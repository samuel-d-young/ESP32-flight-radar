// mode_zulu.cpp — Zulu clock hero + METAR strip (Module 5). Time from NTP
// (configTime is set in the .ino). METAR fetch/decode is a follow-on TODO.
#include "mode.h"
#include "config.h"
#include "common.h"
#include "themes.h"
#include "layout.h"
#include <time.h>

static void zulu_render(Canvas& cv, const Fleet& f) {
  cv.fillScreen(C_BLACK);
  cv.textC(cv.cx(), 26 * cv.h / 360, "Radar > Clock", TH.dim, 1);
  time_t now = time(nullptr);
  struct tm utc;  gmtime_r(&now, &utc);
  char z[16]; snprintf(z, sizeof(z), "%02d:%02d:%02dZ", utc.tm_hour, utc.tm_min, utc.tm_sec);
  int zx = leX(cv, LE_ZULU_TIME), zy = leY(cv, LE_ZULU_TIME), zs = leSz(LE_ZULU_TIME);
  cv.textC(zx, zy, z, leColor(LE_ZULU_TIME, TH.accent), zs);

  if (cfg.showLocal) {
    time_t loc = now + (time_t)cfg.utcOffMin * 60;
    struct tm lt; gmtime_r(&loc, &lt);
    char l[16]; snprintf(l, sizeof(l), "%02d:%02d local", lt.tm_hour, lt.tm_min);
    cv.textC(zx, zy + 12 + zs * 8, l, TH.dim, 2);
  }
  if (leOn(LE_ZULU_DATE)) {
    time_t d = now + (time_t)cfg.utcOffMin * 60; struct tm dt; gmtime_r(&d, &dt);
    char ds[16]; snprintf(ds, sizeof(ds), "%02d/%02d/%02d", dt.tm_mday, dt.tm_mon + 1, (dt.tm_year + 1900) % 100);
    cv.textC(leX(cv, LE_ZULU_DATE), leY(cv, LE_ZULU_DATE), ds, leColor(LE_ZULU_DATE, TH.dim), leSz(LE_ZULU_DATE));
  }
  // METAR strip placeholder
  const char* icao = cfg.metarIcao[0] ? cfg.metarIcao : "auto";
  char strip[32]; snprintf(strip, sizeof(strip), "%s  METAR --", icao);
  cv.textC(leX(cv, LE_ZULU_METAR), leY(cv, LE_ZULU_METAR), strip, leColor(LE_ZULU_METAR, C_DGREY), leSz(LE_ZULU_METAR));
}

const Mode MODE_ZULU = { "zulu", "Zulu clock / METAR", 0, nullptr, zulu_render, nullptr };
void register_mode_zulu() { registerMode(&MODE_ZULU); }
