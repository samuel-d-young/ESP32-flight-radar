// maptiles.cpp — on-device raster map background. Downloads CARTO/OSM tiles,
// decodes them with PNGdec, and reprojects into a 360x360 RGB565 image that
// matches the radar's own projection (home centred, MAXR px = range).
#include "maptiles.h"
#include "config.h"
#include <WiFi.h>
#include <math.h>
#include <new>

// PNGdec is a hard requirement (flight_deck.ino includes it too, which makes
// the Arduino builder link the library). If this include fails, install
// "PNGdec" by Larry Bank via the Library Manager.
#include <PNGdec.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#define HAVE_PNGDEC 1

#ifdef HAVE_PNGDEC

// Radar geometry, set from the live canvas in mapBegin(). These were once
// compile-time constants baked for the 360x360 ST77916, which meant every
// buffer here was 360x360 no matter what panel was attached -- Canvas::blit()
// then copied w*h*2 bytes out of a 360*360*2 allocation at the wrong stride.
static int S_W = 360, S_H = 360, CX = 180, CY = 168, MAXR = 160;
#define S_N ((size_t)S_W * (size_t)S_H)          // pixels in one full-size buffer
static const double DPI = 3.14159265358979323846;

static uint16_t*      g_bg = nullptr;
static volatile bool  g_ready = false;
static PNG*           s_pngm = nullptr;   // decoder state (~50 KB) — kept in PSRAM,
                                          // not internal RAM (TLS needs that heap)

// weather (RainViewer precip) layer — several past frames for the loop
static const int      WX_FRAMES = 6;                // ~1 h of history at 10-min spacing
static uint16_t*      g_wxF[WX_FRAMES] = {};        // frame buffers (PSRAM, oldest..latest)
static int            g_wxAlloc = 0;                // buffers actually allocated
static volatile int   g_wxN = 0;                    // frames baked & ready
static volatile bool  g_wxReady = false;
static char           g_wxStat[40] = "waiting for WiFi";   // human-readable fetch state
static uint16_t*      g_wxMap = nullptr;            // ground map baked at the weather scope
static volatile bool  g_wxMapReady = false;
static uint16_t*      g_wxScratch = nullptr;        // bake target — frames publish via memcpy
                                                    // so the animation never sees a half-baked frame
static bool           g_wxSkipBlack = false;   // weather: leave no-rain (black) transparent
static uint16_t*      g_dst = nullptr;         // current decode destination
static int            g_cyc = 168, g_maxr = 160;   // decode geometry (radar vs weather scope)

// current bake parameters (used by the decode callback)
static int    g_zoom, g_tx0px, g_ty0px;
static double g_lat0, g_lon0, g_cl, g_scale;

// cache of what's currently baked, to know when to refetch
static float   c_lat = 1e9, c_lon = 1e9, c_range = 0;
static uint8_t c_style = 255; static bool c_tiles = false;

static int g_tpx = 256;             // tile pixel size (512 for hi-res RainViewer tiles)

static void gpx(double lon, double lat, int z, double& x, double& y) {
  double n = (double)(1 << z);
  x = (lon + 180.0) / 360.0 * n * 256.0;          // tile-index space (always 256)
  double la = lat * DPI / 180.0;
  y = (1.0 - asinh(tan(la)) / DPI) / 2.0 * n * 256.0;
}
static double latFromGy(double gy, int z) {
  double n = (double)(1 << z);
  double t = DPI * (1.0 - 2.0 * (gy / ((double)g_tpx * n)));
  return atan(sinh(t)) * 180.0 / DPI;
}

// PNGdec gives us one decoded line; reproject it into the destination image.
// When the tile is coarser than the screen (weather at zoom<=7), each source
// pixel is drawn as a filled block instead of a single scattered pixel, so the
// upscaled layer is solid rather than gappy scan lines.
static int drawCB(PNGDRAW* d) {                   // int return: newer PNGdec API (1 = keep going)
  static uint16_t line[512];
  s_pngm->getLineAsRGB565(d, line, PNG_RGB565_LITTLE_ENDIAN, 0x00000000);   // transparent -> black
  double lat  = latFromGy((double)g_ty0px + d->y + 0.5, g_zoom);
  double latN = latFromGy((double)g_ty0px + d->y + 1.5, g_zoom);        // next source line
  int dyp  = g_cyc - (int)lround((lat  - g_lat0) * 60.0 * g_scale);
  int dyp2 = g_cyc - (int)lround((latN - g_lat0) * 60.0 * g_scale);
  if (dyp2 <= dyp) dyp2 = dyp + 1;                // at least one dest row
  if (g_wxSkipBlack && dyp2 - dyp < 2) dyp2 = dyp + 2;   // rain: min 2px blob so
  if (dyp2 - dyp > 16) dyp2 = dyp + 16;           // sanity clamp    isolated echoes read
  if (dyp >= S_H || dyp2 <= 0) return 1;
  double lonPerPx = 360.0 / ((double)g_tpx * (double)(1 << g_zoom));
  int xspan = (int)ceil(lonPerPx * 60.0 * g_cl * g_scale);
  if (xspan < 1) xspan = 1;
  if (g_wxSkipBlack && xspan < 2) xspan = 2;      // rain: min 2px wide
  if (xspan > 16) xspan = 16;
  int wpx = d->iWidth; if (wpx > 512) wpx = 512;
  for (int x = 0; x < wpx; x++) {
    uint16_t c = line[x];
    if (g_wxSkipBlack) {
      // PNGdec blends the tiles' alpha toward black, so feathered rain edges
      // come out near-black instead of transparent — over a ground map those
      // draw as dark smudges. Treat anything dim as "no rain".
      int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
      if (r < 6 && g < 12 && b < 6) continue;
    }
    double lon  = (double)(g_tx0px + x + 0.5) * lonPerPx - 180.0;
    double dxNm = (lon - g_lon0) * 60.0 * g_cl;
    int dxp = CX + (int)lround(dxNm * g_scale);
    if (dxp + xspan <= 0 || dxp >= S_W) continue;
    for (int yy = dyp; yy < dyp2; yy++) {
      if ((unsigned)yy >= (unsigned)S_H) continue;
      uint16_t* row = g_dst + yy * S_W;
      for (int xx = dxp; xx < dxp + xspan; xx++)
        if ((unsigned)xx < (unsigned)S_W) row[xx] = c;
    }
  }
  return 1;
}

static bool fetchPng(const char* url, uint8_t** outBuf, int* outLen) {
  WiFiClient plain; WiFiClientSecure tls;
  WiFiClient* cli;
  if (!strncmp(url, "https:", 6)) { tls.setInsecure(); cli = &tls; }
  else cli = &plain;                              // http:// — no TLS (RainViewer)
  HTTPClient http; http.setTimeout(9000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  if (!http.begin(*cli, url)) return false;
  http.addHeader("User-Agent", "flight_deck/1.0 (personal)");
  int code = http.GET();
  if (code != 200) { Serial.printf("[map] HTTP %d\n", code); http.end(); return false; }
  int len = http.getSize();                       // may be -1 for chunked responses
  WiFiClient* st = http.getStreamPtr();
  size_t cap = (len > 0) ? (size_t)len : 16384;
  uint8_t* buf = (uint8_t*) malloc(cap);
  if (!buf) { http.end(); return false; }
  size_t got = 0; uint32_t t0 = millis();
  while ((len < 0 || got < (size_t)len) && millis() - t0 < 9000) {
    size_t avail = st->available();
    if (avail) {
      if (got + avail > cap) { cap = got + avail + 8192; uint8_t* nb = (uint8_t*) realloc(buf, cap);
                               if (!nb) { free(buf); http.end(); return false; } buf = nb; }
      int r = st->read(buf + got, avail); if (r > 0) { got += r; t0 = millis(); }
    } else if (!http.connected()) break;
    else delay(2);
  }
  http.end();
  if (got < 100) { free(buf); return false; }     // too small to be a tile
  // a truncated download decodes into coloured noise rows that get baked into
  // the map/rain layers as "stripes" — reject anything short of content-length
  if (len > 0 && got != (size_t)len) {
    Serial.printf("[map] truncated tile %u/%d\n", (unsigned)got, len);
    free(buf); return false;
  }
  // sanity: must at least start like a PNG
  if (buf[0] != 0x89 || buf[1] != 'P' || buf[2] != 'N' || buf[3] != 'G') { free(buf); return false; }
  *outBuf = buf; *outLen = (int)got; return true;
}

// bake a CARTO/OSM base map into `dst` for any scope geometry (radar or the
// weather PPI). cyc/maxr = scope centre-y and radius, range in nm.
static int bakeBase(uint16_t* dst, int cyc, int maxr, double range,
                    double lat, double lon) {
  g_lat0 = lat; g_lon0 = lon;
  g_cl = cos(lat * DPI / 180.0); if (fabs(g_cl) < 0.2) g_cl = 0.2;
  g_scale = (double)maxr / range;

  float span_deg = (float)((S_W * (range / maxr)) / (60.0 * g_cl));
  // style 3 "Simple dark" = RainViewer-like: land/water only, low zoom, no
  // labels. Other styles get +2 for road/label detail.
  int zBonus = (cfg.mapStyle == 3) ? 0 : 2;
  int z = (int)ceilf(log2f(S_W * 360.0f / (256.0f * span_deg))) + zBonus;
  if (z < 3) z = 3; if (z > 18) z = 18;

  // view bbox from the device inverse projection at the 4 corners
  double lonMin = 1e9, lonMax = -1e9, latMin = 1e9, latMax = -1e9;
  int cx[2] = {0, S_W}, cy[2] = {0, S_H};
  for (int i = 0; i < 2; i++) for (int j = 0; j < 2; j++) {
    double dxNm = (cx[i] - CX) / g_scale, dyNm = (cyc - cy[j]) / g_scale;
    double plon = lon + dxNm / (60.0 * g_cl), plat = lat + dyNm / 60.0;
    if (plon < lonMin) lonMin = plon; if (plon > lonMax) lonMax = plon;
    if (plat < latMin) latMin = plat; if (plat > latMax) latMax = plat;
  }
  // pick the highest zoom whose tile count stays manageable
  int tx0, ty0, tx1, ty1, ntiles;
  for (;;) {
    g_zoom = z;
    double ax, ay, bx, by;
    gpx(lonMin, latMax, z, ax, ay);       // top-left
    gpx(lonMax, latMin, z, bx, by);       // bottom-right
    tx0 = (int)floor(ax / 256); ty0 = (int)floor(ay / 256);
    tx1 = (int)floor(bx / 256); ty1 = (int)floor(by / 256);
    ntiles = (tx1 - tx0 + 1) * (ty1 - ty0 + 1);
    if ((ntiles <= 80 && ntiles >= 1) || z <= 3) break;
    z--;                                   // too many tiles at this zoom — step back
  }
  Serial.printf("[map] fetch style=%d zoom=%d tiles=%d\n", cfg.mapStyle, z, ntiles);
  if (ntiles > 80 || ntiles < 1) { Serial.println("[map] tile count out of range"); return 0; }

  // CARTO offers @2x retina tiles (512px) — double the terrain detail for the
  // same tile count. OSM has no @2x endpoint, so that style stays at 256px.
  // CARTO works over plain http (verified) — no TLS = much faster tile bakes
  const char* tmpl = (cfg.mapStyle == 3) ? "http://basemaps.cartocdn.com/dark_nolabels/%d/%d/%d@2x.png"
                   : (cfg.mapStyle == 2) ? "https://tile.openstreetmap.org/%d/%d/%d.png"
                   : (cfg.mapStyle == 1) ? "http://basemaps.cartocdn.com/light_all/%d/%d/%d@2x.png"
                                         : "http://basemaps.cartocdn.com/dark_all/%d/%d/%d@2x.png";
  g_dst = dst; g_cyc = cyc; g_maxr = maxr; g_wxSkipBlack = false;
  g_tpx = (cfg.mapStyle == 2) ? 256 : 512;
  for (size_t i = 0; i < S_N; i++) dst[i] = 0;           // clear to black

  int ok = 0;
  for (int tx = tx0; tx <= tx1; tx++)
    for (int ty = ty0; ty <= ty1; ty++) {
      char url[128]; snprintf(url, sizeof(url), tmpl, z, tx, ty);
      for (int attempt = 0; attempt < 2; attempt++) {          // one retry per tile
        uint8_t* buf; int n;
        if (!fetchPng(url, &buf, &n)) continue;
        g_tx0px = tx * g_tpx; g_ty0px = ty * g_tpx;
        int rc = s_pngm->openRAM(buf, n, drawCB);
        if (rc == PNG_SUCCESS) { s_pngm->decode(nullptr, 0); s_pngm->close(); ok++; free(buf); break; }
        Serial.printf("[map] png open rc=%d\n", rc);
        free(buf);
      }
    }
  Serial.printf("[map] done: %d/%d tiles drawn\n", ok, ntiles);
  return ok;
}

// ---- persist the base map to flash so it survives reboots and shows offline
// (in demo / no-wifi). Stored with the view it was baked for; only reused when
// that still matches, so a location change won't display a stale map.
static const char* MAP_CACHE = "/mapbg.bin";
struct MapHdr { uint32_t magic; float lat, lon, range; uint8_t style; uint16_t w, h; };
static const uint32_t MAP_MAGIC = 0x4D415032u;   // 'MAP2' (bumped: hdr now carries w/h)

static void mapSaveCache() {
  if (!g_bg) return;
  File f = LittleFS.open(MAP_CACHE, "w"); if (!f) return;
  MapHdr h { MAP_MAGIC, cfg.lat, cfg.lon, cfg.rangeNm, cfg.mapStyle,
             (uint16_t)S_W, (uint16_t)S_H };
  f.write((const uint8_t*)&h, sizeof(h));
  f.write((const uint8_t*)g_bg, S_N * 2);
  f.close();
  Serial.println("[map] base map cached to flash");
}

static void mapLoadCache() {
  if (!g_bg) return;
  File f = LittleFS.open(MAP_CACHE, "r"); if (!f) return;
  MapHdr h;
  size_t want = sizeof(h) + S_N * 2;
  if (f.size() == want && f.read((uint8_t*)&h, sizeof(h)) == (int)sizeof(h) &&
      h.magic == MAP_MAGIC &&
      fabsf(h.lat - cfg.lat) < 0.02f && fabsf(h.lon - cfg.lon) < 0.02f &&
      fabsf(h.range - cfg.rangeNm) < 0.5f && h.style == cfg.mapStyle &&
      h.w == (uint16_t)S_W && h.h == (uint16_t)S_H) {
    if (f.read((uint8_t*)g_bg, S_N * 2) == (int)(S_N * 2)) {
      g_ready = true;                 // show immediately, even with no wifi
      Serial.println("[map] loaded cached base map (offline-ready)");
    }
  }
  f.close();
}

static void mapFetch() {
  bakeBase(g_bg, CY, MAXR, cfg.rangeNm, cfg.lat, cfg.lon);
  g_ready = true;
  mapSaveCache();          // keep a copy for offline / next boot
}

// ---- RainViewer precipitation (weather mode) ----
// Fills paths[] with the last `want` past-frame paths (oldest..latest); returns count.
static int wxLatest(char* host, size_t hn, char paths[][48], int want) {
  WiFiClient cli;                                  // plain HTTP: no TLS needed
  HTTPClient http; http.setTimeout(9000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  if (!http.begin(cli, "http://api.rainviewer.com/public/weather-maps.json")) {
    strlcpy(g_wxStat, "api begin fail", sizeof(g_wxStat)); return 0;
  }
  int code = http.GET();
  if (code != 200) {
    snprintf(g_wxStat, sizeof(g_wxStat), "api HTTP %d", code);
    http.end(); return 0;
  }
  String body = http.getString();                  // small (~1 KB); robust vs stream quirks
  http.end();
  DynamicJsonDocument doc(16384);
  DeserializationError e = deserializeJson(doc, body);
  if (e) {
    Serial.printf("[wx] json err %s\n", e.c_str());
    snprintf(g_wxStat, sizeof(g_wxStat), "api json err");
    return 0;
  }
  const char* h = doc["host"] | "https://tilecache.rainviewer.com";
  // use plain http for the tile cache too (faster, no TLS heap)
  if (!strncmp(h, "https://", 8)) { strlcpy(host, "http://", hn); strlcat(host, h + 8, hn); }
  else strlcpy(host, h, hn);
  JsonArray past = doc["radar"]["past"].as<JsonArray>();
  int total = past.size(); if (total <= 0) return 0;
  int n = (total < want) ? total : want;
  int i = 0, skip = total - n;
  for (JsonObject fr : past) {
    if (skip-- > 0) continue;
    const char* p = fr["path"] | (const char*)nullptr;
    if (p && i < n) strlcpy(paths[i++], p, 48);
  }
  return i;
}

static void wxFetch() {
  // geometry: weather scope by default; radar scope when overlaying the radar
  bool radarScope = !strcmp(cfg.modeId, "radar");
  const int WCY   = radarScope ? CY   : S_H / 2;    // radar: CY/MAXR; weather: cv.cy / rMax-4
  const int WMAXR = radarScope ? MAXR : (S_W < S_H ? S_W : S_H) / 2 - 4;
  int want = cfg.wxLoop ? g_wxAlloc : 1;            // loop off -> just the latest frame
  if (radarScope) want = cfg.radarWxLoop ? g_wxAlloc : 1;   // radar overlay: loop optional
  if (want < 1) { strlcpy(g_wxStat, "no PSRAM buffers", sizeof(g_wxStat)); return; }
  char host[64]; static char paths[WX_FRAMES][48];
  int nf = wxLatest(host, sizeof(host), paths, want);
  if (nf < 1) { Serial.println("[wx] no frame"); strlcpy(g_wxStat, "API fetch failed", sizeof(g_wxStat)); return; }

  // cache: if the newest frame + geometry + style are unchanged, skip the
  // re-bake (the API refreshes every ~10 min; be kind to the free tile server)
  static char lastKey[128] = "";
  char key[128];
  // weather scope may have its own centre (portal: custom weather location)
  double lat = radarScope ? cfg.lat : wxCtrLat();
  double lon = radarScope ? cfg.lon : wxCtrLon();
  snprintf(key, sizeof(key), "%s|%d|%.1f|%.1f|%d%d%d|%.4f,%.4f", paths[nf-1], nf,
           radarScope ? cfg.rangeNm : (float)cfg.wxRangeKm,
           radarScope ? 1.0f : 0.0f, cfg.wxColor, cfg.wxSmooth, cfg.wxSnow,
           (float)lat, (float)lon);
  if (g_wxReady && !strcmp(lastKey, key)) return;
  strlcpy(lastKey, key, sizeof(lastKey));

  double range = radarScope ? cfg.rangeNm           // radar overlay: match the scope
                            : cfg.wxRangeKm / 1.852; // weather mode: km -> nm
  if (range < 1) range = 1;
  g_lat0 = lat; g_lon0 = lon;
  g_cl = cos(lat * DPI / 180.0); if (fabs(g_cl) < 0.2) g_cl = 0.2;
  g_scale = (double)WMAXR / range;
  // 256px tiles: RainViewer serves RGBA PNGs and PNGdec's line buffer maxes out
  // at 320px for 32-bit images — 512px tiles overflow it and decode as garbage
  // ("stripes"/single line). 256px decodes cleanly.
  g_cyc = WCY; g_maxr = WMAXR; g_wxSkipBlack = true; g_tpx = 256;

  float span_deg = (float)((S_W * (range / WMAXR)) / (60.0 * g_cl));
  int z = (int)ceilf(log2f(S_W * 360.0f / (256.0f * span_deg)));
  if (z < 3) z = 3; if (z > 7) z = 7; g_zoom = z;    // RainViewer max zoom is 7 (api docs)

  double lonMin = 1e9, lonMax = -1e9, latMin = 1e9, latMax = -1e9; int cxa[2] = {0, S_W}, cya[2] = {0, S_H};
  for (int i = 0; i < 2; i++) for (int j = 0; j < 2; j++) {
    double dxNm = (cxa[i] - CX) / g_scale, dyNm = (WCY - cya[j]) / g_scale;
    double plon = lon + dxNm / (60.0 * g_cl), plat = lat + dyNm / 60.0;
    if (plon < lonMin) lonMin = plon; if (plon > lonMax) lonMax = plon;
    if (plat < latMin) latMin = plat; if (plat > latMax) latMax = plat;
  }
  double ax, ay, bx, by; gpx(lonMin, latMax, z, ax, ay); gpx(lonMax, latMin, z, bx, by);
  int tx0 = (int)floor(ax/256), ty0 = (int)floor(ay/256), tx1 = (int)floor(bx/256), ty1 = (int)floor(by/256);
  int ntiles = (tx1 - tx0 + 1) * (ty1 - ty0 + 1);
  if (ntiles > 64 || ntiles < 1) {
    snprintf(g_wxStat, sizeof(g_wxStat), "tile count %d?", ntiles);
    return;
  }

  // bake each past frame (oldest..latest) into its own buffer; publish each
  // frame as soon as it's done so the scope shows rain within seconds instead
  // of waiting out the whole loop download (~6 frames x TLS per tile)
  int okTotal = 0;
  for (int f = 0; f < nf; f++) {
    g_dst = g_wxScratch ? g_wxScratch : g_wxF[f];   // bake off-screen when possible
    for (size_t i = 0; i < S_N; i++) g_dst[i] = 0;   // clear (transparent = no rain)
    int ok = 0;
    for (int tx = tx0; tx <= tx1; tx++) for (int ty = ty0; ty <= ty1; ty++) {
      snprintf(g_wxStat, sizeof(g_wxStat), "frame %d/%d tile %d/%d", f + 1, nf, ok + 1, ntiles);
      char url[160]; snprintf(url, sizeof(url), "%s%s/256/%d/%d/%d/%d/%d_%d.png", host, paths[f], z, tx, ty,
                              cfg.wxColor, cfg.wxSmooth ? 1 : 0, cfg.wxSnow ? 1 : 0);
      for (int attempt = 0; attempt < 2; attempt++) {          // one retry per tile
        uint8_t* buf; int n;
        if (!fetchPng(url, &buf, &n)) { snprintf(g_wxStat, sizeof(g_wxStat), "tile dl failed z%d", z); continue; }
        g_tx0px = tx * 256; g_ty0px = ty * 256;
        int rc = s_pngm->openRAM(buf, n, drawCB);
        if (rc == PNG_SUCCESS) { s_pngm->decode(nullptr, 0); s_pngm->close(); ok++; free(buf); break; }
        Serial.printf("[wx] png rc=%d\n", rc);
        snprintf(g_wxStat, sizeof(g_wxStat), "png err %d", rc);
        free(buf);
      }
    }
    Serial.printf("[wx] frame %d/%d: %d/%d tiles (%s)\n", f + 1, nf, ok, ntiles, paths[f]);
    okTotal += ok;
    // publish only COMPLETE frames (a missing tile would flash a hole in the
    // loop); incomplete frames keep whatever was shown before
    if (ok == ntiles) {
      if (g_wxScratch && g_dst == g_wxScratch)      // atomic publish (fast copy)
        memcpy(g_wxF[f], g_wxScratch, S_N * 2);
      if (f == g_wxN) g_wxN = f + 1;   // grow the loop contiguously only
      if (g_wxN) g_wxReady = true;
    }
  }
  if (okTotal) snprintf(g_wxStat, sizeof(g_wxStat), "ok %d frames z%d", g_wxN, z);
}

static void mapTask(void*) {
  vTaskDelay(pdMS_TO_TICKS(10000));   // let the first ADS-B fetch win the boot rush
  for (;;) {
    bool changed = (c_lat != cfg.lat || c_lon != cfg.lon || c_range != cfg.rangeNm ||
                    c_style != cfg.mapStyle || c_tiles != cfg.mapTiles);
    if (cfg.mapTiles && WiFi.status() == WL_CONNECTED && (changed || !g_ready)) {
      c_lat = cfg.lat; c_lon = cfg.lon; c_range = cfg.rangeNm; c_style = cfg.mapStyle; c_tiles = cfg.mapTiles;
      g_ready = false;
      mapFetch();
    }
    // RainViewer precip: weather mode, or the radar with the rain overlay on
    // (refresh check ~2 min; wxFetch itself skips unchanged frames)
    static uint32_t lastWx = 0; static float wxr = -1; static bool wxl = true;
    static char wxMode[12] = ""; static uint8_t wxStyle = 255;
    static float wxLat = 1e9, wxLon = 1e9;
    uint8_t style = (cfg.wxColor << 3) | (cfg.wxSmooth ? 4 : 0) | (cfg.wxSnow ? 2 : 0)
                  | (cfg.radarWxLoop ? 1 : 0);
    bool radarWx = !strcmp(cfg.modeId, "radar") && cfg.radarWx;
    bool wantWx  = !strcmp(cfg.modeId, "weather") || radarWx;
    float effRange = radarWx ? cfg.rangeNm : (float)cfg.wxRangeKm;   // scope range in use
    float effLat = radarWx ? cfg.lat : wxCtrLat();     // weather scope may be custom
    float effLon = radarWx ? cfg.lon : wxCtrLon();
    if (g_wxAlloc && WiFi.status() == WL_CONNECTED && wantWx &&
        (millis() - lastWx > 120000 || !g_wxReady || wxr != effRange ||
         wxl != cfg.wxLoop || strcmp(wxMode, cfg.modeId) || wxStyle != style ||
         wxLat != effLat || wxLon != effLon)) {
      lastWx = millis();
      if (wxr != effRange || strcmp(wxMode, cfg.modeId) ||
          wxLat != effLat || wxLon != effLon) { g_wxN = 0; g_wxReady = false; }  // stale view
      wxr = effRange; wxl = cfg.wxLoop; wxStyle = style;
      wxLat = effLat; wxLon = effLon;
      strlcpy(wxMode, cfg.modeId, sizeof(wxMode));
      wxFetch();
    }
    // ground map under the weather PPI (RainViewer-site look) — bake at the
    // weather scope geometry whenever home/range/style change
    static float mLat = 1e9, mLon = 1e9; static uint16_t mKm = 0; static uint8_t mSty = 255;
    if (g_wxMap && WiFi.status() == WL_CONNECTED && !strcmp(cfg.modeId, "weather") &&
        (mLat != wxCtrLat() || mLon != wxCtrLon() || mKm != cfg.wxRangeKm || mSty != cfg.mapStyle)) {
      mLat = wxCtrLat(); mLon = wxCtrLon(); mKm = cfg.wxRangeKm; mSty = cfg.mapStyle;
      double rangeNm = cfg.wxRangeKm / 1.852; if (rangeNm < 1) rangeNm = 1;
      uint16_t* tgt = g_wxScratch ? g_wxScratch : g_wxMap;   // bake off-screen
      if (bakeBase(tgt, 180, 176, rangeNm, wxCtrLat(), wxCtrLon()) > 0) {
        if (tgt != g_wxMap) memcpy(g_wxMap, tgt, S_N * 2);
        g_wxMapReady = true;
      }
    }
    vTaskDelay(pdMS_TO_TICKS(2000));
  }
}

int mapW() { return S_W; }
int mapH() { return S_H; }

void mapBegin(int cw, int ch) {
  if (cw > 0 && ch > 0) { S_W = cw; S_H = ch; }
  radarViewGeom(S_W, S_H, CX, CY, MAXR);   // same formula mode_radar.cpp uses
  g_cyc = CY; g_maxr = MAXR;
  Serial.printf("[map] geometry %dx%d cx=%d cy=%d maxr=%d (%u KB per buffer)\r\n",
                S_W, S_H, CX, CY, MAXR, (unsigned)(S_N * 2 / 1024));
  void* pm = ps_malloc(sizeof(PNG));               // decoder state in PSRAM
  if (pm) s_pngm = new (pm) PNG();
  if (!s_pngm) { Serial.println("[map] PNG alloc failed"); return; }
  Serial.printf("[map] PNG decoder %u bytes in PSRAM, free heap %uk\n",
                (unsigned)sizeof(PNG), (unsigned)(ESP.getFreeHeap()/1024));
  g_bg = (uint16_t*) ps_malloc(S_N * 2);
  if (!g_bg) { Serial.println("[map] PSRAM alloc failed"); return; }
  for (size_t i = 0; i < S_N; i++) g_bg[i] = 0;
  mapLoadCache();          // restore a saved base map so it shows offline
  // RainViewer precip frames (~253 KB each in PSRAM); allocate as many as fit
  for (int f = 0; f < WX_FRAMES; f++) {
    g_wxF[f] = (uint16_t*) ps_malloc(S_N * 2);
    if (!g_wxF[f]) break;
    for (size_t i = 0; i < S_N; i++) g_wxF[f][i] = 0;
    g_wxAlloc = f + 1;
  }
  Serial.printf("[wx] %d frame buffers allocated\n", g_wxAlloc);
  if (!g_wxAlloc) strlcpy(g_wxStat, "no PSRAM buffers", sizeof(g_wxStat));
  g_wxMap = (uint16_t*) ps_malloc(S_N * 2);   // weather-scope ground map
  if (g_wxMap) for (size_t i = 0; i < S_N; i++) g_wxMap[i] = 0;
  g_wxScratch = (uint16_t*) ps_malloc(S_N * 2);   // off-screen bake buffer
  Serial.println("[map] tile engine ready (PNGdec found). Enable 'Tile map background' in the portal.");
  xTaskCreatePinnedToCore(mapTask, "maptiles", 12288, nullptr, 1, nullptr, 0);
}
const uint16_t* mapBgLive() { return (g_ready && cfg.mapTiles && g_bg) ? g_bg : nullptr; }
const uint16_t* wxBgLive()  { int n = g_wxN; return (g_wxReady && n > 0) ? g_wxF[n - 1] : nullptr; }
int             wxFrameCount() { return g_wxReady ? g_wxN : 0; }
const uint16_t* wxFrame(int i) { int n = g_wxN; return (g_wxReady && i >= 0 && i < n) ? g_wxF[i] : nullptr; }
const char*     wxStatus()     { return g_wxStat; }
const uint16_t* wxMapLive()    { return (g_wxMapReady && g_wxMap) ? g_wxMap : nullptr; }

#else   // ---- PNGdec not installed: no-op stubs ----
void            mapBegin(int, int) { Serial.println("[map] PNGdec library NOT installed -> tile map disabled. Install 'PNGdec' in Library Manager."); }
int             mapW()       { return 360; }
int             mapH()       { return 360; }
const uint16_t* mapBgLive()  { return nullptr; }
const uint16_t* wxBgLive()   { return nullptr; }
int             wxFrameCount() { return 0; }
const uint16_t* wxFrame(int)   { return nullptr; }
const char*     wxStatus()     { return "PNGdec not installed"; }
const uint16_t* wxMapLive()    { return nullptr; }
#endif
