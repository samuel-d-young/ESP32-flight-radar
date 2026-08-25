// mode.h — Mode interface + registry (Module 7 §2). The portal only offers modes
// whose minTier the board meets. Selected mode id is stored in cfg.modeId.
#pragma once
#include "canvas.h"
#include "aircraft.h"

struct Mode {
  const char* id;        // "radar","closest","map3d","departures","weather","zulu"
  const char* name;      // portal label
  uint8_t     minTier;   // 0 = any board, 1 = needs PSRAM/framebuffer
  void (*init)(Canvas&);
  void (*render)(Canvas&, const Fleet&);
  void (*onTouch)(Canvas&, const TouchEvent&);   // may be null
};

void        registerMode(const Mode* m);
int         modeCount();
const Mode* modeAt(int i);
const Mode* findMode(const char* id);

const Mode* activeMode();
void        setActiveMode(const char* id, Canvas& cv);   // switches + init()s

// registers every compiled-in mode; defined in mode_registry.cpp
void registerAllModes();
