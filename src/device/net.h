// Network task: Wi-Fi, time, CoreScope (REST + live WebSocket), geocoding, map tiles, settings web page.
// Runs on core 0. It never touches the model or LVGL: it posts Events for the UI thread to apply.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "app/platform.h"
#include "core/model.h"
#include "store.h"

namespace net {

enum EvType : uint8_t {
  EV_PACKET,
  EV_NODES,
  EV_OBSERVERS,
  EV_DIR_DONE,
  EV_CENTER,
  EV_CHANNELS,
  EV_HISTORY,
  EV_HEALTH,
  EV_SEARCH,
  EV_TILE,
  EV_SETTINGS,     // saved from the web page
  EV_LIST_REMOVE,  // web page removed a My Node (ok=false) or @mention (ok=true)
  EV_PORTAL,       // Wi-Fi setup portal on (ok=true) / off
  EV_TIME,         // clock is valid now
  EV_WIFI_SCAN,    // nearby networks (wifi)
  EV_WIFI_STATUS,  // text = what happened, ok = connected, x = 1 while trying
  EV_FILE,         // RQ_READ answered: text = path, blob = the file's last part (ok = found)
};

struct RawNode {
  std::string key, name, role;
  bool hasLoc = false;
  double lat = 0, lon = 0;
  int64_t last = 0;
};
struct Health {
  std::string key, name, role;
  int64_t last = 0;
  bool hasSnr = false;
  float snr = 0;
  int today = -1, observers = -1;
  bool hasLoc = false;
  double lat = 0, lon = 0;
};

struct WifiNet {
  std::string ssid;
  int rssi = 0;
  bool secure = true;
};

struct Event {
  EvType type;
  st::PacketIn pkt;
  std::vector<RawNode> nodes;
  std::vector<st::Observer> observers;
  std::vector<st::ChannelInfo> channels;
  std::vector<st::ChatMsg> msgs;
  std::vector<Health> health;
  std::string text;
  double lat = 0, lon = 0;
  bool ok = false;
  int z = 0, x = 0, y = 0;
  uint32_t gen = 0;
  uint32_t dataGen = 0;  // which settings (server, area, radius, data source) this was fetched under: see wantDataGen
  std::string style;
  uint16_t *pix = nullptr;  // EV_TILE: 256x256 RGB565 (heap, owned by the receiver)
  bool standIn = false;     // EV_TILE: another map's tile where CARTO's is wanted (core/tilemem.h)
  bool upgrade = false;     // EV_TILE: the answer to an upgrade request
  store::DeviceCfg cfg;
  std::vector<WifiNet> wifi;
  std::string blob;
};

enum ReqType : uint8_t {
  RQ_CONFIG, RQ_CHANNELS, RQ_HISTORY, RQ_HEALTH, RQ_SEARCH, RQ_TILE, RQ_WIFI_SCAN, RQ_WIFI_CONNECT, RQ_CHIP_UPDATE,
  RQ_APPEND,  // SD card: add b (a line) to the file a
  RQ_READ,    // SD card: read the end of file a -> EV_FILE (text = path, blob = contents)
  RQ_CHAT_CLEAR,  // SD card: delete saved chats. a = the chats folder; b = a chat key ("c:..." / "d:...") to clear
                  // just that chat from every file in it, or "" to delete them all
};
struct Req {
  ReqType type;
  std::string a, b;
  std::vector<std::string> keys;
  int z = 0, x = 0, y = 0;
  uint32_t gen = 0;
  uint32_t dataGen = 0;  // RQ_CONFIG: the number these settings were given (see wantDataGen)
  std::string style;
  bool sdFallback = false;  // online first (Map source): if the download fails, try the card
  bool sdTried = false;  // the card worker already looked for this tile: download it, don't look again
  bool upgrade = false;  // the map shows a stand-in for this tile: fetch CARTO's own, and say nothing if that fails (core/tilemem.h)
  store::DeviceCfg cfg;
};

void start(const store::DeviceCfg &cfg);
bool poll(Event *&e);  // UI thread
void request(Req *r);  // UI thread
// UI thread, the moment the server, area, radius or data source is changed (3.1.50): everything the network
// task is still fetching under the settings before is out of date. It stops a node list it is in the middle
// of, and what it posts is numbered, so the UI can leave out what was fetched for the old settings. Until
// 3.1.49 a node list in progress was finished first, and its last pages landed in the list the UI had
// already emptied for the new server: nodes of the old server on the map, and too few of the new one.
void wantDataGen(uint32_t g);
void post(Event *e);   // network task
// ESP32-P4 panels: the Wi-Fi/Bluetooth chip (ESP32-C6) and its firmware. "" when nothing needs doing.
std::string chipNote();
void dropTiles();
void cartoKeySet(bool has, bool day);  // settings changed: say so before the map asks for tiles again (the network task follows)      // forget queued tile requests (view changed)
// Map tile pictures (256 x 256 RGB565, 128 KB each). A handed-back buffer is kept for the next tile (up to 2
// spare) instead of going back to PSRAM, so a day of map use doesn't break PSRAM into small pieces.
uint16_t *tilePixTake();
void tilePixGive(uint16_t *pix, bool keepSpare = true);
void tilePixDropSpares();  // free the kept spares (PSRAM is low)  // keepSpare=false: really free it (PSRAM is low)
uint32_t currentTileGen();
// SD card helpers for the settings web page (network task)
std::vector<std::string> sdListFiles(const std::string &dir);
bool sdReadTail(const std::string &path, size_t maxBytes, std::string &out);
// The log file on the card (3.1.49), for the settings page. previous = the file before the one being written.
bool sdReady();
void *logOpen(bool previous, size_t &size);  // nullptr: there is none
size_t logRead(void *h, uint8_t *dst, size_t max);
void logClose(void *h);
void wifiForgetKept();  // P4: forget the Wi-Fi name and password MESHtop keeps itself (4.0.1)
void resetWifi();      // network task only (web page)

st::ConnState conn();
std::string connMsg();
std::string netInfo();
std::string cardInfo();  // STATUS "Map card": free space, map packs, tiles saved
std::string settingsUrl();
bool timeValid();
bool setTimeFromRadio(uint32_t unixSeconds);  // true if the panel's clock was set from it
// true while Wi-Fi is scanning or joining a network (Bluetooth backs off so they don't fight over the antenna)
bool wifiBusy();

}  // namespace net
