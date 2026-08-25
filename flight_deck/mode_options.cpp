// mode_options.cpp — the QUICK SET screens from flight_radar_eosnow, as a mode.
// 3 pages of 3x3 icon tiles; tap a tile to cycle that option (saved instantly),
// tap the title (or double-tap anywhere) to flip pages. Swipe L/R still changes
// modes as everywhere else.
#include "mode.h"
#include "config.h"
#include "common.h"
#include "themes.h"
#include <math.h>

enum QOpt { QO_THEME, QO_COLORS, QO_BRIGHT, QO_RANGE,
            QO_MAP, QO_APTS, QO_LABELS, QO_TRAILS,
            QO_SWEEP, QO_VECT, QO_ROT, QO_COMPASS,
            QO_BLIP, QO_DEGL, QO_AZIM, QO_RINGS, QO_PROX, QO_UNITS,
            QO_PATH, QO_ALERT, QO_SWEEPSPD, QO_CLOCK, QO_RLAB,
            QO_PREDICT, QO_EMERG, QO_NIGHT, QO_DEMO };
static const uint8_t QUICK_PAGE_OPTS[3][9] = {
  { QO_DEMO,  QO_COLORS, QO_BRIGHT,     // DEMO first tile = easy to find
    QO_LABELS, QO_BLIP,  QO_MAP,
    QO_APTS,  QO_TRAILS, QO_SWEEP },
  { QO_RANGE, QO_UNITS,  QO_RINGS,
    QO_VECT,  QO_DEGL,   QO_AZIM,
    QO_ROT,   QO_COMPASS,QO_PROX },
  { QO_PATH,  QO_ALERT,  QO_SWEEPSPD,
    QO_CLOCK, QO_RLAB,   QO_PREDICT,
    QO_EMERG, QO_NIGHT,  QO_THEME },    // THEME moved here to make room
};
static const char* QS_LMODE[] = {"Off", "Callsign", "Full"};
static const char* QS_CMODE[] = {"Altitude", "Unique", "Theme", "Size"};
static int s_page = 0;

static void quickOptInfo(int opt, char* name, size_t nn, char* val, size_t nv) {
  switch (opt) {
    case QO_THEME:  strlcpy(name, "THEME", nn);   strlcpy(val, THEME_NAME[cfg.theme], nv); break;
    case QO_COLORS: strlcpy(name, "COLOURS", nn); strlcpy(val, QS_CMODE[cfg.colorMode], nv); break;
    case QO_BRIGHT: strlcpy(name, "BRIGHT", nn);  snprintf(val, nv, "%d%%", cfg.brightness); break;
    case QO_RANGE:  strlcpy(name, "RANGE", nn);
                    snprintf(val, nv, "%.0f%s", cfg.rangeNm * UNIT_FACTOR[cfg.units], UNIT_NAME[cfg.units]); break;
    case QO_MAP:    strlcpy(name, "MAP", nn);     strlcpy(val, cfg.showMap ? "On" : "Off", nv); break;
    case QO_APTS:   strlcpy(name, "AIRPORTS", nn);strlcpy(val, cfg.showAirports ? "On" : "Off", nv); break;
    case QO_LABELS: strlcpy(name, "LABELS", nn);  strlcpy(val, QS_LMODE[cfg.labelMode], nv); break;
    case QO_TRAILS: strlcpy(name, "TRAILS", nn);  strlcpy(val, cfg.trails ? "On" : "Off", nv); break;
    case QO_SWEEP:  strlcpy(name, "SWEEP", nn);   strlcpy(val, cfg.sweep ? "On" : "Off", nv); break;
    case QO_VECT:   strlcpy(name, "VECTORS", nn);
                    if (!cfg.vectorMin) strlcpy(val, "Off", nv);
                    else snprintf(val, nv, "%d min", cfg.vectorMin); break;
    case QO_ROT:    strlcpy(name, "ROTATE", nn);  snprintf(val, nv, "%d", cfg.rotDeg); break;
    case QO_COMPASS:strlcpy(name, "COMPASS", nn); strlcpy(val, cfg.compass ? "On" : "Off", nv); break;
    case QO_BLIP:   strlcpy(name, "BLIP", nn);
                    strlcpy(val, cfg.blip <= 3 ? "Small" : cfg.blip <= 5 ? "Medium" : "Large", nv); break;
    case QO_DEGL:   strlcpy(name, "DEGREES", nn); strlcpy(val, cfg.degLabels ? "On" : "Off", nv); break;
    case QO_AZIM:   strlcpy(name, "AZIMUTH", nn); strlcpy(val, cfg.azimuth ? "On" : "Off", nv); break;
    case QO_RINGS:  strlcpy(name, "RINGS", nn);   snprintf(val, nv, "%d", cfg.rings); break;
    case QO_PROX:   strlcpy(name, "PROX", nn);    strlcpy(val, cfg.proxAlert ? "On" : "Off", nv); break;
    case QO_UNITS:  strlcpy(name, "UNITS", nn);   strlcpy(val, UNIT_NAME[cfg.units], nv); break;
    case QO_PATH: { const char* pm[] = {"Off", "Line", "Dots", "Line+min"};
                    strlcpy(name, "PATH", nn);    strlcpy(val, pm[cfg.pathMode & 3], nv); break; }
    case QO_ALERT: { const char* an[] = {"Off", "Flash", "Beep", "Fl+Beep"};
                    strlcpy(name, "NEW ALERT", nn); strlcpy(val, an[cfg.alertNew & 3], nv); break; }
    case QO_SWEEPSPD: strlcpy(name, "SWP SPD", nn);
                    strlcpy(val, cfg.sweepStep <= 6 ? "Slow" : cfg.sweepStep <= 12 ? "Normal" : "Fast", nv); break;
    case QO_CLOCK:  strlcpy(name, "CLOCK", nn);   strlcpy(val, cfg.clock ? "On" : "Off", nv); break;
    case QO_RLAB:   strlcpy(name, "RING LBL", nn);strlcpy(val, cfg.ringLabels ? "On" : "Off", nv); break;
    case QO_PREDICT:strlcpy(name, "PREDICT", nn); strlcpy(val, cfg.predict ? "On" : "Off", nv); break;
    case QO_EMERG:  strlcpy(name, "EMERG SQK", nn); strlcpy(val, cfg.emerg ? "On" : "Off", nv); break;
    case QO_NIGHT:  strlcpy(name, "NIGHT DIM", nn); strlcpy(val, cfg.nightDim ? "On" : "Off", nv); break;
    case QO_DEMO:   strlcpy(name, "DEMO", nn);    strlcpy(val, cfg.demo ? "On" : "Off", nv); break;
    default:        name[0] = val[0] = 0;
  }
}

static void cycleRange() {
  static const float R[] = {5, 10, 25, 50, 100, 150, 250};
  int idx = 0; float best = 1e9;
  for (int i = 0; i < 7; i++) { float d = fabsf(R[i] - cfg.rangeNm); if (d < best) { best = d; idx = i; } }
  cfg.rangeNm = R[(idx + 1) % 7];
}

static void quickOptApply(int opt) {
  switch (opt) {
    case QO_THEME:  cfg.theme = (cfg.theme + 1) % 5; break;
    case QO_COLORS: cfg.colorMode = (cfg.colorMode + 1) % 4; break;
    case QO_BRIGHT: cfg.brightness = (cfg.brightness >= 100) ? 20 : cfg.brightness + 20; break;
    case QO_RANGE:  cycleRange(); break;
    case QO_MAP:    cfg.showMap = !cfg.showMap; break;
    case QO_APTS:   cfg.showAirports = !cfg.showAirports; break;
    case QO_LABELS: cfg.labelMode = (cfg.labelMode + 1) % 3; break;
    case QO_TRAILS: cfg.trails = !cfg.trails; break;
    case QO_SWEEP:  cfg.sweep = !cfg.sweep; break;
    case QO_VECT:   cfg.vectorMin = (cfg.vectorMin == 0) ? 1 : (cfg.vectorMin == 1) ? 2 : (cfg.vectorMin == 2) ? 5 : 0; break;
    case QO_ROT:    cfg.rotDeg = (cfg.rotDeg + 90) % 360; break;
    case QO_COMPASS:cfg.compass = !cfg.compass; break;
    case QO_BLIP:   cfg.blip = (cfg.blip <= 3) ? 5 : (cfg.blip <= 5) ? 7 : 3; break;
    case QO_DEGL:   cfg.degLabels = !cfg.degLabels; break;
    case QO_AZIM:   cfg.azimuth = !cfg.azimuth; break;
    case QO_RINGS:  cfg.rings = (cfg.rings >= 4) ? 2 : cfg.rings + 1; break;
    case QO_PROX:   cfg.proxAlert = !cfg.proxAlert; break;
    case QO_UNITS:  cfg.units = (cfg.units + 1) % 3; break;
    case QO_PATH:   cfg.pathMode = (cfg.pathMode + 1) % 4; break;
    case QO_ALERT:  cfg.alertNew = (cfg.alertNew + 1) % 2; break;
    case QO_SWEEPSPD: cfg.sweepStep = (cfg.sweepStep <= 6) ? 12 : (cfg.sweepStep <= 12) ? 24 : 6; break;
    case QO_CLOCK:  cfg.clock = !cfg.clock; break;
    case QO_RLAB:   cfg.ringLabels = !cfg.ringLabels; break;
    case QO_PREDICT:cfg.predict = !cfg.predict; break;
    case QO_EMERG:  cfg.emerg = !cfg.emerg; break;
    case QO_NIGHT:  cfg.nightDim = !cfg.nightDim; break;
    case QO_DEMO:   cfg.demo = !cfg.demo; break;
  }
  saveConfig();
}

// simple vector icons, drawn with Canvas primitives (ported from eosnow)
static void drawQuickIcon(Canvas& cv, int opt, int cx, int cy) {
  uint16_t a = TH.accent, d = TH.dim;
  switch (opt) {
    case QO_THEME:
      cv.circle(cx, cy, 10, a);
      cv.fillCircle(cx + 3, cy - 2, 3, C_YELLOW);
      cv.fillCircle(cx - 4, cy - 3, 2, C_CYAN);
      cv.fillCircle(cx - 2, cy + 4, 2, C_RED); break;
    case QO_COLORS:
      cv.fillCircle(cx - 8, cy, 4, C_RED);
      cv.fillCircle(cx, cy, 4, C_YELLOW);
      cv.fillCircle(cx + 8, cy, 4, C_CYAN); break;
    case QO_BRIGHT:
      cv.fillCircle(cx, cy, 5, a);
      for (int k = 0; k < 8; k++) { float t = k * 3.14159f / 4;
        cv.line(cx + 8*sinf(t), cy - 8*cosf(t), cx + 12*sinf(t), cy - 12*cosf(t), a); } break;
    case QO_RANGE:
      cv.circle(cx, cy, 4, a); cv.circle(cx, cy, 8, d); cv.circle(cx, cy, 12, d);
      cv.fillCircle(cx, cy, 1, a); break;
    case QO_MAP:
      cv.line(cx-12, cy+6, cx-4, cy-3, a); cv.line(cx-4, cy-3, cx+3, cy+2, a);
      cv.line(cx+3, cy+2, cx+12, cy-6, a);
      cv.line(cx-10, cy+10, cx+1, cy+6, d); cv.line(cx+1, cy+6, cx+11, cy+9, d); break;
    case QO_APTS:
      cv.rect(cx-6, cy-6, 13, 13, a); cv.fillCircle(cx, cy, 2, a); break;
    case QO_LABELS:
      cv.text(cx-11, cy-7, "Aa", a, 2); break;
    case QO_TRAILS:
      cv.fillCircle(cx+6, cy-5, 4, a);
      cv.fillCircle(cx-1, cy+1, 2, d);
      cv.fillCircle(cx-7, cy+7, 1, d); break;
    case QO_SWEEP:
      cv.circle(cx, cy, 11, d);
      cv.line(cx, cy, cx + 8, cy - 8, a);
      cv.line(cx, cy, cx + 10, cy - 3, d); break;
    case QO_VECT:
      cv.fillCircle(cx-7, cy+7, 3, a);
      cv.line(cx-7, cy+7, cx+9, cy-7, a);
      cv.line(cx+9, cy-7, cx+3, cy-7, a);
      cv.line(cx+9, cy-7, cx+9, cy-1, a); break;
    case QO_ROT:
      cv.circle(cx, cy, 9, a);
      cv.fillTri(cx+9, cy-6, cx+15, cy-2, cx+6, cy+1, a); break;
    case QO_COMPASS:
      cv.fillTri(cx, cy-11, cx-4, cy, cx+4, cy, a);
      cv.fillTri(cx, cy+11, cx-4, cy, cx+4, cy, d); break;
    case QO_BLIP:
      cv.fillCircle(cx-8, cy+3, 2, d);
      cv.fillCircle(cx, cy, 3, d);
      cv.fillCircle(cx+8, cy-3, 5, a); break;
    case QO_DEGL:
      cv.text(cx-8, cy-6, "03", a, 1); cv.text(cx-8, cy+1, "0", a, 1);
      cv.circle(cx+6, cy+3, 2, a); break;
    case QO_AZIM:
      cv.line(cx-9, cy-9, cx+9, cy+9, a); cv.line(cx-9, cy+9, cx+9, cy-9, a);
      cv.line(cx, cy-11, cx, cy+11, d); cv.line(cx-11, cy, cx+11, cy, d); break;
    case QO_RINGS:
      cv.circle(cx, cy, 5, a); cv.circle(cx, cy, 10, a); break;
    case QO_PROX:
      cv.fillCircle(cx-8, cy-4, 3, a); cv.fillCircle(cx+8, cy+4, 3, a);
      cv.line(cx-8, cy-4, cx+8, cy+4, C_RED); break;
    case QO_UNITS:
      cv.text(cx-8, cy-4, "nm", a, 2); break;
    case QO_PATH:
      cv.fillCircle(cx+9, cy-7, 3, a);
      cv.line(cx+9, cy-7, cx+1, cy-1, a);
      cv.line(cx+1, cy-1, cx-5, cy+4, d);
      cv.line(cx-5, cy+4, cx-11, cy+9, d); break;
    case QO_ALERT:
      cv.fillCircle(cx, cy, 3, a);
      cv.circle(cx, cy, 8, a); cv.circle(cx, cy, 12, d); break;
    case QO_SWEEPSPD:
      cv.circle(cx, cy, 11, d);
      cv.line(cx, cy, cx + 10, cy - 4, a);
      cv.line(cx, cy, cx + 7, cy - 8, d);
      cv.line(cx, cy, cx + 3, cy - 10, d); break;
    case QO_CLOCK:
      cv.circle(cx, cy, 10, a);
      cv.line(cx, cy, cx, cy - 6, a);
      cv.line(cx, cy, cx + 4, cy + 2, a); break;
    case QO_RLAB:
      cv.circle(cx, cy, 11, d);
      cv.text(cx - 5, cy - 3, "25", a, 1); break;
    case QO_PREDICT:
      cv.fillCircle(cx-8, cy+6, 3, a);
      cv.line(cx-4, cy+2, cx+2, cy-2, d);
      cv.circle(cx+8, cy-6, 3, a); break;
    case QO_EMERG:
      cv.line(cx-10, cy+8, cx+10, cy+8, a);
      cv.line(cx-10, cy+8, cx, cy-9, a);
      cv.line(cx+10, cy+8, cx, cy-9, a);
      cv.line(cx, cy-4, cx, cy+2, C_RED); cv.pixel(cx, cy+5, C_RED); break;
    case QO_NIGHT:
      cv.fillCircle(cx, cy, 9, a);
      cv.fillCircle(cx + 5, cy - 3, 8, C_BLACK); break;
    case QO_DEMO:
      cv.fillTri(cx-6, cy-9, cx-6, cy+9, cx+9, cy, a); break;
  }
}

static void opt_render(Canvas& cv, const Fleet& f) {
  auto X = [&](int v){ return v * cv.w / 360; };
  auto Yv = [&](int v){ return v * cv.h / 360; };
  cv.fillScreen(C_BLACK);
  char t[24]; snprintf(t, sizeof(t), "QUICK SET %d/3", s_page + 1);
  cv.textC(cv.cx(), Yv(26), t, TH.accent, 2);
  cv.textC(cv.cx(), Yv(44), "tap title = next page", TH.dim, 1);
  for (int k = 0; k < 9; k++) {
    int opt = QUICK_PAGE_OPTS[s_page][k];
    int col = k % 3, row = k / 3;
    int bx = X(36 + col * 98), by = Yv(58 + row * 78);
    int bw = X(92), bh = Yv(66);
    cv.fillRect(bx, by, bw, bh, lerp565(TH.ring, C_BLACK, 0.78f));
    cv.rect(bx, by, bw, bh, TH.ring);
    char name[12], val[14];
    quickOptInfo(opt, name, sizeof(name), val, sizeof(val));
    drawQuickIcon(cv, opt, bx + bw/2, by + Yv(18));
    cv.textC(bx + bw/2, by + Yv(38), name, TH.dim, 1);
    cv.textC(bx + bw/2, by + Yv(52), val, C_WHITE, 1);
  }
  // page dots
  for (int p = 0; p < 3; p++)
    cv.fillCircle(cv.cx() + (p - 1) * 14, cv.h - Yv(14), 3, p == s_page ? TH.accent : TH.ring);
}

static void opt_touch(Canvas& cv, const TouchEvent& e) {
  if (e.type == TE_DTAP) { s_page = (s_page + 1) % 3; return; }
  if (e.type != TE_TAP) return;
  int x360 = e.x * 360 / cv.w, y360 = e.y * 360 / cv.h;
  if (y360 < 54) { s_page = (s_page + 1) % 3; return; }   // title = next page
  if (y360 > 296) return;
  int col = x360 < 132 ? 0 : (x360 < 230 ? 1 : 2);
  int row = y360 < 134 ? 0 : (y360 < 212 ? 1 : 2);
  quickOptApply(QUICK_PAGE_OPTS[s_page][row * 3 + col]);
}

const Mode MODE_OPTIONS = { "quickset", "Quick settings", 0, nullptr, opt_render, opt_touch };
void register_mode_options() { registerMode(&MODE_OPTIONS); }
