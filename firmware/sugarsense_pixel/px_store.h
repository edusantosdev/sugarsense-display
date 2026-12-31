// The clock's settings, kept in non-volatile storage. The Wi-Fi password and
// the session token live here in plain flash, like on every hobby board:
// whoever holds the clock can read them out over USB. The token only reads a
// glucose snapshot; no sensor password is ever on the device.
#ifndef SS_PX_STORE_H
#define SS_PX_STORE_H

#include <Preferences.h>
#include "px_sound.h"
#include "px_ui.h"

struct Prefs {
  char ssid[33];
  char wpass[65];
  char token[48];       // the session token from pairing, 43 characters
  char person[48];      // whose glucose: "" not chosen yet, "me", or a followed person's id
  char setupPass[9];    // the password of the clock's own setup network, eight digits, made once
  uint8_t face;         // px::Face
  uint8_t dayLevel;     // brightness in a lit room, 1..10
  uint8_t nightLevel;   // and in a dark one
  uint8_t clock12;      // 1 = 9:41, 0 = 21:41 (the default)
  uint8_t sound;        // px::Sound; the server's word, this is the copy the clock works by
  px::SoundAsk soundAsk;   // a change made on the clock the server has not answered yet
  px::Heard heard;      // the alerts it already rang for
  int16_t tzMin;        // minutes east of UTC, from the phone that paired the clock
};

static Prefs prefs;
static Preferences store_nvs;

static void store_save() {
  store_nvs.putString("ssid", prefs.ssid);
  store_nvs.putString("wpass", prefs.wpass);
  store_nvs.putString("token", prefs.token);
  store_nvs.putString("person", prefs.person);
  store_nvs.putString("setup", prefs.setupPass);
  store_nvs.putUChar("face", prefs.face);
  store_nvs.putUChar("day", prefs.dayLevel);
  store_nvs.putUChar("night", prefs.nightLevel);
  store_nvs.putUChar("clock12", prefs.clock12);
  store_nvs.putUChar("sound", prefs.sound);
  store_nvs.putUChar("soundask", prefs.soundAsk.sound);
  store_nvs.putLong64("soundaskat", prefs.soundAsk.atMs);
  store_nvs.putLong64("heardlow", prefs.heard.lowMs);
  store_nvs.putLong64("heardhigh", prefs.heard.highMs);
  store_nvs.putShort("tz", prefs.tzMin);
}

static uint8_t store_level(const char *key, uint8_t usual) {
  const uint8_t v = store_nvs.getUChar(key, usual);
  return v >= 1 && v <= px::LEVELS ? v : usual;
}

static void store_load() {
  store_nvs.begin("sspixel", false);
  memset(&prefs, 0, sizeof(prefs));
  store_nvs.getString("ssid", prefs.ssid, sizeof(prefs.ssid));
  store_nvs.getString("wpass", prefs.wpass, sizeof(prefs.wpass));
  store_nvs.getString("token", prefs.token, sizeof(prefs.token));
  store_nvs.getString("person", prefs.person, sizeof(prefs.person));
  store_nvs.getString("setup", prefs.setupPass, sizeof(prefs.setupPass));
  prefs.face = store_nvs.getUChar("face", px::FACE_NUMBER) % px::FACES;
  prefs.dayLevel = store_level("day", 7);
  prefs.nightLevel = store_level("night", 2);
  prefs.clock12 = store_nvs.getUChar("clock12", 0) ? 1 : 0;
  prefs.sound = store_nvs.getUChar("sound", px::SOUND_OFF) % px::SOUNDS;
  prefs.soundAsk.sound = store_nvs.getUChar("soundask", px::SOUND_NONE);
  if (prefs.soundAsk.sound >= px::SOUNDS) prefs.soundAsk.sound = px::SOUND_NONE;
  prefs.soundAsk.atMs = store_nvs.getLong64("soundaskat", 0);
  prefs.heard.lowMs = store_nvs.getLong64("heardlow", 0);
  prefs.heard.highMs = store_nvs.getLong64("heardhigh", 0);
  prefs.tzMin = store_nvs.getShort("tz", 0);
  if (strlen(prefs.setupPass) != 8) {
    for (int i = 0; i < 8; i++) prefs.setupPass[i] = (char)('0' + esp_random() % 10);
    prefs.setupPass[8] = '\0';
    store_nvs.putString("setup", prefs.setupPass);
  }
}

#endif
