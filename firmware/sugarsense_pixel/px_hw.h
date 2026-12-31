// The board: an Ulanzi TC001 pixel clock (ESP32, 8 x 32 WS2812B LEDs, three
// buttons on top, a light sensor, a buzzer, a CH340 on the USB socket).
// Every pin below was tried on a real clock.
#ifndef SS_PX_HW_H
#define SS_PX_HW_H

#include <Arduino.h>
#include "px_ui.h"

static const int PIN_MATRIX = 32, PIN_BUZZER = 15, PIN_LIGHT = 35;
static const int PIN_LEFT = 26, PIN_MIDDLE = 27, PIN_RIGHT = 14;

// ---- the matrix -----------------------------------------------------------------
// One chain of 256 LEDs: the top row left to right, the next right to left,
// and so on. The signal comes out of the RMT unit, 0.1 microseconds a tick;
// all eight of its memory blocks go to this one pin, so the Wi-Fi's own
// interrupts cannot starve it in the middle of a frame.
static const int LEDS = px::W * px::H;
static rmt_data_t hw_symbols[LEDS * 24];
static uint8_t hw_shown[px::H][px::W];   // the frame on the glass
static int hw_shown_level = -1;
static uint32_t hw_shown_ms = 0;

// What the LEDs may draw together. One color of one LED at full power takes
// about 12 mA; a computer's USB port owes 500 mA to the whole clock.
static const int MAX_LED_MA = 350, MA_PER_CHANNEL = 12;

static bool hw_matrix_begin() { return rmtInit(PIN_MATRIX, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_8, 10000000); }

static void hw_push(int level) {
  int sum = 0;
  for (int y = 0; y < px::H; y++)
    for (int x = 0; x < px::W; x++) {
      const px::Rgb c = px::inkColor(px::fb[y][x], level);
      sum += c.r + c.g + c.b;
    }
  const int limit = MAX_LED_MA * 255 / MA_PER_CHANNEL;
  int n = 0;
  for (int i = 0; i < LEDS; i++) {
    const int y = i / px::W, x = y % 2 ? px::W - 1 - i % px::W : i % px::W;
    px::Rgb c = px::inkColor(px::fb[y][x], level);
    if (sum > limit) c = {(uint8_t)((int)c.r * limit / sum), (uint8_t)((int)c.g * limit / sum), (uint8_t)((int)c.b * limit / sum)};
    const uint32_t grb = ((uint32_t)c.g << 16) | ((uint32_t)c.r << 8) | c.b;
    for (int bit = 23; bit >= 0; bit--, n++) {
      const bool one = (grb >> bit) & 1;
      hw_symbols[n].level0 = 1;
      hw_symbols[n].duration0 = one ? 8 : 4;
      hw_symbols[n].level1 = 0;
      hw_symbols[n].duration1 = one ? 4 : 8;
    }
  }
  rmtWrite(PIN_MATRIX, hw_symbols, n, 100);
  memcpy(hw_shown, px::fb, sizeof(hw_shown));
  hw_shown_level = level;
  hw_shown_ms = millis();
}

// Send the frame when it differs from the one on the glass, and once every two
// seconds anyway: an LED that caught a spike on the wire is right again.
static void hw_present(int level) {
  if (level != hw_shown_level || memcmp(hw_shown, px::fb, sizeof(hw_shown)) != 0 || millis() - hw_shown_ms > 2000) hw_push(level);
}

// ---- the buttons ------------------------------------------------------------------
// Low while pressed. Left and right speak on release (and may repeat while held),
// the middle one on release or, held for a second, as HOLD. The two outer ones
// together belong to the clock's own power circuit: they say nothing here.
enum Press { P_NONE = 0, P_LEFT, P_MIDDLE, P_RIGHT, P_HOLD };

struct Button {
  int pin;
  bool down;
  uint32_t changedMs, downMs, repeatMs;
  bool spent;   // this press already said its word (or is not to say one)
};
static Button hw_buttons[3] = {{PIN_LEFT, false, 0, 0, 0, false}, {PIN_MIDDLE, false, 0, 0, 0, false}, {PIN_RIGHT, false, 0, 0, 0, false}};
static Press hw_typed = P_NONE;   // a press asked for over the USB console

// `repeat`: whether a held left or right button speaks again and again. Right
// for the brightness; in the menu one press must be one word, or a held button
// would walk through "SURE?" by itself.
static Press hw_press(bool repeat) {
  if (hw_typed != P_NONE) {
    const Press p = hw_typed;
    hw_typed = P_NONE;
    return p;
  }
  static const Press WORD[3] = {P_LEFT, P_MIDDLE, P_RIGHT};
  const uint32_t now = millis();
  Press said = P_NONE;
  for (int i = 0; i < 3; i++) {
    Button &b = hw_buttons[i];
    const bool down = digitalRead(b.pin) == LOW;
    if (down != b.down && now - b.changedMs > 25) {
      b.down = down;
      b.changedMs = now;
      if (down) {
        b.downMs = b.repeatMs = now;
        b.spent = false;
      } else if (!b.spent && said == P_NONE) {
        said = WORD[i];
      }
    }
  }
  Button &l = hw_buttons[0], &m = hw_buttons[1], &r = hw_buttons[2];
  if (l.down && r.down) l.spent = r.spent = true;
  if (m.down && !m.spent && now - m.downMs > 1000) {
    m.spent = true;
    return P_HOLD;
  }
  if (!repeat) return said;
  for (Button *b : {&l, &r}) {
    if (!b->down || (b->spent && b->repeatMs == b->downMs) || now - b->downMs < 600 || now - b->repeatMs < 250) continue;
    b->repeatMs = now;
    b->spent = true;
    return b == &l ? P_LEFT : P_RIGHT;
  }
  return said;
}

// A button went down after `sinceMs`, whatever else hw_press made of it (two at
// once are "spent" there): that press says nothing more. One that was down
// before (something lying on the clock) does not count.
static bool hw_new_press(uint32_t sinceMs) {
  bool any = false;
  for (Button &b : hw_buttons) {
    if (!b.down || (int32_t)(b.downMs - sinceMs) <= 0) continue;
    b.spent = true;
    any = true;
  }
  return any;
}

// ---- the buzzer --------------------------------------------------------------------
// Silent = the pin held low by hand, never a tone at zero: a floating pin whines.
static void hw_tone(uint16_t hz, uint8_t loud) {
  static const uint16_t DUTY[4] = {0, 14, 90, 512};   // of 1024: how loud
  static uint16_t now_hz = 0;
  static uint8_t now_loud = 0;
  if (!hz || !loud) hz = 0, loud = 0;
  if (hz == now_hz && loud == now_loud) return;
  if (!hz) {
    ledcDetach(PIN_BUZZER);
    pinMode(PIN_BUZZER, OUTPUT);
    digitalWrite(PIN_BUZZER, LOW);
  } else {
    if (!now_hz) ledcAttach(PIN_BUZZER, hz, 10);
    else if (hz != now_hz) ledcChangeFrequency(PIN_BUZZER, hz, 10);
    ledcWrite(PIN_BUZZER, DUTY[loud > 3 ? 3 : loud]);
  }
  now_hz = hz;
  now_loud = loud;
}

// ---- the light in the room -----------------------------------------------------------
static int hw_light_raw = -1;   // 0..4095, more light = higher

static void hw_light_read() {
  static uint32_t last = 0;
  if (hw_light_raw >= 0 && millis() - last < 100) return;
  last = millis();
  int sum = 0;
  for (int i = 0; i < 8; i++) sum += analogRead(PIN_LIGHT);
  const int now = sum / 8;
  hw_light_raw = hw_light_raw < 0 ? now : (hw_light_raw * 7 + now) / 8;
}

static void hw_begin() {
  // The buzzer first: a floating pin makes it whine.
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);
  for (Button &b : hw_buttons) pinMode(b.pin, INPUT_PULLUP);
}

#endif
