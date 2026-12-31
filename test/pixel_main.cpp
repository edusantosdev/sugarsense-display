// Host harness for the pixel clock's pure code (px_ui.h, improv.h).
// Built and driven by tools/pixel_test.py on a computer:
//
//   pixel logic          the assertions
//   pixel render         every face as text: a name, then 8 rows of 32 inks
#include <stdio.h>
#include <string.h>
#include <string>

#include "../firmware/sugarsense_pixel/improv.h"
#include "../firmware/sugarsense_pixel/px_ui.h"
#include "../firmware/sugarsense_pixel/px_sound.h"

static int failures = 0;

#define CHECK(cond)                                          \
  do {                                                       \
    if (!(cond)) {                                           \
      failures++;                                            \
      printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
    }                                                        \
  } while (0)

static const int64_t NOW = 1800000000000LL;

static px::Reading reading(double mgdl, int arrow, double before, bool mmol, int64_t ageMs = 120000) {
  px::Reading r;
  r.state = ss::STATE_OK;
  r.hasValue = true;
  r.mgdl = mgdl;
  r.arrow = arrow;
  r.isMmol = mmol;
  r.dateMs = NOW - ageMs;
  r.tail[0] = {r.dateMs - 300000, before};
  r.tail[1] = {r.dateMs, mgdl};
  r.ntail = 2;
  return r;
}

static px::Home home(const px::Reading &r, int face = px::FACE_NUMBER) { return {&r, NOW, true, true, face, 0, false, 0}; }

static std::string frame() {
  std::string s;
  for (int y = 0; y < px::H; y++)
    for (int x = 0; x < px::W; x++) s += (char)('0' + px::fb[y][x]);
  return s;
}
static bool has(px::Ink ink) { return frame().find((char)('0' + ink)) != std::string::npos; }
static int lit() {
  int n = 0;
  for (char c : frame()) n += c != '0';
  return n;
}

// How many dots the words and arrows of a face should light, counted from the
// glyphs: a face that lost a dot past an edge lights fewer.
static int dots(const char *rows) {
  int n = 0;
  for (const char *p = rows; *p; p++) n += *p == '#';
  return n;
}
static int dots(const px::Glyph *font, const char *s) {
  int n = 0;
  for (const char *p = s; *p; p++) n += dots(px::glyph(font, *p));
  return n;
}

static void fontsAreWhole(const px::Glyph *font, int rows) {
  for (const px::Glyph *g = font; g->rows; g++) {
    int n = 1;
    size_t w = 0, run = 0;
    for (const char *p = g->rows;; p++) {
      if (*p == ' ' || *p == '\0') {
        if (!w) w = run;
        if (run != w) printf("glyph '%c'\n", g->ch);
        CHECK(run == w);
        run = 0;
        if (!*p) break;
        n++;
      } else {
        run++;
      }
    }
    CHECK(n == rows);
  }
}

static int runLogic() {
  fontsAreWhole(px::BIG, 7);
  fontsAreWhole(px::SMALL, 5);
  // every character of a pairing code has a big glyph, and no two look alike
  const char *alphabet = "o123456789ABCDEFGHJKMNPQRSTVWXYZ";
  for (const char *a = alphabet; *a; a++) {
    CHECK(strcmp(px::glyph(px::BIG, *a), "#### #### #### #### #### #### ####") != 0);
    for (const char *b = a + 1; *b; b++) CHECK(strcmp(px::glyph(px::BIG, *a), px::glyph(px::BIG, *b)) != 0);
  }

  // THE NUMBER FACE: whatever the number, the arrow and the change are,
  // nothing falls off the edge and nothing is drawn over anything else
  for (int mmol = 0; mmol < 2; mmol++)
    for (int v = 20; v <= 600; v++)
      for (int d = -120; d <= 120; d += 1) {
        if (v - d <= 0) continue;
        const px::Reading r = reading(v, 1 + (v + d + 240) % 5, v - d, mmol != 0);
        px::drawHome(home(r));
        char num[8], chg[12];
        ss::formatValue(num, sizeof(num), v, mmol != 0);
        ss::formatDelta(chg, sizeof(chg), d, mmol != 0, "-");
        const int base = dots(px::BIG, num) + dots(px::ARROWS[r.arrow]);
        const bool fits = px::textW(px::BIG, num) + 7 + px::textW(px::SMALL, chg) <= px::W;
        if (lit() != base + (fits ? dots(px::SMALL, chg) : 0)) {
          CHECK(!"a dot is lost or drawn over");
          printf("  value %s change %s\n", num, chg);
          return failures;
        }
      }
  // an ordinary change always fits in mg/dL
  for (int v = 40; v <= 400; v++) {
    const px::Reading r = reading(v, 3, v - 29, false);
    px::drawHome(home(r));
    CHECK(has(px::WHITE));
  }
  // the clock face, every minute, both clocks
  for (int clock12 = 0; clock12 < 2; clock12++)
    for (int m = 0; m < 1440; m++)
      for (double v : {52.0, 109.0, 222.0, 400.0})
        for (int mmol = 0; mmol < 2; mmol++) {
          const px::Reading r = reading(v, 3, v, mmol != 0);
          px::clear();
          px::drawClock(r, m / 60, m % 60, clock12 != 0);
          char t[8], num[8];
          ss::formatClockDigits(t, sizeof(t), m / 60, m % 60, clock12 != 0);
          ss::formatValue(num, sizeof(num), v, mmol != 0);
          const int big = dots(px::SMALL, t) + dots(px::BIG, num), small = dots(px::SMALL, t) + dots(px::SMALL, num);
          CHECK(lit() == big || lit() == small);
          if (!mmol) CHECK(lit() == big);
        }

  // zones: the inks, the limits themselves out of range
  px::drawHome(home(reading(109, 2, 113, false)));
  CHECK(has(px::OK) && !has(px::WARN) && !has(px::ALERT));
  px::drawHome(home(reading(180, 2, 176, false)));
  CHECK(has(px::WARN) && !has(px::OK));
  px::drawHome(home(reading(55, 1, 60, false)));
  CHECK(has(px::ALERT) && !has(px::WARN));

  // 15 MINUTES: at 15:00 the number stands, a moment later it is gone, on both
  // faces, and nothing of it stays: no zone color, no arrow
  for (int face = 0; face < px::FACES; face++) {
    const px::Reading at = reading(109, 3, 109, false, 900000), past = reading(109, 3, 109, false, 900001);
    px::drawHome(home(at, face));
    CHECK(has(px::OK));
    px::drawHome(home(past, face));
    CHECK(!has(px::OK) && !has(px::WARN) && !has(px::ALERT) && !has(px::WHITE) && has(px::GREY));
    CHECK(strcmp(px::homeWords(home(past, face)), "NO DATA") == 0);
  }
  const px::Reading ok = reading(109, 3, 109, false);
  px::Home h = home(ok);
  h.timeKnown = false;   // a clock that does not know the time knows no age
  CHECK(strcmp(px::homeWords(h), "NO DATA") == 0);
  h = home(ok);
  h.wifi = false;        // a lost network alone never takes a current number away
  CHECK(px::homeWords(h) == nullptr);
  const px::Reading old = reading(109, 3, 109, false, 1000000);
  h = home(old);
  h.wifi = false;
  CHECK(strcmp(px::homeWords(h), "NO DATA") == 0);
  h.ms = 4000;
  CHECK(strcmp(px::homeWords(h), "NO WI-FI") == 0);
  px::Reading p = ok;
  p.notShared = true;
  CHECK(strcmp(px::homeWords(home(p)), "NOT SHARED") == 0);
  p = ok;
  p.paused = true;
  CHECK(strcmp(px::homeWords(home(p)), "PAUSED") == 0);
  p = ok;
  p.hasValue = false;
  CHECK(strcmp(px::homeWords(home(p)), "NO DATA") == 0);
  p = px::Reading();
  CHECK(strcmp(px::homeWords(home(p)), "...") == 0);
  h = home(p);
  h.ms = 30000;          // no answer for half a minute is no data
  CHECK(strcmp(px::homeWords(h), "NO DATA") == 0);
  p.state = ss::STATE_NO_SOURCE;
  CHECK(strcmp(px::homeWords(home(p)), "CONNECT YOUR SENSOR IN THE APP") == 0);

  // words: what fits stands still, what does not runs all the way out
  CHECK(px::wordsFit("NO DATA") && px::wordsFit("NO WI-FI") && px::wordsFit("PAUSED") && px::wordsPassMs("NO DATA") == 0);
  CHECK(!px::wordsFit("CONNECT YOUR SENSOR IN THE APP"));
  const uint32_t pass = px::wordsPassMs("NOT SHARED");
  px::drawWords("NOT SHARED", 0, px::GREY);
  const std::string first = frame();
  px::drawWords("NOT SHARED", pass, px::GREY);
  CHECK(pass > 0 && frame() == first);
  px::drawWords("NOT SHARED", pass - 1, px::GREY);
  CHECK(lit() <= 3);
  CHECK(px::textW(px::SMALL, "00000000") == 31);   // the setup password fills the clock
  CHECK(px::textW(px::SMALL, "abc") == px::textW(px::SMALL, "ABC"));
  px::drawWords("\xE1\x83\x9C", 0, px::GREY);      // a letter the font lacks still draws
  CHECK(lit() > 0);

  // the code: a zero in it is not a D and not the number's zero
  px::drawCode("7KQ2XM", 0);
  CHECK(lit() == dots(px::BIG, "7KQ2XM"));
  px::drawCode("00DD88", 0);
  CHECK(lit() == dots(px::BIG, "ooDD88"));
  px::drawCode("MWMWMW", 0);   // too wide: beginning, then end
  const std::string left = frame();
  px::drawCode("MWMWMW", 2500);
  CHECK(frame() != left);

  // brightness bars
  for (int l = 1; l <= px::LEVELS; l++) {
    px::drawLevel(l);
    int white = 0;
    for (char c : frame()) white += c == '0' + px::WHITE;
    CHECK(white == l * 8);
  }

  // LIGHT: at every level the three zones are three different colors
  for (int l = 1; l <= px::LEVELS; l++) {
    const px::Rgb g = px::inkColor(px::OK, l), a = px::inkColor(px::WARN, l), r = px::inkColor(px::ALERT, l);
    CHECK(g.g > g.r && g.g >= 1);
    CHECK(a.r > a.g && a.g >= 1 && a.g * 5 >= a.r);        // amber keeps its green part ...
    CHECK(r.r >= 2 && r.g * 12 <= r.r && r.b * 12 <= r.r);   // ... and red never has one to speak of
    if (l > 1) {
      const px::Rgb b = px::inkColor(px::OK, l - 1);
      CHECK(g.g > b.g);
      CHECK(px::inkColor(px::WHITE, l).r >= px::inkColor(px::WHITE, l - 1).r);
    }
    for (int ink = 1; ink < px::INKS; ink++) {
      const px::Rgb c = px::inkColor(ink, l);
      CHECK(c.r + c.g + c.b > 0);
    }
  }
  CHECK(px::inkColor(px::OK, 0).g == 0 && px::inkColor(px::OFF, 10).g == 0);

  // the room: dark only after six steady seconds, light again after one and a half
  px::RoomLight room;
  CHECK(!px::roomIsDark(room, 50, 100, 200, 1000));
  CHECK(!px::roomIsDark(room, 50, 100, 200, 6900));
  CHECK(!px::roomIsDark(room, 150, 100, 200, 6950));   // a flicker starts the wait over
  CHECK(!px::roomIsDark(room, 50, 100, 200, 7100));
  CHECK(!px::roomIsDark(room, 50, 100, 200, 13000));
  CHECK(px::roomIsDark(room, 50, 100, 200, 13100));
  CHECK(px::roomIsDark(room, 150, 100, 200, 20000));   // between the marks nothing changes
  CHECK(px::roomIsDark(room, 250, 100, 200, 30000));
  CHECK(!px::roomIsDark(room, 250, 100, 200, 31500));

  // whose glucose: a choice is never replaced by the clock
  // the round of people, and the way out when the one on the clock is gone
  CHECK(!px::canChoose(0, 1) && !px::canChoose(-1, 0) && px::canChoose(0, 2) && px::canChoose(-1, 1));
  CHECK(px::nextChoice(0, 1, 3) == 1 && px::nextChoice(2, 1, 3) == 0 && px::nextChoice(0, -1, 3) == 2);
  CHECK(px::nextChoice(-1, 1, 1) == 0 && px::nextChoice(-1, -1, 2) == 1);
  CHECK(px::nextChoice(0, 1, 0) == -1 && px::nextChoice(-1, -1, 0) == -1);
  CHECK(strcmp(px::firstChoice("", ss::STATE_OK, "anna"), "me") == 0);
  CHECK(strcmp(px::firstChoice("", ss::STATE_FOLLOWER, "anna"), "anna") == 0);
  CHECK(strcmp(px::firstChoice("", ss::STATE_NO_SOURCE, ""), "") == 0);
  CHECK(strcmp(px::firstChoice("anna", ss::STATE_OK, "tom"), "anna") == 0);
  CHECK(strcmp(px::firstChoice("me", ss::STATE_FOLLOWER, "tom"), "me") == 0);

  // THE SOUND. The words of the wire, and nothing for a word it does not know
  CHECK(px::soundFromWire("off") == px::SOUND_OFF && px::soundFromWire("low") == px::SOUND_LOW && px::soundFromWire("lowHigh") == px::SOUND_LOW_HIGH);
  CHECK(px::soundFromWire("") == px::SOUND_NONE && px::soundFromWire(nullptr) == px::SOUND_NONE && px::soundFromWire("loud") == px::SOUND_NONE);
  CHECK(px::alertFromWire("veryLow") == px::PLAY_VERY_LOW && px::alertFromWire("veryHigh") == px::PLAY_VERY_HIGH && px::alertFromWire("low") == px::PLAY_NONE);
  CHECK(px::covers(px::SOUND_LOW, px::PLAY_VERY_LOW) && px::covers(px::SOUND_LOW_HIGH, px::PLAY_VERY_LOW) && px::covers(px::SOUND_LOW_HIGH, px::PLAY_VERY_HIGH));
  CHECK(!px::covers(px::SOUND_LOW, px::PLAY_VERY_HIGH) && !px::covers(px::SOUND_OFF, px::PLAY_VERY_LOW) && !px::covers(px::SOUND_LOW_HIGH, px::PLAY_NONE));
  // one alert rings once: a sibling row's stamp is the same alert, the next repeat is a new one, the kinds do not mix
  px::Heard heard;
  const int64_t A = NOW;
  CHECK(px::isNews(heard, px::PLAY_VERY_LOW, A) && !px::isNews(heard, px::PLAY_VERY_LOW, A));
  CHECK(!px::isNews(heard, px::PLAY_VERY_LOW, A + 130000) && !px::isNews(heard, px::PLAY_VERY_LOW, A - 60000));
  CHECK(px::isNews(heard, px::PLAY_VERY_HIGH, A + 130000));
  CHECK(px::isNews(heard, px::PLAY_VERY_LOW, A + 285000));   // "every reading": five minutes apart, less the drain
  CHECK(!px::isNews(heard, px::PLAY_NONE, A + 900000) && !px::isNews(heard, px::PLAY_NO_DATA, A + 900000) && !px::isNews(heard, px::PLAY_VERY_LOW, 0));
  // it stops when the glucose has left the zone, by the alert's own borders (at the limit is still inside)
  CHECK(!px::leftZone(reading(55, 1, 60, false), NOW, true, px::PLAY_VERY_LOW) && px::leftZone(reading(56, 3, 55, false), NOW, true, px::PLAY_VERY_LOW));
  CHECK(!px::leftZone(reading(250, 5, 240, false), NOW, true, px::PLAY_VERY_HIGH) && px::leftZone(reading(249, 3, 252, false), NOW, true, px::PLAY_VERY_HIGH));
  // and never because the sensor went silent, the clock lost the time, or for a sound that is no ring
  CHECK(!px::leftZone(reading(120, 3, 118, false, 16 * 60000), NOW, true, px::PLAY_VERY_LOW));
  CHECK(!px::leftZone(reading(120, 3, 118, false), NOW, false, px::PLAY_VERY_LOW));
  CHECK(!px::leftZone(reading(120, 3, 118, false), NOW, true, px::PLAY_TRY_LOW));
  // what it plays: every sound begins at once, ends by itself, and is silent after
  for (int p = px::PLAY_VERY_LOW; p <= px::PLAY_NO_DATA; p++) {
    CHECK(px::playMs(p) > 0 && px::toneAt(p, 0).hz > 0 && px::toneAt(p, 0).loud > 0);
    CHECK(px::toneAt(p, px::playMs(p)).hz == 0 && px::toneAt(p, px::playMs(p) + 5000).hz == 0);
  }
  CHECK(px::toneAt(px::PLAY_NONE, 0).hz == 0 && px::playMs(px::PLAY_NONE) == 0);
  CHECK(px::toneAt(px::PLAY_VERY_LOW, 0).loud < px::toneAt(px::PLAY_VERY_LOW, 5000).loud);
  int beeps = 0;
  for (uint32_t t = 1; t < 1000; t++) beeps += px::toneAt(px::PLAY_VERY_LOW, t).hz == 0 && px::toneAt(px::PLAY_VERY_LOW, t - 1).hz > 0;
  CHECK(beeps == 3);
  // the missing-data note: once per outage, never before there was a reading
  px::Outage outage;
  CHECK(!px::lostData(outage, false, true, false) && !px::lostData(outage, true, true, false) && !px::lostData(outage, true, true, false));
  CHECK(px::lostData(outage, false, true, false) && !px::lostData(outage, false, true, false) && !px::lostData(outage, true, true, false) && px::lostData(outage, false, true, false));
  // it waits for the end of a quiet window, and is forgotten when the data came back or the sound is off
  px::lostData(outage, true, true, false);
  CHECK(!px::lostData(outage, false, true, true) && !px::lostData(outage, false, true, true) && px::lostData(outage, false, true, false) && !px::lostData(outage, false, true, false));
  px::lostData(outage, true, true, false);
  CHECK(!px::lostData(outage, false, true, true) && !px::lostData(outage, true, true, true) && px::lostData(outage, false, true, false));
  px::lostData(outage, true, true, false);
  CHECK(!px::lostData(outage, false, false, false) && !px::lostData(outage, false, true, false));
  // two changes to the same setting are two changes
  CHECK(!px::sameAsk({px::SOUND_LOW, 1}, {px::SOUND_LOW, 2}) && px::sameAsk({px::SOUND_LOW, 2}, {px::SOUND_LOW, 2}));
  // the pictures: the widest setting fits, the widest number leaves both bars whole
  CHECK(10 + px::textW(px::SMALL, px::SOUND_WORD[px::SOUND_LOW_HIGH]) <= px::W);
  px::drawRinging(reading(259.5, 5, 240, true), NOW, true, px::PLAY_VERY_HIGH, 0);
  for (int y = 0; y < px::H; y++) CHECK(px::fb[y][2] == px::ALERT && px::fb[y][3] == px::OFF && px::fb[y][28] == px::OFF && px::fb[y][29] == px::ALERT);
  px::drawRinging(reading(52, 1, 61, false), NOW, true, px::PLAY_VERY_LOW, 700);
  CHECK(px::fb[0][0] == px::OFF && has(px::ALERT));   // the bars pulse
  px::drawRinging(reading(52, 1, 61, false, 16 * 60000), NOW, true, px::PLAY_VERY_LOW, 700);
  CHECK(lit() == dots("#.. #.. #.. #.. ###") + dots("### #.# #.# #.# ###") + dots("#...# #...# #.#.# ##.## #...#"));   // "LOW", never the old number

  // IMPROV: a command written the way a browser writes it
  improv::Reader rd;
  improv::Request rq;
  uint8_t out[improv::MAX_PACKET];
  auto feed = [&](const uint8_t *d, size_t n) {
    improv::Heard last = improv::H_TEXT;
    for (size_t i = 0; i < n; i++) {
      const improv::Heard x = rd.feed(d[i], rq);
      if (x == improv::H_REQUEST || x == improv::H_ERROR) last = x;
    }
    return last;
  };
  const uint8_t wifi[] = {1, 14, 4, 'H', 'o', 'm', 'e', 8, 'p', 'a', 's', 's', '1', '2', '3', '4'};
  size_t n = improv::packet(out, improv::T_RPC, wifi, sizeof(wifi));
  CHECK(feed(out, n) == improv::H_REQUEST && rq.command == improv::C_WIFI);
  CHECK(strcmp(rq.ssid, "Home") == 0 && strcmp(rq.password, "pass1234") == 0);
  const uint8_t open[] = {1, 6, 4, 'O', 'p', 'e', 'n', 0};
  n = improv::packet(out, improv::T_RPC, open, sizeof(open));
  CHECK(feed(out, n) == improv::H_REQUEST && strcmp(rq.ssid, "Open") == 0 && rq.password[0] == '\0');
  const uint8_t ask[] = {2, 0};
  n = improv::packet(out, improv::T_RPC, ask, sizeof(ask));
  CHECK(feed((const uint8_t *)"some log line\nIMIMPROX", 23) == improv::H_TEXT);
  CHECK(feed(out, n) == improv::H_REQUEST && rq.command == improv::C_STATE);
  // a join that failed stays said through every question of the browser, until the next try
  for (int c = improv::C_WIFI; c <= improv::C_SCAN; c++) {
    CHECK(improv::clearsError((improv::Command)c, improv::E_CANNOT_JOIN) == (c == improv::C_WIFI));
    CHECK(improv::clearsError((improv::Command)c, improv::E_BAD_PACKET) && improv::clearsError((improv::Command)c, improv::E_UNKNOWN_COMMAND));
    CHECK(!improv::clearsError((improv::Command)c, improv::E_NONE));
  }
  out[n - 2]++;   // a broken sum
  CHECK(feed(out, n) == improv::H_ERROR && rd.error == improv::E_BAD_PACKET);
  const uint8_t unknown[] = {9, 0};
  n = improv::packet(out, improv::T_RPC, unknown, sizeof(unknown));
  CHECK(feed(out, n) == improv::H_ERROR && rd.error == improv::E_UNKNOWN_COMMAND);
  const uint8_t lies[] = {1, 6, 40, 'H', 'o', 'm', 'e', 0};   // a name longer than the packet
  n = improv::packet(out, improv::T_RPC, lies, sizeof(lies));
  CHECK(feed(out, n) == improv::H_ERROR);
  const char *const two[] = {"https://app.sugarsense.io/display", "x"};
  n = improv::result(out, improv::C_WIFI, two, 2);
  CHECK(out[7] == improv::T_RESULT && out[9] == 1 && out[10] == 36 && out[11] == 33 && n == (size_t)11 + 38);
  n = improv::result(out, improv::C_SCAN, nullptr, 0);
  CHECK(out[8] == 2 && out[9] == 4 && out[10] == 0);

  printf(failures ? "pixel logic: %d FAILED\n" : "pixel logic: ok\n", failures);
  return failures;
}

static void show(const char *name) {
  printf("%s\n", name);
  for (int y = 0; y < px::H; y++) {
    for (int x = 0; x < px::W; x++) putchar('0' + px::fb[y][x]);
    putchar('\n');
  }
}

static void runRender() {
  px::drawHome(home(reading(109, 2, 113, false))), show("number_inrange");
  px::drawHome(home(reading(211, 4, 199, false))), show("number_high");
  px::drawHome(home(reading(52, 1, 61, false))), show("number_verylow");
  px::drawHome(home(reading(110, 3, 106, true))), show("number_mmol");
  px::drawHome(home(reading(211, 4, 199, true))), show("number_mmol_high");
  px::drawHome(home(reading(267, 5, 245, false))), show("number_wide");
  px::Reading r = reading(109, 2, 113, false);
  px::clear(), px::drawClock(r, 23, 41, false), show("clock_24");
  px::clear(), px::drawClock(r, 21, 41, true), show("clock_12");
  r = reading(211, 4, 199, true);
  px::clear(), px::drawClock(r, 23, 41, false), show("clock_mmol_high");
  px::drawHome(home(reading(109, 2, 113, false, 1000000))), show("no_data");
  px::drawWords("NO WI-FI", 0, px::GREY), show("no_wifi");
  px::drawWords("PAUSED", 0, px::GREY), show("paused");
  px::drawSplash(), show("splash");
  px::drawJoining(1100), show("joining");
  px::drawCode("7KQ2XM", 0), show("code");
  px::drawCode("0D8B5S", 0), show("code_lookalikes");
  px::drawCode("2ZVYHN", 0), show("code_lookalikes_2");
  px::drawDigits("48213905"), show("setup_password");
  px::drawLevel(7), show("level");
  px::drawWords("24H", 0, px::WHITE), show("menu_clock");
  px::drawWords("WI-FI >", 0, px::WHITE), show("menu_wifi");
  px::drawWords("UNPAIR >", 0, px::WHITE), show("menu_unpair");
  px::drawSound(px::SOUND_OFF), show("menu_sound_off");
  px::drawSound(px::SOUND_LOW), show("menu_sound_low");
  px::drawSound(px::SOUND_LOW_HIGH), show("menu_sound_low_high");
  px::drawWords(px::SOUND_WARNING, 3000, px::WHITE), show("menu_sound_warning");
  px::drawRinging(reading(52, 1, 61, false), NOW, true, px::PLAY_VERY_LOW, 0), show("ringing_low");
  px::drawRinging(reading(301, 5, 280, false), NOW, true, px::PLAY_VERY_HIGH, 0), show("ringing_high");
  px::drawRinging(reading(259.5, 5, 240, true), NOW, true, px::PLAY_VERY_HIGH, 0), show("ringing_high_mmol");
}

int main(int argc, char **argv) {
  if (argc > 1 && strcmp(argv[1], "render") == 0) {
    runRender();
    return 0;
  }
  return runLogic() ? 1 : 0;
}
