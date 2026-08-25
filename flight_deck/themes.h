// themes.h — colour themes + unit tables shared by every mode, ported verbatim
// from the original flight_radar_eosnow sketch so the modes look identical.
// `const` at namespace scope has internal linkage, so including this in several
// .cpp files each gets its own copy (a handful of bytes) — no linker clash.
#pragma once
#include "common.h"
#include "config.h"

struct Theme { uint16_t ring, sweep, accent, dim; };

// 0 green · 1 amber · 2 ice · 3 mono · 4 night-red  (matches cfg.theme)
static const Theme THEMES[5] = {
  { C_DGREY,        rgb(0,96,0),      C_GREEN,        rgb(64,80,64)   },
  { rgb(72,54,0),   rgb(120,90,0),    rgb(255,190,0), rgb(120,100,50) },
  { rgb(0,54,72),   rgb(0,90,120),    C_CYAN,         rgb(90,110,120) },
  { rgb(64,64,64),  rgb(110,110,110), C_WHITE,        rgb(140,140,140)},
  { rgb(64,0,0),    rgb(110,0,0),     rgb(255,40,40), rgb(120,60,60)  },
};
// cfg.theme is clamped to 0..4 in sanitizeConfig(), so this index is always safe.
#define TH THEMES[cfg.theme]

static const char* const THEME_NAME[] = { "Classic green", "Amber", "Ice blue", "Mono", "Night red" };
static const char* const UNIT_NAME[]  = { "nm", "km", "mi" };
static const float        UNIT_FACTOR[] = { 1.0f, 1.852f, 1.15078f };

// altitude → colour (shared by radar, list, detail)
static inline uint16_t altColor(int a, bool ground) {
  if (ground)     return C_DGREY;
  if (a < 5000)   return C_RED;
  if (a < 15000)  return C_ORANGE;
  if (a < 30000)  return C_YELLOW;
  return C_CYAN;
}
