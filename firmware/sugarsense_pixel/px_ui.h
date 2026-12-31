// Everything the pixel clock can show, as pure drawing functions over a
// 32 x 8 frame. Nothing here reads a clock, a sensor or the network: the
// caller hands in a Reading and "now", so tools/pixel_test.py draws every face
// on a computer exactly as the clock shows it.
//
// A frame holds INKS, not colors: what an ink looks like depends on how
// bright the clock is, and at the lowest levels an LED has only a step or two
// of each color left (inkColor below picks those by hand, so that amber never
// turns into red at night).
#ifndef SS_PX_UI_H
#define SS_PX_UI_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "ss_logic.h"

namespace px {

static const int W = 32, H = 8;

enum Ink : uint8_t { OFF = 0, OK = 1, WARN = 2, ALERT = 3, WHITE = 4, CLOCK = 5, GREY = 6, BRAND = 7, INKS = 8 };

static uint8_t fb[H][W];

static inline void clear() { memset(fb, OFF, sizeof(fb)); }
static inline void dot(int x, int y, Ink ink) {
  if (x >= 0 && x < W && y >= 0 && y < H) fb[y][x] = ink;
}

static inline Ink zoneInk(int zone) { return zone == ss::ZONE_ALERT ? ALERT : (zone == ss::ZONE_WARNING ? WARN : OK); }

// ---- the glyphs ---------------------------------------------------------------
// Rows separated by a space, '#' = lit. The big font is 7 rows (the number
// and the pairing code), the small one 5 (everything else).
struct Glyph {
  char ch;
  const char *rows;
};

static const Glyph BIG[] = {
  {'0', ".##. #..# #..# #..# #..# #..# .##."}, {'1', ".#. ##. .#. .#. .#. .#. ###"},
  {'2', ".##. #..# ...# ..#. .#.. #... ####"}, {'3', "###. ...# ...# .##. ...# ...# ###."},
  {'4', "#..# #..# #..# #### ...# ...# ...#"}, {'5', "#### #... ###. ...# ...# #..# .##."},
  {'6', ".##. #... #... ###. #..# #..# .##."}, {'7', "#### ...# ...# ..#. ..#. .#.. .#.."},
  {'8', ".##. #..# #..# .##. #..# #..# .##."}, {'9', ".##. #..# #..# .### ...# ...# .##."},
  {'.', ". . . . . . #"},
  // the letters of a pairing code (no I, L, O or U in it). The code's zero is
  // slashed ('o' here), so it cannot be read as a D.
  {'o', ".##. #..# #.## ##.# #..# #..# .##."},
  {'A', ".##. #..# #..# #### #..# #..# #..#"}, {'B', "###. #..# #..# ###. #..# #..# ###."},
  {'C', ".### #... #... #... #... #... .###"}, {'D', "###. #..# #..# #..# #..# #..# ###."},
  {'E', "#### #... #... ###. #... #... ####"}, {'F', "#### #... #... ###. #... #... #..."},
  {'G', ".### #... #... #.## #..# #..# .###"}, {'H', "#..# #..# #..# #### #..# #..# #..#"},
  {'J', "..## ...# ...# ...# ...# #..# .##."}, {'K', "#..# #..# #.#. ##.. #.#. #..# #..#"},
  {'M', "#...# ##.## #.#.# #.#.# #...# #...# #...#"}, {'N', "#..# ##.# ##.# #.## #.## #..# #..#"},
  {'P', "###. #..# #..# ###. #... #... #..."}, {'Q', ".##. #..# #..# #..# #..# #.#. .#.#"},
  {'R', "###. #..# #..# ###. #.#. #..# #..#"}, {'S', ".### #... #... .##. ...# ...# ###."},
  {'T', "##### ..#.. ..#.. ..#.. ..#.. ..#.. ..#.."}, {'V', "#...# #...# #...# #...# .#.#. .#.#. ..#.."},
  {'W', "#...# #...# #...# #.#.# #.#.# ##.## #...#"}, {'X', "#..# #..# #..# .##. #..# #..# #..#"},
  {'Y', "#...# #...# .#.#. ..#.. ..#.. ..#.. ..#.."}, {'Z', "#### ...# ..#. ..#. .#.. #... ####"},
  {0, nullptr},
};

static const Glyph SMALL[] = {
  {'0', "### #.# #.# #.# ###"}, {'1', ".#. ##. .#. .#. ###"}, {'2', "### ..# ### #.. ###"},
  {'3', "### ..# ### ..# ###"}, {'4', "#.# #.# ### ..# ..#"}, {'5', "### #.. ### ..# ###"},
  {'6', "### #.. ### #.# ###"}, {'7', "### ..# ..# .#. .#."}, {'8', "### #.# ### #.# ###"},
  {'9', "### #.# ### ..# ###"},
  {'A', ".#. #.# ### #.# #.#"}, {'B', "##. #.# ##. #.# ##."}, {'C', ".## #.. #.. #.. .##"},
  {'D', "##. #.# #.# #.# ##."}, {'E', "### #.. ##. #.. ###"}, {'F', "### #.. ##. #.. #.."},
  {'G', ".## #.. #.# #.# .##"}, {'H', "#.# #.# ### #.# #.#"}, {'I', "# # # # #"},
  {'J', "..# ..# ..# #.# .#."}, {'K', "#.# #.# ##. #.# #.#"}, {'L', "#.. #.. #.. #.. ###"},
  {'M', "#...# ##.## #.#.# #...# #...#"}, {'N', "#..# ##.# #.## #..# #..#"}, {'O', "### #.# #.# #.# ###"},
  {'P', "### #.# ### #.. #.."}, {'Q', "### #.# #.# ### ..#"}, {'R', "##. #.# ##. #.# #.#"},
  {'S', ".## #.. .#. ..# ##."}, {'T', "### .#. .#. .#. .#."}, {'U', "#.# #.# #.# #.# ###"},
  {'V', "#.# #.# #.# #.# .#."}, {'W', "#...# #...# #.#.# ##.## #...#"}, {'X', "#.# #.# .#. #.# #.#"},
  {'Y', "#.# #.# .#. .#. .#."}, {'Z', "### ..# .#. #.. ###"},
  {'+', "... .#. ### .#. ..."}, {'-', "... ... ### ... ..."}, {'.', ". . . . #"}, {':', ". # . # ."},
  {',', ".. .. .. .# #."}, {'?', "### ..# .## ... .#."}, {'!', "# # # . #"}, {'\'', "# # . . ."},
  {'/', "..# ..# .#. #.. #.."}, {'%', "#.# ..# .#. #.. #.#"}, {'(', ".# #. #. #. .#"}, {')', "#. .# .# .# #."},
  {'>', "#.. .#. ..# .#. #.."}, {' ', ".. .. .. .. .."},
  {0, nullptr},
};

// The arrows, 5 x 5: 1 down, 2 down-right, 3 flat, 4 up-right, 5 up.
static const char *const ARROWS[6] = {
  "", "..#.. ..#.. #.#.# .###. ..#..", "#.... .#..# ..#.# ...## .####", "..#.. ...#. ##### ...#. ..#..",
  ".#### ...## ..#.# .#..# #....", "..#.. .###. #.#.# ..#.. ..#..",
};
// The Sugar Sense drop, and a network's fan.
static const char *const DROP = "...#... ..###.. ..###.. .#####. .##.##. .#####. ..###..";
static const char *const FAN = ".#####. #.....# ..###.. .#...#. ....... ...#...";

static inline int rowsWidth(const char *rows) {
  const char *e = strchr(rows, ' ');
  return e ? (int)(e - rows) : (int)strlen(rows);
}

static inline int stamp(const char *rows, int x, int y, Ink ink) {
  const int w = rowsWidth(rows);
  int cx = 0, cy = 0;
  for (const char *p = rows; *p; p++) {
    if (*p == ' ') {
      cy++;
      cx = 0;
      continue;
    }
    if (*p == '#') dot(x + cx, y + cy, ink);
    cx++;
  }
  return x + w;
}

// Lower case reads as upper case (the small font has one case); a character
// the font does not carry is a '?'.
static inline const char *glyph(const Glyph *font, char c) {
  if (font == SMALL && c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
  for (const Glyph *g = font; g->rows; g++)
    if (g->ch == c) return g->rows;
  return font == SMALL ? "### ..# .## ... .#." : "#### #### #### #### #### #### ####";
}

static inline int textW(const Glyph *font, const char *s) {
  int w = 0;
  for (const char *p = s; *p; p++) w += rowsWidth(glyph(font, *p)) + 1;
  return w > 0 ? w - 1 : 0;
}

static inline int text(const Glyph *font, const char *s, int x, int y, Ink ink) {
  for (const char *p = s; *p; p++) x = stamp(glyph(font, *p), x, y, ink) + 1;
  return x - 1;
}

static inline void textCentered(const Glyph *font, const char *s, int y, Ink ink) { text(font, s, (W - textW(font, s)) / 2, y, ink); }

// ---- words --------------------------------------------------------------------
// Words that fit stand still in the middle. Longer ones wait a moment with
// their beginning in view, then run to the left, one column a step, and start
// over. `ms` is the time since the words came up.
static const uint32_t RUN_HOLD_MS = 900, RUN_STEP_MS = 55;

static inline bool wordsFit(const char *s) { return textW(SMALL, s) <= W; }

// How long one full pass of the words takes (0 when they stand still).
static inline uint32_t wordsPassMs(const char *s) {
  return wordsFit(s) ? 0 : RUN_HOLD_MS + (uint32_t)textW(SMALL, s) * RUN_STEP_MS;
}

static inline void words(const char *s, uint32_t ms, Ink ink) {
  if (wordsFit(s)) {
    textCentered(SMALL, s, 1, ink);
    return;
  }
  const uint32_t t = ms % wordsPassMs(s);
  text(SMALL, s, t < RUN_HOLD_MS ? 0 : -(int)((t - RUN_HOLD_MS) / RUN_STEP_MS), 1, ink);
}

// ---- a reading ------------------------------------------------------------------
struct Reading {
  int state = ss::STATE_NONE;
  bool hasValue = false;
  double mgdl = 0;
  int64_t dateMs = 0;
  int arrow = 3;
  bool isMmol = false;
  ss::Band band = ss::DEFAULT_BAND;
  ss::Point tail[2];   // the change partner and the newest reading
  int ntail = 0;
  bool followed = false;    // a person this account follows, not its own
  bool notShared = false;   // that person does not share with this account now
  bool paused = false;      // or paused it
};

// Is there a number that may stand on the clock as the current one? Never
// past 15 minutes, and never while the clock itself does not know the time
// (the age of a reading is then unknown).
static inline bool isCurrent(const Reading &r, int64_t nowMs, bool timeKnown) {
  return timeKnown && r.state == ss::STATE_OK && !r.notShared && !r.paused && r.hasValue && r.mgdl > 0 && !ss::isStale(nowMs, r.dateMs);
}

// The number, the arrow, the change at the right edge. The change goes where
// it does not fit (mmol/L from 10.0 up, a three-digit change): number and
// arrow then stand in the middle.
static inline void drawNumber(const Reading &r, int64_t nowMs) {
  char num[8], chg[12] = "";
  ss::formatValue(num, sizeof(num), r.mgdl, r.isMmol);
  double d = 0;
  if (ss::deltaFromPoints(r.tail, r.ntail, r.dateMs, nowMs, &d)) ss::formatDelta(chg, sizeof(chg), d, r.isMmol, "-");
  const Ink ink = zoneInk(ss::zoneFor(r.mgdl, r.band));
  const char *arrow = ARROWS[ss::clampArrow(r.arrow)];
  const int n = textW(BIG, num), c = textW(SMALL, chg), full = n + 1 + 5 + 1 + c;
  if (chg[0] && full <= W) {
    text(BIG, num, 0, 0, ink);
    stamp(arrow, n + (full < W ? 2 : 1), 1, ink);
    text(SMALL, chg, W - c, 2, WHITE);
    return;
  }
  const int x = (W - (n + 2 + 5)) / 2;
  text(BIG, num, x, 0, ink);
  stamp(arrow, x + n + 2, 1, ink);
}

// The time in grey on the left, the number in its zone color on the right. A
// number too wide to stand beside the time in the big digits (mmol/L from
// 10.0 up) takes the small ones.
static inline void drawClock(const Reading &r, int hour24, int minute, bool clock12) {
  char t[8], num[8];
  ss::formatClockDigits(t, sizeof(t), hour24, minute, clock12);
  ss::formatValue(num, sizeof(num), r.mgdl, r.isMmol);
  const Ink ink = zoneInk(ss::zoneFor(r.mgdl, r.band));
  text(SMALL, t, 0, 1, CLOCK);
  const int room = W - textW(SMALL, t) - 1, n = textW(BIG, num);
  if (n <= room) text(BIG, num, W - n, 0, ink);
  else text(SMALL, num, W - textW(SMALL, num), 1, ink);
}

enum Face { FACE_NUMBER = 0, FACE_CLOCK = 1, FACES = 2 };

struct Home {
  const Reading *reading;
  int64_t nowMs;
  bool timeKnown;
  bool wifi;
  int face;
  int tzMin;
  bool clock12;
  uint32_t ms;   // since this screen came up
};

// The words that stand where no number may. nullptr = there is a number.
// Without Wi-Fi the reason takes turns with "NO DATA", 4 seconds each.
static inline const char *homeWords(const Home &h) {
  const Reading &r = *h.reading;
  if (isCurrent(r, h.nowMs, h.timeKnown)) return nullptr;
  if (r.state == ss::STATE_NONE) return !h.wifi ? "NO WI-FI" : (h.ms < 30000 ? "..." : "NO DATA");
  if (!h.wifi && (h.ms / 4000) % 2 == 1) return "NO WI-FI";
  if (r.notShared) return "NOT SHARED";
  if (r.paused) return "PAUSED";
  if (r.state == ss::STATE_NO_SOURCE) return "CONNECT YOUR SENSOR IN THE APP";
  return "NO DATA";
}

static inline void drawHome(const Home &h) {
  clear();
  const char *w = homeWords(h);
  if (w) {
    words(w, h.ms, GREY);
    return;
  }
  if (h.face == FACE_CLOCK) {
    int hh, mm;
    ss::localHourMinute(h.nowMs, h.tzMin, &hh, &mm);
    drawClock(*h.reading, hh, mm, h.clock12);
  } else {
    drawNumber(*h.reading, h.nowMs);
  }
}

// ---- the other screens ---------------------------------------------------------
static inline void drawSplash() {
  clear();
  stamp(DROP, 1, 0, BRAND);
  text(SMALL, "SUGAR", 11, 1, WHITE);
}

// Joining a network: the fan, and three dots that walk.
static inline void drawJoining(uint32_t ms) {
  clear();
  stamp(FAN, 4, 1, WHITE);
  const int on = (int)(ms / 350) % 4;
  for (int i = 0; i < 3; i++) dot(16 + i * 4, 4, i < on ? WHITE : OFF), dot(17 + i * 4, 4, i < on ? WHITE : OFF);
}

static inline void drawWords(const char *s, uint32_t ms, Ink ink) {
  clear();
  words(s, ms, ink);
}

// The pairing code in the big letters, its zeros slashed. A code of many wide
// letters (about one in two hundred) is wider than the clock: it runs.
static inline void drawCode(const char *code, uint32_t ms) {
  clear();
  char s[12];
  size_t n = 0;
  for (const char *p = code; *p && n + 1 < sizeof(s); p++) s[n++] = *p == '0' ? 'o' : *p;
  s[n] = '\0';
  const int w = textW(BIG, s);
  if (w <= W) {
    textCentered(BIG, s, 0, WHITE);
    return;
  }
  // the few columns that do not fit: hold the beginning, hold the end
  text(BIG, s, (ms / 2500) % 2 ? W - w : 0, 0, WHITE);
}

// The eight digits of the setup network's password: exactly the clock's width.
static inline void drawDigits(const char *digits) {
  clear();
  textCentered(SMALL, digits, 1, WHITE);
}

// Brightness while it is being changed: ten bars.
static const int LEVELS = 10;
static inline void drawLevel(int level) {
  clear();
  for (int i = 0; i < LEVELS; i++) {
    const Ink ink = i < level ? WHITE : OFF;
    const int x = 1 + i * 3;
    for (int y = 2; y <= 5; y++) dot(x, y, ink), dot(x + 1, y, ink);
    if (i >= level) dot(x, 5, GREY), dot(x + 1, 5, GREY);
  }
}

// ---- light -----------------------------------------------------------------------
struct Rgb {
  uint8_t r, g, b;
};

// What an ink is at full power, as LED duty (linear light), from the app's own
// colors: an LED is linear and a phone's color code is not, so 65B741 on the
// phone starts as 45/165/18 here and not 101/183/65. Then by what the glass
// shows (seen on the device, 2026-12-30): three equal parts look BLUE on these
// LEDs and the green leans to teal, so white and the greys carry less green
// and much less blue, and the zone green almost no blue and more red.
static const Rgb INK_FULL[INKS] = {
  {0, 0, 0}, {62, 165, 4}, {250, 68, 8}, {255, 10, 8}, {165, 112, 78}, {76, 52, 36}, {60, 41, 28}, {14, 165, 26},
};
// The two lowest levels by hand: there an LED has one or two steps of a color,
// and rounding alone would turn amber into red.
static const Rgb INK_LOW[2][INKS] = {
  {{0, 0, 0}, {0, 1, 0}, {2, 1, 0}, {2, 0, 0}, {1, 1, 1}, {1, 1, 1}, {1, 1, 1}, {0, 1, 0}},
  {{0, 0, 0}, {1, 3, 0}, {5, 2, 0}, {5, 0, 0}, {2, 2, 2}, {1, 1, 1}, {1, 1, 1}, {0, 3, 1}},
};
static const uint8_t LEVEL_DUTY[LEVELS + 1] = {0, 0, 0, 10, 17, 27, 42, 66, 104, 160, 240};

static inline uint8_t scaled(uint8_t full, uint8_t duty) { return (uint8_t)(((int)full * duty + 127) / 255); }

static inline Rgb inkColor(int ink, int level) {
  if (ink <= OFF || ink >= INKS || level <= 0) return {0, 0, 0};
  if (level > LEVELS) level = LEVELS;
  if (level <= 2) return INK_LOW[level - 1][ink];
  const Rgb &f = INK_FULL[ink];
  const uint8_t d = LEVEL_DUTY[level];
  return {scaled(f.r, d), scaled(f.g, d), scaled(f.b, d)};
}

// Is the room dark? The sensor reads higher in more light. Two marks and a
// wait keep the clock from flipping while a cloud passes or while its own
// light falls on the sensor.
struct RoomLight {
  bool dark = false;
  bool leaning = false;    // the other answer has been true since `sinceMs`
  uint32_t sinceMs = 0;
};
static const uint32_t TO_DARK_MS = 6000, TO_LIGHT_MS = 1500;

static inline bool roomIsDark(RoomLight &s, int raw, int darkBelow, int lightAbove, uint32_t nowMs) {
  const bool other = s.dark ? raw > lightAbove : raw < darkBelow;
  if (!other) {
    s.leaning = false;
    return s.dark;
  }
  if (!s.leaning) {
    s.leaning = true;
    s.sinceMs = nowMs;
  }
  if (nowMs - s.sinceMs >= (s.dark ? TO_LIGHT_MS : TO_DARK_MS)) {
    s.dark = !s.dark;
    s.leaning = false;
  }
  return s.dark;
}

// ---- whose glucose ------------------------------------------------------------------
// The clock shows ONE person and has no room for a name beside the number, so
// it never changes the person by itself: once chosen (by the person, or on
// the first answer), an id stays until it is changed in the menu, and someone
// who stops sharing reads "NOT SHARED", never someone else's number.
//   chosen   what is stored: "" nothing yet, "me", or a followed person's id
// Returns what to store: `chosen` itself, or the first choice of all: the
// account's own glucose when it has a source, else the first followed person.
static inline const char *firstChoice(const char *chosen, int ownState, const char *firstFollowed) {
  if (chosen && chosen[0]) return chosen;
  if (ownState == ss::STATE_OK) return "me";
  if (firstFollowed && firstFollowed[0]) return firstFollowed;
  return "";
}

// The menu's round of people: `n` choices, `at` = the one on the clock or -1
// when it is none of them (they stopped sharing, the own source is gone).
// Something to choose = another one than the one that stands.
static inline bool canChoose(int at, int n) { return n > 1 || (n == 1 && at < 0); }
static inline int nextChoice(int at, int dir, int n) {
  if (n < 1) return -1;
  if (at < 0) return dir > 0 ? 0 : n - 1;
  return (at + dir + n) % n;
}

}  // namespace px

#endif
