// data_adsb.h — the hub's REAL data source (spec §3.4): fetchReadsb/fetchOpenSky
// ported from flight_radar_eosnow.ino. Source picked by cfg.source
// (0 adsb.lol, 1 adsb.fi, 2 airplanes.live, 3 OpenSky). Blocking — call from the
// background fetch task, not the render loop.
#pragma once
#include "aircraft.h"

// fill f with current aircraft (nearest-first, relative to cfg home).
// Returns count; on fetch error keeps f's previous contents and returns f.count.
int hubFetch(Fleet& f);

extern char fetchStatus[48];   // human-readable last-fetch status
extern int  lastHttpCode;
