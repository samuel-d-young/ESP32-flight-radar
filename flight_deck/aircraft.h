// aircraft.h — shared aircraft model + Fleet. Ported from flight_radar_eosnow.ino
// so mode code is unchanged regardless of whether data came from a local fetch
// or a multicast packet (Module 7 §4).
#pragma once
#include <Arduino.h>

#ifndef MAX_AC
#define MAX_AC   60
#endif
#ifndef TRAIL_LEN
#define TRAIL_LEN 8
#endif

struct Aircraft {
  char  flight[10];               // callsign
  char  hex[8];                   // ICAO24 hex
  char  type[6];
  char  orig[5], dest[5];         // route (IATA); "?" = none
  uint8_t sizeClass;              // 0?,1 light,2 small,3 large,4 heavy,5 rotor
  float lat, lon;                 // last reported position
  float distNm, bearingDeg, trackDeg;   // relative to HOME at fetch time
  int   altFt, gsKt, squawk;
  bool  hasTrack, onGround, emergency;
  unsigned long seenMs;           // millis() when the report arrived
  // smooth motion (dead-reckon between updates)
  float blendFromLat, blendFromLon, blendAlpha;
  uint8_t trailN; float trailLat[TRAIL_LEN], trailLon[TRAIL_LEN];
};

// The shared fleet + its guard. A mode receives this by const ref in render().
struct Fleet {
  Aircraft* ac;      // pointer to the ac[] array
  int        count;
  float      homeLat, homeLon;
  uint32_t   epoch;  // fetch/packet timestamp
};
