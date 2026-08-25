// acfields.h — the ADS-B field catalogue shared by the customisable list/card
// modes (closest, departures). Every field the data layer decodes is here; a
// mode shows whichever bits the user enabled (cfg.closestFields / cfg.depFields).
#pragma once
#include "aircraft.h"
#include "config.h"
#include "themes.h"     // UNIT_FACTOR / UNIT_NAME
#include <string.h>
#include <stdio.h>

enum { AF_CALL = 0, AF_TYPE, AF_ALT, AF_SPD, AF_TRK, AF_DST, AF_BRG, AF_RTE, AF_SQK, AF_CAT, AF_COUNT };

// short label (form controls) + longer name (settings page)
static const char* const AF_LBL[AF_COUNT]  = { "FLT","TYP","ALT","SPD","TRK","DST","BRG","RTE","SQK","CAT" };
static const char* const AF_NAME[AF_COUNT] = { "Callsign","Type","Altitude","Speed","Track","Distance",
                                               "Bearing","Route","Squawk","Category" };

// render field `fld` of aircraft `a` into val[] (label goes to lbl[4]).
static inline void acField(const Aircraft& a, int fld, char* lbl, char* val, size_t n) {
  strncpy(lbl, (fld >= 0 && fld < AF_COUNT) ? AF_LBL[fld] : "?", 3); lbl[3] = 0;
  switch (fld) {
    case AF_CALL: snprintf(val, n, "%s", a.flight[0] ? a.flight : a.hex); break;
    case AF_TYPE: snprintf(val, n, "%s", a.type[0] ? a.type : "--"); break;
    case AF_ALT:  if (a.onGround) snprintf(val, n, "GND");
                  else            snprintf(val, n, "%d ft", a.altFt); break;
    case AF_SPD:  snprintf(val, n, "%d kt", a.gsKt); break;
    case AF_TRK:  snprintf(val, n, "%03d", (int)a.trackDeg); break;
    case AF_DST:  snprintf(val, n, "%.1f%s", a.distNm * UNIT_FACTOR[cfg.units], UNIT_NAME[cfg.units]); break;
    case AF_BRG:  snprintf(val, n, "%03d", (int)a.bearingDeg); break;
    case AF_RTE:  snprintf(val, n, "%s>%s", (a.orig[0] && a.orig[0] != '?') ? a.orig : "--",
                                            (a.dest[0] && a.dest[0] != '?') ? a.dest : "--"); break;
    case AF_SQK:  snprintf(val, n, "%04d", a.squawk); break;
    case AF_CAT:  { const char* c[] = {"?","light","small","large","heavy","rotor"};
                    snprintf(val, n, "%s", a.sizeClass <= 5 ? c[a.sizeClass] : "?"); } break;
    default:      val[0] = 0;
  }
}
