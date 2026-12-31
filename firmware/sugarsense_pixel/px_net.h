// The clock's side of the network, in a task of its own: the app's loop never
// waits for the server, so a button answers at once whatever the network does.
// The calls themselves, the wall clock and the pairing are in
// ../SugarSenseShared/src/ss_net.h, shared with every other board.
#ifndef SS_PX_NET_H
#define SS_PX_NET_H

#define SS_MODEL "TC001"

#include "ss_net.h"
#include "px_ui.h"
#include "px_sound.h"

static const int MAX_FOLLOWED = 8;

struct Followed {
  char id[48];
  char label[32];
};

struct Answer {
  px::Reading own;           // the account's own glucose
  px::Reading person;        // the followed person asked for ...
  bool personIn = false;     // ... when the answer carries them
  Followed followed[MAX_FOLLOWED];
  int nfollowed = 0;
  bool hasOffset = false;
  int offsetMin = 0;
  int pullS = 60;
  char latest[12] = "";      // the newest firmware for this board
  uint8_t sound = px::SOUND_NONE;   // the setting in force, SOUND_NONE = the server says nothing of a sound
  int alert = px::PLAY_NONE;        // an alert that went out to the phone ...
  int64_t alertMs = 0;              // ... and when
  px::SoundAsk asked;               // the change this answer has already seen
  bool hush = false;                // a snooze or a quiet window runs
};

static void net_reading(JsonObject r, px::Reading &out) {
  ss::Point pts[64];
  int n = 0, hours = 0;
  read_reading(r, 1, &out.hasValue, &out.mgdl, &out.dateMs, &out.arrow, &out.isMmol, &out.band, pts, 64, &n, &hours);
  // the tail is all the change needs: its partner and the newest reading
  out.ntail = n < 2 ? n : 2;
  for (int i = 0; i < out.ntail; i++) out.tail[i] = pts[n - out.ntail + i];
}

// 200 fills `out`; 401 = the session is gone, pair again. `person` = the
// followed person the clock shows, or "" for the account's own glucose.
// `ask` = the sound the person chose on the clock, if the server has not seen it.
static int api_glance(const char *token, const char *person, const px::SoundAsk &ask, Answer &out) {
  JsonDocument body;
  body["hours"] = 1;
  body["model"] = SS_MODEL;
  body["appVersion"] = FW_VERSION;
  if (person[0]) body["people"].to<JsonArray>().add(person);
  body["sound"] = true;   // this board can ring
  if (ask.sound < px::SOUNDS) {
    body["setSound"] = px::SOUND_WIRE[ask.sound];
    if (ask.atMs > 0) body["setSoundAt"] = ask.atMs;
  }
  String payload;
  serializeJson(body, payload);
  JsonDocument doc;
  const int status = api_post("/getDisplaySnapshot", payload, token, doc);
  if (status != 200) return status;
  JsonObject r = doc["response"];
  if (r.isNull() || r["state"].isNull()) return -103;
  out = Answer();
  out.own.state = r["state"] | (int)ss::STATE_NONE;
  if (out.own.state == ss::STATE_OK) net_reading(r, out.own);
  out.hasOffset = r["utcOffsetMinutes"].is<int>();
  out.offsetMin = constrain((int)(r["utcOffsetMinutes"] | 0), -720, 840);
  out.pullS = constrain((int)(r["pullSeconds"] | 60), 30, 900);
  const char *latest = r["latestVersion"] | "";
  if (latest[0] >= '0' && latest[0] <= '9' && strlen(latest) < sizeof(out.latest)) snprintf(out.latest, sizeof(out.latest), "%s", latest);
  out.sound = px::soundFromWire(r["sound"] | "");
  out.asked = ask;
  out.hush = r["hush"] | false;
  out.alert = px::alertFromWire(r["alert"]["kind"] | "");
  out.alertMs = r["alert"]["at"] | (int64_t)0;
  for (JsonObject f : r["followed"].as<JsonArray>()) {
    const char *id = f["id"] | "";
    if (out.nfollowed >= MAX_FOLLOWED || !id[0] || strlen(id) >= sizeof(out.followed[0].id)) continue;
    Followed &one = out.followed[out.nfollowed++];
    snprintf(one.id, sizeof(one.id), "%s", id);
    ss::asciiLabel(f["label"] | "", one.label, sizeof(one.label));
  }
  for (JsonObject p : r["people"].as<JsonArray>()) {
    if (!person[0] || strcmp(p["id"] | "", person) != 0) continue;
    out.personIn = true;
    out.person.followed = true;
    out.person.state = ss::STATE_OK;
    out.person.notShared = (p["state"] | (int)ss::STATE_FOLLOWER) != ss::STATE_OK;
    out.person.paused = !p["sharingPaused"].isNull();
    if (!out.person.notShared) net_reading(p, out.person);
  }
  return 200;
}

// ---- the task -----------------------------------------------------------------------
enum Job { JOB_NONE = 0, JOB_PAIR, JOB_PULL };

// What the loop asks for and what the task hands back, under one lock. `order`
// grows with every new ask: an answer to an older one is dropped, so a reading
// can never land under another person or another session.
static struct {
  Job job = JOB_NONE;
  uint32_t order = 0;
  char token[48] = "";
  char person[48] = "";
  px::SoundAsk ask;          // goes with every pull until the server answered it
  char endToken[48] = "";    // a session to end on the server
  // pairing
  char code[8] = "";
  char codeUrl[112] = "";
  char newToken[48] = "";
  // the last pull
  Answer answer;
  int rc = 0;
  bool fresh = false;
  // both
  bool hasOffset = false;
  int offsetMin = 0;
  int trouble = 0;           // the last failure while pairing (an HTTP status or a negative number), 0 = none
} net;
static SemaphoreHandle_t net_lock = nullptr;
static TaskHandle_t net_handle = nullptr;
static volatile uint32_t net_beat_ms = 0, app_beat_ms = 0;

struct NetLock {
  NetLock() { xSemaphoreTake(net_lock, portMAX_DELAY); }
  ~NetLock() { xSemaphoreGive(net_lock); }
};

static void net_order(Job job, const char *token, const char *person, const px::SoundAsk &ask = px::SoundAsk()) {
  {
    NetLock hold;
    net.job = job;
    net.order++;
    snprintf(net.token, sizeof(net.token), "%s", token);
    snprintf(net.person, sizeof(net.person), "%s", person);
    net.ask = ask;
    net.code[0] = net.codeUrl[0] = net.newToken[0] = '\0';
    net.fresh = false;
    net.trouble = 0;
  }
  if (net_handle) xTaskNotifyGive(net_handle);
}

// The server has seen the change: the pulls that follow say nothing of it, or they
// would undo a change made on the account's page.
static void net_sound_answered() {
  NetLock hold;
  net.ask = px::SoundAsk();
}

static void net_end_session(const char *token) {
  {
    NetLock hold;
    snprintf(net.endToken, sizeof(net.endToken), "%s", token);
  }
  if (net_handle) xTaskNotifyGive(net_handle);
}

static void net_task(void *) {
  static PairStart ps;
  static Answer got;
  uint32_t order = 0, next = 0, codeUntil = 0;
  for (;;) {
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100));
    net_beat_ms = millis();
    // The LEDs keep their last frame when a program stops, and a number that
    // stands still is the one thing this clock must never show: a loop that
    // has not come round for 30 seconds restarts the clock.
    if (app_beat_ms && (int32_t)(millis() - app_beat_ms) > 30000) ESP.restart();
    if (!net_wifi_up()) continue;
    char ending[48], token[48], person[48];
    px::SoundAsk ask;
    Job job;
    {
      NetLock hold;
      snprintf(ending, sizeof(ending), "%s", net.endToken);
      net.endToken[0] = '\0';
      job = net.job;
      if (order != net.order) {   // a new ask starts now
        order = net.order;
        next = millis();
        codeUntil = 0;
        ps = PairStart();
      }
      snprintf(token, sizeof(token), "%s", net.token);
      snprintf(person, sizeof(person), "%s", net.person);
      ask = net.ask;
    }
    if (ending[0]) api_unpair(ending);
    if (job == JOB_NONE || (int32_t)(millis() - next) < 0) continue;

    if (job == JOB_PULL) {
      const uint32_t t0 = millis();
      const int rc = api_glance(token, person, ask, got);
      Serial.printf("pull: http=%d took=%ums heap=%u\n", rc, (unsigned)(millis() - t0), (unsigned)ESP.getFreeHeap());
      next = millis() + (rc == 200 ? (uint32_t)got.pullS * 1000 : (rc == 429 ? 65000 : 20000));   // the server counts by the minute
      NetLock hold;
      if (order != net.order) continue;
      if (rc == 200) net.answer = got;
      net.rc = rc;
      net.fresh = true;
      continue;
    }

    // pairing: a code lives ten minutes, a fresh one follows by itself
    if (!ps.code[0] || (int32_t)(codeUntil - millis()) <= 0) {
      ps = PairStart();
      const int rc = api_pair_start(ps);
      if (rc != 200) ps.code[0] = '\0';
      next = millis() + (rc == 200 ? (uint32_t)ps.pollS * 1000 : (rc == 429 ? 60000 : 8000));
      codeUntil = millis() + (uint32_t)ps.expiresS * 1000 - 5000;
      Serial.printf("pairing: start http=%d\n", rc);
      NetLock hold;
      if (order != net.order) continue;
      snprintf(net.code, sizeof(net.code), "%s", ps.code);
      snprintf(net.codeUrl, sizeof(net.codeUrl), "%s", ps.url);
      net.trouble = rc == 200 ? 0 : rc;
      continue;
    }
    bool pending = true, hasOffset = false;
    int offsetMin = 0;
    char fresh[48] = "";
    const int rc = api_pair_poll(ps.secret, &pending, fresh, sizeof(fresh), &hasOffset, &offsetMin);
    next = millis() + (uint32_t)ps.pollS * 1000;
    if (rc == 404) ps.code[0] = '\0', next = millis();
    NetLock hold;
    if (order != net.order) continue;
    net.trouble = rc == 200 || rc == 404 ? 0 : rc;
    if (rc != 200 || pending) continue;
    Serial.println("pairing: paired");
    snprintf(net.newToken, sizeof(net.newToken), "%s", fresh);
    net.hasOffset = hasOffset;
    net.offsetMin = constrain(offsetMin, -720, 840);
    net.job = JOB_NONE;
  }
}

static void net_start() {
  net_lock = xSemaphoreCreateMutex();
  net_begin();
  net_tls.setHandshakeTimeout(20);   // seconds; the library's two minutes would hold a pull for too long
  // TLS with certificate checks needs a deep stack.
  xTaskCreatePinnedToCore(net_task, "net", 14336, nullptr, 1, &net_handle, 0);
}

#endif
