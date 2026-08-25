// mode_registry.cpp — the registry + active-mode switching.
#include "mode.h"
#include "config.h"
#include <string.h>

#define MAX_MODES 12
static const Mode* g_modes[MAX_MODES];
static int         g_count = 0;
static const Mode* g_active = nullptr;

void registerMode(const Mode* m) {
  if (g_count < MAX_MODES) g_modes[g_count++] = m;
}
int         modeCount()      { return g_count; }
const Mode* modeAt(int i)    { return (i >= 0 && i < g_count) ? g_modes[i] : nullptr; }
const Mode* activeMode()     { return g_active; }

const Mode* findMode(const char* id) {
  for (int i = 0; i < g_count; i++)
    if (!strcmp(g_modes[i]->id, id)) return g_modes[i];
  return nullptr;
}

void setActiveMode(const char* id, Canvas& cv) {
  const Mode* m = findMode(id);
  if (!m) return;
  g_active = m;
  strncpy(cfg.modeId, id, sizeof(cfg.modeId) - 1);
  cfg.modeId[sizeof(cfg.modeId) - 1] = 0;
  if (m->init) m->init(cv);
}

// each mode file defines its registrar; called once at boot.
void register_mode_radar();
void register_mode_closest();
void register_mode_weather();
void register_mode_map3d();
void register_mode_zulu();
void register_mode_departures();
void register_mode_status();
void register_mode_options();

void registerAllModes() {
  register_mode_radar();
  register_mode_closest();
  register_mode_weather();
  register_mode_map3d();
  register_mode_zulu();
  register_mode_departures();
  register_mode_status();
  register_mode_options();
}
