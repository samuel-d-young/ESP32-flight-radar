// wifi_setup.h — first-boot / no-connection WiFi setup. Brings up a SoftAP with
// a captive config page so you can pick a network and enter the password on any
// phone; saves to LittleFS and reboots. Shown on the panel too.
#pragma once
#include "canvas.h"

// Runs the AP setup portal. Returns true if the user chose "demo mode"
// (or cfg.demoOnNoWifi auto-times-out); reboots itself when creds are saved.
bool wifiSetupRun(Canvas& cv);
