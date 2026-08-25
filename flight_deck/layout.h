// layout.h — helpers to read the drag-and-drop element layout (cfg.layout[]).
// Modes position an element with leX/leY (pixels), leSz (scale), leOn (visible).
#pragma once
#include "config.h"
#include "canvas.h"

static inline int  leX(Canvas& cv, int id) { return cv.w * cfg.layout[id].x / 100; }
static inline int  leY(Canvas& cv, int id) { return cv.h * cfg.layout[id].y / 100; }
static inline int  leSz(int id)            { int s = cfg.layout[id].size; return s < 1 ? 1 : s; }
static inline bool leOn(int id)            { return cfg.layout[id].on != 0; }

// per-element colour override (layout editor): 0 keeps the mode's default `def`
static inline uint16_t leColor(int id, uint16_t def) {
  static const uint16_t C[] = { 0xFFFF /*white*/, 0x07E8 /*accent-green*/, 0x7BEF /*dim*/,
                                0xFFE0 /*yellow*/, 0xFC60 /*orange*/, 0xF800 /*red*/,
                                0x07FF /*cyan*/, 0x07E0 /*green*/ };
  uint8_t c = cfg.layout[id].col;
  return (c >= 1 && c <= 8) ? C[c - 1] : def;
}
