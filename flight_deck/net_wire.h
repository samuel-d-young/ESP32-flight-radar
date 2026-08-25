// net_wire.h — multicast aircraft packet (Module 7 §7 / spec §5.1).
// Binary, little-endian, one UDP datagram per fetch. Hub serializes its fleet;
// satellites deserialize into the same Aircraft/Fleet the modes expect.
#pragma once
#include <Arduino.h>
#include "aircraft.h"

#define WIRE_MAGIC   0xFD01
#define WIRE_VERSION 1
#define WIRE_MAX_AC  40           // ~28 B each => fits one ~1400 B datagram
#define WIRE_GROUP   "239.7.7.7"  // TODO standardise once (spec §9)
#define WIRE_PORT    47007

#pragma pack(push, 1)
struct WireHeader {
  uint16_t magic; uint8_t version; uint8_t count;
  float homeLat, homeLon; uint32_t epoch;
};
struct WireAircraft {
  char    hex[7]; char flight[9];
  float   lat, lon;
  int16_t altFt_25;    // altFt / 25
  uint8_t gs_4;        // kt / 4
  uint8_t trk_2;       // deg / 2
  uint16_t squawk;
  uint8_t flags;       // b0 onGround, b1 emergency, b2 hasTrack
};
#pragma pack(pop)

// serialize up to WIRE_MAX_AC nearest aircraft into buf; returns bytes written.
size_t wireEncode(uint8_t* buf, size_t cap, const Fleet& f);
// parse a datagram into out (its ac[] must hold >= WIRE_MAX_AC). returns count, -1 bad.
int    wireDecode(const uint8_t* buf, size_t len, Fleet& out);
