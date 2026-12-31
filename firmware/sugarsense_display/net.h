// The touchscreen's side of the network: the snapshot it asks for and the QR
// code it draws. The calls themselves, the wall clock and the pairing are in
// ../SugarSenseShared/src/ss_net.h, shared with every other board.
#ifndef SS_NET_H
#define SS_NET_H

#define SS_MODEL "JC3248W535"
// Where a phone gets the app (the "one more step" screen draws it as a QR
// code). The server sends its own with the no-source answer; this is the
// value used when it does not.
#define SS_APP_URL "https://sugarsense.io/download"
// Where a newer firmware is installed from (the "Update available" page prints
// it). The server sends its own with every answer; this is the fallback.
#define SS_INSTALL_URL "https://app.sugarsense.io/install"

#include "qrcode.h"
#include "ss_net.h"
#include "ui.h"

// ---- the snapshot ------------------------------------------------------------------
// 200 fills `out` (its `state` says what the account can show); 401 = the
// session is gone, pair again. `people` names the followed people the screen
// shows (their ids, comma-separated, at most four); `peoplePoints` asks for
// the whole window of the one person shown alone, else each person comes
// with the two newest readings only (enough for the change). `wantTir` and
// `wantSensor` are the two lines of Settings > Extras: asked for only while
// the person has them on, with the clock offset the display shows, so
// "today" is the day on its own clock.
static int api_snapshot(const char *token, int hours, const char *people, bool peoplePoints, bool wantTir, bool wantSensor, int tzMin, ui::Snapshot &out) {
  JsonDocument body;
  body["hours"] = hours;
  body["model"] = SS_MODEL;
  body["appVersion"] = FW_VERSION;
  if (wantTir) {
    body["tir"] = true;
    body["utcOffsetMinutes"] = tzMin;
  }
  if (wantSensor) body["sensor"] = true;
  if (people && people[0]) {
    JsonArray ids = body["people"].to<JsonArray>();
    const char *p = people;
    while (*p) {
      const char *e = strchr(p, ',');
      const size_t len = e ? (size_t)(e - p) : strlen(p);
      char id[48];
      if (len > 0 && len < sizeof(id)) {
        memcpy(id, p, len);
        id[len] = '\0';
        ids.add(id);
      }
      if (!e) break;
      p = e + 1;
    }
    if (peoplePoints) body["peoplePoints"] = true;
  }
  String payload;
  serializeJson(body, payload);
  JsonDocument doc;
  int status = api_post("/getDisplaySnapshot", payload, token, doc);
  if (status != 200) return status;
  JsonObject r = doc["response"];
  if (r.isNull() || r["state"].isNull()) return -103;
  static ui::Snapshot s;   // the net task's own (too large for its stack)
  s = ui::Snapshot();
  s.state = r["state"] | (int)ss::STATE_NONE;
  // on every answer, whatever the state: the clock offset and the cadence
  s.hasOffset = r["utcOffsetMinutes"].is<int>();
  s.offsetMin = constrain((int)(r["utcOffsetMinutes"] | 0), -720, 840);
  s.pullS = constrain((int)(r["pullSeconds"] | 60), 30, 900);
  // the firmware version the install page serves, and that page
  const char *latest = r["latestVersion"] | "";
  if (latest[0] >= '0' && latest[0] <= '9' && strlen(latest) < sizeof(s.latest)) snprintf(s.latest, sizeof(s.latest), "%s", latest);
  const char *install = r["installUrl"] | "";
  snprintf(s.installUrl, sizeof(s.installUrl), "%s", strncmp(install, "https://", 8) == 0 && strlen(install) < sizeof(s.installUrl) ? install : SS_INSTALL_URL);
  const char *app = r["appUrl"] | "";
  snprintf(s.appUrl, sizeof(s.appUrl), "%s", strncmp(app, "https://", 8) == 0 && strlen(app) < sizeof(s.appUrl) ? app : SS_APP_URL);
  if (s.state == ss::STATE_OK) {
    read_reading(r, hours, &s.hasValue, &s.mgdl, &s.dateMs, &s.arrow, &s.isMmol, &s.band, s.pts, SS_MAX_POINTS, &s.npts, &s.hours);
    // the two optional lines: present only when asked for and known
    if (r["tirToday"].is<int>()) {
      const int tir = r["tirToday"] | -1;
      s.tir = (tir >= 0 && tir <= 100) ? tir : -1;
    }
    s.sensorAsked = wantSensor;
    JsonObject sensor = r["sensor"];
    if (!sensor.isNull()) {
      s.sensorEndsAt = sensor["endsAt"] | (int64_t)0;
      s.sensorGraceEndsAt = sensor["graceEndsAt"] | (int64_t)0;
    }
  }
  // everyone this account follows (the People page), then the ones asked for
  for (JsonObject f : r["followed"].as<JsonArray>()) {
    if (s.nfollowed >= SS_MAX_FOLLOWED) break;
    const char *id = f["id"] | "";
    const char *label = f["label"] | "";
    if (!id[0] || strlen(id) >= sizeof(s.followed[0].id)) continue;
    snprintf(s.followed[s.nfollowed].id, sizeof(s.followed[0].id), "%s", id);
    ui::asciiLabel(label, s.followed[s.nfollowed].label, sizeof(s.followed[0].label));
    s.nfollowed++;
  }
  for (JsonObject p : r["people"].as<JsonArray>()) {
    if (s.npeople >= SS_MAX_TILES) break;
    const char *id = p["id"] | "";
    const char *label = p["label"] | "";
    if (!id[0] || strlen(id) >= sizeof(s.people[0].id)) continue;
    ui::Person &q = s.people[s.npeople];
    snprintf(q.id, sizeof(q.id), "%s", id);
    ui::asciiLabel(label, q.label, sizeof(q.label));
    q.state = p["state"] | (int)ss::STATE_FOLLOWER;
    q.paused = !p["sharingPaused"].isNull();
    if (q.state == ss::STATE_OK) {
      read_reading(p, hours, &q.hasValue, &q.mgdl, &q.dateMs, &q.arrow, &q.isMmol, &q.band, q.pts, SS_MAX_POINTS, &q.npts, &q.hours);
    }
    s.npeople++;
  }
  out = s;
  return 200;
}

// ---- the QR code of the pairing page ----------------------------------------------
static uint8_t qr_mods[45 * 45];
static int qr_n = 0;

static void qr_capture(esp_qrcode_handle_t q) {
  int n = esp_qrcode_get_size(q);
  if (n <= 0 || n > 45) return;
  qr_n = n;
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) qr_mods[y * n + x] = esp_qrcode_get_module(q, x, y) ? 1 : 0;
}

static void qr_make(const char *text) {
  esp_qrcode_config_t cfg;
  cfg.display_func = qr_capture;
  cfg.max_qrcode_version = 7;
  cfg.qrcode_ecc_level = ESP_QRCODE_ECC_LOW;
  qr_n = 0;
  esp_qrcode_generate(&cfg, text);
}

#endif
