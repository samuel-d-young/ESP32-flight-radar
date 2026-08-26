// portal.cpp — per-module web portal. Full settings page (ported from the
// original flight_radar_eosnow web UI) so every module can be customised from a
// browser, plus the REST API (spec §5.2). Each module serves its own portal and
// configures itself; cross-module control arrives with the mesh peer table.
#include "portal.h"
#include "mode.h"
#include "config.h"
#include "net_mesh.h"
#include "themes.h"
#include "acfields.h"
#include "board_profiles.h"
#include <WiFi.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <string.h>

static WebServer   srv(80);
static uint32_t    g_identifyUntil = 0;

bool portalIdentifyActive() { return millis() < g_identifyUntil; }

// ---- IP geolocation (city-level; a fallback when GPS/map-pin isn't used) ----
bool ipLocate() {
  if (WiFi.status() != WL_CONNECTED) return false;
  WiFiClient c; HTTPClient http;
  if (!http.begin(c, "http://ip-api.com/json/?fields=status,lat,lon,city")) return false;
  http.setTimeout(6000);
  int code = http.GET();
  if (code != 200) { http.end(); return false; }
  DynamicJsonDocument d(512);
  DeserializationError err = deserializeJson(d, http.getStream());
  http.end();
  if (err || strcmp(d["status"] | "", "success")) return false;
  cfg.lat = d["lat"] | cfg.lat;
  cfg.lon = d["lon"] | cfg.lon;
  saveConfig();
  Serial.printf("[portal] IP locate: %.4f, %.4f (%s)\n", cfg.lat, cfg.lon, (const char*)(d["city"] | "?"));
  return true;
}

static void sendJson(const String& s) {
  srv.sendHeader("Access-Control-Allow-Origin", "*");   // let the dashboard command peers
  srv.send(200, "application/json", s);
}

// ---- small HTML helpers (ported: selOpt / CHK / htmlEsc) --------------------
static String selOpt(int val, int cur, const char* label) {
  return "<option value='" + String(val) + "'" + (val == cur ? " selected" : "") + ">" + label + "</option>";
}
static const char* chk(bool b) { return b ? " checked" : ""; }

// Portal palette. Every page's CSS reads these variables, so light/dark is a
// single switch. The layout editor's canvas preview keeps its own dark colours
// on purpose -- it is a picture of the device screen, not of this page.
static String uiVars() {
  if (cfg.uiLight)
    return F(":root{--bg:#f2f5f3;--fg:#0f1a15;--fg2:#000;--ac:#0b7a3d;--card:#ffffff;"
             "--line:#ccd8d1;--dim:#5b6d64;--inp:#ffffff;--onac:#ffffff;--sat:#7d8d85}");
  return F(":root{--bg:#06090a;--fg:#e9f3ee;--fg2:#ffffff;--ac:#39ff8a;--card:#0b100e;"
           "--line:#1c2622;--dim:#74867e;--inp:#0d1412;--onac:#04130a;--sat:#5a6b63}");
}
static String htmlEsc(const char* s) {
  String o; for (; *s; s++) { char c = *s;
    if (c=='<') o+="&lt;"; else if (c=='>') o+="&gt;"; else if (c=='&') o+="&amp;";
    else if (c=='\'') o+="&#39;"; else if (c=='"') o+="&quot;"; else o+=c; }
  return o;
}

// ================= JSON API =================
static void hModules() {
  IPAddress me = WiFi.localIP();
  String j = "[";
  j += "{\"name\":\"" + String(cfg.moduleName) + "\",\"mode\":\"" + String(cfg.modeId) +
       "\",\"role\":\"" + String(meshIsHub() ? "hub" : "satellite") +
       "\",\"ip\":\"" + me.toString() + "\",\"self\":true}";
  for (int i = 0; i < meshPeerCount(); i++) {
    const MeshPeer* p = meshPeerAt(i);
    IPAddress ip(p->ip[0], p->ip[1], p->ip[2], p->ip[3]);
    j += ",{\"name\":\"" + String(p->name) + "\",\"mode\":\"" + String(p->mode) +
         "\",\"role\":\"" + String(p->role==1 ? "hub" : "satellite") +
         "\",\"ip\":\"" + ip.toString() + "\",\"self\":false}";
  }
  j += "]";
  sendJson(j);
}
static void hModes() {
  String j = "[";
  for (int i = 0; i < modeCount(); i++) {
    const Mode* m = modeAt(i);
    if (i) j += ",";
    j += "{\"id\":\"" + String(m->id) + "\",\"name\":\"" + String(m->name) +
         "\",\"minTier\":" + String(m->minTier) + "}";
  }
  j += "]";
  sendJson(j);
}
static void hSetMode() {
  if (!srv.hasArg("id")) { srv.send(400, "text/plain", "id?"); return; }
  extern Canvas canvas;
  setActiveMode(srv.arg("id").c_str(), canvas);
  saveConfig();
  sendJson("{\"ok\":true,\"mode\":\"" + String(cfg.modeId) + "\"}");
}
static void hConfig() {
  bool boardReboot = false;
  if (srv.method() == HTTP_POST) {
    if (srv.hasArg("lat"))   cfg.lat   = srv.arg("lat").toFloat();
    if (srv.hasArg("lon"))   cfg.lon   = srv.arg("lon").toFloat();
    if (srv.hasArg("range")) cfg.rangeNm = srv.arg("range").toFloat();
    if (srv.hasArg("source"))cfg.source= srv.arg("source").toInt();
    if (srv.hasArg("theme")) cfg.theme = srv.arg("theme").toInt();
    if (srv.hasArg("light")) cfg.uiLight = (srv.arg("light").toInt() != 0);
    if (srv.hasArg("role"))  cfg.role  = srv.arg("role").toInt();
    if (srv.hasArg("name"))  strlcpy(cfg.moduleName, srv.arg("name").c_str(), sizeof(cfg.moduleName));
    if (srv.hasArg("board")) {          // panel type; -1 (or junk) = auto-detect
      int b = srv.arg("board").toInt();
      if (b < 0 || b >= N_BOARD_PROFILES) b = -1;
      if (b != cfg.boardOverride) { cfg.boardOverride = (int8_t)b; boardReboot = true; }
    }
    sanitizeConfig(); saveConfig();
  }
  String j = "{";
  j += "\"name\":\"" + String(cfg.moduleName) + "\",";
  j += "\"lat\":" + String(cfg.lat, 4) + ",\"lon\":" + String(cfg.lon, 4) + ",";
  j += "\"range\":" + String(cfg.rangeNm, 0) + ",\"source\":" + String(cfg.source) + ",";
  j += "\"theme\":" + String(cfg.theme) + ",\"fetchSec\":" + String(cfg.fetchSec) + ",";
  j += "\"role\":" + String(cfg.role) + ",\"isHub\":" + String(meshIsHub() ? "true" : "false") + ",";
  j += "\"light\":" + String(cfg.uiLight ? 1 : 0) + ",";
  j += "\"board\":" + String((int)cfg.boardOverride) + ",";
  j += "\"boardProfile\":" + String((int)cfg.boardProfile) + ",";
  j += "\"boardName\":\"" + String(BOARD_PROFILES[cfg.boardProfile].name) + "\"";
  j += "}";
  sendJson(j);
  // answer first: the panel driver only binds during boot, so a new choice
  // needs a restart before it can take effect
  if (boardReboot) { delay(400); ESP.restart(); }
}
static void hIdentify() { g_identifyUntil = millis() + 3000; sendJson("{\"ok\":true}"); }
static void hStatus() {
  extern Canvas canvas;
  String j = "{\"name\":\"" + String(cfg.moduleName) + "\",\"mode\":\"" +
             String(cfg.modeId) + "\",\"role\":\"" +
             String(meshIsHub() ? "hub" : "satellite") + "\",\"shape\":" +
             String(canvas.shape) + ",\"ip\":\"" +
             WiFi.localIP().toString() + "\"}";
  sendJson(j);
}

// GET returns the element layout; POST (x{i}/y{i}/s{i}/o{i}/c{i}) saves it
static void hLayoutApi() {
  if (srv.method() == HTTP_POST) {
    for (int i = 0; i < LE_COUNT; i++) {
      char k[8];
      snprintf(k, sizeof(k), "x%d", i); if (srv.hasArg(k)) cfg.layout[i].x = srv.arg(k).toInt();
      snprintf(k, sizeof(k), "y%d", i); if (srv.hasArg(k)) cfg.layout[i].y = srv.arg(k).toInt();
      snprintf(k, sizeof(k), "s%d", i); if (srv.hasArg(k)) cfg.layout[i].size = srv.arg(k).toInt();
      snprintf(k, sizeof(k), "o%d", i); if (srv.hasArg(k)) cfg.layout[i].on = srv.arg(k).toInt();
      snprintf(k, sizeof(k), "c%d", i); if (srv.hasArg(k)) cfg.layout[i].col = srv.arg(k).toInt();
    }
    sanitizeConfig(); saveConfig();
  }
  String j = "[";
  for (int i = 0; i < LE_COUNT; i++) {
    if (i) j += ",";
    j += "{\"x\":" + String(cfg.layout[i].x) + ",\"y\":" + String(cfg.layout[i].y) +
         ",\"size\":" + String(cfg.layout[i].size) + ",\"on\":" + String(cfg.layout[i].on) +
         ",\"col\":" + String(cfg.layout[i].col) + "}";
  }
  j += "]";
  sendJson(j);
}

// ================= per-module settings page (/settings) =================
static void hSettings() {
  bool hub = meshIsHub();
  String h; h.reserve(15000);
  h += F("<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>Flight Deck</title><style>");
  h += uiVars();
  h += F(
    "body{font-family:sans-serif;background:var(--bg);color:var(--fg);max-width:560px;margin:22px auto;padding:0 18px}"
    "h2{color:var(--ac);margin-bottom:2px}.sub{color:var(--dim);font-size:13px;margin-top:0}"
    "h3{color:var(--ac);font-size:14px;letter-spacing:1px;text-transform:uppercase;margin:0 0 4px}"
    ".card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:16px;margin-top:16px}"
    "label{display:block;margin-top:12px;color:var(--dim);font-size:13px}"
    "input,select{width:100%;box-sizing:border-box;background:var(--inp);border:1px solid var(--line);color:var(--fg);padding:9px;border-radius:6px;font-size:15px;margin-top:4px}"
    ".row{display:flex;gap:10px}.row>div{flex:1}.row3{display:flex;gap:10px}.row3>div{flex:1}"
    ".chk{display:flex;align-items:center;gap:8px;margin-top:10px;color:var(--fg);font-size:14px}.chk input{width:auto;margin:0}"
    ".chkgrid{display:grid;grid-template-columns:1fr 1fr;column-gap:14px}"
    "button{margin-top:18px;width:100%;background:var(--ac);color:var(--onac);border:none;padding:12px;border-radius:8px;font-size:16px;font-weight:700;cursor:pointer}"
    ".alt{background:var(--line);color:var(--fg)}.pill{display:inline-block;padding:.1em .6em;border-radius:1em;font-size:12px;color:var(--onac)}"
    ".ip{font-family:monospace;color:var(--ac)}.note{color:var(--dim);font-size:12px;margin:6px 0 0}"
    "</style></head><body><h2>Flight Deck</h2><p class='sub'><span class='ip'>");
  h += WiFi.localIP().toString();
  h += F("</span> &middot; role <span class='pill' style='background:");
  h += hub ? F("#39ff8a'>HUB") : F("#5a6b63;color:#e9f3ee'>SATELLITE");
  h += F("</span> &middot; <a class='ip' href='/api/status'>api</a></p>");

  char b[560];
  h += F("<form method='POST' action='/save'>");

  // ---- Module identity + role + mode ----
  h += F("<div class='card'><h3>Module</h3><label>Module name</label>");
  snprintf(b, sizeof(b), "<input name='name' maxlength='23' value='%s'>", htmlEsc(cfg.moduleName).c_str());
  h += b;
  h += F("<label>Display mode</label><select name='mode'>");
  for (int i = 0; i < modeCount(); i++) { const Mode* m = modeAt(i);
    h += "<option value='" + String(m->id) + "'" + (!strcmp(m->id, cfg.modeId) ? " selected" : "") + ">" + m->name + "</option>";
  }
  h += F("</select><label>Hub role</label><select name='role'>");
  h += selOpt(0, cfg.role, "Auto (elect lowest-MAC)");
  h += selOpt(1, cfg.role, "Force this module as HUB");
  h += selOpt(2, cfg.role, "Force SATELLITE (never hub)");
  h += F("</select><p class='note'>Pick one module as Force-HUB, or leave all on Auto. The hub fetches ADS-B and multicasts it to the rest.</p>");
  // Panel type. Normally probed at boot; this overrides it for boards the probe
  // cannot identify, so a panel swap no longer means reflashing over USB.
  h += F("<label>Display type</label><select name='board'>");
  h += selOpt(-1, (int)cfg.boardOverride, "Auto-detect (recommended)");
  for (int i = 0; i < N_BOARD_PROFILES; i++)
    h += selOpt(i, (int)cfg.boardOverride, BOARD_PROFILES[i].name);
  h += F("</select><p class='note'>Now driving: ");
  h += htmlEsc(BOARD_PROFILES[cfg.boardProfile].name);
  h += F(". Changing this reboots the module. If you pick the wrong panel the "
         "screen may come up blank &mdash; WiFi still works, so reopen this page "
         "by IP and set it back to Auto-detect.</p></div>");

  // ---- Location & data ----
  h += F("<div class='card'><h3>Location &amp; data</h3>");
  snprintf(b, sizeof(b), "<div class='row'><div><label>Latitude</label><input id='lat' name='lat' value='%.6f'></div>"
                         "<div><label>Longitude</label><input id='lon' name='lon' value='%.6f'></div></div>", cfg.lat, cfg.lon);
  h += b;
  // town search (OSM Nominatim geocoding, runs in the browser) — moves the pin
  h += F("<label>Search a town</label><div style='display:flex;gap:8px'>"
         "<input id='q' placeholder='e.g. Geelong, Ballarat, London' style='flex:1'>"
         "<button type='button' onclick='geo()' style='width:auto;margin-top:4px;padding:9px 16px'>Find</button></div>"
         "<script>function geo(){var q=document.getElementById('q').value.trim();if(!q)return;"
         "fetch('https://nominatim.openstreetmap.org/search?format=json&limit=1&q='+encodeURIComponent(q))"
         ".then(r=>r.json()).then(a=>{if(!a.length){alert('No match for \"'+q+'\"');return}"
         "document.getElementById('lat').value=(+a[0].lat).toFixed(6);"
         "document.getElementById('lon').value=(+a[0].lon).toFixed(6);"
         "if(window._setHome)window._setHome({lat:+a[0].lat,lng:+a[0].lon});"
         "if(window._panHome)window._panHome();}).catch(()=>alert('Search failed'));}"
         "document.addEventListener('DOMContentLoaded',function(){var q=document.getElementById('q');"
         "if(q)q.addEventListener('keydown',function(e){if(e.key=='Enter'){e.preventDefault();geo();}});});</script>");
  h += F("<link rel='stylesheet' href='https://unpkg.com/leaflet@1.9.4/dist/leaflet.css'>"
         "<script src='https://unpkg.com/leaflet@1.9.4/dist/leaflet.js'></script>"
         "<div id='pmap' style='height:260px;border:1px solid #1c2622;border-radius:8px;margin-top:12px'></div>"
         "<p class='note'>Click the map or drag the pin to set the exact home point.</p>"
         "<script>(function(){var el=document.getElementById('pmap');if(!window.L){el.style.display='none';return}"
         "var la=document.getElementById('lat'),lo=document.getElementById('lon');"
         "var m=L.map('pmap').setView([+la.value,+lo.value],11);"
         "L.tileLayer('https://tile.openstreetmap.org/{z}/{x}/{y}.png',{maxZoom:19,attribution:'&copy; OpenStreetMap'}).addTo(m);"
         "var mk=L.marker([+la.value,+lo.value],{draggable:true}).addTo(m);"
         "function set(ll){la.value=ll.lat.toFixed(5);lo.value=ll.lng.toFixed(5);mk.setLatLng(ll)}"
         "m.on('click',function(e){set(e.latlng)});mk.on('dragend',function(){set(mk.getLatLng())});"
         "la.onchange=function(){var p=[+la.value,+lo.value];mk.setLatLng(p);m.panTo(p)};lo.onchange=la.onchange;"
         "window._setHome=set;window._panHome=function(){m.panTo([+la.value,+lo.value]);m.setZoom(14)};})();</script>");
  // precise browser GPS (works on HTTPS/localhost; on plain-HTTP LAN pages most
  // browsers block it -> we explain and point at the map pin instead)
  h += F("<a href='#' onclick=\"if(!navigator.geolocation){alert('No geolocation in this browser - drag the map pin.');return false;}"
         "navigator.geolocation.getCurrentPosition(function(p){"
         "document.getElementById('lat').value=p.coords.latitude.toFixed(6);"
         "document.getElementById('lon').value=p.coords.longitude.toFixed(6);"
         "if(window._setHome)window._setHome({lat:p.coords.latitude,lng:p.coords.longitude});"
         "if(window._panHome)window._panHome();},"
         "function(e){alert('GPS unavailable ('+e.message+'). Browsers often block location on http:// pages - drag the map pin instead, it is just as accurate.');},"
         "{enableHighAccuracy:true,timeout:8000});return false;\" "
         "style='display:inline-block;margin-top:8px;margin-right:16px;color:#39ff8a;font-size:13px;text-decoration:none'>"
         "&#128205; Use this device's GPS (precise)</a>");
  h += F("<a href='/locate' style='display:inline-block;margin-top:8px;color:#74867e;font-size:13px;text-decoration:none'>"
         "Set from IP (city-level)</a>");
  snprintf(b, sizeof(b), "<div class='row'><div><label>Range (nm, 5-500)</label><input name='range' value='%.0f'></div>"
                         "<div><label>Refresh (s, 5-120)</label><input name='fetch' value='%d'></div></div>", cfg.rangeNm, cfg.fetchSec);
  h += b;
  h += F("<label>Data source</label><select name='src'>");
  const char* srcN[] = {"adsb.lol (no key)", "adsb.fi", "airplanes.live", "OpenSky"};
  for (int i = 0; i < 4; i++) h += selOpt(i, cfg.source, srcN[i]);
  h += F("</select><label>OpenSky client ID (optional)</label><input name='osid' value='");
  h += htmlEsc(cfg.osId);
  h += F("'><label>OpenSky client secret</label><input id='osp' name='ossec' type='password' value='");
  h += htmlEsc(cfg.osSecret);
  h += F("'><div class='chk'><input type='checkbox' onclick=\"document.getElementById('osp').type=this.checked?'text':'password'\">Show secret</div>"
         "<p class='note'>These are <b>API client</b> credentials, not your OpenSky username/password — "
         "create one under Account &rarr; API clients on opensky-network.org. Anonymous OpenSky has a small "
         "daily quota (~400 credits/IP) that a 20&nbsp;s refresh exhausts within hours (HTTP 429).</p>"
         "<label>Units</label><select name='units'>");
  const char* un[] = {"Nautical miles", "Kilometres", "Statute miles"};
  for (int i = 0; i < 3; i++) h += selOpt(i, cfg.units, un[i]);
  h += F("</select></div>");

  // ---- Display ----
  h += F("<div class='card'><h3>Display</h3><label>Theme</label><select name='theme'>");
  for (int i = 0; i < 5; i++) h += selOpt(i, cfg.theme, THEME_NAME[i]);
  h += F("</select><label>This web portal</label><select name='uilight'>");
  h += selOpt(0, cfg.uiLight ? 1 : 0, "Dark");
  h += selOpt(1, cfg.uiLight ? 1 : 0, "Light");
  h += F("</select><label>Screen rotation</label><select name='rot'>");
  const int rots[] = {0, 90, 180, 270}; const char* rotN[] = {"0&deg;", "90&deg;", "180&deg;", "270&deg;"};
  for (int i = 0; i < 4; i++) h += selOpt(rots[i], cfg.rotDeg, rotN[i]);
  h += F("</select><label>Sweep speed</label><select name='sstep'>");
  const int ss[] = {6, 12, 24}; const char* ssN[] = {"Slow", "Normal", "Fast"};
  for (int i = 0; i < 3; i++) h += selOpt(ss[i], cfg.sweepStep, ssN[i]);
  h += F("</select><label>Blip size</label><select name='blip'>");
  const int bs[] = {3, 5, 7}; const char* bsN[] = {"Small", "Medium", "Large"};
  for (int i = 0; i < 3; i++) h += selOpt(bs[i], cfg.blip, bsN[i]);
  h += F("</select><label>Range rings</label><select name='rings'>");
  for (int i = 2; i <= 4; i++) { char rn[4]; snprintf(rn, 4, "%d", i); h += selOpt(i, cfg.rings, rn); }
  h += F("</select><label>Plane labels</label><select name='lmode'>");
  const char* lm[] = {"Off", "Callsign", "Callsign + speed + altitude"};
  for (int i = 0; i < 3; i++) h += selOpt(i, cfg.labelMode, lm[i]);
  h += F("</select><label>Plane colours</label><select name='cmode'>");
  const char* cm[] = {"By altitude", "Unique per plane", "Theme colour", "By aircraft size"};
  for (int i = 0; i < 4; i++) h += selOpt(i, cfg.colorMode, cm[i]);
  h += F("</select><label>Velocity vectors</label><select name='vec'>");
  const int vv[] = {0, 1, 2, 5}; const char* vvN[] = {"Off", "1 min ahead", "2 min ahead", "5 min ahead"};
  for (int i = 0; i < 4; i++) h += selOpt(vv[i], cfg.vectorMin, vvN[i]);
  h += F("</select>");
  snprintf(b, sizeof(b), "<div class='row'><div><label>Alt min (ft)</label><input name='amin' value='%d'></div>"
                         "<div><label>Alt max (ft)</label><input name='amax' value='%d'></div></div>", cfg.altMin, cfg.altMax);
  h += b;
  snprintf(b, sizeof(b), "<div class='row3'><div><label>Brightness</label><input name='bright' value='%d'></div>"
                         "<div><label>Banner rows</label><input name='brows' value='%d'></div>"
                         "<div><label>UTC offset (min)</label><input name='utc' value='%d'></div></div>",
           cfg.brightness, cfg.bannerRows, cfg.utcOffMin);
  h += b;
  h += F("<div class='chkgrid'>");
  snprintf(b, sizeof(b), "<div class='chk'><input type='checkbox' name='pred'%s>Smooth motion (predict)</div>"
                         "<div class='chk'><input type='checkbox' name='arrows'%s>Heading arrows</div>", chk(cfg.predict), chk(cfg.arrows));
  h += b;
  snprintf(b, sizeof(b), "<div class='chk'><input type='checkbox' name='trails'%s>Movement trails</div>"
                         "<div class='chk'><input type='checkbox' name='sweep'%s>Radar sweep</div>", chk(cfg.trails), chk(cfg.sweep));
  h += b;
  snprintf(b, sizeof(b), "<div class='chk'><input type='checkbox' name='strail'%s>Sweep afterglow</div>"
                         "<div class='chk'><input type='checkbox' name='map'%s>Coastline terrain</div>", chk(cfg.sweepTrail), chk(cfg.showMap));
  h += b;
  snprintf(b, sizeof(b), "<div class='chk'><input type='checkbox' name='apts'%s>Airports + codes</div>"
                         "<div class='chk'><input type='checkbox' name='rlab'%s>Ring labels</div>", chk(cfg.showAirports), chk(cfg.ringLabels));
  h += b;
  snprintf(b, sizeof(b), "<div class='chk'><input type='checkbox' name='clouds'%s>Drifting clouds</div>", chk(cfg.showClouds));
  h += b;
  snprintf(b, sizeof(b), "<div class='chk'><input type='checkbox' name='clock'%s>Clock (NTP)</div>"
                         "<div class='chk'><input type='checkbox' name='comp'%s>Compass N/E/S/W</div>", chk(cfg.clock), chk(cfg.compass));
  h += b;
  snprintf(b, sizeof(b), "<div class='chk'><input type='checkbox' name='degl'%s>Degree labels</div>"
                         "<div class='chk'><input type='checkbox' name='azim'%s>Azimuth grid</div>", chk(cfg.degLabels), chk(cfg.azimuth));
  h += b;
  snprintf(b, sizeof(b), "<div class='chk'><input type='checkbox' name='tiles'%s>Tile map background (WiFi)</div>"
                         "<div class='chk'><input type='checkbox' name='touch'%s>Touch screen</div>", chk(cfg.mapTiles), chk(cfg.touchOn));
  h += b;
  snprintf(b, sizeof(b), "<div class='chk'><input type='checkbox' name='rwx'%s>Rain overlay (RainViewer)</div>"
                         "<div class='chk'><input type='checkbox' name='rwxl'%s>Animate rain overlay (loop)</div>",
           chk(cfg.radarWx), chk(cfg.radarWxLoop));
  h += b;
  h += F("</div></div>");   // close chkgrid + Display card

  // ---- Flight data services (airline / route cities / type / logos) ----
  h += F("<div class='card'><h3>Flight data services</h3>"
         "<label>AirLabs API key &mdash; <a class='ip' href='https://airlabs.co/signup'>airlabs.co/signup</a></label>");
  snprintf(b, sizeof(b), "<input name='alkey' value='%s'>", htmlEsc(cfg.alKey).c_str()); h += b;
  h += F("<label>FlightAware AeroAPI key &mdash; <a class='ip' href='https://login.flightaware.com/signin'>flightaware.com</a></label>");
  snprintf(b, sizeof(b), "<input name='fakey' value='%s'>", htmlEsc(cfg.faKey).c_str()); h += b;
  h += F("<label>Flightradar24 API token &mdash; <a class='ip' href='https://fr24api.flightradar24.com/docs/getting-started'>fr24api docs</a></label>");
  snprintf(b, sizeof(b), "<input name='frkey' value='%s'>", htmlEsc(cfg.frKey).c_str()); h += b;
  h += F("<p class='note'>Used on the Flight detail page for airline names, route city names, "
         "aircraft type and logos. All optional &mdash; with no keys the free adsbdb.com lookup is used.</p></div>");

  // ---- Map tiles ----
  h += F("<div class='card'><h3>Map tiles</h3><label>Tile style</label><select name='mstyle'>");
  { const char* ms[] = {"CARTO dark (roads+labels)","CARTO light","OpenStreetMap","Simple dark (RainViewer look)"};
    for (int i=0;i<4;i++) h += selOpt(i, cfg.mapStyle, ms[i]); }
  h += F("</select><p class='note'>Enable \"Tile map background\" above. Needs the PNGdec library + WiFi; the map refetches when you change home or range.</p></div>");

  // ---- System ----
  h += F("<div class='card'><h3>System</h3><label>mDNS hostname (.local)</label>");
  snprintf(b, sizeof(b), "<input name='host' maxlength='31' value='%s'>", htmlEsc(cfg.hostname).c_str()); h += b;
  h += F("<label>New-contact alert</label><select name='alnew'>");
  h += selOpt(0, cfg.alertNew, "Off"); h += selOpt(1, cfg.alertNew, "Flash the rim");
  h += F("</select><label>Selected-plane path (needs touch select)</label><select name='pmode'>");
  { const char* pm[] = {"Off","Line","Dots per fix","Line + minute marks"}; for (int i=0;i<4;i++) h += selOpt(i, cfg.pathMode, pm[i]); }
  h += F("</select><div class='chkgrid'>");
  snprintf(b, sizeof(b), "<div class='chk'><input type='checkbox' name='emerg'%s>Emergency highlight</div>"
                         "<div class='chk'><input type='checkbox' name='prox'%s>Proximity alert</div>", chk(cfg.emerg), chk(cfg.proxAlert)); h += b;
  snprintf(b, sizeof(b), "<div class='chk'><input type='checkbox' name='demo'%s>Demo traffic (offline)</div>"
                         "<div class='chk'><input type='checkbox' name='aloc'%s>Auto-locate at boot</div>", chk(cfg.demo), chk(cfg.autoLocate)); h += b;
  snprintf(b, sizeof(b), "<div class='chk'><input type='checkbox' name='dnw'%s>Auto demo if no WiFi</div>", chk(cfg.demoOnNoWifi)); h += b;
  snprintf(b, sizeof(b), "<div class='chk'><input type='checkbox' name='fpath'%s>Full route (OpenSky tracks)</div>"
                         "<div class='chk'><input type='checkbox' name='svview'%s>Remember pan/zoom</div>", chk(cfg.fullPath), chk(cfg.saveView)); h += b;
  snprintf(b, sizeof(b), "<div class='chk'><input type='checkbox' name='ndim'%s>Night auto-dim</div>", chk(cfg.nightDim)); h += b;
  h += F("</div><div class='row3'>");
  snprintf(b, sizeof(b), "<div><label>Night from (h)</label><input name='nst' value='%d'></div>"
                         "<div><label>Night to (h)</label><input name='nen' value='%d'></div>"
                         "<div><label>Night bright</label><input name='nbr' value='%d'></div>",
           cfg.nightStart, cfg.nightEnd, cfg.nightBright); h += b;
  h += F("</div></div>");

  // ---- Mode options (per-screen customisation) ----
  h += F("<div class='card'><h3>Mode options</h3>"
         "<label>Closest &mdash; ADS-B fields shown</label><div class='chkgrid'>");
  for (int i = 0; i < AF_COUNT; i++) { snprintf(b, sizeof(b),
    "<div class='chk'><input type='checkbox' name='cf%d'%s>%s</div>", i, chk(cfg.closestFields & (1u<<i)), AF_NAME[i]); h += b; }
  h += F("</div><label>Departures &mdash; ADS-B fields shown</label><div class='chkgrid'>");
  for (int i = 0; i < AF_COUNT; i++) { snprintf(b, sizeof(b),
    "<div class='chk'><input type='checkbox' name='df%d'%s>%s</div>", i, chk(cfg.depFields & (1u<<i)), AF_NAME[i]); h += b; }
  h += F("</div><div class='row'><div><label>Dep airport</label><input name='dair' value='");
  h += htmlEsc(cfg.depAirport);
  h += F("'></div><div><label>Dep rows</label><input name='drows' value='");
  h += String(cfg.depRows);
  h += F("'></div></div><label>Weather range</label><select name='wxrng'>");
  { const int wr[] = {64,128,256,512,1024}; char rn[10]; for (int i=0;i<5;i++){ snprintf(rn,sizeof(rn),"%d km",wr[i]); h += selOpt(wr[i], cfg.wxRangeKm, rn); } }
  // custom weather location (scope + forecast centre on this instead of home)
  snprintf(b, sizeof(b), "<div class='chk'><input type='checkbox' name='wxcl'%s>Custom weather location (else follows home)</div>", chk(cfg.wxCustomLoc));
  h += b;
  snprintf(b, sizeof(b), "<div class='row'><div><label>Weather lat</label><input id='wxla' name='wxla' value='%.6f'></div>"
                         "<div><label>Weather lon</label><input id='wxlo' name='wxlo' value='%.6f'></div></div>", cfg.wxLat, cfg.wxLon);
  h += b;
  h += F("<div style='display:flex;gap:8px'><input id='qw' placeholder='search a town for weather' style='flex:1'>"
         "<button type='button' onclick='geow()' style='width:auto;margin-top:4px;padding:9px 16px'>Find</button></div>"
         "<script>function geow(){var q=document.getElementById('qw').value.trim();if(!q)return;"
         "fetch('https://nominatim.openstreetmap.org/search?format=json&limit=1&q='+encodeURIComponent(q))"
         ".then(r=>r.json()).then(a=>{if(!a.length){alert('No match');return}"
         "document.getElementById('wxla').value=(+a[0].lat).toFixed(6);"
         "document.getElementById('wxlo').value=(+a[0].lon).toFixed(6);}).catch(()=>alert('Search failed'));}</script>");
  snprintf(b, sizeof(b), "<label>Text line spacing (0-12 px, stacked elements)</label>"
                         "<input name='lgap' value='%d'>", cfg.lineGap);
  h += b;
  h += F("<label>Rain opacity (ground shows through)</label><select name='wxop'>");
  { const char* op[] = {"Solid", "75%", "50%"}; for (int i = 0; i < 3; i++) h += selOpt(i, cfg.wxOpacity, op[i]); }
  h += F("</select><label>Rain loop speed</label><select name='wxspd'>");
  { const int sp[] = {300, 600, 1000, 1500}; const char* sn[] = {"Fast", "Normal", "Slow", "Very slow"};
    for (int i = 0; i < 4; i++) h += selOpt(sp[i], cfg.wxSpeedMs, sn[i]); }
  h += F("</select><label>Rain color scheme (RainViewer)</label><select name='wxcol'>");
  { const char* cs[] = {"Black & White dBZ","Original","Universal Blue","TITAN","The Weather Channel",
                        "Meteored","NEXRAD Level III","Rainbow SELEX-SI","Dark Sky"};
    for (int i = 0; i < 9; i++) h += selOpt(i, cfg.wxColor, cs[i]); }
  h += F("</select><div class='chkgrid'>");
  snprintf(b, sizeof(b), "<div class='chk'><input type='checkbox' name='wxloop'%s>Weather loop</div>"
                         "<div class='chk'><input type='checkbox' name='wxwarn'%s>Weather warnings</div>", chk(cfg.wxLoop), chk(cfg.wxWarn)); h += b;
  snprintf(b, sizeof(b), "<div class='chk'><input type='checkbox' name='wxobs'%s>Weather obs readout</div>"
                         "<div class='chk'><input type='checkbox' name='wxsm'%s>Smoothed rain</div>", chk(cfg.wxObs), chk(cfg.wxSmooth)); h += b;
  snprintf(b, sizeof(b), "<div class='chk'><input type='checkbox' name='wxsn'%s>Snow in own colors</div>", chk(cfg.wxSnow)); h += b;
  h += F("</div><p class='note'>Weather data by <a style='color:#74867e' href='https://www.rainviewer.com/'>RainViewer</a> "
         "(past 2 h, 10-min frames, max zoom 7).</p><label>3D map focus</label><select name='mfoc'>");
  { const char* mf[] = {"Home","Follow closest","Auto-fit"}; for (int i=0;i<3;i++) h += selOpt(i, cfg.mapFocus, mf[i]); }
  h += F("</select><div class='row'><div><label>3D map labels</label><input name='mlab' value='");
  h += String(cfg.mapLabels);
  h += F("'></div><div><label>METAR refresh (min)</label><input name='mref' value='");
  h += String(cfg.metarRefreshMin);
  h += F("'></div></div><label>METAR ICAO (blank = auto-nearest)</label><input name='micao' value='");
  h += htmlEsc(cfg.metarIcao);
  h += F("'><div class='chk'><input type='checkbox' name='zloc'");
  h += chk(cfg.showLocal);
  h += F(">Zulu: show local time under UTC</div></div>");

  h += F("<button>Save &amp; apply</button></form>");

  // ---- WiFi + reboot ----
  h += F("<div class='card'><h3>WiFi</h3><form method='POST' action='/wifi'><label>SSID</label><input name='ssid' value='");
  h += htmlEsc(cfg.ssid);
  h += F("' autocomplete='username'><label>Password</label><input id='wp' name='pass' type='password' autocomplete='current-password'>"
         "<div class='chk'><input type='checkbox' onclick=\"document.getElementById('wp').type=this.checked?'text':'password'\">Show password</div>"
         "<button class='alt'>Update WiFi &amp; reboot</button></form></div>"
         "<form method='POST' action='/reboot'><button class='alt'>Reboot device</button></form>");
  h += F("</body></html>");
  srv.send(200, "text/html", h);
}

// ---- apply the settings form (ported: handleSave) ---------------------------
static void hSave() {
  WebServer& s = srv;
  extern Canvas canvas;
  if (s.hasArg("name"))  strlcpy(cfg.moduleName, s.arg("name").c_str(), sizeof(cfg.moduleName));
  if (s.hasArg("mode") && s.arg("mode") != cfg.modeId) setActiveMode(s.arg("mode").c_str(), canvas);
  if (s.hasArg("role"))  cfg.role     = s.arg("role").toInt();
  bool boardChanged = false;
  if (s.hasArg("board")) {
    int b = s.arg("board").toInt();
    if (b < 0 || b >= N_BOARD_PROFILES) b = -1;
    if (b != cfg.boardOverride) { cfg.boardOverride = (int8_t)b; boardChanged = true; }
  }
  if (s.hasArg("lat"))   cfg.lat      = s.arg("lat").toFloat();
  if (s.hasArg("lon"))   cfg.lon      = s.arg("lon").toFloat();
  if (s.hasArg("range")) cfg.rangeNm  = s.arg("range").toFloat();
  if (s.hasArg("fetch")) cfg.fetchSec = s.arg("fetch").toInt();
  if (s.hasArg("src"))   cfg.source   = s.arg("src").toInt();
  if (s.hasArg("osid"))  strlcpy(cfg.osId,     s.arg("osid").c_str(),  sizeof(cfg.osId));
  if (s.hasArg("ossec")) strlcpy(cfg.osSecret, s.arg("ossec").c_str(), sizeof(cfg.osSecret));
  if (s.hasArg("alkey")) strlcpy(cfg.alKey, s.arg("alkey").c_str(), sizeof(cfg.alKey));
  if (s.hasArg("fakey")) strlcpy(cfg.faKey, s.arg("fakey").c_str(), sizeof(cfg.faKey));
  if (s.hasArg("frkey")) strlcpy(cfg.frKey, s.arg("frkey").c_str(), sizeof(cfg.frKey));
  if (s.hasArg("units")) cfg.units    = s.arg("units").toInt();
  if (s.hasArg("theme")) cfg.theme    = s.arg("theme").toInt();
  if (s.hasArg("uilight")) cfg.uiLight = (s.arg("uilight").toInt() != 0);
  if (s.hasArg("rot"))   cfg.rotDeg   = s.arg("rot").toInt();
  if (s.hasArg("sstep")) cfg.sweepStep= s.arg("sstep").toInt();
  if (s.hasArg("blip"))  cfg.blip     = s.arg("blip").toInt();
  if (s.hasArg("rings")) cfg.rings    = s.arg("rings").toInt();
  if (s.hasArg("lmode")) cfg.labelMode= s.arg("lmode").toInt();
  if (s.hasArg("cmode")) cfg.colorMode= s.arg("cmode").toInt();
  if (s.hasArg("vec"))   cfg.vectorMin= s.arg("vec").toInt();
  if (s.hasArg("amin"))  cfg.altMin   = s.arg("amin").toInt();
  if (s.hasArg("amax"))  cfg.altMax   = s.arg("amax").toInt();
  if (s.hasArg("bright"))cfg.brightness = s.arg("bright").toInt();
  if (s.hasArg("brows")) cfg.bannerRows = s.arg("brows").toInt();
  if (s.hasArg("utc"))   cfg.utcOffMin  = s.arg("utc").toInt();
  // checkboxes: present only when ticked
  cfg.predict      = s.hasArg("pred");
  cfg.arrows       = s.hasArg("arrows");
  cfg.trails       = s.hasArg("trails");
  cfg.sweep        = s.hasArg("sweep");
  cfg.sweepTrail   = s.hasArg("strail");
  cfg.showMap      = s.hasArg("map");
  cfg.showAirports = s.hasArg("apts");
  cfg.showClouds   = s.hasArg("clouds");
  cfg.ringLabels   = s.hasArg("rlab");
  cfg.clock        = s.hasArg("clock");
  cfg.compass      = s.hasArg("comp");
  cfg.degLabels    = s.hasArg("degl");
  cfg.azimuth      = s.hasArg("azim");
  cfg.mapTiles     = s.hasArg("tiles");
  cfg.touchOn      = s.hasArg("touch");
  if (s.hasArg("mstyle")) cfg.mapStyle = s.arg("mstyle").toInt();
  // system toggles
  cfg.emerg        = s.hasArg("emerg");
  cfg.proxAlert    = s.hasArg("prox");
  cfg.fullPath     = s.hasArg("fpath");
  cfg.saveView     = s.hasArg("svview");
  cfg.demo         = s.hasArg("demo");
  cfg.demoOnNoWifi = s.hasArg("dnw");
  cfg.autoLocate   = s.hasArg("aloc");
  cfg.nightDim     = s.hasArg("ndim");
  if (s.hasArg("alnew")) cfg.alertNew    = s.arg("alnew").toInt();
  if (s.hasArg("pmode")) cfg.pathMode    = s.arg("pmode").toInt();
  if (s.hasArg("host"))  strlcpy(cfg.hostname, s.arg("host").c_str(), sizeof(cfg.hostname));
  if (s.hasArg("nst"))   cfg.nightStart  = s.arg("nst").toInt();
  if (s.hasArg("nen"))   cfg.nightEnd    = s.arg("nen").toInt();
  if (s.hasArg("nbr"))   cfg.nightBright = s.arg("nbr").toInt();
  // per-mode options
  cfg.wxLoop   = s.hasArg("wxloop");
  cfg.wxWarn   = s.hasArg("wxwarn");
  cfg.wxObs    = s.hasArg("wxobs");
  cfg.wxSmooth = s.hasArg("wxsm");
  cfg.wxSnow   = s.hasArg("wxsn");
  cfg.radarWx  = s.hasArg("rwx");
  cfg.radarWxLoop = s.hasArg("rwxl");
  if (s.hasArg("wxspd")) cfg.wxSpeedMs = s.arg("wxspd").toInt();
  if (s.hasArg("wxop"))  cfg.wxOpacity = s.arg("wxop").toInt();
  if (s.hasArg("lgap"))  cfg.lineGap   = s.arg("lgap").toInt();
  cfg.wxCustomLoc = s.hasArg("wxcl");
  if (s.hasArg("wxla")) cfg.wxLat = s.arg("wxla").toFloat();
  if (s.hasArg("wxlo")) cfg.wxLon = s.arg("wxlo").toFloat();
  if (s.hasArg("wxcol")) cfg.wxColor = s.arg("wxcol").toInt();
  cfg.showLocal= s.hasArg("zloc");
  if (s.hasArg("wxrng")) cfg.wxRangeKm  = s.arg("wxrng").toInt();
  if (s.hasArg("mfoc"))  cfg.mapFocus   = s.arg("mfoc").toInt();
  if (s.hasArg("mlab"))  cfg.mapLabels  = s.arg("mlab").toInt();
  if (s.hasArg("mref"))  cfg.metarRefreshMin = s.arg("mref").toInt();
  if (s.hasArg("micao")) strlcpy(cfg.metarIcao, s.arg("micao").c_str(), sizeof(cfg.metarIcao));
  if (s.hasArg("dair"))  strlcpy(cfg.depAirport, s.arg("dair").c_str(), sizeof(cfg.depAirport));
  if (s.hasArg("drows")) cfg.depRows    = s.arg("drows").toInt();
  { uint16_t cf = 0, df = 0; char k[6];
    for (int i = 0; i < AF_COUNT; i++) {
      snprintf(k, sizeof(k), "cf%d", i); if (s.hasArg(k)) cf |= (1u << i);
      snprintf(k, sizeof(k), "df%d", i); if (s.hasArg(k)) df |= (1u << i);
    }
    cfg.closestFields = cf; cfg.depFields = df;
  }
  sanitizeConfig(); saveConfig();
  if (boardChanged) {            // panel driver binds at boot -- restart to apply
    srv.send(200, "text/html",
             "<meta http-equiv='refresh' content='8;url=/'>Display type saved. Rebooting&hellip;");
    delay(400); ESP.restart();
    return;
  }
  srv.sendHeader("Location", "/");
  srv.send(303, "text/plain", "saved");
}

static void hWifi() {
  if (srv.hasArg("ssid")) strlcpy(cfg.ssid, srv.arg("ssid").c_str(), sizeof(cfg.ssid));
  if (srv.hasArg("pass")) strlcpy(cfg.pass, srv.arg("pass").c_str(), sizeof(cfg.pass));
  saveConfig();
  srv.send(200, "text/html", "<meta http-equiv='refresh' content='6;url=/'>WiFi saved. Rebooting...");
  delay(400); ESP.restart();
}
static void hReboot() {
  srv.send(200, "text/html", "<meta http-equiv='refresh' content='6;url=/'>Rebooting...");
  delay(400); ESP.restart();
}

// ================= multi-module dashboard (/) =================
// Lists every module discovered on the LAN and lets you set each one's mode,
// flash-identify it, or open its full settings page — all from this one address.
// The browser (on the LAN) talks to each module's API directly; CORS is open.
static void hDash() {
  String h; h.reserve(4200);
  h += F("<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>Flight Deck</title><style>");
  h += uiVars();
  h += F(
    "body{font-family:sans-serif;background:var(--bg);color:var(--fg);max-width:640px;margin:22px auto;padding:0 18px}"
    "h2{color:var(--ac);margin-bottom:2px}.sub{color:var(--dim);font-size:13px;margin-top:0}"
    ".card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:14px 16px;margin-top:14px;display:flex;align-items:center;gap:10px;flex-wrap:wrap}"
    ".nm{font-weight:700;font-size:16px}.ip{font-family:monospace;color:var(--dim);font-size:12px}"
    ".pill{padding:.1em .6em;border-radius:1em;font-size:12px;color:var(--onac);background:var(--ac)}.sat{background:var(--sat);color:var(--fg)}"
    "select{background:var(--inp);border:1px solid var(--line);color:var(--fg);padding:7px;border-radius:6px;font-size:14px}"
    "button,a.btn{background:var(--line);color:var(--fg);border:none;padding:7px 12px;border-radius:6px;font-size:13px;cursor:pointer;text-decoration:none}"
    ".spacer{flex:1}</style></head><body>"
    "<h2>Flight Deck</h2><p class='sub'>every module on the LAN &mdash; set what each one shows.<br>"
    "<a style='color:#39ff8a' href='/settings'>settings</a> &middot; <a style='color:#39ff8a' href='/layout'>layout editor</a></p>"
    "<div id='list'>searching for modules&hellip;</div><p class='sub' id='foot'></p><script>");
  h += F("let modes=[];"
    "function esc(s){return (s||'').replace(/[<>&]/g,c=>({'<':'&lt;','>':'&gt;','&':'&amp;'}[c]));}"
    "function opts(cur){return modes.map(m=>`<option value='${m.id}'${m.id==cur?' selected':''}>${esc(m.name)}</option>`).join('');}"
    "function render(list){if(!list.length){document.getElementById('list').innerHTML=`<div class='card'>no modules found</div>`;return;}"
    "document.getElementById('list').innerHTML=list.map(m=>{let base='http://'+m.ip;"
    "return `<div class='card'><span class='nm'>${esc(m.name)||m.ip}</span> <span class='pill ${m.role=='hub'?'':'sat'}'>${m.role}</span>"
    " <span class='ip'>${m.ip}${m.self?' (this)':''}</span><span class='spacer'></span>"
    "<label class='ip'>mode</label> <select onchange=\"setMode('${m.ip}',this.value)\">${opts(m.mode)}</select>"
    " <button onclick=\"ident('${m.ip}')\">identify</button>"
    " <a class='btn' href='${base}/settings'>settings</a></div>`;}).join('');"
    "document.getElementById('foot').textContent=list.length+' module'+(list.length>1?'s':'')+' \\u00b7 refreshes every 5s';}"
    "function load(){fetch('/api/modules').then(r=>r.json()).then(render).catch(()=>{});}"
    "function setMode(ip,id){fetch('http://'+ip+'/api/mode?id='+encodeURIComponent(id)).then(()=>setTimeout(load,700)).catch(()=>{});}"
    "function ident(ip){fetch('http://'+ip+'/api/identify',{method:'POST'}).catch(()=>{});}"
    "fetch('/api/modes').then(r=>r.json()).then(m=>{modes=m;load();}).catch(()=>load());setInterval(load,5000);"
    "</script></body></html>");
  srv.send(200, "text/html", h);
}

// ================= drag-and-drop layout editor (/layout) =================
static void hLayout() {
  String h; h.reserve(4600);
  h += F("<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>Layout</title><style>");
  h += uiVars();
  h += F(
    "body{font-family:sans-serif;background:var(--bg);color:var(--fg);max-width:520px;margin:20px auto;padding:0 16px}"
    "h2{color:var(--ac);margin:.2em 0}.sub{color:var(--dim);font-size:13px}"
    "select,button{background:var(--inp);color:var(--fg);border:1px solid var(--line);border-radius:6px;padding:8px;font-size:15px}"
    "button{cursor:pointer}#pv{position:relative;width:300px;height:300px;margin:16px auto;background:var(--card);border:1px solid var(--line);overflow:hidden}"
    ".el{position:absolute;transform:translate(-50%,-50%);padding:2px 6px;background:rgba(57,255,138,.15);border:1px solid var(--ac);color:var(--fg);white-space:nowrap;cursor:move;touch-action:none;border-radius:4px}"
    ".el.sel{background:rgba(57,255,138,.4);border-color:var(--fg2)}"
    "#ctl{min-height:44px;font-size:14px}#ctl .r{margin-top:6px;display:flex;gap:8px;align-items:center}"
    "a{color:var(--ac)}</style></head><body>"
    "<h2>Layout editor</h2><p class='sub'>Drag elements on the module preview. Tap one to resize or hide, then Save.</p>"
    "<label>Mode </label><select id='mode'><option value='radar'>Radar</option><option value='closest'>Closest</option>"
    "<option value='departures'>Departures</option><option value='status'>Status</option><option value='zulu'>Zulu clock</option>"
    "<option value='weather'>Weather</option></select>"
    "<div style='display:flex;gap:14px;flex-wrap:wrap;align-items:flex-start;margin-top:12px'>"
    "<div id='pv' style='margin:0'><canvas id='rc' width='300' height='300' style='position:absolute;left:0;top:0'></canvas></div>"
    "<div id='els' style='min-width:150px;font-size:14px'></div></div><div id='ctl'></div>"
    "<button onclick='save()'>Save &amp; apply</button> <span id='msg'></span>"
    "<p class='sub'><a href='/'>&larr; dashboard</a> &middot; <a href='/settings'>settings</a></p>");
  h += F("<script>"
    "const EL=[{i:0,m:'radar',n:'Info banner'},{i:1,m:'radar',n:'Clock'},{i:2,m:'radar',n:'Title'},{i:3,m:'radar',n:'Compass'},"
    "{i:4,m:'closest',n:'Callsign'},{i:5,m:'departures',n:'Header'},{i:6,m:'status',n:'Status block'},"
    "{i:7,m:'zulu',n:'Zulu clock'},{i:8,m:'zulu',n:'METAR'},{i:9,m:'weather',n:'WX banner'},"
    "{i:10,m:'radar',n:'Count'},{i:11,m:'radar',n:'Date'},{i:12,m:'radar',n:'Range'},"
    "{i:13,m:'closest',n:'Bearing dial'},{i:14,m:'zulu',n:'Date'},{i:15,m:'weather',n:'Obs'},"
    // individual ADS-B fields on the Closest page (LE_CLOSEST_AF0 + AF_*)
    "{i:16,m:'closest',n:'Callsign fld'},{i:17,m:'closest',n:'Type fld'},{i:18,m:'closest',n:'Altitude'},"
    "{i:19,m:'closest',n:'Speed'},{i:20,m:'closest',n:'Track'},{i:21,m:'closest',n:'Distance'},"
    "{i:22,m:'closest',n:'Bearing'},{i:23,m:'closest',n:'Route'},{i:24,m:'closest',n:'Squawk'},"
    "{i:25,m:'closest',n:'Category'},"
    // weather conditions + forecast (Open-Meteo)
    "{i:26,m:'weather',n:'Temp now'},{i:27,m:'weather',n:'Feels like'},{i:28,m:'weather',n:'Humidity'},"
    "{i:29,m:'weather',n:'Wind'},{i:30,m:'weather',n:'Pressure'},{i:31,m:'weather',n:'Tomorrow'},"
    "{i:32,m:'weather',n:'Day after'},{i:33,m:'weather',n:'Hourly temps'},{i:34,m:'weather',n:'Sunrise/set'},"
    "{i:35,m:'weather',n:'UV index'},{i:36,m:'closest',n:'LIVE + time left'},{i:37,m:'closest',n:'Progress bar'}];"
    "let L=[],shape=1,mode='radar',sel=-1,drag=null;"
    "const pv=()=>document.getElementById('pv');"
    "function chips(){pv().querySelectorAll('.el').forEach(e=>e.remove());"
    "EL.filter(e=>e.m===mode&&L[e.i]&&L[e.i].on).forEach(e=>{const d=L[e.i];const b=document.createElement('div');b.className='el'+(e.i===sel?' sel':'');"
    "b.dataset.i=e.i;b.style.left=d.x+'%';b.style.top=d.y+'%';b.style.fontSize=(9+d.size*3)+'px';"
    "b.style.color=COLV[d.col||0]||'#e9f3ee';b.textContent=e.n;"
    "b.onpointerdown=sd;pv().appendChild(b);});els();ctl();}"
    // show/hide checklist beside the preview: ticked = element on the screen
    "function els(){const c=document.getElementById('els');"
    "c.innerHTML='<b style=color:#39ff8a>Elements</b>'+EL.filter(e=>e.m===mode).map(e=>{const d=L[e.i]||{};"
    "return `<label style='display:flex;gap:7px;align-items:center;margin-top:6px;cursor:pointer'>"
    "<input type=checkbox ${d.on?'checked':''} onchange='tgl(${e.i},this.checked)' style='margin:0'>${e.n}</label>`;}).join('');}"
    "function tgl(i,v){if(!L[i])return;L[i].on=v?1:0;if(!v&&sel===i)sel=-1;chips();}"
    "function sd(ev){ev.preventDefault();sel=+this.dataset.i;drag=this;"
    "pv().querySelectorAll('.el').forEach(x=>x.classList.remove('sel'));this.classList.add('sel');"
    "this.setPointerCapture(ev.pointerId);this.onpointermove=md;this.onpointerup=ed;ctl();}"
    "function md(ev){if(!drag)return;const r=pv().getBoundingClientRect();"
    "let x=Math.round((ev.clientX-r.left)/r.width*100),y=Math.round((ev.clientY-r.top)/r.height*100);"
    "x=Math.max(0,Math.min(100,x));y=Math.max(0,Math.min(100,y));L[sel].x=x;L[sel].y=y;drag.style.left=x+'%';drag.style.top=y+'%';ctl();}"
    "function ed(){this.onpointermove=null;this.onpointerup=null;drag=null;}"
    "const COLS=['default','white','accent','dim','yellow','orange','red','cyan','green'];"
    "const COLV=['','#fff','#39ff8a','#74867e','#ffe100','#ff9b2f','#ff2f2f','#00e5ff','#00c853'];"
    "function ctl(){const c=document.getElementById('ctl');if(sel<0){c.innerHTML='<span class=sub>Tap an element to select, drag to move.</span>';return;}"
    "const d=L[sel],nm=(EL.find(e=>e.i===sel)||{}).n||'';"
    "c.innerHTML=`<b>${nm}</b><div class=r>x <input type=number min=0 max=100 value=${d.x} style='width:62px' onchange='nx(this.value)'>"
    " y <input type=number min=0 max=100 value=${d.y} style='width:62px' onchange='ny(this.value)'></div>"
    "<div class=r>size <input type=range min=1 max=5 value=${d.size} oninput='szset(this.value)'> <span id=szn>${d.size}</span>"
    "<label><input type=checkbox ${d.on?'checked':''} onchange='vis(this.checked)'> visible</label></div>"
    "<div class=r>color <select onchange='colset(this.value)'>${COLS.map((n,i)=>`<option value=${i}${(d.col||0)==i?' selected':''}>${n}</option>`).join('')}</select></div>`;}"
    "function nx(v){if(sel<0)return;L[sel].x=Math.max(0,Math.min(100,+v));chips();}"
    "function ny(v){if(sel<0)return;L[sel].y=Math.max(0,Math.min(100,+v));chips();}"
    "function colset(v){if(sel<0)return;L[sel].col=+v;const b=pv().querySelector('.el.sel');if(b)b.style.color=COLV[+v]||'#e9f3ee';}"
    "function szset(v){if(sel<0)return;L[sel].size=+v;const b=pv().querySelector('.el.sel');if(b)b.style.fontSize=(9+(+v)*3)+'px';var n=document.getElementById('szn');if(n)n.textContent=v;}"
    "function vis(v){if(sel<0)return;L[sel].on=v?1:0;chips();}"
    "function save(){let b='';for(let i=0;i<L.length;i++){b+=`x${i}=${L[i].x}&y${i}=${L[i].y}&s${i}=${L[i].size}&o${i}=${L[i].on}&c${i}=${L[i].col||0}&`;}"
    "fetch('/api/layout',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:b}).then(()=>{document.getElementById('msg').textContent='saved';});}"
    "function radar(){const cv=document.getElementById('rc');if(!cv)return;const g=cv.getContext('2d');"
    "g.fillStyle='#06090a';g.fillRect(0,0,300,300);if(mode!=='radar')return;const cx=150,cy=140,R=135;"
    "g.lineWidth=1;g.strokeStyle='rgba(0,130,70,.5)';"
    "for(let k=1;k<=3;k++){g.beginPath();g.arc(cx,cy,R*k/3,0,7);g.stroke();}"
    "for(let d=0;d<360;d+=30){const a=d*Math.PI/180;g.beginPath();g.moveTo(cx+Math.sin(a)*(R-6),cy-Math.cos(a)*(R-6));g.lineTo(cx+Math.sin(a)*R,cy-Math.cos(a)*R);g.stroke();}"
    "const t=(Date.now()/18)%360,ra=t*Math.PI/180;g.strokeStyle='#39ff8a';g.beginPath();g.moveTo(cx,cy);g.lineTo(cx+Math.sin(ra)*R,cy-Math.cos(ra)*R);g.stroke();"
    "g.fillStyle='#39ff8a';[[60,-40],[-55,25],[25,70],[-30,-65]].forEach(b=>{g.beginPath();g.arc(cx+b[0],cy+b[1],3,0,7);g.fill();});"
    "g.fillStyle='#e9f3ee';g.font='9px sans-serif';[[60,-40,'QFA8'],[-55,25,'JST9'],[25,70,'VOZ2']].forEach(b=>{g.fillText(b[2],cx+b[0]+5,cy+b[1]+3);});"
    "g.fillStyle='#fff';g.beginPath();g.arc(cx,cy,2,0,7);g.fill();}"
    "setInterval(radar,80);"
    "document.getElementById('mode').onchange=function(){mode=this.value;sel=-1;chips();};"
    "fetch('/api/status').then(r=>r.json()).then(s=>{shape=s.shape;if(s.mode){mode=s.mode;document.getElementById('mode').value=s.mode;}"
    "pv().style.borderRadius=shape==1?'50%':'8px';fetch('/api/layout').then(r=>r.json()).then(d=>{L=d;chips();});});"
    "</script></body></html>");
  srv.send(200, "text/html", h);
}

void portalBegin() {
  srv.on("/",              hDash);
  srv.on("/settings",      hSettings);
  srv.on("/layout",        hLayout);
  srv.on("/api/layout",    hLayoutApi);
  srv.on("/save",          HTTP_POST, hSave);
  srv.on("/locate", []() {                       // IP geolocation on demand
    bool ok = ipLocate();
    srv.sendHeader("Location", "/settings");
    srv.send(303, "text/plain", ok ? "located" : "locate failed");
  });
  srv.on("/wifi",          HTTP_POST, hWifi);
  srv.on("/reboot",        HTTP_POST, hReboot);
  srv.on("/api/modules",   hModules);
  srv.on("/api/modes",     hModes);
  srv.on("/api/mode",      hSetMode);
  srv.on("/api/config",    hConfig);
  srv.on("/api/identify",  HTTP_POST, hIdentify);
  srv.on("/api/status",    hStatus);
  srv.begin();
}
void portalLoop() { srv.handleClient(); }
