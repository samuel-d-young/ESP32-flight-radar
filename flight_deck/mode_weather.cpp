// mode_weather.cpp — precipitation PPI (Module 2). Same PPI grammar as the flight
// radar. Imagery: RainViewer weather-maps API (past 2 h, 10-min frames), fetched
// and reprojected in maptiles.cpp; this mode animates the frames on the scope.
#include "mode.h"
#include "config.h"
#include "common.h"
#include "themes.h"
#include "layout.h"
#include "maptiles.h"
#include "data_weather.h"
#include <time.h>

// little vector weather icon for a WMO code: sun / clouds / rain / storm / snow / fog
static void drawWxIcon(Canvas& cv, int code, int x, int y, int r) {
  uint16_t sun = C_YELLOW, cld = 0x7BEF, rn = rgb(80, 200, 255);
  bool rain  = (code >= 51 && code <= 67) || (code >= 80 && code <= 82);
  bool storm = code >= 95;
  bool snow  = (code >= 71 && code <= 77) || code == 85 || code == 86;
  bool fog   = (code == 45 || code == 48);
  if (code == 0) {                                        // clear: sun with rays
    cv.fillCircle(x, y, r * 2 / 3, sun);
    for (int k = 0; k < 8; k++) { float t = k * 3.14159f / 4;
      cv.line(x + (int)((r*2/3 + 2) * sinf(t)), y - (int)((r*2/3 + 2) * cosf(t)),
              x + (int)(r * sinf(t)),            y - (int)(r * cosf(t)), sun); }
    return;
  }
  if (fog) { for (int i = 0; i < 3; i++) cv.line(x - r, y - 4 + i * 4, x + r, y - 4 + i * 4, cld); return; }
  if (code <= 2) cv.fillCircle(x - r / 2, y - r / 3, r / 2, sun);   // sun peeking out
  cv.fillCircle(x - r / 3, y, r / 2, cld);                          // the cloud
  cv.fillCircle(x + r / 4, y - r / 6, r / 2 + 1, cld);
  cv.fillRect(x - r / 3, y - 1, r * 2 / 3 + 3, r / 2 + 1, cld);
  if (rain)  for (int i = -1; i <= 1; i++) cv.line(x + i * 5, y + r/2 + 2, x + i * 5 - 2, y + r/2 + 6, rn);
  if (snow)  for (int i = -1; i <= 1; i++) { cv.pixel(x + i * 5, y + r/2 + 3, C_WHITE);
                                             cv.pixel(x + i * 5 - 1, y + r/2 + 5, C_WHITE);
                                             cv.pixel(x + i * 5 + 1, y + r/2 + 5, C_WHITE); }
  if (storm) { cv.fillTri(x + 1, y + r/2, x + 5, y + r/2, x - 2, y + r/2 + 8, sun);
               cv.fillTri(x + 3, y + r/2 + 4, x + 6, y + r/2 + 4, x, y + r/2 + 11, sun); }
}

// short weekday name for local today + n days
static const char* dayName(int n) {
  static const char* wd[] = {"SUN","MON","TUE","WED","THU","FRI","SAT"};
  time_t t = time(nullptr);
  if (t < 100000) return n == 1 ? "TMRW" : "+2d";
  t += (time_t)cfg.utcOffMin * 60 + (time_t)n * 86400;
  struct tm tmv; gmtime_r(&t, &tmv);
  return wd[tmv.tm_wday];
}

static void wx_render(Canvas& cv, const Fleet& f) {
  // animation: step through past frames, hold the latest a little longer
  const uint16_t* wx = nullptr;
  int nfr = wxFrameCount(), fi = nfr - 1;
  if (cfg.wxLoop && nfr > 1) {
    const uint32_t STEP = cfg.wxSpeedMs, HOLD = STEP * 3;   // portal-configurable speed
    uint32_t cyc = (nfr - 1) * STEP + HOLD;
    uint32_t t = millis() % cyc;
    fi = (t < (uint32_t)(nfr - 1) * STEP) ? (int)(t / STEP) : nfr - 1;
  }
  wx = wxFrame(fi);
  if (!wx) wx = wxBgLive();                     // fallback: latest frame
  // RainViewer-site look: ground map underneath, precip overlaid transparently
  const uint16_t* ground = cfg.mapTiles ? wxMapLive() : nullptr;
  static const uint8_t WX_A[] = { 255, 190, 128 };   // solid / 75% / 50%
  if (ground) { cv.blit(ground, mapW(), mapH()); cv.blitOver(wx, mapW(), mapH(), WX_A[cfg.wxOpacity]); }
  else if (wx) cv.blit(wx, mapW(), mapH());
  else cv.fillScreen(C_BLACK);
  const int cx = cv.cx(), cy = cv.cy(), maxR = cv.rMax() - 4;
  for (int i = 1; i <= 3; i++) cv.circle(cx, cy, maxR*i/3, TH.ring);
  cv.fillCircle(cx, cy, 2, C_WHITE);

  // status banner (position + visibility from the layout editor; also gated by
  // the portal's "Weather warnings" checkbox). Untick "WX banner" in the
  // layout editor's element list to remove the strip entirely.
  if (cfg.wxWarn && leOn(LE_WX_BANNER)) { int wy = leY(cv, LE_WX_BANNER);
    if (nfr) {                                   // radar live: quiet label, no bar
      cv.textC(cv.cx(), wy + 3, "RainViewer", leColor(LE_WX_BANNER, TH.dim), leSz(LE_WX_BANNER));
    } else {                                     // fetching / error: highlighted strip
      cv.fillRect(0, wy, cv.w, 14, rgb(40,40,0));
      char ban[52]; snprintf(ban, sizeof(ban), "WX  %s", wxStatus());
      cv.text(3, wy + 3, ban, leColor(LE_WX_BANNER, C_YELLOW), leSz(LE_WX_BANNER));
    } }

  // ---- Open-Meteo conditions + forecast (each its own layout element) ----
  const WxData& wd = wxData();
  if (!wd.valid && leOn(LE_WX_TEMP))
    cv.textC(leX(cv, LE_WX_TEMP), leY(cv, LE_WX_TEMP), "weather loading...", TH.dim, 1);
  if (wd.valid) {
    char t[40];
    auto lh = [&](int sz){ return sz * 8 + 2 + cfg.lineGap; };   // stacked line height
    if (leOn(LE_WX_TEMP)) {
      int sz = leSz(LE_WX_TEMP), x = leX(cv, LE_WX_TEMP), y = leY(cv, LE_WX_TEMP);
      drawWxIcon(cv, wd.code, x, y - 14 - sz * 4, 8 + sz * 2);   // condition icon above
      snprintf(t, sizeof(t), "%.0fC", wd.tempC);
      cv.textC(x, y, t, leColor(LE_WX_TEMP, C_WHITE), sz + 1);
      cv.textC(x, y + lh(sz + 1), wxCodeName(wd.code), TH.dim, sz);
    }
    if (leOn(LE_WX_FEEL)) { snprintf(t, sizeof(t), "feels %.0fC", wd.feelsC);
      cv.textC(leX(cv, LE_WX_FEEL), leY(cv, LE_WX_FEEL), t, leColor(LE_WX_FEEL, TH.dim), leSz(LE_WX_FEEL)); }
    if (leOn(LE_WX_HUM))  { snprintf(t, sizeof(t), "RH %d%%", wd.hum);
      cv.textC(leX(cv, LE_WX_HUM), leY(cv, LE_WX_HUM), t, leColor(LE_WX_HUM, C_WHITE), leSz(LE_WX_HUM)); }
    if (leOn(LE_WX_WIND)) {
      static const char* cp[] = {"N","NE","E","SE","S","SW","W","NW"};
      snprintf(t, sizeof(t), "%.0fkt %s", wd.windKmh * 0.539957f, cp[((wd.windDeg + 22) / 45) & 7]);
      cv.textC(leX(cv, LE_WX_WIND), leY(cv, LE_WX_WIND), t, leColor(LE_WX_WIND, C_WHITE), leSz(LE_WX_WIND)); }
    if (leOn(LE_WX_PRES)) { snprintf(t, sizeof(t), "%.0f hPa", wd.pressHpa);
      cv.textC(leX(cv, LE_WX_PRES), leY(cv, LE_WX_PRES), t, leColor(LE_WX_PRES, TH.dim), leSz(LE_WX_PRES)); }
    // hourly strip: temp (and rain% when >0) at +3/+6/+9/+12 h
    if (leOn(LE_WX_HOURS)) {
      int szh = leSz(LE_WX_HOURS);
      int hx = leX(cv, LE_WX_HOURS), hy = leY(cv, LE_WX_HOURS);
      int colw = (30 + szh * 12) * cv.w / 360;             // column pitch scales with size
      for (int k = 0; k < 4; k++) {
        int x = hx + (k - 1) * colw - colw / 2;
        snprintf(t, sizeof(t), "%02d:00", wd.hrs[k].hour);
        cv.textC(x, hy, t, leColor(LE_WX_HOURS, TH.dim), szh);
        snprintf(t, sizeof(t), "%.0fC", wd.hrs[k].tempC);
        cv.textC(x, hy + lh(szh), t, C_WHITE, szh);
        if (wd.hrs[k].rainPct > 0) {
          snprintf(t, sizeof(t), "%d%%", wd.hrs[k].rainPct);
          cv.textC(x, hy + 2 * lh(szh), t, rgb(80,200,255), szh);
        }
      }
    }
    if (leOn(LE_WX_SUN) && wd.sunrise[0]) {
      snprintf(t, sizeof(t), "^ %s  v %s", wd.sunrise, wd.sunset);
      cv.textC(leX(cv, LE_WX_SUN), leY(cv, LE_WX_SUN), t, leColor(LE_WX_SUN, C_YELLOW), leSz(LE_WX_SUN));
    }
    if (leOn(LE_WX_UV)) {
      snprintf(t, sizeof(t), "UV %.0f", wd.uvMax);
      cv.textC(leX(cv, LE_WX_UV), leY(cv, LE_WX_UV), t,
               leColor(LE_WX_UV, wd.uvMax >= 8 ? C_RED : wd.uvMax >= 3 ? C_ORANGE : TH.dim), leSz(LE_WX_UV));
    }
    for (int di = 1; di <= 2; di++) {
      int le = (di == 1) ? LE_WX_TMRW : LE_WX_D3;
      if (!leOn(le)) continue;
      const WxDay& dy = wd.day[di];
      int szd = leSz(le), x = leX(cv, le), y = leY(cv, le);
      drawWxIcon(cv, dy.code, x, y - 12 - szd * 3, 6 + szd * 2);  // day's forecast icon
      cv.textC(x, y, dayName(di), leColor(le, TH.accent), szd);
      snprintf(t, sizeof(t), "%.0f/%.0fC", dy.tminC, dy.tmaxC);
      cv.textC(x, y + lh(szd), t, C_WHITE, szd);
      snprintf(t, sizeof(t), "rain %d%%", dy.rainPct);
      cv.textC(x, y + 2 * lh(szd), t, TH.dim, szd);
    }
  }

  // RainViewer options/readout at the BOTTOM of the scope (draggable via layout editor)
  if (cfg.wxObs && leOn(LE_WX_OBS)) {
    char km[48];
    if (cfg.wxLoop && nfr > 1) snprintf(km, sizeof(km), "RainViewer  %d km  loop %d/%d", cfg.wxRangeKm, fi + 1, nfr);
    else                       snprintf(km, sizeof(km), "RainViewer  %d km  %s", cfg.wxRangeKm, cfg.wxLoop ? "loop" : "live");
    cv.textC(leX(cv, LE_WX_OBS), leY(cv, LE_WX_OBS), km, leColor(LE_WX_OBS, TH.dim), leSz(LE_WX_OBS));
  }
}

const Mode MODE_WEATHER = { "weather", "Weather radar", 1, nullptr, wx_render, nullptr };
void register_mode_weather() { registerMode(&MODE_WEATHER); }
                                                                                                                                                                                                