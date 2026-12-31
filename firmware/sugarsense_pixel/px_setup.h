// The clock's own setup network, for a home whose Wi-Fi the clock does not
// know yet and no computer at hand: the clock opens a network named
// "SugarSense", a phone joins it with the eight digits the clock shows, and
// the page that opens there takes the home network's name and password.
// The network has a password of its own on purpose: on an open one the home
// password would cross the air for anybody near to read. It is up only
// during setup; at every other time nothing on the clock listens.
#ifndef SS_PX_SETUP_H
#define SS_PX_SETUP_H

#include <DNSServer.h>
#include <WebServer.h>
#include <WiFi.h>
#include "px_store.h"

#define SETUP_NETWORK "SugarSense"

// Who named the network the clock is joining: its own memory, the page on a
// phone, or the install page over the cable.
enum JoinFrom { FROM_MEMORY = 0, FROM_PHONE, FROM_CABLE };

static WebServer setup_web(80);
static DNSServer setup_dns;
static bool setup_up = false;
static bool setup_asked = false;   // the page sent a network to join
static char setup_ssid[33], setup_pass[65];
static uint32_t setup_touched_ms = 0;   // the last time somebody used the page

// The networks around, from the last scan: by strength, each name once.
struct HomeNet {
  char ssid[33];
  int rssi;
  bool open;
};
static HomeNet networks[12];
static int nnetworks = 0;

// The radio refuses to look around while it is trying to join, so a clock that
// is not on a network stops trying first (the loop starts again when the look
// is over), and a look that could not start is started again.
static bool scan_wanted = false;
static uint32_t scan_try_ms = 0;

static void networks_try_scan() {
  scan_try_ms = millis();
  if (WiFi.scanComplete() == WIFI_SCAN_RUNNING) return;
  if (!net_wifi_up()) {
    WiFi.disconnect();
    delay(100);
  }
  WiFi.scanDelete();
  WiFi.scanNetworks(true);
}

static void networks_start_scan(bool joining) {
  scan_wanted = true;
  if (!joining) networks_try_scan();
}

// True once per finished scan.
static bool networks_collect(bool joining) {
  const int found = WiFi.scanComplete();
  if (found < 0) {
    if (scan_wanted && !joining && found != WIFI_SCAN_RUNNING && millis() - scan_try_ms > 1500) networks_try_scan();
    return false;
  }
  scan_wanted = false;
  nnetworks = 0;
  for (int i = 0; i < found && nnetworks < (int)(sizeof(networks) / sizeof(networks[0])); i++) {
    const String s = WiFi.SSID(i);
    if (s.length() == 0 || s.length() > 32 || s == SETUP_NETWORK) continue;
    bool seen = false;
    for (int k = 0; k < nnetworks; k++) seen = seen || s == networks[k].ssid;
    if (seen) continue;
    snprintf(networks[nnetworks].ssid, sizeof(networks[0].ssid), "%s", s.c_str());
    networks[nnetworks].rssi = WiFi.RSSI(i);
    networks[nnetworks].open = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
    nnetworks++;
  }
  WiFi.scanDelete();
  return true;
}

// A network's name is a stranger's text: never raw in the page.
static String setup_escape(const char *s) {
  String out;
  for (const char *p = s; *p; p++) {
    switch (*p) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&#39;"; break;
      default: out += *p;
    }
  }
  return out;
}

static const char SETUP_HEAD[] =
  "<!doctype html><html lang=en><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
  "<title>Sugar Sense Display</title><style>"
  "body{margin:0;background:#0a0e11;color:#fff;font:17px/1.45 -apple-system,system-ui,Roboto,sans-serif}"
  "main{max-width:26em;margin:0 auto;padding:28px 20px}h1{font-size:25px;margin:0 0 6px}p{color:#8b95a1;margin:0 0 18px}"
  "label{display:flex;align-items:center;gap:12px;background:#161d24;border-radius:14px;padding:14px 16px;margin:0 0 8px}"
  "input[type=text],input[type=password]{box-sizing:border-box;width:100%;background:#161d24;color:#fff;border:1px solid #2c3742;border-radius:14px;padding:14px 16px;font:inherit;margin:0 0 10px}"
  "input[type=radio]{accent-color:#34c06e;width:20px;height:20px;margin:0}"
  "button{width:100%;background:#34c06e;color:#0e1316;border:0;border-radius:999px;padding:16px;font:600 17px/1 inherit;font-size:17px;margin:8px 0 16px}"
  "a{color:#34c06e}b{color:#fff}</style><main>";

static bool setup_ours() { return setup_web.client().localIP() == WiFi.softAPIP(); }

static void setup_page() {
  setup_touched_ms = millis();
  String h = SETUP_HEAD;
  h += "<h1>Connect the clock</h1><p>Pick your home Wi-Fi. The clock uses 2.4 GHz networks.</p><form method=post action=/join>";
  for (int i = 0; i < nnetworks; i++) {
    const String name = setup_escape(networks[i].ssid);
    h += "<label><input type=radio name=ssid value=\"" + name + "\"" + (i == 0 ? " checked" : "") + "><span>" + name + (networks[i].open ? " (open)" : "") + "</span></label>";
  }
  h += String("<label><input type=radio name=ssid value=\"\"") + (nnetworks ? "" : " checked") + "><span>Another network</span></label>";
  // typing a name picks "Another network", picking a listed one clears the name
  h += "<input type=text name=other maxlength=32 placeholder='Its name (for another network)' autocomplete=off autocapitalize=off>"
       "<input type=password name=pass maxlength=64 placeholder='Wi-Fi password' autocomplete=off>"
       "<button>Connect</button></form><p><a href=/scan>Look for networks again</a></p></main>"
       "<script>var f=document.forms[0],r=f.querySelectorAll('[type=radio]');"
       "f.other.oninput=function(){if(this.value)r[r.length-1].checked=true};"
       "r.forEach(function(x){x.onchange=function(){if(x.value)f.other.value=''}})</script>";
  setup_web.send(200, "text/html; charset=utf-8", h);
}

static void setup_join() {
  String ssid = setup_web.arg("ssid"), pass = setup_web.arg("pass");
  if (setup_web.arg("other").length()) ssid = setup_web.arg("other");   // a typed name is meant
  setup_touched_ms = millis();
  if (ssid.length() == 0 || ssid.length() > 32 || pass.length() > 64) {
    setup_web.sendHeader("Location", "/");
    setup_web.send(303);
    return;
  }
  snprintf(setup_ssid, sizeof(setup_ssid), "%s", ssid.c_str());
  snprintf(setup_pass, sizeof(setup_pass), "%s", pass.c_str());
  String h = SETUP_HEAD;
  h += "<h1>Look at the clock</h1><p>It is joining <b>" + setup_escape(setup_ssid) +
       "</b>. If it says WRONG PASSWORD?, come back to this network and try again.</p>"
       "<p>Once it shows a <b>6-character code</b>, open <b>app.sugarsense.io/display</b> on this phone, sign in with the "
       "account you use in the Sugar Sense app, and type the code.</p></main>";
  setup_web.send(200, "text/html; charset=utf-8", h);
  setup_asked = true;
}

static void setup_begin() {
  if (setup_up) return;
  WiFi.disconnect();   // a radio that keeps looking for the lost network serves no phone
  delay(100);
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(SETUP_NETWORK, prefs.setupPass, 1, 0, 2);
  setup_dns.start(53, "*", WiFi.softAPIP());   // every address leads here: phones open the page by themselves
  static bool routed = false;
  if (!routed) {
    routed = true;
    setup_web.on("/", HTTP_GET, []() { if (setup_ours()) setup_page(); else setup_web.send(404); });
    setup_web.on("/join", HTTP_POST, []() { if (setup_ours()) setup_join(); else setup_web.send(404); });
    setup_web.on("/scan", HTTP_GET, []() {
      if (!setup_ours()) return (void)setup_web.send(404);
      setup_touched_ms = millis();
      networks_start_scan(setup_asked);
      setup_web.send(200, "text/html; charset=utf-8", String(SETUP_HEAD) + "<meta http-equiv=refresh content='6;url=/'><h1>Looking...</h1><p>A few seconds.</p></main>");
    });
    setup_web.onNotFound([]() {
      if (!setup_ours()) return (void)setup_web.send(404);
      setup_web.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/");
      setup_web.send(302);
    });
  }
  setup_web.begin();
  setup_asked = false;
  setup_up = true;
  setup_touched_ms = millis();
  networks_start_scan(false);
}

static void setup_end() {
  if (!setup_up) return;
  setup_web.stop();
  setup_dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  setup_up = false;
}

static void setup_service() {
  if (!setup_up) return;
  setup_dns.processNextRequest();
  setup_web.handleClient();
}

#endif
