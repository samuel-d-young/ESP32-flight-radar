// portal.h — REST API + central portal served by every module (Module 7 §8).
#pragma once
void portalBegin();
void portalLoop();
bool portalIdentifyActive();   // mode_render can flash the screen while true
bool ipLocate();               // set cfg.lat/lon from IP geolocation (city-level)
