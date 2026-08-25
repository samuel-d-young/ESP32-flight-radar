// led_status.h — onboard WS2812 RGB status beacon (patterns in led_status.cpp).
// Wire nothing: this drives the LED already on the back of the dev board.
#pragma once
#include <Arduino.h>

enum LedEvent : uint8_t {
  LED_EV_DATA  = 0,   // fleet fetched (hub) / received (satellite) — cyan blip
  LED_EV_ERROR = 1,   // fetch failed — amber blip
};

void ledBegin();               // once, early in setup()
void ledBootDone();            // end of setup(): switch from boot glow to live patterns
void ledLoop();                // call often from loop(); cheap + non-blocking
void ledEvent(uint8_t ev);     // one-shot 150 ms blip overlay (safe from any task)
void ledSetupPortal(bool on);  // captive WiFi portal active
