// canvas.h — the display abstraction every mode draws through (Module 7 §1).
// Modes never touch panel specifics; they read w/h/shape and call primitives.
#pragma once
#include <Arduino.h>
#include "board_profiles.h"

// Raw types 0..2 come straight from the panel; 3+ are produced by the gesture
// engine (touch_input.cpp) and carry the gesture position (dx/dy for drags).
enum : uint8_t { TE_UP = 0, TE_DOWN, TE_MOVE,
                 TE_TAP, TE_DTAP, TE_SWIPE_L, TE_SWIPE_R, TE_SWIPE_U, TE_SWIPE_D,
                 TE_HOLD, TE_DRAG, TE_ZOOM };
struct TouchEvent { int16_t x = 0, y = 0; uint8_t type = TE_UP; int16_t dx = 0, dy = 0; };

class Canvas {
public:
  int16_t  w = 0, h = 0;
  uint8_t  shape = SHAPE_RECT;   // SHAPE_RECT / SHAPE_ROUND
  bool     buffered = false;     // true => full framebuffer exists (PSRAM)

  bool begin(const BoardProfile& p);   // allocate fb, init panel
  void flush();                        // push fb to panel (no-op if direct)

  // geometry helpers modes use to lay out responsively
  int16_t cx() const { return w / 2; }
  int16_t cy() const { return h / 2; }
  int16_t rMax() const { return (w < h ? w : h) / 2; }   // round safe radius

  // primitives
  void fillScreen(uint16_t c);
  // Copy an RGB565 image into the frame. sw/sh are the SOURCE dimensions and
  // are mandatory: these used to assume the source was exactly w*h, so a map
  // baked for one panel was memcpy'd into another panel's framebuffer at the
  // wrong stride -- and read past the end of the allocation when the canvas
  // was larger. Anything smaller than the canvas is clipped and centred-left;
  // anything larger is cropped.
  void blit(const uint16_t* src, int sw, int sh);
  void blitOver(const uint16_t* src, int sw, int sh, uint8_t alpha = 255);
                                      // black (0) = transparent;
                                      // alpha < 255 blends the overlay with what's under it
  void pixel(int x, int y, uint16_t c);
  void hline(int x0, int x1, int y, uint16_t c);
  void line(int x0, int y0, int x1, int y1, uint16_t c);
  void rect(int x, int y, int w, int h, uint16_t c);
  void fillRect(int x, int y, int w, int h, uint16_t c);
  void circle(int cx, int cy, int r, uint16_t c);
  void fillCircle(int cx, int cy, int r, uint16_t c);
  void fillTri(int x0,int y0,int x1,int y1,int x2,int y2,uint16_t c);
  void ch(int x, int y, char c, uint16_t col, int sz);
  void text(int x, int y, const char* s, uint16_t col, int sz);
  void textC(int cx, int y, const char* s, uint16_t col, int sz);  // centered

private:
  uint16_t* fb = nullptr;
  bool hubI80 = false;           // 3.5" panel driven by the native i80 path
  void* panel = nullptr;         // Arduino_GFX* or native driver handle
  uint8_t driver = 0;
};

extern Canvas canvas;
