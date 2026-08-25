// led_status.cpp — drives the dev board's onboard WS2812 "neopixel" as a
// status beacon. Entirely non-blocking: ledLoop() derives the pattern from
// live state (WiFi, mesh role, data freshness) on every call, and one-shot
// events overlay short blips. Only ledLoop() ever writes to the LED, so
// ledEvent() is safe to call from the background fetch task.
//
// Pattern language (aviation-ish — read the module from across the room):
//   boot           breathing blue glow            "starting up"
//   setup portal   amber double-blink             "needs WiFi configuration"
//   offline        red beacon flash every 2 s     "no WiFi"
//   hub online     green double-strobe every 3 s  "I am the hub, feed is live"
//   sat online     white single strobe every 3 s  "satellite, receiving"
//   stale data     amber single strobe every 3 s  "online but no traffic >60 s"
//   data blip      cyan 150 ms                    fleet fetched / received
//   error blip     amber 150 ms                   ADS-B fetch failed
#include "led_status.h"
#include "build_config.h"
#include "net_mesh.h"
#include <WiFi.h>

// Fallback defaults so this file builds even if build_config.h predates the
// LED settings (e.g. an editor reverted it). Override them in build_config.h.
#ifndef STATUS_LED_PIN
#define STATUS_LED_PIN 48        // WS2812 on the back of the dev board (-1 = none)
#endif
#ifndef STATUS_LED_BRIGHT
#define STATUS_LED_BRIGHT 40     // 0-255
#endif

#if STATUS_LED_PIN >= 0

#if __has_include("esp_arduino_version.h")
  #include "esp_arduino_version.h"
#endif
#if defined(ESP_ARDUINO_VERSION_VAL) && ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
  #define LED_WRITE(p, r, g, b) rgbLedWrite(p, r, g, b)
#else
  #define LED_WRITE(p, r, g, b) neopixelWrite(p, r, g, b)
#endif

static bool              g_boot   = true;
static bool              g_portal = false;
static volatile uint32_t g_evUntil  = 0;   // millis() the current blip ends
static volatile uint8_t  g_evKind   = 0;
static volatile uint32_t g_lastData = 0;   // millis() of the last good fleet

// single writer; skips the RMT driver when the colour hasn't changed
static void px(uint8_t r, uint8_t g, uint8_t b) {
  static uint8_t lr = 255, lg = 255, lb = 255;
  if (r == lr && g == lg && b == lb) return;
  lr = r; lg = g; lb = b;
  LED_WRITE(STATUS_LED_PIN, r, g, b);
}

static inline uint8_t dim(uint8_t v) {
  return (uint8_t)((uint16_t)v * STATUS_LED_BRIGHT / 255);
}

void ledBegin()              { px(0, 0, dim(80)); }   // immediate boot glow
void ledBootDone()           { g_boot = false; }
void ledSetupPortal(bool on) { g_portal = on; }

void ledEvent(uint8_t ev) {
  g_evKind  = ev;
  g_evUntil = millis() + 150;
  if (ev == LED_EV_DATA) g_lastData = millis();
}

void ledLoop() {
  uint32_t now = millis();

  // one-shot event blip overlays everything
  if (now < g_evUntil) {
    if (g_evKind == LED_EV_DATA) px(0, dim(140), dim(160));   // cyan
    else                         px(dim(220), dim(100), 0);   // amber
    return;
  }

  if (g_portal) {                        // amber double-blink, 1.2 s period
    uint32_t p = now % 1200;
    bool on = (p < 100) || (p >= 200 && p < 300);
    px(on ? dim(220) : 0, on ? dim(110) : 0, 0);
    return;
  }

  if (g_boot) {                          // breathing blue while setup() runs
    uint32_t p = now % 2000;
    uint8_t  v = (p < 1000) ? (uint8_t)(p / 8) : (uint8_t)((2000 - p) / 8);
    px(0, 0, dim(v));
    return;
  }

  if (WiFi.status() != WL_CONNECTED) {   // red beacon, 2 s period
    uint32_t p = now % 2000;
    px((p < 80) ? dim(255) : 0, 0, 0);
    return;
  }

  // online: role strobe, or amber if the traffic feed has gone stale
  bool stale = (g_lastData == 0) ? (now > 60000) : (now - g_lastData > 60000);
  uint32_t p = now % 3000;
  if (stale) {                           // amber single strobe
    bool on = p < 60;
    px(on ? dim(220) : 0, on ? dim(110) : 0, 0);
  } else if (meshIsHub()) {              // green double-strobe (wingtip style)
    bool on = (p < 60) || (p >= 150 && p < 210);
    px(0, on ? dim(255) : 0, 0);
  } else {                               // white single strobe
    bool on = p < 60;
    uint8_t v = on ? dim(190) : 0;
    px(v, v, v);
  }
}

#else  // STATUS_LED_PIN < 0 — no LED, everything compiles out
void ledBegin() {}
void ledBootDone() {}
void ledLoop() {}
void ledEvent(uint8_t) {}
void ledSetupPortal(bool) {}
#endif
