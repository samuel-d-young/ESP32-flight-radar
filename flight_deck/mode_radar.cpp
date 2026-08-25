// mode_radar.cpp — the PPI flight radar, drawn through the Canvas HAL (Module 1).
// Faithful port of the original flight_radar_eosnow drawRadar() main screen:
// coastline underlay, airport symbols, range rings + compass ticks + ring labels,
// rotating sweep with fading afterglow, altitude-coloured plane shapes with
// heading arrows / trails / labels, home marker, NTP clock, and the traffic
// banner. Pan/zoom and the touch detail/list sub-screens are follow-on parity.
#include "mode.h"
#include "config.h"
#include "common.h"
#include "themes.h"
#include "maptiles.h"
#include "layout.h"
#include "worldmap.h"
#include "airports.h"
#include <time.h>
#include <pgmspace.h>

// Optional baked CARTO/OSM tile map background (generate with tools/gen_mapbg.py).
// Compiles with or without it — enable via cfg.mapTiles once mapbg.h is present.
#if defined(__has_include)
#  if __has_include("mapbg.h")
#    include "mapbg.h"
#    define HAVE_MAPBG 1
#  endif
#endif

// ---- view state (pan/zoom persists between frames; reset on cfg change) ------
static int      VW, VH, CX, CY, MAXR;
static float    viewLat, viewLon, viewRange;
static uint16_t g_rot;
static bool     g_viewInit = false;
static float    v_lat = 1e9, v_lon = 1e9, v_range = 0;   // cfg snapshot
static char     g_selHex[8] = "";                        // tap-selected aircraft

// screen positions of drawn blips this frame (tap-select hit testing)
static int16_t  g_hitX[MAX_AC], g_hitY[MAX_AC];
static char     g_hitHex[MAX_AC][8];
static int      g_hitN = 0;

static void setupView(Canvas& cv) {
  VW = cv.w; VH = cv.h;
  CX = VW / 2;
  CY = (int)(VH * 168.0f / 360.0f);          // slight upward bias leaves banner room
  MAXR = (VW < VH ? VW : VH) / 2 - 20;
  if (!g_viewInit || v_lat != cfg.lat || v_lon != cfg.lon || v_range != cfg.rangeNm) {
    viewLat = cfg.lat; viewLon = cfg.lon; viewRange = cfg.rangeNm;
    v_lat = cfg.lat; v_lon = cfg.lon; v_range = cfg.rangeNm;
    g_viewInit = true;
  }
  g_rot = cfg.rotDeg;
}

// ---- geometry (ported: polarXY / latLonToXY) --------------------------------
static void polarXY(float deg, float r, int& x, int& y) {
  float a = toRad(deg - (float)g_rot);
  x = CX + (int)(r * sinf(a));
  y = CY - (int)(r * cosf(a));
}
static void latLonToXY(float lat, float lon, int& x, int& y) {
  float dxNm = (lon - viewLon) * 60.0f * cosf(toRad(viewLat));
  float dyNm = (lat - viewLat) * 60.0f;
  float rr = toRad((float)g_rot);
  float rx = dxNm * cosf(rr) - dyNm * sinf(rr);
  float ry = dyNm * cosf(rr) + dxNm * sinf(rr);
  float s = MAXR / viewRange;
  x = CX + (int)(rx * s);
  y = CY - (int)(ry * s);
}

// dead-reckon the displayed position along the aircraft's track since its last
// report, so blips glide smoothly between ~20 s fetches instead of jumping.
static void displayPos(const Aircraft& a, float& plat, float& plon) {
  plat = a.lat; plon = a.lon;
  if (!cfg.predict || a.onGround || !a.hasTrack || a.gsKt < 30) return;
  float dtH = (millis() - a.seenMs) / 3600000.0f;   // hours since the fix
  if (dtH < 0) dtH = 0; if (dtH > 0.05f) dtH = 0.05f; // cap ~3 min so stale doesn't fly off
  float distNm = a.gsKt * dtH;
  float t = toRad(a.trackDeg);
  float cosLat = cosf(toRad(a.lat)); if (fabsf(cosLat) < 0.1f) cosLat = 0.1f;
  plat = a.lat + (distNm * cosf(t)) / 60.0f;
  plon = a.lon + (distNm * sinf(t)) / (60.0f * cosLat);
}

// ---- colours (ported: planeColor) -------------------------------------------
static const uint16_t PLANE_COLORS[] = {
  C_GREEN, C_CYAN, C_YELLOW, C_ORANGE, 0xF81F, 0x07F5,
  0x7D7F, 0xFBCF, 0xB7E0, 0xFE60, 0x64BF, C_WHITE
};
static uint16_t planeColor(const Aircraft& a) {
  if (a.emergency && cfg.emerg) return C_RED;
  switch (cfg.colorMode) {
    case 1: { unsigned h = 5381; for (const char* p = a.hex; *p; p++) h = h*33 + (unsigned char)*p;
              return PLANE_COLORS[h % (sizeof(PLANE_COLORS)/sizeof(PLANE_COLORS[0]))]; }
    case 2: return TH.accent;
    case 3: switch (a.sizeClass) {
              case 1: return C_GREEN; case 2: return C_YELLOW; case 3: return C_ORANGE;
              case 4: return rgb(255,70,130); case 5: return C_CYAN; default: return C_WHITE; }
    default: return altColor(a.altFt, a.onGround);
  }
}

// ---- plane silhouette (ported: drawPlaneShape) ------------------------------
static void planeShape(Canvas& cv, int x, int y, float t, int size, uint16_t c) {
  float nx = sinf(t), ny = -cosf(t), rx = -ny, ry = nx;
  float L = size * 2.4f;
  int nX = x + (int)(nx*L),        nY = y + (int)(ny*L);
  int tX = x - (int)(nx*L*0.9f),   tY = y - (int)(ny*L*0.9f);
  cv.fillTri(nX, nY, tX+(int)(rx*2), tY+(int)(ry*2), tX-(int)(rx*2), tY-(int)(ry*2), c);
  cv.fillTri(x+(int)(nx*L*0.30f), y+(int)(ny*L*0.30f),
             x-(int)(nx*L*0.10f)+(int)(rx*L*0.95f), y-(int)(ny*L*0.10f)+(int)(ry*L*0.95f),
             x-(int)(nx*L*0.10f)-(int)(rx*L*0.95f), y-(int)(ny*L*0.10f)-(int)(ry*L*0.95f), c);
  cv.fillTri(x-(int)(nx*L*0.55f), y-(int)(ny*L*0.55f),
             tX+(int)(rx*L*0.42f), tY+(int)(ry*L*0.42f),
             tX-(int)(rx*L*0.42f), tY-(int)(ry*L*0.42f), c);
}

// ---- one aircraft (ported: drawPlane, minus selection/track path) -----------
static void drawPlane(Canvas& cv, const Aircraft& a) {
  float plat, plon; displayPos(a, plat, plon);
  int x, y; latLonToXY(plat, plon, x, y);
  if (x < -30 || x > VW+30 || y < -30 || y > VH+30) return;
  uint16_t c = planeColor(a);
  bool blink = (millis()/400) & 1;

  // movement history: fading line through the fixes + a dot at each fix
  if (cfg.trails && a.trailN) {
    int px = x, py = y;                          // start at the current blip
    for (int k = 0; k < a.trailN; k++) {
      int qx, qy; latLonToXY(a.trailLat[k], a.trailLon[k], qx, qy);
      uint16_t fc = lerp565(c, C_BLACK, 0.30f + 0.60f * k / TRAIL_LEN);
      bool pin = (px>-40 && px<VW+40 && py>-40 && py<VH+40);
      bool qin = (qx>-40 && qx<VW+40 && qy>-40 && qy<VH+40);
      if (pin || qin) cv.line(px, py, qx, qy, fc);   // connecting line
      if (qin)        cv.fillCircle(qx, qy, 1, fc);  // dot at the fix
      px = qx; py = qy;
    }
  }
  if (cfg.vectorMin && a.hasTrack && !a.onGround && a.gsKt > 30) {
    float lenNm = a.gsKt * cfg.vectorMin / 60.0f;
    float lenPx = lenNm * MAXR / viewRange;
    if (lenPx > 3) {
      float t = toRad(a.trackDeg - (float)g_rot);
      cv.line(x, y, x + (int)(lenPx*sinf(t)), y - (int)(lenPx*cosf(t)), lerp565(c, C_BLACK, 0.35f));
    }
  }
  if (cfg.arrows && a.hasTrack) planeShape(cv, x, y, toRad(a.trackDeg - (float)g_rot), cfg.blip, c);
  else                         cv.fillCircle(x, y, cfg.blip - 1, c);
  if (a.emergency && cfg.emerg && blink) cv.circle(x, y, cfg.blip + 6, C_RED);

  if (cfg.labelMode >= 1 && a.flight[0])
    cv.text(x + cfg.blip + 5, y - 3, a.flight, cfg.labelMode == 2 ? c : TH.dim, 1);
  if (cfg.labelMode == 2) {
    char ln[20];
    snprintf(ln, sizeof(ln), "%dkt", a.gsKt);                       cv.text(x+cfg.blip+5, y+6,  ln, TH.dim, 1);
    if (a.onGround) snprintf(ln, sizeof(ln), "GND");
    else            snprintf(ln, sizeof(ln), "FL%03d", a.altFt/100); cv.text(x+cfg.blip+5, y+15, ln, TH.dim, 1);
    if (a.dest[0] && a.dest[0] != '?') { snprintf(ln, sizeof(ln), ">%s", a.dest); cv.text(x+cfg.blip+5, y+24, ln, TH.dim, 1); }
  }
}

// ---- coastline underlay (ported: drawMap) -----------------------------------
static void drawMap(Canvas& cv) {
  float cosLat = cosf(toRad(viewLat)); if (fabsf(cosLat) < 0.2f) cosLat = 0.2f;
  float rr = toRad((float)g_rot), cr = cosf(rr), sr = sinf(rr);
  float s = MAXR / viewRange;
  float dLatDeg = viewRange / 60.0f * 1.7f;
  float dLonDeg = viewRange / (60.0f * cosLat) * 1.7f;
  long latMinL = (long)((viewLat - dLatDeg)*100), latMaxL = (long)((viewLat + dLatDeg)*100);
  long lonMinL = (long)((viewLon - dLonDeg)*100), lonMaxL = (long)((viewLon + dLonDeg)*100);
  uint16_t land = lerp565(TH.accent, C_BLACK, 0.34f);   // bright shoreline
  uint16_t halo = lerp565(TH.accent, C_BLACK, 0.78f);   // soft coastal glow -> relief

  const int16_t* p = WORLD_COAST;
  while (true) {
    int n = (int16_t)pgm_read_word(p++);
    if (n <= 0) break;
    int16_t sLatMin=(int16_t)pgm_read_word(p++), sLatMax=(int16_t)pgm_read_word(p++);
    int16_t sLonMin=(int16_t)pgm_read_word(p++), sLonMax=(int16_t)pgm_read_word(p++);
    if (sLatMax < latMinL || sLatMin > latMaxL || sLonMax < lonMinL || sLonMin > lonMaxL) { p += n*2; continue; }
    int prevX=0, prevY=0; bool prevIn=false;
    for (int i = 0; i < n; i++) {
      int16_t la=(int16_t)pgm_read_word(p++), lo=(int16_t)pgm_read_word(p++);
      bool in = (la>=latMinL && la<=latMaxL && lo>=lonMinL && lo<=lonMaxL);
      if (in) {
        float dx = (lo*0.01f - viewLon)*60.0f*cosLat, dy = (la*0.01f - viewLat)*60.0f;
        float rx = dx*cr - dy*sr, ry = dy*cr + dx*sr;
        int x = CX + (int)(rx*s), y = CY - (int)(ry*s);
        if (prevIn) {
          cv.line(prevX+1, prevY+1, x+1, y+1, halo);   // soft glow gives the land depth
          cv.line(prevX-1, prevY-1, x-1, y-1, halo);
          cv.line(prevX, prevY, x, y, land);           // crisp shoreline on top
        }
        prevX = x; prevY = y;
      }
      prevIn = in;
    }
  }
}

// ---- airport symbols (ported: drawAirports) ---------------------------------
static void drawAirports(Canvas& cv) {
  float cosLat = cosf(toRad(viewLat)); if (fabsf(cosLat) < 0.2f) cosLat = 0.2f;
  float rr = toRad((float)g_rot), cr = cosf(rr), sr = sinf(rr);
  float s = MAXR / viewRange;
  float dLatDeg = viewRange / 60.0f * 1.5f;
  float dLonDeg = viewRange / (60.0f * cosLat) * 1.5f;
  long latMinL = (long)((viewLat - dLatDeg)*100), latMaxL = (long)((viewLat + dLatDeg)*100);
  long lonMinL = (long)((viewLon - dLonDeg)*100), lonMaxL = (long)((viewLon + dLonDeg)*100);
  bool labels = viewRange <= 150;                 // show IATA codes across more zooms
  uint16_t col = lerp565(TH.accent, C_BLACK, 0.45f);

  int lo = 0, hi = N_AIRPORTS;                     // AIRPORT_POS sorted by lat
  while (lo < hi) { int mid=(lo+hi)/2;
    if ((int16_t)pgm_read_word(&AIRPORT_POS[mid*2]) < latMinL) lo = mid+1; else hi = mid; }
  for (int i = lo; i < N_AIRPORTS; i++) {
    int16_t la = (int16_t)pgm_read_word(&AIRPORT_POS[i*2]);
    if (la > latMaxL) break;
    int16_t lon16 = (int16_t)pgm_read_word(&AIRPORT_POS[i*2+1]);
    if (lon16 < lonMinL || lon16 > lonMaxL) continue;
    float dx = (lon16*0.01f - viewLon)*60.0f*cosLat, dy = (la*0.01f - viewLat)*60.0f;
    float rx = dx*cr - dy*sr, ry = dy*cr + dx*sr;
    int x = CX + (int)(rx*s), y = CY - (int)(ry*s);
    if (x < -8 || x >= VW+8 || y < -8 || y >= VH+8) continue;
    cv.line(x-3,y-3,x+3,y-3,col); cv.line(x-3,y+3,x+3,y+3,col);
    cv.line(x-3,y-3,x-3,y+3,col); cv.line(x+3,y-3,x+3,y+3,col);
    cv.pixel(x, y, col);
    if (labels) { char code[4];
      for (int k=0;k<3;k++) code[k]=(char)pgm_read_byte(&AIRPORT_CODE[i*3+k]); code[3]=0;
      cv.text(x+6, y-3, code, col, 1); }
  }
}

// ---- NTP clock (top centre) -------------------------------------------------
static void drawClock(Canvas& cv) {
  if (!cfg.clock || !leOn(LE_RADAR_CLOCK)) return;
  time_t now = time(nullptr);
  if (now < 100000) return;                 // not synced yet
  time_t local = now + (time_t)cfg.utcOffMin * 60;
  struct tm tmv; gmtime_r(&local, &tmv);
  char buf[6]; snprintf(buf, sizeof(buf), "%02d:%02d", tmv.tm_hour, tmv.tm_min);
  cv.textC(leX(cv, LE_RADAR_CLOCK), leY(cv, LE_RADAR_CLOCK), buf, leColor(LE_RADAR_CLOCK, TH.dim), leSz(LE_RADAR_CLOCK));
}

// ---- traffic banner (ported: drawBanner, minus selection) -------------------
static void drawBanner(Canvas& cv, const Fleet& f) {
  if (!leOn(LE_RADAR_BANNER)) return;                // draggable/resizable readout
  int SZ = leSz(LE_RADAR_BANNER), ROWH = 6 + SZ * 7;
  int bx = leX(cv, LE_RADAR_BANNER), by = leY(cv, LE_RADAR_BANNER);
  if (cfg.emerg) for (int i = 0; i < f.count; i++) if (f.ac[i].emergency) {   // emergency override
    const Aircraft& a = f.ac[i]; char ln[40];
    snprintf(ln, sizeof(ln), "! %s SQ%04d", a.flight[0]?a.flight:a.hex, a.squawk);
    cv.textC(bx, by, ln, ((millis()/400)&1)?C_RED:C_WHITE, SZ); return;
  }
  if (!cfg.bannerRows) return;
  if (f.count == 0) {                       // show WHY the scope is empty
    extern char fetchStatus[48];
    cv.textC(bx, by, "No traffic", TH.dim, SZ);
    cv.textC(bx, by + 6 + SZ * 7, fetchStatus, TH.dim, 1);
    return;
  }
  int rows = f.count < cfg.bannerRows ? f.count : cfg.bannerRows;
  for (int i = 0; i < rows; i++) {
    const Aircraft& a = f.ac[i]; char ln[40];
    float d = a.distNm * UNIT_FACTOR[cfg.units];
    snprintf(ln, sizeof(ln), "%s FL%03d %.0f%s %dkt",
             a.flight[0]?a.flight:"----", a.altFt/100, d, UNIT_NAME[cfg.units], a.gsKt);
    cv.textC(bx, by + i*ROWH, ln, leColor(LE_RADAR_BANNER, altColor(a.altFt, a.onGround)), SZ);
  }
}

// ---- the frame (ported: drawRadar main screen) ------------------------------
// ---- drifting clouds (map ambience) -----------------------------------------
// A handful of soft puffs that slowly cross the view and wrap around. Drawn over
// the map but under airports/rings/aircraft so planes stay readable. Positions
// are time-driven (no per-frame state), so it is cheap and smooth.
extern "C" uint32_t esp_random(void);
extern bool demoActive();   // data_adsb.cpp - clouds only show in demo mode

#define CLOUD_N 6
struct Cloud { int16_t y; uint8_t r; float speed; float phase; };
static Cloud s_cloud[CLOUD_N];
static bool  s_cloudInit = false;

static void cloudsInit(int vw, int vh) {
  for (int i = 0; i < CLOUD_N; i++) {
    Cloud& c = s_cloud[i];
    c.r     = 6 + (esp_random() % 8);                       // 6..13 px puff radius
    c.y     = 8 + (esp_random() % (vh > 16 ? vh - 16 : 1)); // anywhere down the screen
    c.speed = 2.0f + (esp_random() % 60) / 10.0f;          // 2.0..8.0 px/s, all same way
    c.phase = esp_random() % (vw + 60);
  }
  s_cloudInit = true;
}

static void puff(Canvas& cv, int cx, int cy, int r, uint16_t col) {
  cv.fillCircle(cx,          cy,          r,          col);
  cv.fillCircle(cx - r,      cy + r/3,    (r*2)/3,    col);
  cv.fillCircle(cx + r,      cy + r/4,    (r*3)/4,    col);
  cv.fillCircle(cx - r/2,    cy - r/2,    (r*2)/3,    col);
  cv.fillCircle(cx + r/2,    cy - r/3,    (r*2)/3,    col);
}

static void drawClouds(Canvas& cv) {
  if (!cfg.showClouds || !demoActive()) return;   // clouds are a demo-mode effect
  if (!s_cloudInit) cloudsInit(cv.w, cv.h);
  const uint16_t body = rgb(88, 96, 112);    // dim blue-grey
  const uint16_t hi   = rgb(140, 150, 170);  // soft highlight
  float tsec = millis() / 1000.0f;
  for (int i = 0; i < CLOUD_N; i++) {
    Cloud& c = s_cloud[i];
    int   M   = c.r * 3;                      // off-screen margin for clean wrap
    float span = cv.w + 2 * M;
    float x = c.phase + c.speed * tsec;
    x = fmodf(x, span); if (x < 0) x += span;
    int cx = (int)x - M, cy = c.y;
    if (cx < -M || cx > cv.w + M) continue;
    puff(cv, cx, cy, c.r, body);             // body
    puff(cv, cx - c.r/3, cy - c.r/3, c.r/2, hi);  // lit top
  }
}

static void radar_render(Canvas& cv, const Fleet& f) {
  setupView(cv);
  // tile background is baked for the home view; while panned/zoomed use vectors
  bool homeView = (viewLat == cfg.lat && viewLon == cfg.lon && viewRange == cfg.rangeNm);
  const uint16_t* bg = nullptr;
  if (cfg.mapTiles && homeView) {
    bg = mapBgLive();                    // live-fetched CARTO/OSM tiles (PNGdec)
#ifdef HAVE_MAPBG
    if (!bg) bg = MAP_BG;                // fall back to a baked mapbg.h if present
#endif
  }
  if (bg) cv.blit(bg); else cv.fillScreen(C_BLACK);
  if (cfg.showMap && !bg) drawMap(cv);   // vector coastline (tiles already have it)
  if (cfg.radarWx && homeView) {                          // RainViewer rain overlay
    const uint16_t* wx = nullptr;
    int nfr = wxFrameCount();
    if (cfg.radarWxLoop && nfr > 1) {                     // animated loop on the radar
      const uint32_t STEP = cfg.wxSpeedMs, HOLD = STEP * 3;
      uint32_t cyc = (nfr - 1) * STEP + HOLD;
      uint32_t t = millis() % cyc;
      int fi = (t < (uint32_t)(nfr - 1) * STEP) ? (int)(t / STEP) : nfr - 1;
      wx = wxFrame(fi);
    }
    static const uint8_t WX_A[] = { 255, 190, 128 };   // solid / 75% / 50%
    cv.blitOver(wx ? wx : wxBgLive(), WX_A[cfg.wxOpacity]);
  }
  drawClouds(cv);                       // drifting cloud ambience (over map, under planes)
  if (cfg.showAirports)             drawAirports(cv);

  // rings + 30-deg compass ticks
  for (int k = 1; k <= cfg.rings; k++) cv.circle(CX, CY, MAXR*k/cfg.rings, TH.ring);
  for (int d = 0; d < 360; d += 30) {
    int x1,y1,x2,y2; polarXY(d, MAXR-5, x1, y1); polarXY(d, MAXR, x2, y2);
    cv.line(x1, y1, x2, y2, TH.ring);
  }
  if (cfg.azimuth) { uint16_t az = lerp565(TH.ring, C_BLACK, 0.45f);
    for (int d = 0; d < 360; d += 45) { int x1,y1,x2,y2; polarXY(d,14,x1,y1); polarXY(d,MAXR-2,x2,y2); cv.line(x1,y1,x2,y2,az); } }
  if (cfg.degLabels) {
    for (int d = 0; d < 360; d += 30) { char t[5]; snprintf(t,sizeof(t),"%03d",d);
      int x,y; polarXY(d, MAXR-12, x, y); cv.textC(x, y-3, t, TH.dim, 1); }
  } else if (cfg.compass) {
    int x,y;
    polarXY(0,   MAXR-14, x, y); cv.textC(x, y-7, "N", TH.accent, 2);
    polarXY(180, MAXR-14, x, y); cv.textC(x, y-7, "S", TH.dim, 2);
    polarXY(90,  MAXR-14, x, y); cv.textC(x, y-7, "E", TH.dim, 2);
    polarXY(270, MAXR-14, x, y); cv.textC(x, y-7, "W", TH.dim, 2);
  }
  if (cfg.ringLabels) {
    float ff = UNIT_FACTOR[cfg.units];
    for (int k = 1; k <= cfg.rings; k++) { char t[12];
      float rr = viewRange * k / (float)cfg.rings * ff;
      snprintf(t, sizeof(t), rr < 10 ? "%.1f%s" : "%.0f%s", rr, UNIT_NAME[cfg.units]);
      int rx, ry; polarXY(135, MAXR*k/(float)cfg.rings, rx, ry); cv.text(rx+2, ry, t, TH.dim, 1); }
  }

  // sweep with fading afterglow (time-based, frame-rate independent)
  if (cfg.sweep) {
    float degPerSec = cfg.sweepStep * 3.0f;
    float ang = fmodf(millis() * degPerSec / 1000.0f, 360.0f);
    if (cfg.sweepTrail) for (int k = 30; k >= 1; k--) {
      float a2 = toRad(ang - k*1.6f);
      cv.line(CX, CY, CX + (int)(MAXR*sinf(a2)), CY - (int)(MAXR*cosf(a2)), lerp565(TH.sweep, C_BLACK, k/30.0f));
    }
    float rad = toRad(ang);
    cv.line(CX, CY, CX + (int)(MAXR*sinf(rad)), CY - (int)(MAXR*cosf(rad)), TH.accent);
  }

  // home marker
  { int hx, hy; latLonToXY(cfg.lat, cfg.lon, hx, hy);
    if (hx>-10 && hx<VW+10 && hy>-10 && hy<VH+10) { cv.fillCircle(hx,hy,3,TH.accent); cv.circle(hx,hy,6,TH.dim); } }

  // aircraft (nearest last so it sits on top); record blip positions for taps
  g_hitN = 0;
  bool selSeen = false;
  for (int i = f.count - 1; i >= 0; i--) {
    const Aircraft& a = f.ac[i];
    if (a.altFt < cfg.altMin || a.altFt > cfg.altMax) continue;
    drawPlane(cv, a);
    float plat, plon; displayPos(a, plat, plon);
    int x, y; latLonToXY(plat, plon, x, y);
    if (x >= 0 && x < VW && y >= 0 && y < VH && g_hitN < MAX_AC) {
      g_hitX[g_hitN] = x; g_hitY[g_hitN] = y;
      strlcpy(g_hitHex[g_hitN], a.hex, 8); g_hitN++;
    }
    if (g_selHex[0] && !strcmp(a.hex, g_selHex)) {          // selection ring
      selSeen = true;
      cv.circle(x, y, cfg.blip + 4, C_WHITE);
      cv.circle(x, y, cfg.blip + 5, C_WHITE);
    }
  }
  if (g_selHex[0] && !selSeen && f.count) g_selHex[0] = 0;  // left coverage

  // selected-aircraft readout (top of scope)
  if (g_selHex[0]) for (int i = 0; i < f.count; i++) {
    const Aircraft& a = f.ac[i];
    if (strcmp(a.hex, g_selHex)) continue;
    char ln[48];
    cv.textC(CX, 40, a.flight[0] ? a.flight : a.hex, C_WHITE, 2);
    float d = a.distNm * UNIT_FACTOR[cfg.units];
    snprintf(ln, sizeof(ln), "FL%03d %dkt %.0f%s %s%s", a.altFt/100, a.gsKt,
             d, UNIT_NAME[cfg.units], (a.dest[0] && a.dest[0] != '?') ? ">" : "",
             (a.dest[0] && a.dest[0] != '?') ? a.dest : "");
    cv.textC(CX, 58, ln, TH.dim, 1);
    break;
  }

  // proximity conflict alert: pairs < 3 nm horizontally and < 1000 ft vertically
  if (cfg.proxAlert && ((millis()/350)&1)) {
    for (int i = 0; i < f.count; i++) {
      if (f.ac[i].onGround || f.ac[i].gsKt < 50) continue;
      for (int j = i+1; j < f.count; j++) {
        if (f.ac[j].onGround || f.ac[j].gsKt < 50) continue;
        if (abs(f.ac[i].altFt - f.ac[j].altFt) > 1000) continue;
        float dLat = (f.ac[i].lat - f.ac[j].lat) * 60.0f;
        float dLon = (f.ac[i].lon - f.ac[j].lon) * 60.0f * cosf(toRad(f.ac[i].lat));
        if (dLat*dLat + dLon*dLon > 9.0f) continue;         // > 3 nm apart
        int x1,y1,x2,y2;
        latLonToXY(f.ac[i].lat, f.ac[i].lon, x1, y1);
        latLonToXY(f.ac[j].lat, f.ac[j].lon, x2, y2);
        cv.line(x1,y1,x2,y2,C_RED);
        cv.circle(x1,y1,cfg.blip+8,C_RED); cv.circle(x2,y2,cfg.blip+8,C_RED);
        cv.textC(CX, 64, "PROX", C_RED, 2);
      }
    }
  }

  // new-contact alert: bright rim pulse for ~1.2 s when the aircraft count rises
  static int s_lastCount = 0; static uint32_t s_newMs = 0;
  if (f.count > s_lastCount) s_newMs = millis();
  s_lastCount = f.count;
  if ((cfg.alertNew & 1) && s_newMs && millis() - s_newMs < 1200 && ((millis()/150)&1)) {
    cv.circle(CX, CY, MAXR,   C_WHITE);
    cv.circle(CX, CY, MAXR-1, TH.accent);
  }

  if (leOn(LE_RADAR_COUNT)) { char c[16]; snprintf(c, sizeof(c), "%d ac", f.count);
    cv.textC(leX(cv, LE_RADAR_COUNT), leY(cv, LE_RADAR_COUNT), c, leColor(LE_RADAR_COUNT, TH.dim), leSz(LE_RADAR_COUNT)); }
  if (leOn(LE_RADAR_RANGE)) { char c[16]; snprintf(c, sizeof(c), "%.0f%s", cfg.rangeNm * UNIT_FACTOR[cfg.units], UNIT_NAME[cfg.units]);
    cv.textC(leX(cv, LE_RADAR_RANGE), leY(cv, LE_RADAR_RANGE), c, leColor(LE_RADAR_RANGE, TH.dim), leSz(LE_RADAR_RANGE)); }
  if (leOn(LE_RADAR_DATE)) { time_t nt = time(nullptr);
    if (nt > 100000) { time_t lc = nt + (time_t)cfg.utcOffMin * 60; struct tm t; gmtime_r(&lc, &t);
      char c[12]; snprintf(c, sizeof(c), "%02d/%02d", t.tm_mday, t.tm_mon + 1);
      cv.textC(leX(cv, LE_RADAR_DATE), leY(cv, LE_RADAR_DATE), c, leColor(LE_RADAR_DATE, TH.dim), leSz(LE_RADAR_DATE)); } }

  drawClock(cv);
  drawBanner(cv, f);
}

// ---- touch: pan / zoom / select (ported from the original sketch) -----------
static void clampZoom() {
  if (viewRange < 2) viewRange = 2;
  if (viewRange > cfg.rangeNm) viewRange = cfg.rangeNm;
}
static void panView(int ddxPx, int ddyPx) {
  float s = viewRange / (float)MAXR;                    // nm per pixel
  float rxNm = -ddxPx * s;                              // drag right = map follows finger
  float ryNm =  ddyPx * s;
  float rr = toRad((float)g_rot);                       // undo screen rotation
  float dxNm = rxNm * cosf(rr) + ryNm * sinf(rr);
  float dyNm = ryNm * cosf(rr) - rxNm * sinf(rr);
  viewLat += dyNm / 60.0f;
  viewLon += dxNm / (60.0f * cosf(toRad(viewLat)));
  // keep the view within the fetched data area
  float dLat = (viewLat - cfg.lat) * 60.0f;
  float dLon = (viewLon - cfg.lon) * 60.0f * cosf(toRad(cfg.lat));
  float d = sqrtf(dLat*dLat + dLon*dLon);
  if (d > cfg.rangeNm) {
    float t = cfg.rangeNm / d;
    viewLat = cfg.lat + (viewLat - cfg.lat) * t;
    viewLon = cfg.lon + (viewLon - cfg.lon) * t;
  }
}
static void selectAt(int tx, int ty) {
  int bestI = -1; long bestD = 28L * 28L;
  for (int i = 0; i < g_hitN; i++) {
    long d = (long)(g_hitX[i]-tx)*(g_hitX[i]-tx) + (long)(g_hitY[i]-ty)*(g_hitY[i]-ty);
    if (d < bestD) { bestD = d; bestI = i; }
  }
  if (bestI >= 0) strlcpy(g_selHex, g_hitHex[bestI], sizeof(g_selHex));
  else            g_selHex[0] = 0;                      // tap empty sky = deselect
}

static void radar_init(Canvas& cv) { setupView(cv); }
static void radar_touch(Canvas& cv, const TouchEvent& e) {
  switch (e.type) {
    case TE_TAP: selectAt(e.x, e.y); break;   // zoom = double-tap then slide
    case TE_DTAP:                                        // double-tap: recentre
      viewLat = cfg.lat; viewLon = cfg.lon; viewRange = cfg.rangeNm; break;
    case TE_DRAG: panView(e.dx, e.dy); break;
    case TE_ZOOM: viewRange *= (1.0f + e.dy * 0.006f); clampZoom(); break;
    case TE_HOLD: cfg.theme = (cfg.theme + 1) % 5; saveConfig(); break;
    default: break;
  }
}

const Mode MODE_RADAR = { "radar", "Flight radar", 1, radar_init, radar_render, radar_touch };
void register_mode_radar() { registerMode(&MODE_RADAR); }