// mode_map3d.cpp — isometric airspace, aircraft on altitude stalks (Module 3).
// Scaffold: simple iso projection of home + fleet stalks. worldmap.h coastline
// ground plane and remote view control (from the 3.5" panel) are follow-on work.
#include "mode.h"
#include "config.h"
#include "common.h"
#include "themes.h"

static uint16_t altCol(int a){ if(a<5000)return C_RED; if(a<15000)return C_ORANGE;
  if(a<30000)return C_YELLOW; return C_CYAN; }

// crude iso: east->+x, north->depth (up-left), altitude->up
static void iso(Canvas& cv, float eNm, float nNm, float upPx, int& x, int& y) {
  float s = (cv.rMax()-8) / (cfg.rangeNm);   // px per nm
  x = cv.cx() + (int)((eNm - nNm) * 0.87f * s);
  y = cv.cy() + (int)((eNm + nNm) * 0.50f * s) - (int)upPx;
}

static void map3d_render(Canvas& cv, const Fleet& f) {
  cv.fillScreen(C_BLACK);
  // ground reference diamond (placeholder for worldmap.h coastline)
  int gx, gy; iso(cv, 0, 0, 0, gx, gy);
  cv.fillCircle(gx, gy, 2, C_WHITE);
  for (int r = 1; r <= 3; r++) {
    int x0,y0; iso(cv,  cfg.rangeNm*r/3, 0, 0, x0,y0);
    int x1,y1; iso(cv, 0,  cfg.rangeNm*r/3, 0, x1,y1);
    int x2,y2; iso(cv, -cfg.rangeNm*r/3, 0, 0, x2,y2);
    int x3,y3; iso(cv, 0, -cfg.rangeNm*r/3, 0, x3,y3);
    uint16_t gc = lerp565(TH.ring, C_BLACK, 0.2f);
    cv.line(x0,y0,x1,y1,gc); cv.line(x1,y1,x2,y2,gc);
    cv.line(x2,y2,x3,y3,gc); cv.line(x3,y3,x0,y0,gc);
  }
  for (int i = 0; i < f.count; i++) {
    const Aircraft& a = f.ac[i];
    if (a.distNm > cfg.rangeNm) continue;
    float e = a.distNm * sinf(toRad(a.bearingDeg));
    float n = a.distNm * cosf(toRad(a.bearingDeg));
    float up = a.altFt / 45000.0f * (cv.rMax());   // altitude scale
    int bx,by; iso(cv, e, n, 0,  bx, by);          // ground foot
    int tx,ty; iso(cv, e, n, up, tx, ty);          // blip
    cv.line(bx, by, tx, ty, TH.dim);
    cv.fillCircle(tx, ty, 3, altCol(a.altFt));
    if (i < cfg.mapLabels && a.flight[0]) cv.text(tx + 5, ty - 3, a.flight, TH.dim, 1);
  }
  cv.text(2, 2, "3D MAP", TH.accent, 1);
  const char* fn[] = {"home", "follow", "auto-fit"};
  cv.text(2, cv.h - 10, fn[cfg.mapFocus <= 2 ? cfg.mapFocus : 0], TH.dim, 1);
}

const Mode MODE_MAP3D = { "map3d", "3D map", 1, nullptr, map3d_render, nullptr };
void register_mode_map3d() { registerMode(&MODE_MAP3D); }
