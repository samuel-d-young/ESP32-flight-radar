// mode_departures.cpp — nearest-traffic board in the original TRAFFIC LIST page
// style (Module 6). Customisable: each row is built from the enabled ADS-B
// fields (cfg.depFields), nearest-first, up to cfg.depRows rows.
#include "mode.h"
#include "config.h"
#include "common.h"
#include "themes.h"
#include "acfields.h"
#include "layout.h"

static void dep_render(Canvas& cv, const Fleet& f) {
  const int CXc = cv.cx();
  auto Y = [&](int y360){ return y360 * cv.h / 360; };
  int tx = leX(cv, LE_DEP), ty = leY(cv, LE_DEP), ts = leSz(LE_DEP);
  const int ROW_H = Y(24) - Y(0), Y0 = ty + 26 + ts * 8;
  cv.fillScreen(C_BLACK);

  cv.textC(CXc, Y(26), "Radar > Departures", TH.dim, 1);
  char hdr[24]; snprintf(hdr, sizeof(hdr), "%s TRAFFIC", cfg.depAirport);
  cv.textC(tx, ty, hdr, leColor(LE_DEP, TH.accent), ts);
  cv.line(CXc - 60, ty + ts * 8 + 3, CXc + 60, ty + ts * 8 + 3, TH.ring);
  char sub[52];
  snprintf(sub, sizeof(sub), "%d within %.0f%s", f.count,
           cfg.rangeNm * UNIT_FACTOR[cfg.units], UNIT_NAME[cfg.units]);
  cv.textC(tx, ty + 8 + ts * 8, sub, TH.dim, 1);

  if (!f.count) { cv.textC(CXc, Y(170), "No traffic", TH.dim, 2); return; }

  // nearest-first order
  int idx[MAX_AC]; int n = f.count < MAX_AC ? f.count : MAX_AC;
  for (int i = 0; i < n; i++) idx[i] = i;
  for (int i = 1; i < n; i++) { int k = idx[i]; float dk = f.ac[k].distNm; int j = i-1;
    while (j >= 0 && f.ac[idx[j]].distNm > dk) { idx[j+1] = idx[j]; j--; } idx[j+1] = k; }

  int maxRows = cfg.depRows;
  int rows = n < maxRows ? n : maxRows;
  for (int r = 0; r < rows; r++) {
    const Aircraft& a = f.ac[idx[r]];
    char line[64] = ""; char lbl[4], val[24];
    for (int fld = 0; fld < AF_COUNT; fld++) {
      if (!(cfg.depFields & (1u << fld))) continue;
      acField(a, fld, lbl, val, sizeof(val));
      if (line[0]) strlcat(line, " ", sizeof(line));
      strlcat(line, val, sizeof(line));
    }
    uint16_t c = (a.emergency && cfg.emerg && ((millis()/400)&1)) ? C_RED
                                                                  : altColor(a.altFt, a.onGround);
    cv.textC(CXc, Y0 + r * ROW_H, line, c, 1);
  }
}

const Mode MODE_DEPARTURES = { "departures", "Departures", 0, nullptr, dep_render, nullptr };
void register_mode_departures() { registerMode(&MODE_DEPARTURES); }
