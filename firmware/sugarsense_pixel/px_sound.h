// The clock's sound: when it rings, what it plays, what it shows meanwhile.
// Pure like px_ui.h: tools/pixel_test.py runs all of it on a computer.
//
// THE RULE: the clock rings when the PHONE was alerted, never by a limit of its
// own. The server hands it the moment an alert went out to the phone; the
// clock's part is to ring for it once, to stop when a button is pressed or
// the glucose has left that zone, and to say when it has nothing to go by.
// An EXTRA sound, off until somebody turns it on: the alerts live on the phone.
#ifndef SS_PX_SOUND_H
#define SS_PX_SOUND_H

#include "px_ui.h"

namespace px {

// The setting, as the server spells it.
enum Sound : uint8_t { SOUND_OFF = 0, SOUND_LOW = 1, SOUND_LOW_HIGH = 2, SOUNDS = 3 };
static const uint8_t SOUND_NONE = 255;   // no word about it
static const char *const SOUND_WIRE[SOUNDS] = {"off", "low", "lowHigh"};

static inline uint8_t soundFromWire(const char *s) {
  for (uint8_t i = 0; i < SOUNDS; i++)
    if (s && strcmp(s, SOUND_WIRE[i]) == 0) return i;
  return SOUND_NONE;
}

// A change made on the clock, and when: it may reach the server much later, and
// a newer choice on the account's page must win over it.
struct SoundAsk {
  uint8_t sound = SOUND_NONE;
  int64_t atMs = 0;
};
static inline bool sameAsk(const SoundAsk &a, const SoundAsk &b) { return a.sound == b.sound && a.atMs == b.atMs; }

// Everything the buzzer can play.
enum Play : uint8_t { PLAY_NONE = 0, PLAY_VERY_LOW, PLAY_VERY_HIGH, PLAY_TRY_LOW, PLAY_TRY_HIGH, PLAY_NO_DATA };

static inline Play alertFromWire(const char *kind) {
  if (kind && strcmp(kind, "veryLow") == 0) return PLAY_VERY_LOW;
  if (kind && strcmp(kind, "veryHigh") == 0) return PLAY_VERY_HIGH;
  return PLAY_NONE;
}
static inline bool isRing(int play) { return play == PLAY_VERY_LOW || play == PLAY_VERY_HIGH; }

// The setting in force on the clock decides too: a change made here a moment ago
// may not have reached the server that sent the alert.
static inline bool covers(int sound, int play) {
  return play == PLAY_VERY_LOW ? sound == SOUND_LOW || sound == SOUND_LOW_HIGH : play == PLAY_VERY_HIGH && sound == SOUND_LOW_HIGH;
}

// One alert on the phone may reach the clock with more than one moment: every
// row of an account is stamped by itself, seconds to minutes apart. Inside the
// phone's own four minutes a second moment of a kind is the same alert. The
// clock keeps what it heard over a restart, or a ring somebody stopped would
// begin again. A sound switched on a few minutes after an alert does ring for it:
// the glucose is still there.
static const int64_t SAME_ALERT_MS = 4 * 60 * 1000;
struct Heard {
  int64_t lowMs = 0, highMs = 0;
};
static inline bool isNews(Heard &h, int play, int64_t atMs) {
  if (!isRing(play) || atMs <= 0) return false;
  int64_t &last = play == PLAY_VERY_LOW ? h.lowMs : h.highMs;
  if (atMs - last < SAME_ALERT_MS) return false;
  last = atMs;
  return true;
}

// Has the glucose left the zone the clock rings for? Only a current reading can
// say so: silence from the sensor never stops a ring.
static inline bool leftZone(const Reading &own, int64_t nowMs, bool timeKnown, int play) {
  if (!isRing(play) || !isCurrent(own, nowMs, timeKnown)) return false;
  return play == PLAY_VERY_LOW ? own.mgdl > own.band.veryLow : own.mgdl < own.band.veryHigh;
}

struct Tone {
  uint16_t hz;    // 0 = silence
  uint8_t loud;   // 1 soft, 2 middle, 3 all it has
};

// How long each one lasts by itself.
static inline uint32_t playMs(int play) {
  switch (play) {
    case PLAY_VERY_LOW: return 60000;
    case PLAY_VERY_HIGH: return 15000;
    case PLAY_TRY_LOW: return 450;
    case PLAY_TRY_HIGH: return 500;
    case PLAY_NO_DATA: return 250;
    default: return 0;
  }
}

// Very low: three quick high notes every second, the first four seconds less
// loud. Very high: two calm falling notes every two and a half seconds. No data:
// one short soft note.
static inline Tone toneAt(int play, uint32_t ms) {
  if (ms >= playMs(play)) return {0, 0};
  switch (play) {
    case PLAY_VERY_LOW:
    case PLAY_TRY_LOW: {
      const uint32_t t = ms % 1000;
      const bool on = t < 450 && t % 170 < 110;
      return on ? Tone{2800, (uint8_t)(play == PLAY_VERY_LOW && ms < 4000 ? 2 : 3)} : Tone{0, 0};
    }
    case PLAY_VERY_HIGH:
    case PLAY_TRY_HIGH: {
      const uint32_t t = ms % 2500;
      if (t < 220) return {1800, 2};
      if (t >= 280 && t < 500) return {1300, 2};
      return {0, 0};
    }
    case PLAY_NO_DATA: return {1300, 1};
    default: return {0, 0};
  }
}

// The missing-data note: once per outage, and only for a clock that had a
// current reading before (a clock that was just switched on has not lost one).
// `held` = a quiet window, a snooze or another sound stands in the way: the note
// waits, and is played if there is still no data after it.
struct Outage {
  bool had = false;
  bool owed = false;
};
static inline bool lostData(Outage &o, bool current, bool soundOn, bool held) {
  if (current) {
    o.had = true;
    o.owed = false;
    return false;
  }
  if (o.had) o.owed = true;
  o.had = false;
  if (!soundOn) o.owed = false;
  if (!o.owed || held) return false;
  o.owed = false;
  return true;
}

// ---- what it shows ----------------------------------------------------------------
static const char *const SPEAKER = "..#.#. ###..# ###..# ###..# ..#.#.";
static const char *const SPEAKER_OFF = "..# ### ### ### ..#";
static const char *const SOUND_WORD[SOUNDS] = {"OFF", "LO", "LO+HI"};
static const char *const SOUND_WARNING = "EXTRA SOUND ONLY. KEEP PHONE ALERTS ON. OK? >";

static inline void drawSound(int sound) {
  clear();
  stamp(sound == SOUND_OFF ? SPEAKER_OFF : SPEAKER, 1, 1, WHITE);
  if (sound >= 0 && sound < SOUNDS) text(SMALL, SOUND_WORD[sound], 10, 1, WHITE);
}

// The number in the middle, a bar pulsing on each side of it.
static inline void drawRinging(const Reading &own, int64_t nowMs, bool timeKnown, int play, uint32_t ms) {
  clear();
  if (isCurrent(own, nowMs, timeKnown)) {
    char num[8];
    ss::formatValue(num, sizeof(num), own.mgdl, own.isMmol);
    const Ink ink = zoneInk(ss::zoneFor(own.mgdl, own.band));
    const int n = textW(BIG, num), x = (W - (n + 7)) / 2;
    text(BIG, num, x, 0, ink);
    stamp(ARROWS[ss::clampArrow(own.arrow)], x + n + 2, 1, ink);
  } else {
    textCentered(SMALL, play == PLAY_VERY_LOW ? "LOW" : "HIGH", 1, ALERT);
  }
  if (ms % 1000 < 550)
    for (int y = 0; y < H; y++)
      for (int x = 0; x < 3; x++) dot(x, y, ALERT), dot(W - 1 - x, y, ALERT);
}

}  // namespace px

#endif
