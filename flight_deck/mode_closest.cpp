// mode_closest.cpp — FLIGHT DETAIL page (Module 4), smart-display style:
// airline logo, airline name, route with city names, aircraft type, stat line,
// origin->destination progress bar, and PREV/NEXT buttons to step through the
// fleet (nearest first). Enrichment comes from data_route.cpp (AirLabs /
// AeroAPI / FR24 / adsbdb per the portal's Flight data services card).
// The individual ADS-B field elements (layout editor) still render on top.
#include "mode.h"
#include "config.h"
#include "common.h"
#include "themes.h"
#include "acfields.h"
#include "layout.h"
#include "data_route.h"
#include <math.h>
#include <ctype.h>

static int s_idx = 0;                 // which aircraft (0 = nearest)
static int s_count = 0;               // fleet count at last render

static void closest_render(Canvas& cv, const Fleet& f) {
  const int CXc = cv.cx();
  auto Y = [&](int y360){ return y360 * cv.h / 360; };
  cv.fillScreen(C_BLACK);

  s_count = f.count;
  if (f.count == 0) {
    cv.textC(CXc, Y(150), "FLIGHT DETAIL", TH.accent, 2);
    cv.textC(CXc, Y(185), "No traffic", TH.dim, 2);
    return;
  }
  if (s_idx >= f.count) s_idx = f.count - 1;
  if (s_idx < 0) s_idx = 0;
  const Aircraft& a = f.ac[s_idx];
  const char* call = a.flight[0] ? a.flight : a.hex;
  const RouteInfo* ri = routeFor(a.flight, a.hex);

  // breadcrumb
  char bc[28]; snprintf(bc, sizeof(bc), "Radar > Flight > %s", call);
  cv.textC(CXc, Y(26), bc, TH.dim, 1);

  // airline logo (or airline name while it loads)
  int y = Y(44);
  int lw, lh; const uint16_t* lg = (ri && ri->alIata[0]) ? logoFor(ri->alIata, lw, lh) : nullptr;
  if (lg) {
    int x0 = CXc - lw/2, y0 = y;
    for (int yy = 0; yy < lh; yy++) for (int xx = 0; xx < lw; xx++) {
      uint16_t c = lg[yy*lw + xx];
      if (c) cv.pixel(x0 + xx, y0 + yy, c);
    }
    y += lh + 6;
  } else y += 8;

  // hero: "American Airlines 175" style — airline name + flight number in the
  // accent colour; falls back to the raw callsign while the lookup runs
  int hs = leSz(LE_CLOSEST);
  char hero[44];
  if (ri && ri->airline[0]) {
    const char* num = call; while (*num && !isdigit((unsigned char)*num)) num++;
    if (*num) snprintf(hero, sizeof(hero), "%s %s", ri->airline, num);
    else      strlcpy(hero, ri->airline, sizeof(hero));
  } else strlcpy(hero, call, sizeof(hero));
  cv.textC(CXc, y, hero, leColor(LE_CLOSEST, TH.accent), hs > 2 ? 2 : hs);
  y += (hs > 2 ? 2 : hs) * 8 + 6;

  // route with city names: "STL, St Louis > SFO, San Francisco"
  char rt[64] = "";
  const char* oI = (ri && ri->orig[0]) ? ri->orig : (a.orig[0] && a.orig[0] != '?') ? a.orig : nullptr;
  const char* dI = (ri && ri->dest[0]) ? ri->dest : (a.dest[0] && a.dest[0] != '?') ? a.dest : nullptr;
  if (oI && dI) {
    if (ri && ri->origCity[0]) snprintf(rt, sizeof(rt), "%s, %s > %s, %s", oI, ri->origCity, dI,
                                        ri->destCity[0] ? ri->destCity : dI);
    else                       snprintf(rt, sizeof(rt), "%s > %s", oI, dI);
    uint16_t cyan = rgb(80, 200, 255);
    cv.textC(CXc, y, rt, cyan, 1); y += 12;
  }

  // aircraft type name
  if (ri && ri->typeName[0]) { cv.textC(CXc, y, ri->typeName, TH.dim, 1); y += 12; }
  else if (a.type[0])        { cv.textC(CXc, y, a.type, TH.dim, 1); y += 12; }
  y += 4;

  // LIVE divider + estimated time remaining (own layout element, like the
  // tracker photo). ETR = distance-to-destination / groundspeed.
  float olat, olon, dlat, dlon;
  bool havePorts = oI && dI && airportPos(oI, olat, olon) && airportPos(dI, dlat, dlon);
  if (leOn(LE_DET_LIVE)) {
    int ly = leY(cv, LE_DET_LIVE);
    uint16_t cyan = rgb(80, 200, 255);
    cv.line(Y(60), ly - 8, CXc - 24, ly - 8, TH.ring);
    cv.line(CXc + 24, ly - 8, cv.w - Y(60), ly - 8, TH.ring);
    cv.textC(CXc, ly - 11, "LIVE", leColor(LE_DET_LIVE, cyan), 1);
    if (havePorts && a.gsKt > 50 && !a.onGround) {
      float remNm = haversineNm(a.lat, a.lon, dlat, dlon);
      int mins = (int)(remNm / a.gsKt * 60.0f + 0.5f);
      char et[40]; snprintf(et, sizeof(et), "Time remaining: %d:%02d", mins / 60, mins % 60);
      cv.textC(CXc, ly + 2, et, cyan, leSz(LE_DET_LIVE));
    }
  }

  // combined stat line: dist . alt . speed . heading
  char st[64];
  if (a.onGround)
    snprintf(st, sizeof(st), "%.0f%s . GND . %dkt . HDG %03d",
             a.distNm * UNIT_FACTOR[cfg.units], UNIT_NAME[cfg.units], a.gsKt, (int)a.trackDeg);
  else
    snprintf(st, sizeof(st), "%.0f%s . FL%03d . %dkt . HDG %03d",
             a.distNm * UNIT_FACTOR[cfg.units], UNIT_NAME[cfg.units],
             a.altFt / 100, a.gsKt, (int)a.trackDeg);
  cv.textC(CXc, y, st, altColor(a.altFt, a.onGround), 1); y += 14;

  // origin -> destination progress bar with a plane marker (own layout element)
  if (leOn(LE_DET_PROG) && havePorts) {
    float total = haversineNm(olat, olon, dlat, dlon);
    float flown = haversineNm(olat, olon, a.lat, a.lon);
    if (total > 10) {
      float prog = flown / total; if (prog > 1) prog = 1; if (prog < 0) prog = 0;
      int by = leY(cv, LE_DET_PROG);
      int bx0 = Y(64), bx1 = cv.w - Y(64);
      int px = bx0 + (int)((bx1 - bx0) * prog);
      cv.line(bx0, by, bx1, by, TH.ring);                       // remaining
      cv.line(bx0, by, px, by, leColor(LE_DET_PROG, TH.accent));// flown
      cv.line(bx0, by - 1, px, by - 1, leColor(LE_DET_PROG, TH.accent));
      cv.fillCircle(bx0, by, 2, TH.dim); cv.fillCircle(bx1, by, 2, TH.dim);
      // little plane silhouette pointing along the route
      cv.fillTri(px + 7, by, px - 4, by - 5, px - 4, by + 5, C_YELLOW);
      cv.line(px - 1, by - 5, px - 1, by + 5, C_YELLOW);
      cv.text(bx0 - 2, by + 6, oI, TH.dim, 1);
      cv.text(bx1 - 16, by + 6, dI, TH.dim, 1);
    }
  }

  // individual ADS-B field elements (optional, from the layout editor)
  char lbl[4], val[24], line[32];
  for (int fld = 0; fld < AF_COUNT; fld++) {
    int le = LE_CLOSEST_AF(fld);
    if (!leOn(le)) continue;
    if (fld != AF_CALL && fld != AF_TYPE && !(cfg.closestFields & (1u << fld))) continue;
    if (fld == AF_SQK && !a.squawk) continue;
    acField(a, fld, lbl, val, sizeof(val));
    snprintf(line, sizeof(line), "%-4s %s", lbl, val);
    uint16_t col = (fld == AF_ALT) ? altColor(a.altFt, a.onGround)
                 : (fld == AF_DST) ? TH.accent : C_WHITE;
    cv.textC(leX(cv, le), leY(cv, le), line, (a.emergency && fld == AF_SQK) ? C_RED : leColor(le, col), leSz(le));
  }

  // bearing dial (draggable/resizable/toggleable; honours rotation)
  if (leOn(LE_CLOSEST_DIAL)) {
    int dcx = leX(cv, LE_CLOSEST_DIAL), dcy = leY(cv, LE_CLOSEST_DIAL), dr = 8 + leSz(LE_CLOSEST_DIAL) * 5;
    float ang = toRad(a.bearingDeg - (float)cfg.rotDeg);
    cv.circle(dcx, dcy, dr, TH.ring);
    int px2 = dcx + (int)((dr - 3) * sinf(ang)), py2 = dcy - (int)((dr - 3) * cosf(ang));
    cv.line(dcx, dcy, px2, py2, TH.accent);
    cv.fillCircle(px2, py2, 2, TH.accent);
  }

  // position indicator (tap left/right half of the screen to step through)
  if (cfg.touchOn && f.count > 1) {
    char pos[10]; snprintf(pos, sizeof(pos), "%d / %d", s_idx + 1, f.count);
    cv.textC(CXc, cv.h - Y(40), pos, TH.dim, 1);
  }
}

// no on-screen buttons: tap the left half = previous aircraft, right half = next
static void closest_touch(Canvas& cv, const TouchEvent& e) {
  if (e.type != TE_TAP || s_count < 1) return;
  if (e.x < cv.cx()) s_idx = (s_idx + s_count - 1) % s_count;
  else               s_idx = (s_idx + 1) % s_count;
}

const Mode MODE_CLOSEST = { "closest", "Flight detail", 0, nullptr, closest_render, closest_touch };
void register_mode_closest() { registerMode(&MODE_CLOSEST); }
