// maptiles.h — on-device raster map background (Module 1 terrain). Fetches
// CARTO/OSM map tiles over WiFi and decodes them (PNGdec) into an RGB565 image
// reprojected to the radar's projection. Refreshes when home/range/style change.
//
// Requires the "PNGdec" library (bitbank2) via the Arduino Library Manager.
// Without it the module compiles to no-ops and mapBgLive() returns nullptr, so
// the radar just falls back to the vector coastline / baked mapbg.h.
#pragma once
#include <Arduino.h>

void            mapBegin();       // allocate the bg buffer + start the fetch task (call in setup)
const uint16_t* mapBgLive();      // ready RGB565 base-map background (360*360) or nullptr
const uint16_t* wxBgLive();       // latest RGB565 RainViewer precip frame (360*360) or nullptr
int             wxFrameCount();   // baked animation frames (0 = none ready)
const uint16_t* wxFrame(int i);   // frame i (0 = oldest .. count-1 = latest) or nullptr
const char*     wxStatus();       // human-readable fetch state (shown while no frames)
const uint16_t* wxMapLive();      // ground map baked at the weather scope, or nullptr
