// Wi-Fi's far side: the wall clock and the calls every Sugar Sense Display
// makes, whatever board it runs on. The sketch names itself before it
// includes this file:
//   FW_VERSION   its version, "0.5.0"
//   SS_MODEL     its board, as the account's list of displays keeps it
//
// The display is a read-only client. On the network it talks to
// app.sugarsense.io, over TLS checked against the root certificates in
// ss_certs.h, and to the public time servers (pool.ntp.org, time.google.com)
// for the clock; nothing else:
//   POST /displayPairStart {}                     -> a 6-character code, a poll
//                                                    secret and the address of
//                                                    the pairing page
//   POST /displayPairPoll  {pollSecret, deviceId} -> pending, then ONE session
//                                                    token (displayToken)
//   POST /getDisplaySnapshot {hours, people?,     -> the latest reading, the
//        tir?, sensor?, utcOffsetMinutes?}
//        Authorization: Bearer <displayToken>        account's limits and unit,
//                                                    the trend points and the
//                                                    clock offset; `followed`
//                                                    (everyone the account
//                                                    follows) and `people`
//                                                    (the followed ones asked
//                                                    for, each with their own
//                                                    reading) since 0.4.0;
//                                                    `tirToday` and `sensor`
//                                                    (when it ends) only when
//                                                    asked for, since 0.5.0
//   POST /displayUnpair {}                        -> ends the session
//        Authorization: Bearer <displayToken>        ("Disconnect")
// A device with no keyboard shows a code; the person confirms it on a page
// where they are signed in. No sensor password ever reaches the device, and
// the token it holds can only read this one snapshot.
#ifndef SS_SHARED_NET_H
#define SS_SHARED_NET_H

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <sys/time.h>
#include "ss_certs.h"
#include "ss_logic.h"

#if !defined(FW_VERSION) || !defined(SS_MODEL)
#error "define FW_VERSION and SS_MODEL before including ss_net.h"
#endif

#define SS_API "https://app.sugarsense.io/api/v1"
// The page where the person confirms the code. The server names it on every
// pairing start (so a display flashed once survives a page move); these are
// the values used when it does not. The QR code carries the address with the
// code inside, the screen prints the address the way a person would type it.
#define SS_PAIR_URL "https://app.sugarsense.io/display"
#define SS_PAIR_URL_LABEL "app.sugarsense.io/display"

static WiFiClientSecure net_tls;
static HTTPClient net_http;   // one long-lived client, so a connection can be kept between pulls
static char net_device_id[24] = "";

static void net_begin() {
  // "disp-" + the chip's factory MAC: how the server tells displays from watches
  uint64_t mac = ESP.getEfuseMac();
  snprintf(net_device_id, sizeof(net_device_id), "disp-%02x%02x%02x%02x%02x%02x", (unsigned)(mac & 0xFF), (unsigned)((mac >> 8) & 0xFF),
           (unsigned)((mac >> 16) & 0xFF), (unsigned)((mac >> 24) & 0xFF), (unsigned)((mac >> 32) & 0xFF), (unsigned)((mac >> 40) & 0xFF));
  net_tls.setCACert(SS_ROOT_CAS);
  net_http.setReuse(true);
  // UTC only: the display adds its own offset (Settings), it keeps no zone database.
  configTime(0, 0, "pool.ntp.org", "time.google.com");
}

static bool net_wifi_up() { return WiFi.status() == WL_CONNECTED; }

// ---- the wall clock ------------------------------------------------------------
static bool clock_synced() { return time(nullptr) > 1700000000; }

static int64_t clock_now_ms() {
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  return (int64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000;
}

// Every answer from our server carries the time in its Date header. When the
// clock is unset or has drifted by more than a minute, take it from there, so
// the display keeps time on a network that blocks NTP.
static void clock_adopt(const String &dateHeader) {
  int64_t server = 0;
  if (!ss::parseHttpDate(dateHeader.c_str(), &server)) return;
  int64_t drift = server - (int64_t)time(nullptr);
  if (drift > -60 && drift < 60) return;
  struct timeval tv = {(time_t)server, 0};
  settimeofday(&tv, nullptr);
}

// ---- one JSON POST ---------------------------------------------------------------
// Returns the HTTP status (the body parsed into `doc` on 200), or a negative
// number when the request never completed.
static int api_post(const char *path, const String &body, const char *bearer, JsonDocument &doc) {
  for (int attempt = 0; attempt < 2; attempt++) {
    net_http.setConnectTimeout(8000);
    net_http.setTimeout(10000);
    if (!net_http.begin(net_tls, String(SS_API) + path)) return -1;
    static const char *wanted[] = {"Date"};
    net_http.collectHeaders(wanted, 1);
    net_http.setUserAgent("SugarSenseDisplay/" FW_VERSION);
    net_http.addHeader("Content-Type", "application/json");
    net_http.addHeader("Accept", "application/json");
    if (bearer && bearer[0]) net_http.addHeader("Authorization", String("Bearer ") + bearer);
    int status = net_http.POST(body);
    if (status > 0) {
      if (net_http.hasHeader("Date")) clock_adopt(net_http.header("Date"));
      String answer = net_http.getString();
      net_http.end();
      if (status == 200 && deserializeJson(doc, answer) != DeserializationError::Ok) return -100;
      return status;
    }
    // the kept connection was closed by the far end: once more on a fresh one
    net_http.end();
    net_tls.stop();
  }
  return -1;
}

// ---- pairing ---------------------------------------------------------------------
struct PairStart {
  char code[8];
  char secret[64];
  char url[112];     // what the QR code carries: the pairing page with the code inside
  char label[48];    // the same page as a person would type it
  int expiresS;
  int pollS;
};

static int api_pair_start(PairStart &out) {
  JsonDocument doc;
  int status = api_post("/displayPairStart", "{}", nullptr, doc);
  if (status != 200) return status;
  JsonObject r = doc["response"];
  const char *code = r["code"] | "";
  const char *secret = r["pollSecret"] | "";
  if (!code[0] || !secret[0] || strlen(code) >= sizeof(out.code) || strlen(secret) >= sizeof(out.secret)) return -101;
  snprintf(out.code, sizeof(out.code), "%s", code);
  snprintf(out.secret, sizeof(out.secret), "%s", secret);
  out.expiresS = r["expiresInSeconds"] | 600;
  out.pollS = r["pollIntervalSeconds"] | 5;
  if (out.pollS < 2) out.pollS = 2;
  // the server's own address for the page, when it sent a usable one
  const char *url = r["pairUrl"] | "";
  const char *label = r["pairLabel"] | "";
  if (strncmp(url, "https://", 8) == 0 && strlen(url) < sizeof(out.url)) snprintf(out.url, sizeof(out.url), "%s", url);
  else snprintf(out.url, sizeof(out.url), SS_PAIR_URL "?c=%s", out.code);
  if (label[0] && strlen(label) < sizeof(out.label)) ss::asciiLabel(label, out.label, sizeof(out.label));
  else snprintf(out.label, sizeof(out.label), "%s", SS_PAIR_URL_LABEL);
  return 200;
}

// 200 + *pending = still waiting for the person; 200 + a token = paired; 404 =
// the code expired or was used, start over. With the token comes the clock
// offset of the phone that confirmed the code, when the server has it.
static int api_pair_poll(const char *secret, bool *pending, char *token, size_t tokenLen, bool *hasOffset, int *offsetMin) {
  JsonDocument body;
  body["pollSecret"] = secret;
  body["deviceId"] = net_device_id;
  body["model"] = SS_MODEL;
  body["appVersion"] = FW_VERSION;
  String payload;
  serializeJson(body, payload);
  JsonDocument doc;
  int status = api_post("/displayPairPoll", payload, nullptr, doc);
  if (status != 200) return status;
  JsonObject r = doc["response"];
  *pending = r["pending"] | true;
  if (*pending) return 200;
  const char *t = r["displayToken"] | "";
  if (strlen(t) != 43 || strlen(t) >= tokenLen) return -102;
  snprintf(token, tokenLen, "%s", t);
  *hasOffset = r["utcOffsetMinutes"].is<int>();
  *offsetMin = r["utcOffsetMinutes"] | 0;
  return 200;
}

// "Disconnect": end the session on the server too. Best effort: the display
// forgets its token whatever this returns.
static int api_unpair(const char *token) {
  JsonDocument doc;
  return api_post("/displayUnpair", "{}", token, doc);
}

// ---- one reading ---------------------------------------------------------------
// One reading as the server sends it (the account's own at the top level, a
// followed person's inside `people`): the value, its moment, the arrow, the
// unit, the four limits and the points of the window.
static void read_reading(JsonObject r, int hours, bool *hasValue, double *mgdl, int64_t *dateMs, int *arrow, bool *isMmol, ss::Band *band, ss::Point *pts, int maxPts, int *npts, int *outHours) {
  *hasValue = !r["value"].isNull() && (r["date"] | (int64_t)0) > 0;
  *mgdl = r["value"] | 0.0;
  *dateMs = r["date"] | (int64_t)0;
  *arrow = r["arrowDirection"] | 3;
  *isMmol = r["isMmol"] | false;
  *outHours = r["hours"] | hours;
  band->veryLow = r["veryLowLimit"] | ss::DEFAULT_BAND.veryLow;
  band->low = r["lowLimit"] | ss::DEFAULT_BAND.low;
  band->high = r["highLimit"] | ss::DEFAULT_BAND.high;
  band->veryHigh = r["veryHighLimit"] | ss::DEFAULT_BAND.veryHigh;
  *npts = 0;
  JsonArray arr = r["points"].as<JsonArray>();
  int skip = (int)arr.size() - maxPts;   // keep the newest when there are too many
  for (JsonArray p : arr) {
    if (skip-- > 0) continue;
    if (p.size() < 2 || *npts >= maxPts) continue;
    pts[*npts].dateMs = p[0] | (int64_t)0;
    pts[*npts].mgdl = p[1] | 0.0;
    (*npts)++;
  }
}

#endif
