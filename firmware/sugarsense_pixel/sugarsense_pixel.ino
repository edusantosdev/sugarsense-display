// Sugar Sense display on a pixel clock (Ulanzi TC001, model 2882).
//
// The same free second screen as the touchscreen in ../sugarsense_display, on
// 32 x 8 LEDs: the number in its zone color, the arrow and the change, or the
// time beside the number. It pairs with a Sugar Sense account by a
// 6-character code and asks for that account's glucose once a minute.
//
// NOT A MEDICAL DEVICE. Past 15 minutes without a reading it says "NO DATA"
// instead of an old number. It is silent until somebody turns its sound on, and
// then the sound is an extra one: it rings when the phone was alerted, it needs
// the Wi-Fi and the cable, and it never replaces the alerts on the phone.
// Treatment decisions belong on your phone and your sensor's own app.
//
// Files: px_ui.h (every face and the light), px_sound.h (when it rings, what it
// plays), px_hw.h (the board), px_store.h
// (settings), px_net.h (the server, in a task of its own), px_setup.h (the
// clock's own setup network), improv.h (Wi-Fi from the install page, over the
// cable). The display rules and the server calls: ../SugarSenseShared/src.
//
// The buttons: left / right = darker / brighter, middle = the other face,
// middle held = the menu (left / right change, middle = next, held = close).
// While it rings any of them makes it stop.

#define FW_VERSION "0.2.1"
// The name the install page's manifest carries too: the browser compares them
// to tell an update from another firmware.
#define PX_FIRMWARE_NAME "Sugar Sense Display TC001"

#include "improv.h"
#include "px_ui.h"
#include "px_sound.h"
#include "px_hw.h"
#include "px_store.h"
#include "px_net.h"
#include "px_setup.h"

#define INSTALL_PAGE "APP.SUGARSENSE.IO/INSTALL"

enum Mode { M_SETUP = 0, M_JOINING, M_PAIR, M_HOME };
static Mode mode = M_JOINING;
static uint32_t mode_ms = 0;      // since when

static px::Reading reading;       // what the home face shows
static Followed followed[MAX_FOLLOWED];
static int nfollowed = 0;
static bool own_source = false;   // the account has a glucose source of its own
static char latest[12] = "";
static char code[8] = "", code_url[112] = "";
static int pair_trouble = 0;

static char said[72] = "";        // words that take the clock for a moment
static uint32_t said_ms = 0, said_for = 0;
static uint32_t level_until = 0;  // the brightness bars are up until then
static px::RoomLight room;
static int level_now = 0;

// Below the first mark the room is dark, above the second it is lit (raw
// readings of the light sensor, 0..4095; `light` on the console prints them).
static const int DARK_BELOW = 60, LIGHT_ABOVE = 140;

static void enter(Mode m) {
  mode = m;
  mode_ms = millis();
}

static void say(const char *words, uint32_t forMs) {
  snprintf(said, sizeof(said), "%s", words);
  said_ms = millis();
  const uint32_t pass = px::wordsPassMs(said);
  said_for = pass > forMs ? pass : forMs;
}

// ---- whose glucose --------------------------------------------------------------------
static const char *followed_label(int i) {
  static char alone[12];
  for (const char *p = followed[i].label; *p; p++)
    if ((*p >= '0' && *p <= '9') || (*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z')) return followed[i].label;
  snprintf(alone, sizeof(alone), "PERSON %d", i + 1);   // a name in letters the clock does not have
  return alone;
}

static int followed_index(const char *id) {
  for (int i = 0; i < nfollowed; i++)
    if (strcmp(followed[i].id, id) == 0) return i;
  return -1;
}

static bool shows_other() { return prefs.person[0] && strcmp(prefs.person, "me") != 0; }

static uint32_t pull_due = 0;   // a pull waits for the choice to rest, 0 = none

static void pull_now() {
  pull_due = 0;
  net_order(JOB_PULL, prefs.token, shows_other() ? prefs.person : "", prefs.soundAsk);
}

// Another person: the number on the clock goes at once, never to stand under
// the new name for a second, and an answer still on its way is dropped. The
// ask itself waits until the choice has rested: the server answers a clock
// twelve times a minute, and a walk through the list must not use that up.
static void show_person(const char *id) {
  snprintf(prefs.person, sizeof(prefs.person), "%s", id);
  store_save();
  reading = px::Reading();
  mode_ms = millis();   // the wait for this person's number starts now
  net_order(JOB_NONE, "", "");
  pull_due = (millis() + 900) | 1;
}

// ---- the sound ----------------------------------------------------------------------------
// Always about the account's OWN glucose, whoever the clock shows.
static px::Reading own_reading;
static bool can_sound = false;   // the server speaks of a sound for this clock
static bool hush = false;        // a snooze or a quiet window runs: no missing-data note
static px::Outage outage;
static int playing = px::PLAY_NONE;
static uint32_t playing_ms = 0;
static bool playing_trial = false;   // asked for over USB: rings whatever the glucose is

static void play(int what, bool trial = false) {
  playing = what;
  playing_trial = trial;
  playing_ms = millis();
  if (px::isRing(what)) Serial.printf("ring: %s\n", what == px::PLAY_VERY_LOW ? "very low" : "very high");
}

static void sound_forget() {
  playing = px::PLAY_NONE;
  prefs.sound = px::SOUND_OFF;
  prefs.soundAsk = px::SoundAsk();
  prefs.heard = px::Heard();
  own_reading = px::Reading();
  can_sound = hush = false;
  outage = px::Outage();
}

// Chosen in the menu: in force here at once, and carried to the server by the
// next pull (it waits a moment for the choice to rest, like another person).
static void sound_choose(int sound) {
  if (sound > prefs.sound) play(sound == px::SOUND_LOW ? px::PLAY_TRY_LOW : px::PLAY_TRY_HIGH);
  prefs.sound = prefs.soundAsk.sound = (uint8_t)sound;
  prefs.soundAsk.atMs = clock_synced() ? clock_now_ms() : 0;
  store_save();
  net_order(JOB_NONE, "", "");
  pull_due = (millis() + 900) | 1;
}

// The server's word. A change made on the account's page is said and heard here,
// so nobody has to wonder whether it arrived.
static void sound_answer(uint8_t sound, const px::SoundAsk &asked) {
  can_sound = sound != px::SOUND_NONE;
  if (!can_sound) return;
  if (prefs.soundAsk.sound != px::SOUND_NONE) {
    if (!px::sameAsk(asked, prefs.soundAsk)) return;   // it has not seen our change: the next pull carries it
    prefs.soundAsk = px::SoundAsk();   // seen: what it says now holds, ours or a newer one from the page
    net_sound_answered();
    store_save();
  }
  if (sound == prefs.sound) return;
  if (sound > prefs.sound && !px::isRing(playing)) play(sound == px::SOUND_LOW ? px::PLAY_TRY_LOW : px::PLAY_TRY_HIGH);
  prefs.sound = sound;
  if (px::isRing(playing) && !px::covers(sound, playing)) playing = px::PLAY_NONE;   // switched off from the page while it rings
  store_save();
  say(sound == px::SOUND_OFF ? "SOUND OFF" : "SOUND ON", 2500);
}

static void sound_service() {
  const int64_t now = clock_now_ms();
  const bool known = clock_synced();
  if (px::lostData(outage, px::isCurrent(own_reading, now, known), prefs.sound != px::SOUND_OFF, !can_sound || hush || playing != px::PLAY_NONE)) play(px::PLAY_NO_DATA);
  const uint32_t ms = millis() - playing_ms;
  if (ms >= px::playMs(playing) || (!playing_trial && px::leftZone(own_reading, now, known, playing))) playing = px::PLAY_NONE;
  const px::Tone t = px::toneAt(playing, ms);
  hw_tone(t.hz, t.loud);
}

// ---- pairing and its end -----------------------------------------------------------------
static void begin_pairing() {
  pull_due = 0;
  code[0] = code_url[0] = '\0';
  pair_trouble = 0;
  net_order(JOB_PAIR, "", "");
  enter(M_PAIR);
}

static void begin_home() {
  pull_now();
  enter(M_HOME);
}

static void forget_account() {
  prefs.token[0] = prefs.person[0] = '\0';
  sound_forget();
  store_save();
  reading = px::Reading();
  nfollowed = 0;
  own_source = false;
}

static void adopt_offset(bool has, int minutes) {
  if (!has || minutes == prefs.tzMin) return;
  prefs.tzMin = (int16_t)minutes;
  store_save();
}

static void net_collect() {
  static Answer a;
  int rc = 0;
  bool fresh = false;
  char token[48] = "";
  {
    NetLock hold;
    fresh = net.fresh;
    net.fresh = false;
    rc = net.rc;
    if (fresh && rc == 200) a = net.answer;
    snprintf(code, sizeof(code), "%s", net.code);
    snprintf(code_url, sizeof(code_url), "%s", net.codeUrl);
    pair_trouble = net.trouble;
    if (net.newToken[0]) {
      snprintf(token, sizeof(token), "%s", net.newToken);
      net.newToken[0] = '\0';
      if (net.hasOffset) prefs.tzMin = (int16_t)net.offsetMin;
    }
  }
  if (token[0]) {
    snprintf(prefs.token, sizeof(prefs.token), "%s", token);
    prefs.person[0] = '\0';
    sound_forget();   // a new pairing starts silent
    store_save();
    reading = px::Reading();
    say("PAIRED", 1800);
    begin_home();
    return;
  }
  if (!fresh) return;
  if (rc == 401) {   // the session was ended on the account
    forget_account();
    begin_pairing();
    return;
  }
  if (rc != 200) return;   // the reading on the clock ages by itself
  adopt_offset(a.hasOffset, a.offsetMin);
  snprintf(latest, sizeof(latest), "%s", a.latest);
  own_source = a.own.state == ss::STATE_OK;
  own_reading = a.own;
  hush = a.hush;
  sound_answer(a.sound, a.asked);
  if (px::covers(prefs.sound, a.alert) && px::isNews(prefs.heard, a.alert, a.alertMs)) {
    store_save();
    if (!px::leftZone(own_reading, clock_now_ms(), clock_synced(), a.alert)) play(a.alert);
  }
  nfollowed = a.nfollowed;
  memcpy(followed, a.followed, sizeof(followed));
  const char *choice = px::firstChoice(prefs.person, a.own.state, nfollowed ? followed[0].id : "");
  if (strcmp(choice, prefs.person) != 0) {   // the first answer of a new pairing
    if (strcmp(choice, "me") == 0) {
      snprintf(prefs.person, sizeof(prefs.person), "me");
      store_save();
    } else {
      say(followed_label(0), 2500);
      show_person(choice);
      return;
    }
  }
  if (!shows_other()) {
    reading = a.own;
  } else if (a.personIn) {
    reading = a.person;
  } else if (nfollowed > 0 && followed_index(prefs.person) < 0) {
    reading = px::Reading();   // no longer followed: say so, show nobody else
    reading.state = ss::STATE_OK;
    reading.followed = reading.notShared = true;
  }
}

// ---- joining a network ----------------------------------------------------------------------
static struct {
  bool on = false;
  JoinFrom from = FROM_MEMORY;
  char ssid[33] = "", pass[65] = "";
  uint32_t ms = 0;
} joining;
// Set by the radio when the network gave this clock an address. The status word
// alone is not enough: for a moment after a change it still describes the old
// network, and a wrong password would be taken for a right one.
static volatile bool got_address = false;
static uint32_t cable_url_until = 0;   // the browser waits for the pairing page's address

static void improv_state(improv::State s) {
  uint8_t out[improv::MAX_PACKET + 1] = {'\n'};
  const uint8_t v = s;
  Serial.write(out, 1 + improv::packet(out + 1, improv::T_STATE, &v, 1));
}
static improv::Error cable_error = improv::E_NONE;   // the one the browser was told last
static void improv_error(improv::Error e) {
  cable_error = e;
  uint8_t out[improv::MAX_PACKET + 1] = {'\n'};
  const uint8_t v = e;
  Serial.write(out, 1 + improv::packet(out + 1, improv::T_ERROR, &v, 1));
}
static void improv_result(improv::Command c, const char *const *strings, int count) {
  uint8_t out[improv::MAX_PACKET + 1] = {'\n'};
  Serial.write(out, 1 + improv::result(out + 1, c, strings, count));
}
static void improv_url(improv::Command c) {
  const char *url = code_url[0] && !prefs.token[0] ? code_url : SS_PAIR_URL;
  improv_result(c, &url, 1);
}

static void join(const char *ssid, const char *pass, JoinFrom from) {
  snprintf(joining.ssid, sizeof(joining.ssid), "%s", ssid);
  snprintf(joining.pass, sizeof(joining.pass), "%s", pass);
  joining.from = from;
  joining.on = true;
  joining.ms = millis();
  pull_due = 0;
  net_order(JOB_NONE, "", "");
  WiFi.scanDelete();
  WiFi.mode(setup_up ? WIFI_AP_STA : WIFI_STA);
  WiFi.disconnect();
  delay(100);
  got_address = false;
  WiFi.begin(joining.ssid, joining.pass);
  if (from == FROM_CABLE) improv_state(improv::S_JOINING);
  enter(M_JOINING);
}

static void begin_setup() {
  pull_due = 0;
  net_order(JOB_NONE, "", "");
  setup_begin();
  enter(M_SETUP);
}

static void join_service() {
  if (!joining.on) return;
  if (got_address && net_wifi_up() && WiFi.SSID() == joining.ssid) {
    joining.on = false;
    Serial.println("wifi: joined");
    if (joining.from != FROM_MEMORY) {
      snprintf(prefs.ssid, sizeof(prefs.ssid), "%s", joining.ssid);
      snprintf(prefs.wpass, sizeof(prefs.wpass), "%s", joining.pass);
      store_save();
    }
    setup_end();
    if (joining.from == FROM_CABLE) {
      improv_state(improv::S_ONLINE);
      cable_url_until = millis() + 10000;
    }
    if (prefs.token[0]) begin_home();
    else begin_pairing();
    return;
  }
  if (millis() - joining.ms < 20000) return;
  joining.on = false;
  Serial.println("wifi: could not join");
  if (joining.from == FROM_CABLE) {
    improv_error(improv::E_CANNOT_JOIN);
    improv_state(improv::S_READY);
  }
  if (joining.from != FROM_MEMORY) say("WRONG PASSWORD?", 2500);
  if (joining.from == FROM_MEMORY && prefs.token[0]) {
    begin_home();   // a paired clock keeps trying its own network (loop) and says "NO WI-FI"
    return;
  }
  if (joining.from == FROM_CABLE && prefs.ssid[0] && !setup_up) {   // back to the one that worked
    join(prefs.ssid, prefs.wpass, FROM_MEMORY);
    return;
  }
  begin_setup();   // from there the clock goes back to its own network by itself (loop)
}

// ---- the cable: the install page, and a small console ----------------------------------------
// Beside the browser's packets the clock answers a few line commands, for
// checking a build from a computer (tools/pixeltool.py):
//   info | light | shot | press left|middle|right|hold | play low|high|nodata
// It needs the cable in hand; nothing here is reachable over the network.
static bool cable_scan = false;   // the browser asked for the networks
static uint32_t cable_scan_ms = 0;

static void print_info() {
  Serial.printf("INFO v%s up=%lus id=%s mode=%d wifi=%d rssi=%d paired=%d other=%d state=%d ageMin=%d synced=%d light=%d dark=%d level=%d face=%d sound=%d ask=%d can=%d playing=%d heap=%u low=%u\n",
                FW_VERSION, (unsigned long)(millis() / 1000), net_device_id, (int)mode, net_wifi_up() ? 1 : 0, net_wifi_up() ? (int)WiFi.RSSI() : 0,
                prefs.token[0] ? 1 : 0, shows_other() ? 1 : 0, reading.state, ss::elapsedMinutes(clock_now_ms(), reading.dateMs),
                clock_synced() ? 1 : 0, hw_light_raw, room.dark ? 1 : 0, level_now, prefs.face,
                prefs.sound, prefs.soundAsk.sound == px::SOUND_NONE ? -1 : prefs.soundAsk.sound, can_sound ? 1 : 0, playing, (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap());
}

static void console_line(const char *line) {
  if (strcmp(line, "info") == 0) print_info();
  else if (strcmp(line, "light") == 0) Serial.printf("LIGHT %d\n", hw_light_raw);
  else if (strcmp(line, "press left") == 0) hw_typed = P_LEFT;
  else if (strcmp(line, "press middle") == 0) hw_typed = P_MIDDLE;
  else if (strcmp(line, "press right") == 0) hw_typed = P_RIGHT;
  else if (strcmp(line, "press hold") == 0) hw_typed = P_HOLD;
  else if (strcmp(line, "play low") == 0) play(px::PLAY_VERY_LOW, true);
  else if (strcmp(line, "play high") == 0) play(px::PLAY_VERY_HIGH, true);
  else if (strcmp(line, "play nodata") == 0) play(px::PLAY_NO_DATA);
  else if (strcmp(line, "shot") == 0) {
    Serial.printf("SHOT %d\n", hw_shown_level);
    for (int y = 0; y < px::H; y++) {
      char row[px::W + 1];
      for (int x = 0; x < px::W; x++) row[x] = (char)('0' + hw_shown[y][x]);
      row[px::W] = '\0';
      Serial.println(row);
    }
    Serial.println("END");
  }
}

static void improv_command(const improv::Request &q) {
  if (improv::clearsError(q.command, cable_error)) improv_error(improv::E_NONE);
  switch (q.command) {
    case improv::C_WIFI:
      join(q.ssid, q.password, FROM_CABLE);
      break;
    case improv::C_STATE:
      improv_state(joining.on ? improv::S_JOINING : (net_wifi_up() ? improv::S_ONLINE : improv::S_READY));
      if (!joining.on && net_wifi_up()) improv_url(improv::C_STATE);
      break;
    case improv::C_INFO: {
      const char *about[] = {PX_FIRMWARE_NAME, FW_VERSION, "ESP32", "Ulanzi TC001"};
      improv_result(improv::C_INFO, about, 4);
      break;
    }
    case improv::C_SCAN:
      cable_scan = true;
      cable_scan_ms = millis();
      networks_start_scan(joining.on);
      break;
    default: break;
  }
}

static void cable_service() {
  static improv::Reader reader;
  static improv::Request request;
  static char line[40];
  static size_t len = 0;
  while (Serial.available() > 0) {
    const uint8_t b = (uint8_t)Serial.read();
    switch (reader.feed(b, request)) {
      case improv::H_REQUEST: improv_command(request); len = 0; break;
      case improv::H_ERROR: improv_error(reader.error); len = 0; break;
      case improv::H_MORE: break;
      case improv::H_TEXT:
        if (b == '\n' || b == '\r') {
          line[len] = '\0';
          if (len) console_line(line);
          len = 0;
        } else if (len < sizeof(line) - 1) {
          line[len++] = (char)b;
        }
    }
  }
  // answered even when the radio could not look: the browser waits for the end
  const bool looked = networks_collect(joining.on);
  if (cable_scan && (looked || millis() - cable_scan_ms > 25000)) {
    cable_scan = false;
    for (int i = 0; i < nnetworks; i++) {
      char rssi[8];
      snprintf(rssi, sizeof(rssi), "%d", networks[i].rssi);
      const char *one[] = {networks[i].ssid, rssi, networks[i].open ? "NO" : "YES"};
      improv_result(improv::C_SCAN, one, 3);
    }
    improv_result(improv::C_SCAN, nullptr, 0);
  }
  // the address the browser offers to open: the pairing page with this
  // clock's code inside, as soon as the server gave one
  if (cable_url_until && (prefs.token[0] || code_url[0] || (int32_t)(millis() - cable_url_until) > 0)) {
    cable_url_until = 0;
    improv_url(improv::C_WIFI);
  }
}

// ---- the menu -------------------------------------------------------------------------------------
enum Item { I_CLOCK = 0, I_SOUND, I_WHO, I_WIFI, I_UNPAIR, I_VERSION, ITEMS };
static bool menu_open = false, menu_sure = false;
static int menu_item = 0;
static uint32_t menu_ms = 0, menu_item_ms = 0;

// The account's own glucose first, then the followed people.
static int people_count() { return (own_source ? 1 : 0) + nfollowed; }
static int people_at() {   // the one on the clock, -1 = no longer one of them
  if (!shows_other()) return own_source ? 0 : -1;
  const int i = followed_index(prefs.person);
  return i < 0 ? -1 : i + (own_source ? 1 : 0);
}

static bool item_exists(int item) {
  if (item == I_WHO) return prefs.token[0] && px::canChoose(people_at(), people_count());
  if (item == I_SOUND) return prefs.token[0] && can_sound;
  if (item == I_UNPAIR) return prefs.token[0] != '\0';
  return true;
}

static void menu_go(int item) {
  while (item < ITEMS && !item_exists(item)) item++;
  menu_open = item < ITEMS;
  menu_item = item;
  menu_sure = false;
  menu_ms = menu_item_ms = millis();
}

static void menu_words(char *out, size_t n) {
  out[0] = '\0';
  switch (menu_item) {
    case I_CLOCK: snprintf(out, n, "%s", prefs.clock12 ? "12H" : "24H"); break;
    case I_SOUND: snprintf(out, n, "%s", px::SOUND_WARNING); break;   // the setting itself is a picture (draw)
    case I_WHO: {
      const int i = followed_index(prefs.person);
      snprintf(out, n, "%s", !shows_other() ? "ME" : (i >= 0 ? followed_label(i) : "NOT SHARED"));
      break;
    }
    case I_WIFI: snprintf(out, n, "WI-FI >"); break;
    case I_UNPAIR: snprintf(out, n, menu_sure ? "SURE? >" : "UNPAIR >"); break;
    case I_VERSION:
      if (latest[0] && ss::compareVersions(latest, FW_VERSION) > 0) snprintf(out, n, "UPDATE %s: " INSTALL_PAGE, latest);
      else snprintf(out, n, "V" FW_VERSION);
      break;
    default: break;
  }
}

static void menu_change(int dir) {
  switch (menu_item) {
    case I_CLOCK:
      prefs.clock12 = !prefs.clock12;
      store_save();
      break;
    case I_SOUND:
      // off, very low, very low and very high; the way out of "off" asks first
      if (dir < 0) {
        if (!menu_sure && prefs.sound > px::SOUND_OFF) sound_choose(prefs.sound - 1);
        menu_sure = false;
      } else if (prefs.sound == px::SOUND_OFF && !menu_sure) {
        menu_sure = true;
      } else {
        menu_sure = false;
        if (prefs.sound < px::SOUND_LOW_HIGH) sound_choose(prefs.sound + 1);
      }
      break;
    case I_WHO: {
      const int to = px::nextChoice(people_at(), dir, people_count());
      if (to >= 0) show_person(own_source && to == 0 ? "me" : followed[to - (own_source ? 1 : 0)].id);
      break;
    }
    case I_WIFI:
      if (dir > 0) {
        menu_open = false;
        begin_setup();
      }
      break;
    case I_UNPAIR:
      if (dir < 0) {
        menu_sure = false;
      } else if (!menu_sure) {
        menu_sure = true;
      } else {
        menu_open = false;
        net_end_session(prefs.token);
        forget_account();
        begin_pairing();
      }
      break;
    default: break;
  }
  menu_item_ms = millis();
}

static void on_press(Press p) {
  if (p == P_NONE) return;
  const uint32_t now = millis();
  if (menu_open) {
    menu_ms = now;
    if (p == P_HOLD) menu_open = false;
    else if (p == P_MIDDLE || !item_exists(menu_item)) menu_go(menu_item + 1);   // an answer may have emptied it
    else menu_change(p == P_RIGHT ? 1 : -1);
    return;
  }
  if (p == P_HOLD) {
    if (mode == M_SETUP && prefs.ssid[0]) {   // leave the setup: back to the network the clock knows
      setup_end();
      join(prefs.ssid, prefs.wpass, FROM_MEMORY);
    } else if (mode != M_SETUP && !joining.on) {
      menu_go(0);
    }
    return;
  }
  if (p == P_MIDDLE) {
    if (mode != M_HOME) return;
    prefs.face = (prefs.face + 1) % px::FACES;
    store_save();
    return;
  }
  // Left and right set the brightness in force: the dark room's while the room
  // is dark, the day's otherwise. The first press only shows it.
  uint8_t &level = room.dark ? prefs.nightLevel : prefs.dayLevel;
  if (level_until && (int32_t)(level_until - now) > 0) {
    level = (uint8_t)constrain((int)level + (p == P_RIGHT ? 1 : -1), 1, px::LEVELS);
    level_now = level;
    store_save();
  }
  level_until = now + 1800;
}

// ---- the picture --------------------------------------------------------------------------------------
static void draw_setup(uint32_t ms) {
  if (WiFi.softAPgetStationNum() > 0) {   // a phone is in: its page opens by itself, or here
    px::drawWords("OPEN 192.168.4.1", ms, px::WHITE);
    return;
  }
  static const char *const HOW = "JOIN WI-FI " SETUP_NETWORK ", PASSWORD:";
  const uint32_t pass = px::wordsPassMs(HOW), t = ms % (pass + 9000);
  if (t < pass) px::drawWords(HOW, t, px::WHITE);
  else px::drawDigits(prefs.setupPass);
}

static void draw() {
  const uint32_t now = millis();
  if (menu_open && now - menu_ms > (menu_item == I_SOUND && menu_sure ? 40000u : 15000u)) menu_open = false;
  if (px::isRing(playing)) {
    px::drawRinging(own_reading, clock_now_ms(), clock_synced(), playing, now - playing_ms);
    return;
  }
  if (level_until && (int32_t)(level_until - now) > 0) {
    px::drawLevel(room.dark ? prefs.nightLevel : prefs.dayLevel);
    return;
  }
  level_until = 0;
  if (menu_open && menu_item == I_SOUND && !menu_sure) {
    px::drawSound(prefs.sound);
    return;
  }
  if (menu_open) {
    char w[64];
    menu_words(w, sizeof(w));
    px::drawWords(w, now - menu_item_ms, px::WHITE);
    return;
  }
  if (said[0]) {
    if (now - said_ms < said_for) {
      px::drawWords(said, now - said_ms, px::WHITE);
      return;
    }
    said[0] = '\0';
  }
  switch (mode) {
    case M_SETUP: draw_setup(now - mode_ms); break;
    case M_JOINING: px::drawJoining(now - mode_ms); break;
    case M_PAIR:
      if (code[0]) px::drawCode(code, now - mode_ms);
      else if (!net_wifi_up()) px::drawWords("NO WI-FI", now - mode_ms, px::GREY);
      else if (pair_trouble) px::drawWords("CAN'T REACH SUGAR SENSE", now - mode_ms, px::GREY);
      else px::drawJoining(now - mode_ms);
      break;
    case M_HOME: {
      px::Home h = {&reading, clock_now_ms(), clock_synced(), net_wifi_up(), prefs.face, prefs.tzMin, prefs.clock12 != 0, now - mode_ms};
      px::drawHome(h);
      break;
    }
  }
}

// One level at a time towards the one in force, so the light never jumps.
static int next_level() {
  static uint32_t last = 0;
  const int want = room.dark ? prefs.nightLevel : prefs.dayLevel;
  if (level_now != want && millis() - last > 90) {
    last = millis();
    level_now += level_now < want ? 1 : -1;
  }
  return level_now;
}

void setup() {
  hw_begin();
  Serial.setRxBufferSize(1024);
  Serial.begin(115200);
  store_load();
  hw_matrix_begin();
  hw_light_read();
  room.dark = hw_light_raw < DARK_BELOW;
  level_now = room.dark ? prefs.nightLevel : prefs.dayLevel;
  px::drawSplash();
  hw_push(level_now);
  Serial.printf("\n=== sugarsense-display TC001 v%s ===\n", FW_VERSION);
  const uint32_t t0 = millis();
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.onEvent([](arduino_event_id_t) { got_address = true; }, ARDUINO_EVENT_WIFI_STA_GOT_IP);
  net_start();
  while (millis() - t0 < 1500) {   // the install page may be asking already
    cable_service();
    delay(5);
  }
  if (joining.on) return;   // it asked, and gave a network
  if (prefs.ssid[0]) join(prefs.ssid, prefs.wpass, FROM_MEMORY);
  else begin_setup();
}

void loop() {
  static uint32_t last_draw = 0, last_reconnect = 0;
  const uint32_t now = millis();
  app_beat_ms = now ? now : 1;
  // the network's task answers for itself too: five minutes without a sign
  // from it and the clock starts over
  if (net_beat_ms && (int32_t)(now - net_beat_ms) > 300000) ESP.restart();

  cable_service();
  setup_service();
  if (setup_asked && !joining.on) {
    setup_asked = false;
    const uint32_t t0 = millis();
    while (millis() - t0 < 700) setup_service();   // the page is still on its way to the phone
    join(setup_ssid, setup_pass, FROM_PHONE);
  }
  // A setup nobody finished: with a network of its own to go back to, the clock
  // does not stand without glucose for longer than five minutes after the page
  // was last used. A phone that is merely connected does not count (phones
  // come back to a network they know by themselves), nor does one that keeps
  // opening the page on its own: fifteen minutes and it is over.
  if (mode == M_SETUP && prefs.ssid[0] && ((int32_t)(now - setup_touched_ms) > 300000 || now - mode_ms > 900000)) {
    setup_end();
    join(prefs.ssid, prefs.wpass, FROM_MEMORY);
  }
  join_service();
  net_collect();
  if ((mode == M_HOME || mode == M_PAIR) && !net_wifi_up() && prefs.ssid[0] && !scan_wanted && now - last_reconnect > 30000) {
    last_reconnect = now;
    WiFi.begin(prefs.ssid, prefs.wpass);
  }
  hw_light_read();
  px::roomIsDark(room, hw_light_raw, DARK_BELOW, LIGHT_ABOVE, now);
  // A ring stops at a new press of any button, and that press does nothing else.
  const bool ringing = px::isRing(playing), typed = hw_typed != P_NONE;
  const Press pressed = hw_press(!menu_open && !ringing);
  if (ringing && (hw_new_press(playing_ms) || typed)) playing = px::PLAY_NONE;
  else on_press(pressed);
  sound_service();
  if (pull_due && (int32_t)(millis() - pull_due) >= 0) pull_now();
  if (now - last_draw >= 20) {
    last_draw = now;
    draw();
    hw_present(next_level());
  }
  delay(2);
}
