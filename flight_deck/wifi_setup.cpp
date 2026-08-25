// wifi_setup.cpp — SoftAP captive setup for first boot / lost connection.
//
// Order of operations matters on the ESP32:
//  1. scan networks FIRST (STA mode) and cache the list — scanning while the
//     SoftAP has a client pulls the radio off-channel and drops the client;
//  2. then switch to pure AP mode (no STA retrying in the background, which
//     otherwise makes the AP intermittently invisible);
//  3. run a catch-all DNS server so phones pop the captive-portal page.
#include "wifi_setup.h"
#include "config.h"
#include "common.h"
#include "themes.h"
#include "led_status.h"
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>

static WebServer apSrv(80);
static DNSServer apDns;
static volatile bool g_demoReq = false;   // set by the "demo mode" button

// cached scan results (taken before the AP starts)
static String g_nets;                 // pre-rendered <option> list
static int    g_nNets = 0;

static void apRoot() {
  String h = F("<!doctype html><html><head><meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'><title>WiFi setup</title><style>"
    "body{font-family:sans-serif;background:#06090a;color:#e9f3ee;max-width:420px;margin:24px auto;padding:0 16px}"
    "h2{color:#39ff8a}label{display:block;margin:.7em 0 .2em;color:#74867e}"
    "input,select{width:100%;box-sizing:border-box;background:#0d1412;color:#e9f3ee;border:1px solid #1c2622;border-radius:6px;padding:9px;font-size:15px}"
    "button{margin-top:1em;width:100%;background:#39ff8a;color:#04130a;border:0;border-radius:8px;padding:12px;font-size:16px;font-weight:700}"
    "</style></head><body><h2>Flight Deck &mdash; WiFi setup</h2><form method='POST' action='/save'>"
    "<label>Network</label><select name='ssid'>");
  h += g_nets;
  h += F("</select><label>Or type a network name</label><input name='ssid2' placeholder='(optional)'>"
         "<label>Password</label><input id='pw' name='pass' type='password'>"
         "<label style='display:flex;align-items:center;gap:8px;margin-top:.6em'>"
         "<input type='checkbox' style='width:auto' "
         "onchange=\"document.getElementById('pw').type=this.checked?'text':'password'\">"
         "Show password</label>"
         "<button>Save &amp; reboot</button></form>"
         "<form method='POST' action='/demo' style='margin-top:.5em'>"
         "<button style='background:#1c2622;color:#39ff8a'>Enter demo mode (no WiFi)</button></form>"
         "<p style='color:#74867e;font-size:13px'>The device restarts and joins this network.</p></body></html>");
  apSrv.send(200, "text/html", h);
}

static void apSave() {
  String ss = (apSrv.hasArg("ssid2") && apSrv.arg("ssid2").length()) ? apSrv.arg("ssid2") : apSrv.arg("ssid");
  strlcpy(cfg.ssid, ss.c_str(), sizeof(cfg.ssid));
  strlcpy(cfg.pass, apSrv.arg("pass").c_str(), sizeof(cfg.pass));
  saveConfig();
  apSrv.send(200, "text/html", "<meta http-equiv='refresh' content='4;url=/'>Saved. Rebooting&hellip;");
  delay(600); ESP.restart();
}

// captive-portal probes (generate_204, hotspot-detect, ncsi…) → redirect to us
static void apDemo() {
  apSrv.send(200, "text/html", "<meta http-equiv='refresh' content='2;url=/'>Starting demo mode&hellip;");
  g_demoReq = true;                    // wifiSetupRun loop picks this up and returns
}

static void apRedirect() {
  apSrv.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
  apSrv.send(302, "text/plain", "");
}

bool wifiSetupRun(Canvas& cv) {
  ledSetupPortal(true);                 // amber double-blink for the whole portal
  // 1) scan while still in STA mode, cache the list
  cv.fillScreen(C_BLACK);
  cv.textC(cv.cx(), cv.cy() - 8, "WiFi setup", TH.accent, 2);
  cv.textC(cv.cx(), cv.cy() + 16, "scanning networks...", C_WHITE, 1);
  cv.flush();
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(true, true);        // stop any background reconnect attempts
  delay(150);
  int n = WiFi.scanNetworks();
  g_nets = ""; g_nNets = 0;
  for (int i = 0; i < n && i < 20; i++) { g_nets += "<option>" + WiFi.SSID(i) + "</option>"; g_nNets++; }
  WiFi.scanDelete();
  Serial.printf("[wifi] setup portal: %d networks cached\n", g_nNets);

  // 2) pure AP mode — no STA activity to knock the AP off the air
  WiFi.mode(WIFI_AP);
  delay(100);
  WiFi.softAPConfig(IPAddress(192,168,4,1), IPAddress(192,168,4,1), IPAddress(255,255,255,0));
  bool ok = WiFi.softAP("FlightDeck-Setup", nullptr, 1 /*channel*/, 0 /*visible*/, 4);
  IPAddress ip = WiFi.softAPIP();
  Serial.printf("[wifi] softAP %s, ip=%s\n", ok ? "up" : "FAILED", ip.toString().c_str());

  cv.fillScreen(C_BLACK);
  cv.textC(cv.cx(), cv.cy() - 46, "WiFi setup", TH.accent, 2);
  cv.textC(cv.cx(), cv.cy() - 16, "Join WiFi network:", C_WHITE, 1);
  cv.textC(cv.cx(), cv.cy(),      "FlightDeck-Setup", TH.accent, 2);
  cv.textC(cv.cx(), cv.cy() + 26, "then open", C_WHITE, 1);
  cv.textC(cv.cx(), cv.cy() + 40, ip.toString().c_str(), TH.accent, 2);
  cv.textC(cv.cx(), cv.cy() + 58, cfg.demoOnNoWifi ? "or wait for demo..." : "or tap Demo mode", TH.dim, 1);
  cv.flush();

  // 3) captive DNS: answer every lookup with our IP so the sign-in page pops
  apDns.setErrorReplyCode(DNSReplyCode::NoError);
  apDns.start(53, "*", ip);

  apSrv.on("/", apRoot);
  apSrv.on("/save", HTTP_POST, apSave);
  apSrv.on("/demo", HTTP_POST, apDemo);
  apSrv.onNotFound(apRedirect);       // catch generate_204 & friends
  apSrv.begin();
  uint32_t t0 = millis();
  for (;;) {
    apDns.processNextRequest(); apSrv.handleClient(); ledLoop();
    if (g_demoReq) return true;                                   // user chose demo
    if (cfg.demoOnNoWifi && WiFi.softAPgetStationNum() == 0 &&
        millis() - t0 > 8000) return true;                        // auto-demo if no one is configuring
    delay(2);
  }
}
