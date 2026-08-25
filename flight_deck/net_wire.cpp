// net_wire.cpp — encode/decode the multicast aircraft packet.
#include "net_wire.h"
#include <string.h>

size_t wireEncode(uint8_t* buf, size_t cap, const Fleet& f) {
  int n = f.count; if (n > WIRE_MAX_AC) n = WIRE_MAX_AC;
  size_t need = sizeof(WireHeader) + (size_t)n * sizeof(WireAircraft);
  if (cap < need) return 0;
  WireHeader h { WIRE_MAGIC, WIRE_VERSION, (uint8_t)n, f.homeLat, f.homeLon, f.epoch };
  memcpy(buf, &h, sizeof(h));
  WireAircraft* w = (WireAircraft*)(buf + sizeof(h));
  for (int i = 0; i < n; i++) {
    const Aircraft& a = f.ac[i];
    memset(&w[i], 0, sizeof(WireAircraft));
    strncpy(w[i].hex,    a.hex,    sizeof(w[i].hex) - 1);
    strncpy(w[i].flight, a.flight, sizeof(w[i].flight) - 1);
    w[i].lat = a.lat; w[i].lon = a.lon;
    w[i].altFt_25 = (int16_t)(a.altFt / 25);
    w[i].gs_4  = (uint8_t)constrain(a.gsKt / 4, 0, 255);
    w[i].trk_2 = (uint8_t)((int)a.trackDeg / 2);
    w[i].squawk = (uint16_t)a.squawk;
    w[i].flags = (a.onGround?1:0) | (a.emergency?2:0) | (a.hasTrack?4:0);
  }
  return need;
}

int wireDecode(const uint8_t* buf, size_t len, Fleet& out) {
  if (len < sizeof(WireHeader)) return -1;
  WireHeader h; memcpy(&h, buf, sizeof(h));
  if (h.magic != WIRE_MAGIC || h.version != WIRE_VERSION) return -1;
  int n = h.count; if (n > WIRE_MAX_AC) n = WIRE_MAX_AC;
  if (len < sizeof(WireHeader) + (size_t)n * sizeof(WireAircraft)) return -1;
  out.homeLat = h.homeLat; out.homeLon = h.homeLon; out.epoch = h.epoch;
  const WireAircraft* w = (const WireAircraft*)(buf + sizeof(h));
  for (int i = 0; i < n; i++) {
    Aircraft& a = out.ac[i]; memset(&a, 0, sizeof(a));
    memcpy(a.hex, w[i].hex, sizeof(w[i].hex)); a.hex[7] = 0;
    memcpy(a.flight, w[i].flight, sizeof(w[i].flight)); a.flight[9] = 0;
    a.lat = w[i].lat; a.lon = w[i].lon;
    a.altFt = w[i].altFt_25 * 25;
    a.gsKt  = w[i].gs_4 * 4;
    a.trackDeg = w[i].trk_2 * 2;
    a.squawk = w[i].squawk;
    a.onGround  = w[i].flags & 1;
    a.emergency = w[i].flags & 2;
    a.hasTrack  = w[i].flags & 4;
    a.seenMs = millis();
  }
  out.count = n;
  return n;
}
