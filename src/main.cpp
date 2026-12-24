// MESHtop (formerly the ScopeThing panel) for the Elecrow CrowPanel Advance 7" (ESP32-S3)
// Internal names (SCOPETHING_*, the "scopething" settings namespace, /scopething on the SD card) are
// kept on purpose: renaming them would lose saved settings and cached map tiles on update.
// A live CoreScope MeshCore map for your desk: streaks, feed, channels, My Nodes, alerts.
// MIT License. By DudeTested (HamRadioDude).
#include <Arduino.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_rom_sys.h>
#include <sdkconfig.h>
#if CONFIG_IDF_TARGET_ESP32P4
#include <esp32-hal-hosted.h>
#endif
#include <atomic>
#include <Preferences.h>
#include <esp_random.h>
#include <lvgl.h>
#include <sys/time.h>

#include <unordered_map>

// The screen task's stack. Arduino's default is 8 KB. Drawing an emoji goes a few calls deeper into LVGL than
// drawing a letter (label -> glyph -> image -> decoder -> blend), and 3.1.32 crashed once in a way that fits a
// stack running over (FreeRTOS's list code, list.c:183). 12 KB, and the [mem] line now reports how much of every
// task's stack has never been used, so the next log shows whether that was it.
// Measured on a real panel with 3.1.33: the screen task used 9.9 KB of 12 KB, so the old 8 KB did run over.
// 14 KB leaves about 4 KB spare. The 6 KB extra is paid for by the network task (see net.cpp).
SET_LOOP_TASK_STACK_SIZE(14 * 1024);

#include "app/board_name.h"
#include "app/demo.h"
#include "core/stamp.h"
#include "app/platform.h"
#include "app/radio_bridge.h"
#include "core/model.h"
#include "core/companion.h"
#include "core/chatlog.h"
#include "core/textfix.h"
#include "device/ble_radio.h"
#include "device/board.h"
#include "device/net.h"
#include "core/tilemem.h"
#include "device/limits.h"
#include "device/store.h"
#include "ui/ui.h"
#include "device/serial_log.h"  // last: Serial is the tee that also keeps the log for the SD card

#ifndef SCOPETHING_VERSION
#define SCOPETHING_VERSION "2.1.2"
#endif

static st::Model model;
static st::Demo demo;
static st::Companion radio;
static store::DeviceCfg dcfg;
static store::Lists lists;

// ---------------------------------------------------------------- tile cache (UI thread only)
struct TileSlot {
  uint64_t key;
  uint16_t *pix;
  uint32_t used;  // millis() when the map last used it
  uint32_t pass;  // the round of loop() in which the map last used it
  // With a CARTO key: this is another map's tile, shown until CARTO's own has come (core/tilemem.h).
  bool standIn = false;
  uint8_t asked = 0;   // how often CARTO's tile has been asked for
  uint32_t askAt = 0;  // millis() when to ask next
};
static std::vector<TileSlot> tileCache;
// A redraw of the map asks for all its tiles within one round of loop(). So the tiles "on the screen" are the
// ones used in the round of the latest redraw (st::tileOnScreen), for as long as the MAP tab is showing.
static uint32_t loopPass = 1, tilePass = 0;
static uint32_t mapSeenAt = 0;  // millis() when the MAP tab was last the one showing
// Tiles that redraw lacked. They are asked for at the start of the next round, after the cache has let go of
// what the redraw no longer used: with memory tight that is what makes room for them (sendTileRequests()).
static std::vector<net::Req *> tileWanted;
// Give tile memory back when PSRAM is low. The rules, and how they went wrong twice (tiles going black in turn),
// are in core/tilemem.h; the tests play them through for every amount of memory.
//  - under TILE_TRIM_BELOW: tiles the last redraw didn't use (any tile, once another tab has been up for a minute)
//  - under TILE_CRITICAL_BELOW for two seconds: tiles on the screen too, until TILE_MIN_PSRAM is free again
// `tick` is the once-a-second call; the other call is a tile arriving, which never changes the critical state.
static const st::TileLimits &TILE_LIMITS = lim::TILE_LIMITS;
static void trimTiles(bool tick) {
  static st::TileCritical low;
  static bool critical = false;
  size_t freeP = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
  if (tick) critical = low.check(freeP, TILE_LIMITS);
  if (freeP >= lim::TILE_TRIM_BELOW) return;
  net::tilePixDropSpares();  // 128 KB each, and only worth keeping while memory is plentiful
  uint32_t hiddenFor = millis() - mapSeenAt;
  size_t before = tileCache.size(), shownGone = 0;
  for (;;) {
    auto shown = [&](size_t i) { return st::tileOnScreen(tileCache[i].pass, tilePass, hiddenFor); };
    int i = st::tileToDrop(tileCache.size(), heap_caps_get_free_size(MALLOC_CAP_SPIRAM), critical, TILE_LIMITS, shown,
                           [&](size_t k) { return tileCache[k].used; });
    if (i < 0) break;
    shownGone += shown((size_t)i);
    net::tilePixGive(tileCache[i].pix, false);
    tileCache.erase(tileCache.begin() + i);
  }
  if (shownGone)
    Serial.printf("[mem] PSRAM very low (%u free): the map let go of %u tiles it was showing (cache %u to %u)\n", (unsigned)freeP,
                  (unsigned)shownGone, (unsigned)before, (unsigned)tileCache.size());
}
// Squares that show a stand-in: ask for CARTO's own tile, now and then, while the map is up and Wi-Fi is on.
// The answer comes back as an ordinary tile and is swapped in (EV_TILE below). Called once a second.
static void upgradeTiles() {
  if (WiFi.status() != WL_CONNECTED || dcfg.cartoKey.empty()) return;
  uint32_t now = millis(), hiddenFor = now - mapSeenAt;
  int sent = 0;
  for (auto &t : tileCache) {
    if (!t.standIn || !st::tileOnScreen(t.pass, tilePass, hiddenFor) || (int32_t)(now - t.askAt) < 0) continue;
    net::Req *r = new net::Req();
    r->type = net::RQ_TILE;
    r->z = (int)((t.key >> 52) & 0xFF);  // tileKey() backwards
    r->x = (int)((t.key >> 26) & 0x3FFFFFF);
    r->y = (int)(t.key & 0x3FFFFFF);
    r->style = (t.key >> 60) & 1 ? "light" : "dark";
    r->gen = net::currentTileGen();
    r->upgrade = true;
    Serial.printf("[tile] %s %d/%d/%d shows a stand-in: asking for CARTO's own (time %d)\n", r->style.c_str(), r->z, r->x, r->y, t.asked + 1);
    net::request(r);
    if (t.asked < 200) t.asked++;
    t.askAt = now + st::tileUpgradeWaitMs(t.asked);
    if (++sent >= 4) break;
  }
}
static void sendTileRequests() {
  if (tileWanted.empty()) return;
  trimTiles(false);
  for (auto *r : tileWanted) net::request(r);
  tileWanted.clear();
}
static std::unordered_map<uint64_t, uint32_t> tilePending;  // key -> retry-after (millis)
static std::unordered_map<uint64_t, uint32_t> tileMissed;   // key -> when a try last found nothing
using lim::TILE_SLOTS;

static uint64_t tileKey(const std::string &style, int z, int x, int y) {
  uint64_t s = style == "light" ? 1 : 0;
  return (s << 60) | ((uint64_t)z << 52) | ((uint64_t)x << 26) | (uint64_t)y;
}

static void applySettings(const store::DeviceCfg &c, bool first);
static void radioOnlySync(bool force = false);
static uint32_t lastNodesChange = 0;
// A background refresh of the node list arrives in several pages: redraw the map once at the end, not after each
// page (a redraw holds up the screen loop). Flushed anyway after a minute in case the refresh stops partway.
static uint32_t nodesDeferredSince = 0;

class DevicePlatform : public st::Platform {
 public:
  int64_t nowMs() override {
    if (!net::timeValid()) return (int64_t)millis();
    struct timeval tv;
    gettimeofday(&tv, nullptr);
    return (int64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000;
  }
  bool timeValid() override { return net::timeValid(); }
  void localClock(int64_t ms, int &h, int &m, int &s) override {
    time_t t = (time_t)(ms / 1000);
    struct tm lt;
    localtime_r(&t, &lt);
    h = lt.tm_hour;
    m = lt.tm_min;
    s = lt.tm_sec;
  }
  const uint16_t *tile(int z, int x, int y, const std::string &style) override {
    if (style == "none") return nullptr;
    uint64_t k = tileKey(style, z, x, y);
    tilePass = loopPass;
    for (auto &t : tileCache)
      if (t.key == k) {
        t.used = millis();
        t.pass = loopPass;
        return t.pix;
      }
    auto it = tilePending.find(k);
    if (it != tilePending.end() && (int32_t)(millis() - it->second) < 0) return nullptr;
    tilePending[k] = millis() + 90000;  // node-list loading can hold the download queue for half a minute
    net::Req *r = new net::Req();
    r->type = net::RQ_TILE;
    r->z = z;
    r->x = x;
    r->y = y;
    r->style = style;
    r->gen = net::currentTileGen();
    tileWanted.push_back(r);  // sent by sendTileRequests() once this redraw is over
    return nullptr;
  }
  const uint16_t *tilePeek(int z, int x, int y, const std::string &style) override {
    uint64_t k = tileKey(style, z, x, y);
    tilePass = loopPass;
    for (auto &t : tileCache)
      if (t.key == k) {
        t.used = millis();
        t.pass = loopPass;
        return t.pix;
      }
    return nullptr;
  }
  bool tileFailed(int z, int x, int y, const std::string &style) override { return tileMissed.count(tileKey(style, z, x, y)) > 0; }
  void dropTileRequests() override {
    net::dropTiles();
    tilePending.clear();
    for (auto *r : tileWanted) delete r;
    tileWanted.clear();
  }
  void beep(int ms) override { board::beep(ms); }
  void setBacklight(int pct) override { board::backlight(pct * dcfg.brightness / 100); }
  void requestChannels() override {
    if (model.cfg.radioOnly() && !model.cfg.demo) return;  // CoreScope is off
    if (model.cfg.demo) {
      demo.channels(model, nowMs());
      ui::channelsChanged();
      return;
    }
    net::Req *r = new net::Req();
    r->type = net::RQ_CHANNELS;
    net::request(r);
  }
  void requestHistory(const std::string &ch, const std::string &hash) override {
    if (model.cfg.radioOnly() && !model.cfg.demo) return;
    if (model.cfg.demo) {
      demo.history(model, ch, nowMs());
      ui::historyChanged(ch);
      return;
    }
    net::Req *r = new net::Req();
    r->type = net::RQ_HISTORY;
    r->a = ch;
    r->b = hash;
    net::request(r);
  }
  void requestMyNodes() override {
    model.resolveMyNodes();
    if (model.cfg.demo) {
      demo.myCards(model, nowMs());
      ui::myNodesChanged();
      return;
    }
    if (model.cfg.radioOnly() || model.radioFallback) {  // from what your radio knows; nothing goes to CoreScope
      st::radioOnlyCards(model);
      ui::myNodesChanged();
      return;
    }
    net::Req *r = new net::Req();
    r->type = net::RQ_HEALTH;
    r->keys = model.myKeys;
    net::request(r);
  }
  void requestSearch(const std::string &q) override {
    if (model.cfg.demo || model.cfg.radioOnly()) return;  // radio only: the panel searches your contacts itself
    net::Req *r = new net::Req();
    r->type = net::RQ_SEARCH;
    r->a = q;
    net::request(r);
  }
  void saveLists() override { persistLists(); }
  void saveFilter() override { persistLists(); }
  void saveSettings() override {
    dcfg.s = model.cfg;
    store::saveCfg(dcfg);
    store::publish(dcfg, lists, net::connMsg());
  }
  st::ConnState conn() override { return model.cfg.demo ? st::CONN_DEMO : net::conn(); }
  std::string connMsg() override {
    if (model.cfg.demo) return "Demo mode (fake traffic)";
    if (model.radioFallback) return "Map from your radio for now. CoreScope: " + net::connMsg();
    return net::connMsg();
  }
  std::string settingsUrl() override { return net::settingsUrl(); }
  std::string netInfo() override { return net::netInfo(); }
  std::string cardInfo() override { return net::cardInfo(); }
  std::string version() override { return "v" SCOPETHING_VERSION; }
  st::Companion *radio() override { return &::radio; }
  bool radioEnabled() override { return model.cfg.radioOn; }
  void setDataSource(const std::string &mode) override {
    store::DeviceCfg c = dcfg;
    c.s = model.cfg;
    c.s.useCoreScope = mode != "radio";
    c.s.radioOn = mode != "corescope";
    applySettings(c, false);
  }
  void setDimMode(const std::string &mode) override {
    model.cfg.dimMode = mode;
    saveSettings();
  }
  void radioEnable(bool on) override {
    if (!on && model.cfg.radioOnly()) {  // no radio and no CoreScope would leave nothing to show
      setDataSource("corescope");
      ui::radioResult(true, "Radio off. Showing CoreScope only.");
      return;
    }
    model.cfg.radioOn = on;
    saveSettings();
    bleradio::configure(on, model.cfg.radioPin, model.cfg.radioName);
    if (!on) ::radio.setState(st::R_OFF, "Radio off");
    else ::radio.setState(st::R_SCANNING, "Starting Bluetooth...");
  }
  std::string radioPin() override { return std::to_string(model.cfg.radioPin); }
  void setRadioPin(uint32_t pin) override {
    model.cfg.radioPin = pin;
    saveSettings();
    bleradio::configure(model.cfg.radioOn, pin, model.cfg.radioName);
    if (model.cfg.radioOn) ::radio.setState(st::R_SCANNING, "Trying the new PIN...");
  }
  std::string radioName() override { return model.cfg.radioName; }
  std::string chipNote() override { return net::chipNote(); }
  void chipUpdate() override {
    net::Req *r = new net::Req();
    r->type = net::RQ_CHIP_UPDATE;
    net::request(r);
  }
  int webPin() override { return model.cfg.webPin; }
  void clearSavedChats(const std::string &chatKey) override {
    net::Req *r = new net::Req();
    r->type = net::RQ_CHAT_CLEAR;
    r->a = "/scopething/chats";
    r->b = chatKey;
    net::request(r);
  }
  void wifiScan() override {
    net::Req *r = new net::Req();
    r->type = net::RQ_WIFI_SCAN;
    net::request(r);
  }
  void wifiConnect(const std::string &ssid, const std::string &pass) override {
    net::Req *r = new net::Req();
    r->type = net::RQ_WIFI_CONNECT;
    r->a = ssid;
    r->b = pass;
    net::request(r);
  }
  void radioForget() override {
    bleradio::forget();
    ::radio.setState(st::R_SCANNING, "Looking for a radio...");
  }
  bool radioSetupDone() override {
    Preferences p;
    p.begin("scopething", true);
    bool d = p.getBool("rwiz", false);
    p.end();
    return d;
  }
  void setRadioSetupDone(bool d) override {
    Preferences p;
    p.begin("scopething", false);
    p.putBool("rwiz", d);
    p.end();
  }

  static void persistLists() {
    lists.myNodes = model.savedMyNodes;
    lists.mentions = model.savedMentions;
    lists.groupMask = 0;
    for (int i = 0; i < st::G_COUNT; i++)
      if (model.groupOn[i]) lists.groupMask |= 1 << i;
    store::saveLists(lists);
    store::publish(dcfg, lists, net::connMsg());
  }
};
static DevicePlatform plat;

// ---------------------------------------------------------------- settings
static void resolveRepeater() {
  const std::string &want = model.cfg.watchRepeater;
  if (want.empty()) {
    model.repeaterKey.clear();
    model.repeaterName.clear();
    return;
  }
  st::Node *n = model.findByName(want);
  if (n) {
    model.repeaterKey = n->key;
    model.repeaterName = n->name;
    if (n->hasLoc) model.center = {n->lat, n->lon};
  } else {
    model.repeaterKey.clear();
    model.repeaterName = want + " (not found yet)";
    // Ask CoreScope once, then at most every 5 minutes (3.1.53, issue #37). The search's answer calls this again,
    // so a repeater the server doesn't know was searched for about 8 times a second without end, and the queue of
    // searches kept the network task from serving the settings page, where the repeater could be cleared.
    static std::string askedFor;
    static uint32_t askedAt = 0;
    if (want != askedFor || millis() - askedAt >= 5 * 60 * 1000UL) {
      askedFor = want;
      askedAt = millis();
      plat.requestSearch(want);
    }
  }
}

static uint32_t dataGen = 0;  // goes up when the server, area, radius or data source changes (net::wantDataGen)
static void sendConfig() {
  net::Req *r = new net::Req();
  r->type = net::RQ_CONFIG;
  r->dataGen = dataGen;
  r->cfg = dcfg;
  net::request(r);
}

// Where the map is centred from: the area looked up online, an area typed as "lat, lon" (works offline),
// or, with neither (radio only, no Wi-Fi), your radio's own position.
static bool areaLatLon(const std::string &area, double &lat, double &lon) {
  char tail;
  return sscanf(area.c_str(), "%lf , %lf %c", &lat, &lon, &tail) == 2 && lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180 &&
         !(lat == 0 && lon == 0);
}
static void centerOnRadio() {
  if (model.centerKnown || !model.cfg.radioOnly() || !radio.hasSelfLoc || (radio.selfLat == 0 && radio.selfLon == 0)) return;
  if (!model.repeaterKey.empty()) return;
  model.centerKnown = true;
  model.center = {radio.selfLat, radio.selfLon};
  Serial.printf("[area] no area lookup (offline): map centred on your radio (%.4f, %.4f)\n", radio.selfLat, radio.selfLon);
  ui::configChanged();
}

static void applySettings(const store::DeviceCfg &c0, bool first) {
  store::DeviceCfg c = c0;
  if (c.s.radioOnly()) c.s.radioOn = true;  // radio only needs the radio
  bool wasDemo = model.cfg.demo;
  bool wasRadioOnly = model.cfg.radioOnly();
  bool areaChanged = c.s.area != model.cfg.area;
  bool serverChanged = !first && c.s.server != model.cfg.server;
  bool namesChanged = !first && c.s.nameEmoji != model.cfg.nameEmoji;
  bool kbChanged = !first && c.s.kbLayout != model.cfg.kbLayout;
  if (!first && (areaChanged || serverChanged || c.s.radiusMi != model.cfg.radiusMi || c.s.demo != wasDemo || c.s.radioOnly() != wasRadioOnly ||
                 c.s.useCoreScope != model.cfg.useCoreScope)) {
    dataGen++;  // before anything is emptied below: what is still on its way for the old settings is left out (handle())
    net::wantDataGen(dataGen);
  }
  bool cartoChanged = !first && (c.cartoKey != dcfg.cartoKey || c.cartoDay != dcfg.cartoDay || c.mapSrc != dcfg.mapSrc);
  dcfg = c;
  model.cfg = c.s;
  st::emojiInNames() = c.s.nameEmoji;
  model.groupOn[st::G_CONTROL] = c.s.showControl || (lists.groupMask & (1 << st::G_CONTROL));
  if (!first) model.groupOn[st::G_CONTROL] = c.s.showControl;
  setenv("TZ", c.tz.c_str(), 1);
  tzset();
  if (areaChanged) model.areaLabel = c.s.area;
  if (first || areaChanged) {
    double la, lo;
    model.centerKnown = areaLatLon(c.s.area, la, lo);
    if (model.centerKnown && model.repeaterKey.empty()) model.center = {la, lo};
  }
  if (c.s.demo && (!wasDemo || first)) {
    model.feed.clear();
    demo.seed(model, plat.nowMs());
    demo.channels(model, plat.nowMs());
  } else if (!c.s.demo && wasDemo && !first) {
    model.nodes.clear();
    model.nodeIndex.clear();
    model.feed.clear();
    model.channels.clear();
    model.messages.clear();
    model.directoryReady = false;
  }
  // CoreScope switched off or on: nothing from one source stays beside the other
  if (!first && !c.s.demo && c.s.radioOnly() != wasRadioOnly) {
    st::clearForSourceSwitch(model);
    if (c.s.radioOnly()) radioOnlySync(true);
  } else if (serverChanged && !c.s.demo && !c.s.radioOnly()) {
    // a different CoreScope: drop the old server's nodes, feed and channels instead of piling the new ones on top
    st::clearForSourceSwitch(model);
    if (model.radioFeedsMap()) radioOnlySync(true);
  }
  model.resolveMyNodes();
  resolveRepeater();
  if (!first) {
    store::saveCfg(dcfg);
    sendConfig();
    plat.requestMyNodes();
    plat.setBacklight(100);
    plat.dropTileRequests();
    if (cartoChanged) {  // the night map comes from another source now: let go of the tiles drawn from the old one
      net::cartoKeySet(!c.cartoKey.empty(), c.cartoDay);
      for (auto &t : tileCache) net::tilePixGive(t.pix, false);
      tileCache.clear();
      tileMissed.clear();
      ui::mapChanged();
    }
    ui::themeChanged();
    if (namesChanged) ui::namesChanged();
    if (kbChanged) ui::keyboardLayoutChanged();
    ui::configChanged();
  }
  logfile::wanted(c.s.logToSd);
  bleradio::configure(c.s.radioOn, c.s.radioPin, c.s.radioName);
  radio.leaveForPhone = c.s.phoneMode;
  if (!c.s.radioOn) radio.setState(st::R_OFF, "Radio off");
  store::publish(dcfg, lists, net::connMsg());
}

// Radio only: your radio's contacts are the panel's node list (map, My Nodes, search)
static void radioOnlySync(bool force) {
  if (!model.radioFeedsMap()) return;
  centerOnRadio();
  if (st::bridgeContacts(model, radio, force)) {
    lastNodesChange = millis();
    model.resolveMyNodes();
  }
  if (!model.directoryReady && radio.state == st::R_READY) {
    model.markDirectoryReady();
    plat.requestMyNodes();
    ui::mapChanged();
  }
}

// A nod to Michigan's own Physicsduck: on the Michigan CoreScope, the first time the live feed comes up after
// power-on, the panel asks his question once. The phrase, a test tube and a duck: no name, no picture.
static void michiganHello() {
  static bool said = false;
  if (said || model.cfg.demo || !model.cfg.useCoreScope || net::conn() != st::CONN_LIVE) return;
  if (model.cfg.server.find("corescope.timmins.net") == std::string::npos) return;
  said = true;
  ui::radioResult(true, "Wanna see something cool? \xF0\x9F\xA7\xAA\xF0\x9F\xA6\x86");
}

// CoreScope and radio both on, but CoreScope not live for a while (no Wi-Fi, no CoreScope in your area, server
// down): the map uses your radio's contacts and what it hears until CoreScope is live again.
using lim::FALLBACK_AFTER_MS;
static void checkRadioFallback() {
  static uint32_t notLiveSince = 0;
  bool eligible = model.cfg.useCoreScope && model.cfg.radioOn && !model.cfg.demo;
  if (!eligible || net::conn() == st::CONN_LIVE) {
    notLiveSince = 0;
    if (model.radioFallback) {
      model.radioFallback = false;
      Serial.println("[main] CoreScope is live again: map back to CoreScope");
      ui::mapFallbackChanged();
      if (eligible) ui::radioResult(true, "CoreScope is back. The map shows CoreScope again.");
      plat.requestMyNodes();
    }
    return;
  }
  if (!notLiveSince) notLiveSince = st::stamp(millis());
  if (model.radioFallback || radio.state != st::R_READY || millis() - notLiveSince < FALLBACK_AFTER_MS) return;
  model.radioFallback = true;
  Serial.println("[main] CoreScope unreachable: map shows what your radio knows");
  radioOnlySync(true);
  ui::mapFallbackChanged();
  ui::radioResult(false, "Can't reach CoreScope. The map is showing what your radio hears for now.");
  plat.requestMyNodes();
}

static void handleRadio(bleradio::Event *e) {
  switch (e->type) {
    case bleradio::BE_FRAME:
      radio.frame(e->data.data(), e->data.size());
      break;
    case bleradio::BE_CONNECTED:
      radio.devName = e->text;
      radio.connected();
      break;
    case bleradio::BE_DISCONNECTED:
      // NimBLE reasons: 520 = link timed out (radio out of range or starved), 531 = the radio hung up,
      // 534 = we hung up, 574 = never connected
      Serial.printf("[radio] link lost (%s)  internal free %u (lowest %u)\n", e->text.c_str(),
                    (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
      radio.disconnected();
      break;
    case bleradio::BE_STATUS:
      if (radio.state != st::R_READY && radio.state != st::R_SYNCING) radio.setState(e->state, e->text);
      break;
  }
  delete e;
}

// ---------------------------------------------------------------- saved chats (SD card)
static std::string chatFile() {
  return radio.selfKey.size() >= 12 ? "/scopething/chats/" + radio.selfKey.substr(0, 12) + ".txt" : "";
}
static void storeChat(const st::Conv &c, const st::RMsg &m) {
  std::string path = chatFile();
  if (!model.cfg.chatsToSd || model.cfg.demo || path.empty()) return;
  if (model.isUnsaved(st::Model::chatKey(c.isChannel, c.isChannel ? c.title : c.key))) return;  // "don't save this one"
  st::ChatLine l;
  l.isChannel = c.isChannel;
  l.chanName = c.isChannel ? c.title : "";
  l.dmKey = c.isChannel ? "" : c.key;
  l.title = c.title;
  l.ts = m.ts;
  l.mine = m.mine;
  l.who = m.who;
  l.hops = m.hops;
  l.hasSnr = m.hasSnr;
  l.snr = m.snr;
  l.text = m.text;
  net::Req *r = new net::Req();
  r->type = net::RQ_APPEND;
  r->a = path;
  r->b = st::chatLineEncode(l);
  net::request(r);
}
static std::string chatsRestored;  // the radio whose saved chats have been put back
static uint32_t radioReadySince = 0;
static void maybeRestoreChats() {  // once per radio, a few seconds after it's ready (channels loaded)
  if (radio.state != st::R_READY || !model.cfg.chatsToSd || model.cfg.demo || chatFile().empty()) {
    radioReadySince = 0;
    return;
  }
  if (chatsRestored == radio.selfKey) return;
  if (!radioReadySince) radioReadySince = millis();
  if (millis() - radioReadySince < 5000) return;
  chatsRestored = radio.selfKey;
  net::Req *r = new net::Req();
  r->type = net::RQ_READ;
  r->a = chatFile();
  net::request(r);
}
static void restoreChats(const std::string &data) {
  int n = 0;
  for (auto &l : st::chatParseAll(data)) {
    st::RMsg m;
    m.who = l.who;
    m.text = l.text;
    m.ts = l.ts;
    m.mine = l.mine;
    m.hops = l.hops;
    m.hasSnr = l.hasSnr;
    m.snr = l.snr;
    radio.restoreMsg(l.isChannel, l.chanName, l.dmKey, m);
    n++;
  }
  Serial.printf("[chats] %d saved messages put back from %s\n", n, chatFile().c_str());
  if (n) ui::radioChanged();
}

// ---------------------------------------------------------------- network events -> model / UI
static void handle(net::Event *e) {
  using namespace net;
  switch (e->type) {  // fetched for a server, area or radius that has been changed since: leave it out (3.1.50)
    case EV_PACKET:
    case EV_NODES:
    case EV_OBSERVERS:
    case EV_DIR_DONE:
    case EV_CENTER:
    case EV_CHANNELS:
    case EV_HISTORY:
      if (e->dataGen != dataGen) {
        delete e;
        return;
      }
      break;
    default:
      break;
  }
  switch (e->type) {
    case EV_FILE:
      if (e->ok && e->text == chatFile()) restoreChats(e->blob);
      break;
    case EV_PACKET:
      if (!model.cfg.demo) model.handlePacket(e->pkt);
      break;
    case EV_NODES:
    case EV_SEARCH:
      if (model.cfg.demo) break;
      for (auto &n : e->nodes) model.upsertNode(n.key, n.name, n.role, n.hasLoc, n.lat, n.lon, n.last);
      if (e->type == EV_NODES && model.directoryReady) {  // background refresh: one redraw when it's done
        if (!nodesDeferredSince) nodesDeferredSince = st::stamp(millis());
      } else {
        lastNodesChange = millis();  // first load: let the map fill in as pages arrive
      }
      if (e->type == EV_SEARCH) {
        if (!model.cfg.watchRepeater.empty() && model.repeaterKey.empty()) {
          resolveRepeater();
          if (!model.repeaterKey.empty()) ui::configChanged();
        }
        ui::searchChanged();
        ui::mapChanged();
      }
      break;
    case EV_OBSERVERS:
      if (!model.cfg.demo) model.setObservers(std::move(e->observers));
      ui::observersChanged();
      break;
    case EV_DIR_DONE: {
      if (model.cfg.demo) break;
      if (nodesDeferredSince) {
        nodesDeferredSince = 0;
        lastNodesChange = millis();
      }
      bool firstLoad = !model.directoryReady;
      model.markDirectoryReady();
      std::string before = model.repeaterKey;
      resolveRepeater();
      if (model.repeaterKey != before) ui::configChanged();
      if (firstLoad) {
        plat.requestMyNodes();
        plat.requestChannels();
      }
      ui::mapChanged();
      break;
    }
    case EV_CENTER:
      if (e->ok) {
        model.centerKnown = true;
        if (model.repeaterKey.empty()) model.center = {e->lat, e->lon};
        model.areaLabel = e->text;
        if (model.cfg.demo) {
          demo.seed(model, plat.nowMs());
          model.resolveMyNodes();
        }
        ui::configChanged();
      } else {
        model.areaLabel = e->text + " (not found)";
      }
      break;
    case EV_CHANNELS:
      if (!model.cfg.demo) {
        model.setChannels(std::move(e->channels));
        ui::channelsChanged();
      }
      break;
    case EV_HISTORY:
      if (!model.cfg.demo) {
        model.setHistory(e->text, std::move(e->msgs));
        ui::historyChanged(e->text);
      }
      break;
    case EV_HEALTH: {
      std::vector<st::MyNodeCard> cards;
      for (auto &h : e->health) {
        if (!model.isMine(h.key)) continue;  // removed meanwhile
        st::Node *n = model.findKey(h.key);
        st::MyNodeCard c;
        c.key = h.key;
        c.name = !h.name.empty() ? h.name : n ? n->name.str() : h.key.substr(0, 8);
        c.role = !h.role.empty() ? st::parseRole(h.role) : n ? n->role : st::ROLE_UNKNOWN;
        c.last = std::max(h.last, n ? n->last : (int64_t)0);
        c.hasSnr = h.hasSnr;
        c.avgSnr = h.snr;
        c.today = h.today;
        c.observers = h.observers;
        if (h.hasLoc) {
          c.hasLoc = true;
          c.lat = h.lat;
          c.lon = h.lon;
        } else if (n && n->hasLoc) {
          c.hasLoc = true;
          c.lat = n->lat;
          c.lon = n->lon;
        }
        cards.push_back(c);
      }
      // keep cards for My Nodes the server did not answer for
      for (auto &k : model.myKeys)
        if (std::none_of(cards.begin(), cards.end(), [&](auto &c) { return c.key == k; })) {
          st::Node *n = model.findKey(k);
          st::MyNodeCard c;
          c.key = k;
          c.name = n ? n->name.str() : k.substr(0, 8);
          c.role = n ? n->role : st::ROLE_UNKNOWN;
          c.last = n ? n->last : 0;
          if (n && n->hasLoc) {
            c.hasLoc = true;
            c.lat = n->lat;
            c.lon = n->lon;
          }
          cards.push_back(c);
        }
      model.setMyCards(std::move(cards));
      ui::myNodesChanged();
      break;
    }
    case EV_TILE: {
      uint64_t k = tileKey(e->style, e->z, e->x, e->y);
      if (e->ok && e->pix) {
        tilePending.erase(k);
        tileMissed.erase(k);
        bool have = false;  // a second copy of a tile we already hold (asked twice): keep the first
        for (auto &t : tileCache)
          if (t.key == k) {
            have = true;
            t.used = millis();
            t.pass = tilePass;
            if (t.standIn && !e->standIn) {  // CARTO's own tile for a square that showed a stand-in: swap it in
              net::tilePixGive(t.pix, false);
              t.pix = e->pix;
              e->pix = nullptr;
              t.standIn = false;
              ui::mapChanged();
            }
          }
        if (have || e->upgrade) break;  // handle() frees e->pix. (An upgrade for a square the map let go of isn't needed.)
        if (tileCache.size() >= TILE_SLOTS) {
          auto lru = std::min_element(tileCache.begin(), tileCache.end(), [](auto &a, auto &b) { return a.used < b.used; });
          net::tilePixGive(lru->pix);  // kept for the next tile
          tileCache.erase(lru);
        }
        tileCache.push_back({k, e->pix, millis(), tilePass});  // it was asked for by the redraw that is on the screen
        tileCache.back().standIn = e->standIn;
        tileCache.back().askAt = millis() + st::tileUpgradeWaitMs(0);
        trimTiles(false);
        e->pix = nullptr;
        ui::mapChanged();
      } else if (!e->upgrade) {
        tilePending[k] = millis() + 60000;  // failed: retry in a minute
        if (tileMissed.size() > 2000) tileMissed.clear();
        if (tileMissed.emplace(k, millis()).second) ui::mapChanged();  // draw a stretched lower-zoom tile there
      }
      break;
    }
    case EV_SETTINGS:
      applySettings(e->cfg, false);
      break;
    case EV_LIST_REMOVE:
      if (e->ok) {
        for (auto &m : model.savedMentions)
          if (m.first == e->text) {
            model.setMention(m.first, m.second, false);
            break;
          }
      } else {
        model.setMyNode(e->text, "", false);
        plat.requestMyNodes();
      }
      ui::myNodesChanged();
      break;
    case EV_PORTAL:
      ui::showSetup(e->ok, e->text.c_str());
      break;
    case EV_TIME:
      break;
    case EV_WIFI_SCAN: {
      std::vector<ui::WifiItem> items;
      for (auto &w : e->wifi) items.push_back({w.ssid, w.rssi, w.secure});
      ui::wifiScanResult(items);
      break;
    }
    case EV_WIFI_STATUS:
      ui::wifiStatus(e->text, e->ok, e->x != 0);
      break;
  }
  if (e->pix) net::tilePixGive(e->pix);
  delete e;
}

// ---------------------------------------------------------------- Arduino
// TLS (CoreScope API, live feed, map tiles) allocates ~35 KB per connection. This build keeps those
// buffers in internal RAM, which Wi-Fi, Bluetooth and the display also need, so a few connections
// at once could starve the handshake. Big TLS buffers go to PSRAM (what Espressif's
// MBEDTLS_EXTERNAL_MEM_ALLOC option does); small ones stay internal.
extern "C" int mbedtls_platform_set_calloc_free(void *(*)(size_t, size_t), void (*)(void *));
static void *tlsCalloc(size_t n, size_t size) {
  size_t total = n * size;
  if (size && total / size != n) return nullptr;
  // Everything TLS allocates goes to PSRAM first (as Espressif's MBEDTLS_EXTERNAL_MEM_ALLOC does):
  // with the live feed, CoreScope and a tile server connected at once, even the small pieces added up.
  // None of it is DMA memory; the AES/SHA hardware drivers allocate their own internal buffers.
  void *p = heap_caps_calloc(1, total, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!p) p = heap_caps_calloc(1, total, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!p) p = heap_caps_calloc(1, total, MALLOC_CAP_8BIT);
  return p;
}
static void tlsFree(void *p) { heap_caps_free(p); }

// Every failed allocation, with its size and which memory it wanted, so a dip in the [mem] line can be traced
// to its cause. Runs inside the allocator: ROM printf only, and quiet after the first few.
static std::atomic<uint32_t> allocFails{0}, lastFailSize{0}, lastFailCaps{0};
static std::atomic<const char *> lastFailFn{nullptr};  // heap_caps passes a string that lives for good
static void onAllocFailed(size_t size, uint32_t caps, const char *fn) {
  uint32_t n = ++allocFails;
  lastFailSize = (uint32_t)size;
  lastFailCaps = caps;
  lastFailFn = fn;
  if (n <= 20 || n % 100 == 0)
    esp_rom_printf("[mem] allocation failed #%u: %u bytes, %s, in %s\n", (unsigned)n, (unsigned)size,
                   (caps & MALLOC_CAP_SPIRAM) ? "PSRAM" : (caps & MALLOC_CAP_DMA) ? "internal, for DMA" : (caps & MALLOC_CAP_INTERNAL) ? "internal" : "any", fn ? fn : "?");
}

// Which part of the screen loop took longest since the last [mem] line (v3.1.24): a few clock reads a pass.
enum { LP_NET, LP_RADIO, LP_TICK, LP_MAP, LP_DEMO, LP_LOG, LP_PUBLISH, LP_BOARD, LP_DRAW, LP_COUNT };
static const char *const LP_NAME[LP_COUNT] = {"network events", "radio data", "radio tick", "map update", "demo",
                                              "log line", "settings publish", "touch", "drawing the screen"};
static uint32_t lpMax[LP_COUNT] = {0};
// and, since 3.1.43, how much time each part took altogether, and how many passes of the loop were slow:
// the longest pass alone says nothing about how the panel feels the rest of the time
static uint32_t lpSum[LP_COUNT] = {0}, lpPasses = 0, lpDrawOver[3] = {0};  // redraws over 50, 200 and 500 ms
static inline void lpMark(int part, uint32_t &t0) {
  uint32_t now = millis(), d = now - t0;
  if (d > lpMax[part]) lpMax[part] = d;
  lpSum[part] += d;
  if (part == LP_DRAW) {
    lpPasses++;
    if (d > 50) lpDrawOver[0]++;
    if (d > 200) lpDrawOver[1]++;
    if (d > 500) lpDrawOver[2]++;
  }
  t0 = now;
}

void setup() {
  mbedtls_platform_set_calloc_free(tlsCalloc, tlsFree);
#if CONFIG_IDF_TARGET_ESP32P4
  // 4.0.1: on the P4 everything of 128 bytes and more that is simply "allocated" goes to PSRAM (it has 32 MB,
  // 24 MB of it free). Internal memory is what the link to the ESP32-C6 needs, in 9 KB blocks of DMA memory:
  // with 4.0.0 on NashMesh it ran out (lowest 232 bytes) and the link's driver stopped the panel
  // ("assert failed: sdio_rx_get_buffer"). Whatever must be internal asks for that by name and still gets it.
  heap_caps_malloc_extmem_enable(128);
#endif
  heap_caps_register_failed_alloc_callback(onAllocFailed);
  // The screen loop runs above the network task and the card worker (both priority 1 on this core): equal
  // priorities take turns, so a tile decode could cut into a frame. The loop sleeps every pass, so they still
  // get all the time the screen doesn't need. (Espressif's LCD FAQ and LVGL both advise this.)
  vTaskPrioritySet(nullptr, 2);
#if CONFIG_IDF_TARGET_ESP32P4
  Serial.setTxBufferSize(8192);  // the log goes out through a USB-serial chip: don't let a long line hold up the screen
#endif
  Serial.begin(115200);
  // Note: no global PSRAM malloc threshold. Wi-Fi/lwIP/WPA must stay in internal RAM on this build;
  // big app data is put in PSRAM explicitly (PStr, ExtAlloc, LVGL hooks, JSON allocator).
#ifdef MESHTOP_BOARD_NAME
  Serial.println("\nMESHtop v" SCOPETHING_VERSION " for " MESHTOP_BOARD_NAME);
#else  // Linux: the computer's own name for its board
  Serial.print("\nMESHtop v" SCOPETHING_VERSION " for ");
  Serial.println(boardName());
#endif
  {  // why the panel started: the first thing to look for in a log file after "it restarted by itself"
    const char *why = "unknown";
    switch (esp_reset_reason()) {
      case ESP_RST_POWERON: why = "power on"; break;
      case ESP_RST_SW: why = "restart asked for (update, Wi-Fi reset)"; break;
      case ESP_RST_PANIC: why = "crash"; break;
      case ESP_RST_INT_WDT:
      case ESP_RST_TASK_WDT:
      case ESP_RST_WDT: why = "watchdog (something hung)"; break;
      case ESP_RST_BROWNOUT: why = "power dipped too low (brownout)"; break;
      case ESP_RST_DEEPSLEEP: why = "woke from sleep"; break;
      case ESP_RST_EXT: why = "reset button"; break;
      case ESP_RST_USB: why = "USB"; break;
      default: break;
    }
    Serial.printf("[boot] started because: %s\n", why);
  }
  if (!board::begin()) Serial.println("[main] display init failed");

  // Hold a finger on the screen during power-up for ~4 s to forget Wi-Fi
  if (board::touchHeld()) {
    uint32_t t0 = millis();
    while (board::touchHeld() && millis() - t0 < 4000) delay(20);
    if (millis() - t0 >= 4000) {
      Serial.println("[main] touch held at boot: forgetting Wi-Fi");
      WiFi.mode(WIFI_STA);
      WiFi.disconnect(true, true);
      net::wifiForgetKept();
      board::beep(300);
      delay(400);
      board::loop();
    }
  }

  store::load(dcfg, lists);
  logfile::wanted(dcfg.s.logToSd);  // off: what was kept since power-on is dropped
  if (dcfg.s.webPin < 100000 || dcfg.s.webPin > 999999) {  // first start: make the Messages page PIN
    dcfg.s.webPin = 100000 + (int)(esp_random() % 900000);
    store::saveCfg(dcfg);
  }
  model.nowMs = [] { return plat.nowMs(); };
  model.onRoute = [](const st::Route &r) { ui::onRoute(r); };
  model.onAlert = [](const st::Alert &a) { ui::onAlert(a); };
  model.onChatMsg = [](const std::string &c, const st::ChatMsg &m) { ui::onChatMsg(c, m); };
  model.onSaveLists = [] { DevicePlatform::persistLists(); };
  model.savedMyNodes = lists.myNodes;
  model.savedMentions = lists.mentions;
  for (int i = 0; i < st::G_COUNT; i++) model.groupOn[i] = (lists.groupMask >> i) & 1;
  if (!(lists.groupMask & 0x3F)) model.groupOn[st::G_ADVERT] = model.groupOn[st::G_CHANNEL] = true;
  model.areaLabel = dcfg.s.area;
  model.cfg.demo = false;
  applySettings(dcfg, true);
  if (model.cfg.demo) demo.myCards(model, plat.nowMs());
  else
    for (auto &m : lists.myNodes) {  // placeholder cards until the server answers
      st::MyNodeCard c;
      c.key = m.first;
      c.name = m.second;
      model.myCards.push_back(c);
    }

  radio.nowMs = [] { return plat.nowMs(); };
  radio.clockValid = [] { return net::timeValid(); };
  radio.onRadioTime = [](uint32_t t) {
    if (net::setTimeFromRadio(t)) radioOnlySync(true);  // times from the radio now line up with the clock
  };
  radio.write = [](const std::vector<uint8_t> &f) { bleradio::write(f); };
  radio.onChange = [] {
    radioOnlySync();
    ui::radioChanged();
  };
  radio.onHeard = [](const st::HeardPkt &h) {
    if (!model.radioFeedsMap()) return;  // only while CoreScope is off or unreachable
    st::bridgeHeard(model, radio, h);
    if (h.type == 4) lastNodesChange = millis();  // an advert may have added a node
  };
  radio.onMessage = [](const st::Conv &c, const st::RMsg &m) { ui::onRadioMessage(c, m); };
  radio.onStore = storeChat;
  radio.leaveForPhone = model.cfg.phoneMode;
  radio.onResult = [](bool ok, const std::string &t) { ui::radioResult(ok, t); };
  radio.randomBytes = [](uint8_t *b, size_t n) { esp_fill_random(b, n); };  // hardware RNG for private channel keys
  radio.log = [](const std::string &m) { Serial.println(m.c_str()); };
  bleradio::start();
  bleradio::configure(model.cfg.radioOn, model.cfg.radioPin, model.cfg.radioName);

  net::start(dcfg);  // before the UI: the map asks for tiles while it is being built
  sendConfig();
  ui::begin(&model, &plat);
  plat.setBacklight(100);
}

static uint32_t loopMaxMs = 0;  // longest pass of the screen loop (without its sleep) since the last [mem] line
// With "online first" (Map source), the map drawn at start-up comes from the card, because Wi-Fi isn't up yet. Once per
// start, a moment after Wi-Fi has come up, let go of those tiles so the map asks again, online this time.
static void onlineFirstReload() {
  static bool done = false;
  static uint32_t upAt = 0;
  if (done) return;
  if (WiFi.status() != WL_CONNECTED) {
    upAt = 0;
    return;
  }
  if (!upAt) upAt = st::stamp(millis());
  if (millis() - upAt < 3000) return;
  done = true;
  if (dcfg.mapSrc != 1) return;
  Serial.printf("[tile] Wi-Fi is up: loading the map again, online first (%u tiles from the start let go)\n", (unsigned)tileCache.size());
  net::dropTiles();
  for (auto *r : tileWanted) delete r;
  tileWanted.clear();
  tilePending.clear();
  for (auto &t : tileCache) net::tilePixGive(t.pix, false);
  tileCache.clear();
  tileMissed.clear();
  ui::mapChanged();
}

void loop() {
  static uint32_t nextDemo = 0, lastPublish = 0;
  uint32_t loopStart = millis();
  sendTileRequests();  // what the map's redraw in the last round lacked
  loopPass++;
  if (ui::mapOnScreen()) mapSeenAt = millis();
  net::Event *e;
  int n = 0;
  while (n++ < 24 && net::poll(e)) handle(e);
  uint32_t lp = loopStart;
  lpMark(LP_NET, lp);
  bleradio::Event *be;
  // the radio's data: as much as fits in ~10 ms, so a burst (a sync, busy traffic) clears quickly
  // without starving the screen
  uint32_t radioStart = millis();
  n = 0;
  while (n++ < 128 && bleradio::poll(be)) {
    handleRadio(be);
    if (millis() - radioStart > 10) break;
  }
  lpMark(LP_RADIO, lp);
  static uint32_t lastRadioTick = 0;
  if (millis() - lastRadioTick > 1000) {
    lastRadioTick = millis();
    radio.tick();
    maybeRestoreChats();
    checkRadioFallback();
    michiganHello();
  }
  lpMark(LP_TICK, lp);
  // Keep PSRAM from running out, whether or not a new tile arrives (before 3.1.26 the cache was only trimmed
  // when one did, and below 400 KB none does).
  static uint32_t lastTrim = 0;
  if (millis() - lastTrim > 1000) {
    lastTrim = millis();
    trimTiles(true);
    upgradeTiles();
    onlineFirstReload();
  }
  if (nodesDeferredSince && millis() - nodesDeferredSince > 60000) {  // a refresh that never finished
    nodesDeferredSince = 0;
    lastNodesChange = millis();
  }
  if (lastNodesChange && millis() - lastNodesChange > 800) {
    lastNodesChange = 0;
    ui::mapChanged();
  }
  lpMark(LP_MAP, lp);
  if (model.cfg.demo && (int32_t)(millis() - nextDemo) >= 0) nextDemo = millis() + demo.tick(model, plat.nowMs());
  lpMark(LP_DEMO, lp);
#if CONFIG_IDF_TARGET_ESP32P4
  {  // once the link to the ESP32-C6 is up, say which firmware each side runs: a mismatch is the first suspect
    // The C6's own version arrives a moment after the link is up (0.0.0 until then): wait for it, up to 20 s
    static bool said = false;
    static uint32_t upSince = 0;
    if (!said && hostedIsInitialized()) {
      if (!upSince) upSince = st::stamp(millis());
      uint32_t a = 0, b = 0, c = 0, x = 0, y = 0, z = 0;
      hostedGetHostVersion(&a, &b, &c);
      hostedGetSlaveVersion(&x, &y, &z);
      said = x || y || z || millis() - upSince > 20000;
      if (said) Serial.printf("[c6] link to the ESP32-C6 is up: this side %u.%u.%u, the C6's firmware %u.%u.%u (%s)\n", (unsigned)a, (unsigned)b,
                    (unsigned)c, (unsigned)x, (unsigned)y, (unsigned)z, hostedGetSlaveTargetName());
    }
  }
#endif
  static uint32_t lastMem = 0;
  if (millis() - lastMem > 30000) {
    lastMem = millis();
    int slow = 0;
    for (int i = 1; i < LP_COUNT; i++)
      if (lpMax[i] > lpMax[slow]) slow = i;
    Serial.printf("[mem] internal free %u (largest %u, lowest %u)  psram free %u (lowest %u)  nodes %u  tiles %u  chat msgs %u  paths kept %u  radio frames lost %u"
                  "  longest: map redraw %u ms, screen loop %u ms (slowest part: %s %u ms)  failed allocations %u",
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                  (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                  (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM), (unsigned)model.nodes.size(), (unsigned)tileCache.size(),
                  (unsigned)model.chatCount(), (unsigned)model.pathsKept(), (unsigned)bleradio::droppedFrames(), (unsigned)ui::mapRedrawMaxMs(), (unsigned)loopMaxMs, LP_NAME[slow],
                  (unsigned)lpMax[slow], (unsigned)allocFails.load());
    if (allocFails.load()) {
      uint32_t caps = lastFailCaps.load();
      const char *fn = lastFailFn.load();
      Serial.printf(" (latest: %u bytes, %s, in %s)", (unsigned)lastFailSize.load(),
                    (caps & MALLOC_CAP_SPIRAM) ? "PSRAM" : (caps & MALLOC_CAP_DMA) ? "internal, for DMA" : (caps & MALLOC_CAP_INTERNAL) ? "internal" : "any", fn ? fn : "?");
    }
    {  // the least stack each task has ever had left, in bytes: near 0 means it has run over (or nearly)
      static const char *const TASKS[] = {"loopTask", "net", "card", "radio"};
      static const char *const LABEL[] = {"screen", "net", "card", "radio"};
      Serial.print("  stack left:");
      for (int i = 0; i < 4; i++) {
        TaskHandle_t h = xTaskGetHandle(TASKS[i]);
        if (h) Serial.printf(" %s %u", LABEL[i], (unsigned)uxTaskGetStackHighWaterMark(h));
      }
    }
    Serial.println();
    loopMaxMs = 0;
    {
      ui::MapPerf mp;
      ui::mapPerfTake(mp);
      Serial.printf("[draw] last 30 s on %s: %u passes; drawing the screen %u ms in all, %u redraws over 50 ms, %u over 200, %u over 500; of that: "
                    "map picture %u ms (%u times), routes %u ms (%u times, %u lines, up to %d routes at once, %u of %u frames lean, %u kpx asked), "
                    "traffic panel %u ms (%u times); network events %u ms in all, radio %u ms, map update %u ms\n",
                    ui::screenNameForTest(), (unsigned)lpPasses, (unsigned)lpSum[LP_DRAW], (unsigned)lpDrawOver[0], (unsigned)lpDrawOver[1], (unsigned)lpDrawOver[2],
                    (unsigned)mp.mapMs, (unsigned)mp.mapDraws, (unsigned)mp.routesMs, (unsigned)mp.routeDraws, (unsigned)mp.lines, mp.routesMax,
                    (unsigned)mp.leanFrames, (unsigned)mp.frames, (unsigned)mp.dirtyKpx, (unsigned)mp.panelMs, (unsigned)mp.panelDraws,
                    (unsigned)lpSum[LP_NET], (unsigned)(lpSum[LP_RADIO] + lpSum[LP_TICK]), (unsigned)lpSum[LP_MAP]);
      memset(lpSum, 0, sizeof lpSum);
      lpPasses = 0;
      memset(lpDrawOver, 0, sizeof lpDrawOver);
    }
    memset(lpMax, 0, sizeof lpMax);
  }
  lpMark(LP_LOG, lp);
  if (millis() - lastPublish > 5000) {
    lastPublish = millis();
    store::publish(dcfg, lists, plat.connMsg());
  }
  lpMark(LP_PUBLISH, lp);
  board::loop();
  lpMark(LP_BOARD, lp);
  uint32_t wait = lv_timer_handler();
  lpMark(LP_DRAW, lp);
  uint32_t pass = millis() - loopStart;
  if (pass > loopMaxMs) loopMaxMs = pass;
  delay(wait > 5 ? 5 : (wait ? wait : 1));
}
