// data_route.h — flight enrichment: airline name, route with city names,
// aircraft type name, and airline logo bitmaps for the detail pages.
// Sources (portal-configurable): AirLabs, FlightAware AeroAPI, Flightradar24;
// falls back to the free keyless adsbdb.com. Lookups run on a background task,
// one at a time, results cached — modes just call routeFor() every frame.
#pragma once
#include <Arduino.h>

struct RouteInfo {
  char callsign[10];
  char airline[28];        // "Southwest Airlines"
  char alIata[4];          // "WN" — for the logo fetch
  char orig[4],  dest[4];  // IATA
  char origCity[18], destCity[18];
  char typeName[26];       // "Boeing 737 MAX 8"
  bool valid;              // lookup finished (fields may still be partial)
  uint32_t ts;
};

void routeBegin();                              // start the lookup task (in setup)
const RouteInfo* routeFor(const char* callsign, const char* hex);  // cached or nullptr (queues fetch)

// airline logo (via pics.avs.io, decoded to RGB565; black = transparent)
const uint16_t* logoFor(const char* alIata, int& w, int& h);       // ready bitmap or nullptr

// IATA airport position from the baked airports.h table (true if found)
bool airportPos(const char* iata, float& lat, float& lon);
