// net_mesh.cpp — multicast data path + lowest-MAC hub election with heartbeat
// failover (Module 7 §6-7). Scaffold: full UDP + mDNS wiring; election logic is
// implemented in simplified form (extend hello/capability exchange as needed).
#include "net_mesh.h"
#include "net_wire.h"
#include "config.h"
#include "led_status.h"
#include <WiFi.h>
#include <WiFiUdp.h>
#include <ESPmDNS.h>
#include <string.h>

static WiFiUDP   udp;
static IPAddress g_group;
static Role     g_role = ROLE_UNKNOWN;
static uint8_t  g_buf[1500];

static Aircraft g_ac[WIRE_MAX_AC];
static Fleet    g_fleet { g_ac, 0, cfg.lat, cfg.lon, 0 };

static uint32_t g_lastHeartbeatRx = 0;
static uint32_t g_lastHeartbeatTx = 0;
static uint64_t g_myMac = 0;
static uint64_t g_bestMac = 0;            // lowest MAC seen (self or peer)


// send a mesh packet both ways: multicast group + subnet broadcast. Many home
// routers (mesh systems especially) silently filter multicast between WiFi
// clients; broadcast usually survives. Receivers are bound to the port, so
// they accept either; duplicate packets are harmless (handlers are idempotent).
static void meshSend(const uint8_t* buf, size_t len) {
  udp.beginMulticastPacket(); udp.write(buf, len); udp.endPacket();
  IPAddress b = WiFi.broadcastIP();
  if ((uint32_t)b) { udp.beginPacket(b, WIRE_PORT); udp.write(buf, len); udp.endPacket(); }
}

// message tags on the multicast group
#define MSG_HELLO    'H'
#define MSG_BEAT     'B'
#define MSG_DATA     'D'
#define MSG_ANNOUNCE 'A'    // identity beacon: name/mode/role/ip

// ---- peer table (every module announces; all others record it) --------------
#define ANNOUNCE_LEN 54     // 1 tag +8 mac +1 role +4 ip +24 name +16 mode
static MeshPeer  g_peers[12];
static int       g_peerN = 0;
static uint32_t  g_lastAnnounce = 0;

static void upsertPeer(uint64_t mac, uint8_t role, const uint8_t* ip,
                       const char* name, const char* mode, uint32_t now) {
  int idx = -1;
  for (int i = 0; i < g_peerN; i++) if (g_peers[i].mac == mac) { idx = i; break; }
  if (idx < 0) {
    if (g_peerN >= (int)(sizeof(g_peers)/sizeof(g_peers[0]))) return;
    idx = g_peerN++; g_peers[idx].mac = mac;
  }
  MeshPeer& p = g_peers[idx];
  p.role = role; memcpy(p.ip, ip, 4);
  strncpy(p.name, name, sizeof(p.name)-1); p.name[sizeof(p.name)-1] = 0;
  strncpy(p.mode, mode, sizeof(p.mode)-1); p.mode[sizeof(p.mode)-1] = 0;
  p.lastSeen = now;
}
int             meshPeerCount()   { return g_peerN; }
const MeshPeer* meshPeerAt(int i) { return (i >= 0 && i < g_peerN) ? &g_peers[i] : nullptr; }

static uint64_t macToU64() { uint8_t m[6]; WiFi.macAddress(m);
  uint64_t v=0; for (int i=0;i<6;i++) v=(v<<8)|m[i]; return v; }

void meshBegin() {
  g_myMac = macToU64(); g_bestMac = g_myMac;
  g_group.fromString(WIRE_GROUP);
  udp.beginMulticast(g_group, WIRE_PORT);
  if (MDNS.begin(cfg.hostname[0] ? cfg.hostname : cfg.moduleName)) {
    MDNS.addService("flightdeck", "tcp", 80);
    MDNS.addServiceTxt("flightdeck", "tcp", "name", (const char*)cfg.moduleName);
    MDNS.addServiceTxt("flightdeck", "tcp", "mode", (const char*)cfg.modeId);
  }
  // announce presence; role resolves in meshLoop()
  uint8_t hello[9]; hello[0]=MSG_HELLO; memcpy(hello+1,&g_myMac,8);
  meshSend(hello, 9);
  g_role = (cfg.role == 2) ? ROLE_SATELLITE : ROLE_HUB;  // provisional
}

static void sendBeat() {
  uint8_t b[9]; b[0]=MSG_BEAT; memcpy(b+1,&g_myMac,8);
  meshSend(b, 9);
}

// broadcast this module's identity so every other module can list + control it
static void sendAnnounce() {
  uint8_t a[ANNOUNCE_LEN]; memset(a, 0, sizeof(a));
  a[0] = MSG_ANNOUNCE;
  memcpy(a+1, &g_myMac, 8);
  a[9] = (uint8_t)g_role;
  IPAddress ip = WiFi.localIP();
  a[10]=ip[0]; a[11]=ip[1]; a[12]=ip[2]; a[13]=ip[3];
  strncpy((char*)a+14, cfg.moduleName, 23);
  strncpy((char*)a+38, cfg.modeId, 15);
  meshSend(a, ANNOUNCE_LEN);
}

void meshLoop() {
  uint32_t now = millis();
  // receive
  int n = udp.parsePacket();
  if (n > 0) {
    int len = udp.read(g_buf, sizeof(g_buf));
    if (len >= 1) {
      if (g_buf[0]==MSG_DATA) {
        wireDecode(g_buf+1, len-1, g_fleet);
        ledEvent(LED_EV_DATA);               // satellite: blip on fresh traffic
      } else if ((g_buf[0]==MSG_HELLO || g_buf[0]==MSG_BEAT) && len>=9) {
        uint64_t peer; memcpy(&peer, g_buf+1, 8);
        if (g_buf[0]==MSG_BEAT) g_lastHeartbeatRx = now;
        if (cfg.role==0 && peer < g_bestMac) { g_bestMac = peer; }
      } else if (g_buf[0]==MSG_ANNOUNCE && len>=ANNOUNCE_LEN) {
        uint64_t peer; memcpy(&peer, g_buf+1, 8);
        if (peer != g_myMac)                       // record everyone but ourselves
          upsertPeer(peer, g_buf[9], g_buf+10, (char*)g_buf+14, (char*)g_buf+38, now);
      }
    }
  }
  // election (auto): lowest MAC becomes hub. (A lone node is trivially the hub,
  // so a single test board self-promotes immediately.) TODO prefer internet-
  // capable nodes via the hello capability flag in a multi-node deployment.
  if (cfg.role==0) {
    bool shouldHub = (g_bestMac == g_myMac);
    // failover: if we deferred to a hub but heartbeats stopped (~3 missed), retry
    if (!shouldHub && now - g_lastHeartbeatRx > 6500) { g_bestMac = g_myMac; shouldHub = true; }
    g_role = shouldHub ? ROLE_HUB : ROLE_SATELLITE;
  } else {
    g_role = (cfg.role==1) ? ROLE_HUB : ROLE_SATELLITE;
  }
  // hub heartbeat every 2 s
  if (g_role==ROLE_HUB && now - g_lastHeartbeatTx > 2000) { sendBeat(); g_lastHeartbeatTx = now; }

  // identity announce every 3 s so peers can list + control this module
  if (now - g_lastAnnounce > 3000) { sendAnnounce(); g_lastAnnounce = now; }
  // drop peers we haven't heard from in ~12 s
  for (int i = 0; i < g_peerN; ) {
    if (now - g_peers[i].lastSeen > 12000) g_peers[i] = g_peers[--g_peerN];
    else i++;
  }
}

Role meshRole()  { return g_role; }
bool meshIsHub() { return g_role == ROLE_HUB; }

void meshPublishFleet(const Fleet& f) {
  // copy into our own buffer (keep g_fleet.ac pointing at g_ac; don't alias f's array)
  int n = f.count; if (n > WIRE_MAX_AC) n = WIRE_MAX_AC;
  for (int i = 0; i < n; i++) g_ac[i] = f.ac[i];
  g_fleet.count = n; g_fleet.homeLat = f.homeLat; g_fleet.homeLon = f.homeLon; g_fleet.epoch = f.epoch;
  g_buf[0] = MSG_DATA;
  size_t nb = wireEncode(g_buf+1, sizeof(g_buf)-1, g_fleet);
  if (nb) meshSend(g_buf, nb+1);
}

const Fleet& meshFleet() { return g_fleet; }
