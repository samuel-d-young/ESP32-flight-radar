// net_mesh.h — discovery (mDNS), hub election, and the multicast data path
// (Module 7 §5-7). Hub fetches + multicasts; satellites render from packets.
#pragma once
#include <Arduino.h>
#include "aircraft.h"

enum Role { ROLE_UNKNOWN = 0, ROLE_HUB, ROLE_SATELLITE };

// One entry per other module discovered on the LAN (via periodic announces).
struct MeshPeer {
  uint64_t mac;
  uint8_t  role;          // 1 hub, 2 satellite
  uint8_t  ip[4];
  char     name[24];
  char     mode[16];
  uint32_t lastSeen;      // millis() of the last announce
};

void meshBegin();                 // join multicast group, start mDNS, kick election
void meshLoop();                  // service election/heartbeat + receive packets
Role meshRole();
bool meshIsHub();

// discovered peers (this module excluded; add self separately in the portal)
int             meshPeerCount();
const MeshPeer* meshPeerAt(int i);

// hub calls this after each successful fetch to publish the fleet
void meshPublishFleet(const Fleet& f);
// latest fleet available to modes (own fetch if hub, else last packet)
const Fleet& meshFleet();
