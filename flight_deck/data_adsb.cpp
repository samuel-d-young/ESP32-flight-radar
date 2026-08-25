// data_adsb.cpp — REAL hub data source, ported from flight_radar_eosnow.ino
// (fetchReadsb lines 780-853, openskyAuth 861-896, fetchOpenSky 898-989).
// Sources: 0 adsb.lol, 1 adsb.fi, 2 airplanes.live, 3 OpenSky (cfg.source).
// Needs the ArduinoJson library (same as the original sketch).
#include "data_adsb.h"
#include "build_config.h"
#include "config.h"
#include "common.h"
#include "airports.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

char fetchStatus[48] = "no fetch yet";

// demo is active if forced in config, chosen at the no-wifi portal this boot
// (g_forceDemo), or auto-on-offline via cfg.demoOnNoWifi.
bool g_forceDemo = false;
bool demoActive() {
  return cfg.demo || g_forceDemo ||
         (cfg.demoOnNoWifi && WiFi.status() != WL_CONNECTED);
}
int  lastHttpCode = 0;

// big JSON parse buffer in PSRAM when available (matches original's BIG_JSON_DOC)
static DynamicJsonDocument* bigDoc() {
  static DynamicJsonDocument doc(ESP.getPsramSize() ? 262144 : 32768);
  doc.clear();
  return &doc;
}

static void buildUrl(char* url, size_t n) {
  int r = (int)ceilf(cfg.rangeNm); if (r > 250) r = 250;
  switch (cfg.source) {
    case 1:  snprintf(url, n, "https://opendata.adsb.fi/api/v2/lat/%.4f/lon/%.4f/dist/%d", cfg.lat, cfg.lon, r); break;
    case 2:  snprintf(url, n, "https://api.airplanes.live/v2/point/%.4f/%.4f/%d", cfg.lat, cfg.lon, r); break;
    default: snprintf(url, n, "https://api.adsb.lol/v2/point/%.4f/%.4f/%d", cfg.lat, cfg.lon, r); break;
  }
}

static bool isEmergency(int squawk) {
  return squawk == 7500 || squawk == 7600 || squawk == 7700;
}

// nearest-first so the multicast cap (WIRE_MAX_AC) keeps the closest traffic
static void sortByDist(Aircraft* a, int n) {
  for (int i = 1; i < n; i++) {
    Aircraft key = a[i]; int j = i - 1;
    while (j >= 0 && a[j].distNm > key.distNm) { a[j+1] = a[j]; j--; }
    a[j+1] = key;
  }
}

// ---------------- readsb-style JSON (adsb.lol / adsb.fi / airplanes.live) ----
static int fetchReadsb(Aircraft* out, int cap) {
  WiFiClientSecure client; client.setInsecure();
  HTTPClient http; char url[192];
  buildUrl(url, sizeof(url));
  if (!http.begin(client, url)) { strcpy(fetchStatus, "begin fail"); return -1; }
  http.useHTTP10(true);                       // chunked TE corrupts stream parse
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(8000);
  lastHttpCode = http.GET();
  if (lastHttpCode != 200) {
    snprintf(fetchStatus, sizeof(fetchStatus), "HTTP %d", lastHttpCode);
    http.end(); return -1;
  }

  StaticJsonDocument<384> filter;
  JsonObject fa = filter["ac"].createNestedObject();
  fa["flight"]=true; fa["hex"]=true; fa["t"]=true; fa["lat"]=true; fa["lon"]=true;
  fa["alt_baro"]=true; fa["gs"]=true; fa["track"]=true; fa["squawk"]=true; fa["category"]=true;

  DynamicJsonDocument& doc = *bigDoc();
  DeserializationError err = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (err) { snprintf(fetchStatus, sizeof(fetchStatus), "parse: %s", err.c_str()); return -1; }

  int n = 0;
  for (JsonObject a : doc["ac"].as<JsonArray>()) {
    if (n >= cap) break;
    if (!a.containsKey("lat") || !a.containsKey("lon")) continue;
    Aircraft cur = {};
    strlcpy(cur.flight, a["flight"] | "", sizeof(cur.flight));
    for (int i = strlen(cur.flight)-1; i >= 0 && cur.flight[i]==' '; i--) cur.flight[i]=0;
    strlcpy(cur.hex,  a["hex"] | "", sizeof(cur.hex));
    strlcpy(cur.type, a["t"]   | "", sizeof(cur.type));
    cur.lat = a["lat"]; cur.lon = a["lon"];
    cur.distNm     = haversineNm(cfg.lat, cfg.lon, cur.lat, cur.lon);
    cur.bearingDeg = calcBearing(cfg.lat, cfg.lon, cur.lat, cur.lon);
    if (cur.distNm > cfg.rangeNm) continue;
    if (a["alt_baro"].is<const char*>()) { cur.onGround = true; cur.altFt = 0; }
    else cur.altFt = a["alt_baro"] | 0;
    if (!cur.onGround && (cur.altFt < cfg.altMin || cur.altFt > cfg.altMax)) continue;
    cur.gsKt = (int)((a["gs"] | 0.0f) + 0.5f);
    cur.hasTrack = a.containsKey("track");
    cur.trackDeg = a["track"] | 0.0f;
    cur.squawk = atoi(a["squawk"] | "0");
    cur.emergency = isEmergency(cur.squawk);
    const char* cat = a["category"] | "";
    if (cat[0]=='A') switch (cat[1]) {
      case '1': cur.sizeClass=1; break; case '2': cur.sizeClass=2; break;
      case '3': case '4': cur.sizeClass=3; break;
      case '5': cur.sizeClass=4; break; case '7': cur.sizeClass=5; break;
    }
    cur.seenMs = millis();
    cur.blendAlpha = 1.0f;
    out[n++] = cur;
  }
  snprintf(fetchStatus, sizeof(fetchStatus), "OK %d aircraft", n);
  return n;
}

// ---------------- OpenSky ----------------
static String osToken; static unsigned long osTokenExpiry = 0;

static bool openskyAuth() {
  if (!cfg.osId[0]) return false;                       // anonymous
  if (osToken.length() && millis() < osTokenExpiry) return true;
  WiFiClientSecure client; client.setInsecure();
  HTTPClient http;
  if (!http.begin(client, "https://auth.opensky-network.org/auth/realms/opensky-network/protocol/openid-connect/token")) return false;
  http.useHTTP10(true);
  http.setTimeout(8000);
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");
  String body = String("grant_type=client_credentials&client_id=") + cfg.osId + "&client_secret=" + cfg.osSecret;
  int code = http.POST(body);
  if (code != 200) { http.end(); osToken = ""; return false; }
  DynamicJsonDocument doc(12288);                       // token is a ~2KB JWT
  StaticJsonDocument<128> filter;
  filter["access_token"]=true; filter["expires_in"]=true;
  DeserializationError err = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (err) { osToken = ""; return false; }
  osToken = doc["access_token"] | "";
  long expSec = doc["expires_in"] | 1800;
  osTokenExpiry = millis() + (unsigned long)max(60L, expSec - 120) * 1000UL;
  return osToken.length() > 0;
}

static unsigned long osBackoffUntil = 0;   // rest period after a 429

static int fetchOpenSky(Aircraft* out, int cap) {
  if (millis() < osBackoffUntil) return -1;               // quota cooldown — don't hammer
  bool haveToken = openskyAuth();
  float dLat = cfg.rangeNm / 60.0f;
  float cl = cosf(toRad(cfg.lat)); if (fabsf(cl) < 0.1f) cl = 0.1f;
  float dLon = cfg.rangeNm / (60.0f * cl);
  char url[224];
  snprintf(url, sizeof(url),
    "https://opensky-network.org/api/states/all?lamin=%.4f&lomin=%.4f&lamax=%.4f&lomax=%.4f&extended=1",
    cfg.lat - dLat, cfg.lon - dLon, cfg.lat + dLat, cfg.lon + dLon);
  WiFiClientSecure client; client.setInsecure();
  HTTPClient http;
  if (!http.begin(client, url)) { strcpy(fetchStatus, "begin fail"); return -1; }
  http.useHTTP10(true);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(20000);
  if (haveToken) http.addHeader("Authorization", "Bearer " + osToken);
  lastHttpCode = http.GET();
  if (lastHttpCode == 401 || lastHttpCode == 403) { snprintf(fetchStatus,sizeof(fetchStatus),"auth rejected %d",lastHttpCode); osToken=""; http.end(); return -1; }
  if (lastHttpCode == 429) {
    strcpy(fetchStatus, haveToken ? "429 quota (authed)" : "429 quota: add creds");
    osBackoffUntil = millis() + 10UL * 60000UL;           // rest 10 min before retrying
    http.end(); return -1;
  }
  if (lastHttpCode != 200) { snprintf(fetchStatus,sizeof(fetchStatus),"HTTP %d",lastHttpCode); http.end(); return -1; }

  DynamicJsonDocument& doc = *bigDoc();
  DeserializationError err = deserializeJson(doc, http.getStream());
  http.end();
  if (err) { snprintf(fetchStatus, sizeof(fetchStatus), "parse: %s", err.c_str()); return -1; }

  int n = 0;
  for (JsonArray s : doc["states"].as<JsonArray>()) {
    if (n >= cap) break;
    if (s[5].isNull() || s[6].isNull()) continue;
    Aircraft cur = {};
    strlcpy(cur.hex,    s[0] | "", sizeof(cur.hex));
    strlcpy(cur.flight, s[1] | "", sizeof(cur.flight));
    for (int i = strlen(cur.flight)-1; i >= 0 && cur.flight[i]==' '; i--) cur.flight[i]=0;
    cur.lat = s[6]; cur.lon = s[5];
    cur.distNm     = haversineNm(cfg.lat, cfg.lon, cur.lat, cur.lon);
    cur.bearingDeg = calcBearing(cfg.lat, cfg.lon, cur.lat, cur.lon);
    if (cur.distNm > cfg.rangeNm) continue;
    cur.onGround = s[8] | false;
    cur.altFt = cur.onGround ? 0 : (int)((s[7] | 0.0f) * 3.28084f);   // m -> ft
    if (!cur.onGround && (cur.altFt < cfg.altMin || cur.altFt > cfg.altMax)) continue;
    cur.gsKt = (int)((s[9] | 0.0f) * 1.94384f + 0.5f);                // m/s -> kt
    cur.hasTrack = !s[10].isNull();
    cur.trackDeg = s[10] | 0.0f;
    cur.squawk = atoi(s[14] | "0");
    cur.emergency = isEmergency(cur.squawk);
    int osc = s[17] | 0;
    switch (osc) { case 2: cur.sizeClass=1; break; case 3: cur.sizeClass=2; break;
      case 4: cur.sizeClass=3; break; case 5: case 6: case 7: cur.sizeClass=4; break;
      case 8: cur.sizeClass=5; break; default: break; }
    cur.seenMs = millis();
    cur.blendAlpha = 1.0f;
    out[n++] = cur;
  }
  snprintf(fetchStatus, sizeof(fetchStatus), "OK %d aircraft%s", n, haveToken ? "" : " (anon)");
  return n;
}

// ---------------- demo traffic: real routes between real airports ----------
// Planes depart a nearby airport, fly the great-circle track to another at a
// realistic ground speed (advancing by real elapsed time), climb/cruise/descend,
// then pick a new destination on arrival. Small per-tick steps keep motion and
// the position trails smooth. Enable with cfg.demo (portal: /api/config?demo=1).
extern "C" uint32_t esp_random(void);
static inline float demoRand()      { return (float)((esp_random() >> 8) & 0xFFFFFF) / 16777216.0f; }
static inline int   demoRandInt(int n){ return n > 0 ? (int)(demoRand() * n) % n : 0; }

struct DemoApt   { float lat, lon; char code[4]; };
struct DemoPlane { int8_t o, d; float prog, gs, cruiseAlt; char cs[10], hx[8], ty[6]; uint8_t sz; };

static DemoApt   s_apt[16];
static int       s_napts   = 0;
static DemoPlane s_dp[8];
static bool      s_dpReady = false;
static uint32_t  s_lastMs  = 0;

// collect real airports near home. Keep them near the map so legs cross the
// visible area, and put the field NEAREST home at index 0 as the "local" hub
// that most traffic flies to/from (arrivals + departures over the centre).
static float s_minLeg = 18.0f;

static void demoLoadAirports() {
  const float homeLat = cfg.lat, homeLon = cfg.lon;
  const float range = (cfg.rangeNm > 8 ? cfg.rangeNm : 25.0f);
  const float cl0 = (fabsf(cosf(toRad(homeLat))) < 0.1f) ? 0.1f : cosf(toRad(homeLat));
  // gather REAL airports, but only ones near enough to stay in/around the map
  float radiusNm = range * 1.5f; if (radiusNm < 35.0f) radiusNm = 35.0f;
  s_minLeg = range * 0.5f; if (s_minLeg < 10.0f) s_minLeg = 10.0f;
  s_napts = 0;
  {
    const float latWin = radiusNm / 60.0f + 0.5f;
    int lo = 0, hi = N_AIRPORTS;
    int16_t want = (int16_t)((homeLat - latWin) * 100);
    while (lo < hi) { int mid = (lo + hi) / 2;
      if ((int16_t)pgm_read_word(&AIRPORT_POS[mid*2]) < want) lo = mid + 1; else hi = mid; }
    for (int i = lo; i < N_AIRPORTS && s_napts < 10; i++) {
      float la = (int16_t)pgm_read_word(&AIRPORT_POS[i*2]) * 0.01f;
      if (la > homeLat + latWin) break;
      float ln = (int16_t)pgm_read_word(&AIRPORT_POS[i*2+1]) * 0.01f;
      if (haversineNm(homeLat, homeLon, la, ln) > radiusNm) continue;
      DemoApt& A = s_apt[s_napts++];
      A.lat = la; A.lon = ln;
      for (int k = 0; k < 3; k++) A.code[k] = (char)pgm_read_byte(&AIRPORT_CODE[i*3+k]);
      A.code[3] = 0;
    }
  }
  // ensure good directional spread AND on-screen visibility: fill up to 8
  // waypoints with a ring around home just inside the map edge, skipping any
  // bearing already covered by a nearby real field.
  const float ringNm = range * 0.85f;
  for (int k = 0; k < 8 && s_napts < 8; k++) {
    float brg = k * 45.0f;
    float wla = homeLat + ringNm/60.0f * cosf(toRad(brg));
    float wlo = homeLon + ringNm/60.0f * sinf(toRad(brg)) / cl0;
    bool near = false;
    for (int j = 0; j < s_napts; j++)
      if (haversineNm(wla, wlo, s_apt[j].lat, s_apt[j].lon) < range * 0.4f) { near = true; break; }
    if (near) continue;
    DemoApt& A = s_apt[s_napts++];
    A.lat = wla; A.lon = wlo;
    A.code[0]='W'; A.code[1]='P'; A.code[2]='1'+k; A.code[3]=0;
  }
  // move the airport nearest home to index 0
  int best = 0; float bestD = 1e9f;
  for (int i = 0; i < s_napts; i++) {
    float d = haversineNm(homeLat, homeLon, s_apt[i].lat, s_apt[i].lon);
    if (d < bestD) { bestD = d; best = i; }
  }
  if (best != 0) { DemoApt t = s_apt[0]; s_apt[0] = s_apt[best]; s_apt[best] = t; }
}

// choose a destination: a random DIFFERENT airport at least s_minLeg away, so
// each plane heads somewhere of its own and the traffic fans out in all
// directions (no shared line). Falls back to the farthest field if none qualify.
static int demoPickDest(int o) {
  if (s_napts <= 1) return 0;
  int cand[16], nc = 0, far = (o == 0 ? 1 : 0); float farD = -1.0f;
  for (int j = 0; j < s_napts; j++) {
    if (j == o) continue;
    float d = haversineNm(s_apt[o].lat, s_apt[o].lon, s_apt[j].lat, s_apt[j].lon);
    if (d > farD) { farD = d; far = j; }
    if (d >= s_minLeg) cand[nc++] = j;
  }
  return nc ? cand[demoRandInt(nc)] : far;
}

// pick speed + cruise altitude scaled to how long the leg is, so short regional
// hops cruise low (and still level off) while longer legs climb higher.
static void demoNewLeg(DemoPlane& p) {
  p.prog = 0.0f;
  float legNm = haversineNm(s_apt[p.o].lat, s_apt[p.o].lon, s_apt[p.d].lat, s_apt[p.d].lon);
  if (legNm < 5.0f) legNm = 5.0f;
  p.gs = 240.0f + demoRand() * 180.0f;                 // 240..420 kt, constant on the leg
  float ca = legNm * 450.0f + 3000.0f;                 // ~450 ft per nm of leg
  if (ca < 6000.0f)  ca = 6000.0f;
  if (ca > 30000.0f) ca = 30000.0f;
  p.cruiseAlt = ca;
}

// give a plane a fresh random identity (airline + flight number + type). Called
// at start and whenever a plane departs on a new leg, so traffic keeps varying.
static void demoAssignIdentity(DemoPlane& p) {
  static const char* AL[] = {
    "QFA","JST","VOZ","UAE","SIA","ANZ","THA","RXA","BAW","UAL",
    "AAL","DLH","QTR","CPA","JAL","AFR","KLM","ANA","CSN","AIC" };
  static const struct { const char* t; uint8_t sz; } TY[] = {
    {"B738",3},{"A320",3},{"A21N",3},{"B739",3},{"E190",2},{"AT76",2},
    {"DH8D",2},{"B789",4},{"A388",4},{"B77W",4},{"B744",4},{"A359",4},{"B763",4} };
  int na = sizeof(AL)/sizeof(AL[0]), nt = sizeof(TY)/sizeof(TY[0]);
  snprintf(p.cs, sizeof(p.cs), "%s%d", AL[demoRandInt(na)], 1 + demoRandInt(3998));
  int ti = demoRandInt(nt);
  strlcpy(p.ty, TY[ti].t, sizeof(p.ty));
  p.sz = TY[ti].sz;
}

static void demoInitPlanes() {
  for (int i = 0; i < 8; i++) {
    DemoPlane& p = s_dp[i];
    p.o = (demoRandInt(s_napts) + i) % s_napts;   // spread starting fields
    p.d = demoPickDest(p.o);
    demoNewLeg(p);
    p.prog = demoRand();                               // stagger positions along legs
    snprintf(p.hx, sizeof(p.hx), "DEMO%02d", i);      // stable id for trail matching
    demoAssignIdentity(p);                            // random airline/flight/type
  }
  s_dpReady = true;
}

// great-circle (slerp) interpolation between two lat/lon by fraction f (0..1)
static void gcInterp(float la1,float lo1,float la2,float lo2,float f,float& oLa,float& oLo) {
  float p1=toRad(la1), l1=toRad(lo1), p2=toRad(la2), l2=toRad(lo2);
  float dLa=p2-p1, dLo=l2-l1;
  float hav=sinf(dLa/2)*sinf(dLa/2)+cosf(p1)*cosf(p2)*sinf(dLo/2)*sinf(dLo/2);
  float dsig=2.0f*asinf(fminf(1.0f, sqrtf(hav)));
  if (dsig < 1e-6f) { oLa=la1; oLo=lo1; return; }
  float A=sinf((1.0f-f)*dsig)/sinf(dsig), B=sinf(f*dsig)/sinf(dsig);
  float x=A*cosf(p1)*cosf(l1)+B*cosf(p2)*cosf(l2);
  float y=A*cosf(p1)*sinf(l1)+B*cosf(p2)*sinf(l2);
  float z=A*sinf(p1)+B*sinf(p2);
  oLa=toDeg(atan2f(z, sqrtf(x*x+y*y)));
  oLo=toDeg(atan2f(y, x));
}

static int demoFleet(Aircraft* out, int cap) {
  if (s_napts == 0) demoLoadAirports();
  if (!s_dpReady)   demoInitPlanes();
  int n = 8; if (n > cap) n = cap;

  uint32_t now = millis();
  float dt = s_lastMs ? (now - s_lastMs) / 1000.0f : 0.0f;
  if (dt < 0) dt = 0; if (dt > 8.0f) dt = 8.0f;        // clamp long gaps/first tick
  s_lastMs = now;

  const float homeLat = cfg.lat, homeLon = cfg.lon;
  for (int i = 0; i < n; i++) {
    DemoPlane& p = s_dp[i];
    float oLat=s_apt[p.o].lat, oLon=s_apt[p.o].lon;
    float dLat=s_apt[p.d].lat, dLon=s_apt[p.d].lon;
    float legNm=haversineNm(oLat,oLon,dLat,dLon); if (legNm < 5.0f) legNm = 5.0f;
    p.prog += (p.gs * dt / 3600.0f) / legNm;
    if (p.prog >= 1.0f) {                              // arrived -> depart again
      p.o = p.d; p.d = demoPickDest(p.o); demoNewLeg(p);
      demoAssignIdentity(p);        // new flight => new callsign/type
      oLat=s_apt[p.o].lat; oLon=s_apt[p.o].lon;
      dLat=s_apt[p.d].lat; dLon=s_apt[p.d].lon;
      legNm=haversineNm(oLat,oLon,dLat,dLon); if (legNm < 5.0f) legNm = 5.0f;
    }
    float la, lo; gcInterp(oLat,oLon,dLat,dLon,p.prog,la,lo);

    Aircraft a = {};
    strlcpy(a.flight, p.cs, sizeof(a.flight));
    strlcpy(a.hex,    p.hx, sizeof(a.hex));
    strlcpy(a.type,   p.ty, sizeof(a.type));
    strlcpy(a.orig, s_apt[p.o].code, sizeof(a.orig));
    strlcpy(a.dest, s_apt[p.d].code, sizeof(a.dest));
    a.lat = la; a.lon = lo;
    a.distNm     = haversineNm(homeLat, homeLon, la, lo);
    a.bearingDeg = calcBearing(homeLat, homeLon, la, lo);
    a.trackDeg   = calcBearing(la, lo, dLat, dLon); a.hasTrack = true;

    // altitude ramps by ABSOLUTE distance from each end, so the plane levels off
    // at cruise in the middle instead of see-sawing on every leg.
    float flown = p.prog * legNm, togo = legNm - flown;
    float cd = legNm * 0.30f; if (cd > 12.0f) cd = 12.0f; if (cd < 3.0f) cd = 3.0f;
    const float ground = 800.0f;
    float alt;
    if      (flown < cd) alt = ground + (p.cruiseAlt-ground) * (flown/cd);
    else if (togo  < cd) alt = ground + (p.cruiseAlt-ground) * (togo/cd);
    else                 alt = p.cruiseAlt;
    a.altFt = (int)alt;

    a.gsKt      = (int)p.gs;        // same speed that advances position -> smooth predict
    a.squawk    = 1000 + (i * 617) % 6777;
    a.sizeClass = p.sz;
    a.onGround  = false;            // keep dead-reckoning on for smooth motion
    a.seenMs    = now; a.blendAlpha = 1.0f;
    out[i] = a;
  }
  return n;
}

// ---------------- entry point ----------------
int hubFetch(Fleet& f) {
  int n;
  if (demoActive()) {
    n = demoFleet(f.ac, MAX_AC);
    strcpy(fetchStatus, "demo mode");
  } else {
    if (WiFi.status() != WL_CONNECTED) { strcpy(fetchStatus, "no wifi"); f.count = 0; return 0; }
    n = (cfg.source == 3) ? fetchOpenSky(f.ac, MAX_AC) : fetchReadsb(f.ac, MAX_AC);
    if (n < 0) { return f.count; }            // keep last good fleet on error
  }

  // carry position trails across fetches (match by hex) so the radar can draw
  // the dots + lines of each plane's movement history.
  static Aircraft s_prev[MAX_AC]; static int s_prevN = 0;
  for (int i = 0; i < n; i++) {
    Aircraft& cur = f.ac[i];
    if (!cur.hex[0]) continue;
    for (int j = 0; j < s_prevN; j++) {
      if (strcmp(cur.hex, s_prev[j].hex)) continue;
      Aircraft& pv = s_prev[j];
      float moved = fabsf(cur.lat - pv.lat) + fabsf(cur.lon - pv.lon);
      if (moved > 0.0002f) {                  // ~20 m: push a new trail point
        int m = pv.trailN; if (m > TRAIL_LEN - 1) m = TRAIL_LEN - 1;
        for (int k = m; k > 0; k--) { cur.trailLat[k] = pv.trailLat[k-1]; cur.trailLon[k] = pv.trailLon[k-1]; }
        cur.trailLat[0] = pv.lat; cur.trailLon[0] = pv.lon;
        cur.trailN = m + 1;
      } else {                                // stationary: keep the trail as-is
        cur.trailN = pv.trailN;
        memcpy(cur.trailLat, pv.trailLat, sizeof(cur.trailLat));
        memcpy(cur.trailLon, pv.trailLon, sizeof(cur.trailLon));
      }
      break;
    }
  }
  s_prevN = n; for (int i = 0; i < n; i++) s_prev[i] = f.ac[i];

  sortByDist(f.ac, n);
  f.count = n; f.homeLat = cfg.lat; f.homeLon = cfg.lon; f.epoch = millis()/1000;
  Serial.printf("[deck] fetch: %s\r\n", fetchStatus);
  return n;
}
