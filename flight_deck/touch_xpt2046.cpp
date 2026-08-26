// touch_xpt2046.cpp — resistive touch for the 3.5" hub panel (XPT2046).
// Implements the firmware's oldest TODO. Soft-SPI on the guide wiring:
//   T_CS = profile touchCs (GPIO 42), CLK = 47, DIN/MOSI = 45, DO/MISO = 46.
// PEN/IRQ is not needed - presses are detected by polling the Z1 pressure
// channel. Returns calibrated screen coordinates for the active profile.
//
// Calibration: if touch position is mirrored or diagonal, flip XPT_SWAP_XY /
// XPT_INV_X / XPT_INV_Y below. If edges are unreachable or offset, adjust
// XPT_RAW_MIN / XPT_RAW_MAX (raw ADC spans roughly 200..3900).
#include <Arduino.h>
#include "build_config.h"
#include "config.h"
#include "board_profiles.h"

#ifndef XPT_CLK_PIN
#define XPT_CLK_PIN 47
#endif
#ifndef XPT_DIN_PIN
#define XPT_DIN_PIN 45
#endif
#ifndef XPT_DO_PIN
#define XPT_DO_PIN  46
#endif
#ifndef XPT_RAW_MIN
#define XPT_RAW_MIN 200
#endif
#ifndef XPT_RAW_MAX
#define XPT_RAW_MAX 3900
#endif
#ifndef XPT_Z_THRESHOLD
#define XPT_Z_THRESHOLD 60
#endif
// orientation defaults tuned for the landscape (rot 90) hub profile
#ifndef XPT_SWAP_XY
#define XPT_SWAP_XY 1
#endif
#ifndef XPT_INV_X
#define XPT_INV_X 0
#endif
#ifndef XPT_INV_Y
#define XPT_INV_Y 1
#endif

static bool   s_init = false;
static int8_t s_cs   = -1;

static void xptInit() {
  const BoardProfile& p = BOARD_PROFILES[cfg.boardProfile];
  s_cs = p.touchCs;
  s_init = true;
  if (s_cs < 0) return;
  pinMode(s_cs, OUTPUT);        digitalWrite(s_cs, HIGH);
  pinMode(XPT_CLK_PIN, OUTPUT); digitalWrite(XPT_CLK_PIN, LOW);
  pinMode(XPT_DIN_PIN, OUTPUT); digitalWrite(XPT_DIN_PIN, LOW);
  pinMode(XPT_DO_PIN, INPUT);
}

// one 8-bit command out, 12-bit result in (soft SPI, mode 0)
// The XPT2046 is specified to about 2 MHz and its ADC needs acquisition time.
// An unthrottled digitalWrite loop on a 240 MHz S3 clocks several MHz, which
// reads back noise -- Z1 never crosses the threshold, so every press looks
// like "no touch" and the panel appears dead. XPT_CLK_US throttles it to
// roughly 250 kHz, still far faster than a finger.
#ifndef XPT_CLK_US
#define XPT_CLK_US 2
#endif
static uint16_t xptXfer(uint8_t cmd) {
  uint16_t v = 0;
  for (int i = 7; i >= 0; i--) {
    digitalWrite(XPT_DIN_PIN, (cmd >> i) & 1);
    delayMicroseconds(XPT_CLK_US);
    digitalWrite(XPT_CLK_PIN, HIGH);
    delayMicroseconds(XPT_CLK_US);
    digitalWrite(XPT_CLK_PIN, LOW);
  }
  for (int i = 15; i >= 0; i--) {          // busy + 12 data bits + pad
    digitalWrite(XPT_CLK_PIN, HIGH);
    delayMicroseconds(XPT_CLK_US);
    digitalWrite(XPT_CLK_PIN, LOW);
    delayMicroseconds(XPT_CLK_US);
    v = (v << 1) | (uint16_t)(digitalRead(XPT_DO_PIN) & 1);
  }
  return (v >> 4) & 0x0FFF;
}

static uint16_t med3(uint16_t a, uint16_t b, uint16_t c) {
  if (a > b) { uint16_t t = a; a = b; b = t; }
  if (b > c) { uint16_t t = b; b = c; c = t; }
  if (a > b) { uint16_t t = a; a = b; b = t; }
  return b;
}

// polled by touch_input.cpp when boardProfile == 0
bool xpt2046Point(int& x, int& y) {
  if (!s_init) xptInit();
  if (s_cs < 0) return false;
  digitalWrite(s_cs, LOW);
  uint16_t z1 = xptXfer(0xB1);                                   // pressure
  uint16_t rx = med3(xptXfer(0xD1), xptXfer(0xD1), xptXfer(0xD1)); // X, powered
  uint16_t ry = med3(xptXfer(0x91), xptXfer(0x91), xptXfer(0x91)); // Y, powered
  xptXfer(0x90);                                                 // power down
  digitalWrite(s_cs, HIGH);

  // Bounded bring-up trace: the first few polls after boot are printed no
  // matter what they contain. A dead or miswired XPT2046 reads a stuck 0 or
  // 4095 on all three channels; a live one shows z1 near zero untouched and
  // rx/ry wandering in the 200..3900 band under a finger.
  static int s_trace = 12;
  if (s_trace > 0) {
    s_trace--;
    Serial.printf("[touch] raw z1=%u x=%u y=%u (thr=%u)\r\n",
                  z1, rx, ry, (unsigned)XPT_Z_THRESHOLD);
  }
  if (z1 < XPT_Z_THRESHOLD) return false;                        // no press

  const BoardProfile& p = BOARD_PROFILES[cfg.boardProfile];
  long lx = rx; if (lx < XPT_RAW_MIN) lx = XPT_RAW_MIN; if (lx > XPT_RAW_MAX) lx = XPT_RAW_MAX;
  long ly = ry; if (ly < XPT_RAW_MIN) ly = XPT_RAW_MIN; if (ly > XPT_RAW_MAX) ly = XPT_RAW_MAX;
#if XPT_SWAP_XY
  long sx = (ly - XPT_RAW_MIN) * (p.w - 1) / (XPT_RAW_MAX - XPT_RAW_MIN);
  long sy = (lx - XPT_RAW_MIN) * (p.h - 1) / (XPT_RAW_MAX - XPT_RAW_MIN);
#else
  long sx = (lx - XPT_RAW_MIN) * (p.w - 1) / (XPT_RAW_MAX - XPT_RAW_MIN);
  long sy = (ly - XPT_RAW_MIN) * (p.h - 1) / (XPT_RAW_MAX - XPT_RAW_MIN);
#endif
#if XPT_INV_X
  sx = p.w - 1 - sx;
#endif
#if XPT_INV_Y
  sy = p.h - 1 - sy;
#endif
  x = (int)sx; y = (int)sy;
  return true;
}
