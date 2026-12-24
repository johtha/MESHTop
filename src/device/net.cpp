#include "net.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#if __has_include(<ESPmDNS.h>)  // absent where platformio.ini ignores the library
#include <ESPmDNS.h>
#define ST_HAS_MDNS 1
#endif
#include <FS.h>
#include <HTTPClient.h>
#include "sdfs.h"
#include <SPI.h>
#include <NetworkClientSecure.h>
#include <WebSocketsClient.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <WiFiManager.h>
#include <Preferences.h>
#include <nvs.h>
#include <esp_vfs_fat.h>
#if !CONFIG_IDF_TARGET_ESP32P4
#include <esp_phy_init.h>  // the P4 has no radio of its own
#endif
#if CONFIG_IDF_TARGET_ESP32P4
#include <esp32-hal-hosted.h>
#endif
#include <esp_attr.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include <sys/time.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <deque>
#include <map>
#include <mutex>

#include "web.h"
#include "limits.h"
#include "core/nodefile.h"
#include "core/server.h"
#include "core/stamp.h"
#include "net_int.h"
#include "core/tiles.h"
#include "device/serial_log.h"  // last: Serial is the tee that also keeps the log for the SD card

extern const uint8_t ca_bundle_start[] asm("_binary_data_x509_crt_bundle_start");
extern const uint8_t ca_bundle_end[] asm("_binary_data_x509_crt_bundle_end");

#ifndef SCOPETHING_VERSION
#define SCOPETHING_VERSION "2.1.2"
#endif

namespace net {

const char *UA = "MESHtop/" SCOPETHING_VERSION " (CrowPanel; +https://github.com/HamRadioDude/MESHTop)";
static const char *PORTAL_SSID = "MESHtop-Setup";

QueueHandle_t evQ, rqQ, sdQ;
static std::atomic<uint8_t> connState{st::CONN_WAIT};
static std::atomic<bool> clockOk{false};
std::atomic<uint32_t> tileGen{1};
static std::mutex msgMtx;
static std::string msg = "Starting";

store::DeviceCfg cfg;
static WiFiManager wm;
static WebSocketsClient ws;
NetworkClientSecure tlsApi, tlsTile;
NetworkClient plainApi, plainTile;

static void setStatus(st::ConnState s, const std::string &m) {
  connState = s;
  std::lock_guard<std::mutex> g(msgMtx);
  msg = m;
}
st::ConnState conn() { return (st::ConnState)connState.load(); }
std::string connMsg() {
  std::lock_guard<std::mutex> g(msgMtx);
  return msg;
}
bool timeValid() { return clockOk; }
// No internet time yet (no Wi-Fi, radio only): take the clock from your MeshCore radio. Internet time still
// corrects it later if Wi-Fi comes up.
bool setTimeFromRadio(uint32_t t) {
  if (clockOk || t < 1735689600u) return false;  // already set, or the radio's clock isn't set either
  struct timeval tv = {(time_t)t, 0};
  settimeofday(&tv, nullptr);
  clockOk = true;
  Serial.printf("[clock] set from your radio: %u\n", (unsigned)t);
  return true;
}
static std::atomic<int> wifiBusyN{0};
struct WifiBusy {
  WifiBusy() { wifiBusyN++; }
  ~WifiBusy() { wifiBusyN--; }
};
bool wifiBusy() { return wifiBusyN.load() > 0; }
std::atomic<bool> sdOkPub{false};
std::mutex sdInfoMtx;
// STATUS "Map card" line (the net task writes it, the UI reads it)
std::string sdInfo = "Looking for a card...";
std::string netInfo() {
  if (WiFi.status() != WL_CONNECTED) return "Wi-Fi not connected";
  char b[96];
  snprintf(b, sizeof b, "%s  %d dBm  %s", WiFi.SSID().c_str(), WiFi.RSSI(), WiFi.localIP().toString().c_str());
  return b;
}
std::string cardInfo() {
  std::lock_guard<std::mutex> g(sdInfoMtx);
  return sdInfo;
}
std::string settingsUrl() {
  if (WiFi.status() != WL_CONNECTED) return "http://192.168.4.1";
  return std::string("http://") + WiFi.localIP().toString().c_str();
}

// Queues are created on first use, so callers never depend on start() having run first
// (the UI asks for map tiles while it is still being built).
void ensureQueues() {
  static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
  if (evQ && rqQ && sdQ) return;
  QueueHandle_t e = xQueueCreate(96, sizeof(Event *)), r = xQueueCreate(96, sizeof(Req *)), t = xQueueCreate(96, sizeof(Req *));
  portENTER_CRITICAL(&mux);
  if (!evQ) evQ = e;
  else vQueueDelete(e);
  if (!rqQ) rqQ = r;
  else vQueueDelete(r);
  if (!sdQ) sdQ = t;
  else vQueueDelete(t);
  portEXIT_CRITICAL(&mux);
}

static std::atomic<uint32_t> wantedGen{0}, activeGen{0};  // settings asked for by the UI; settings this task works under
void wantDataGen(uint32_t g) { wantedGen = g; }
static bool superseded() { return wantedGen.load() != activeGen.load(); }
static bool dirStopped = false;  // the node list was stopped because the settings changed: not a failure

void post(Event *e) {
  e->dataGen = activeGen;
  ensureQueues();
  if (xQueueSend(evQ, &e, e->type == EV_PACKET ? 0 : pdMS_TO_TICKS(200)) != pdTRUE) {
    if (e->pix) tilePixGive(e->pix);
    delete e;
  }
}
bool poll(Event *&e) {
  ensureQueues();
  return xQueueReceive(evQ, &e, 0) == pdTRUE;
}
void request(Req *r) {
  ensureQueues();
  // map tiles go to the card worker first: reading the card must never wait behind a slow download
  bool card = (r->type == RQ_TILE && !r->sdTried) || r->type == RQ_APPEND || r->type == RQ_READ || r->type == RQ_CHAT_CLEAR;
  QueueHandle_t q = card ? sdQ : rqQ;
  // a settings change must not be lost to a full queue (the node list waits for it: wantDataGen)
  if (xQueueSend(q, &r, r->type == RQ_CONFIG ? pdMS_TO_TICKS(300) : 0) != pdTRUE) delete r;
}
void dropTiles() { tileGen++; }
uint32_t currentTileGen() { return tileGen; }

// ================================================================ helpers
// JSON documents (node pages hold thousands of small strings) go to external PSRAM
struct PsramJsonAllocator : ArduinoJson::Allocator {
  void *allocate(size_t n) override {
    void *p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? p : malloc(n);
  }
  void deallocate(void *p) override { heap_caps_free(p); }
  void *reallocate(void *p, size_t n) override {
    void *q = heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return q ? q : realloc(p, n);
  }
};
static PsramJsonAllocator psramJson;
struct PDoc : JsonDocument {
  PDoc() : JsonDocument(&psramJson) {}
};

static double num(JsonVariantConst v, double def = NAN) {
  if (v.is<double>() || v.is<long>() || v.is<int>()) return v.as<double>();
  if (v.is<const char *>()) {
    const char *s = v.as<const char *>();
    char *end = nullptr;
    double d = strtod(s, &end);
    if (end != s) return d;
  }
  return def;
}
static std::string str(JsonVariantConst v) {
  if (v.is<const char *>()) return v.as<const char *>();
  if (v.is<long>() || v.is<double>()) {
    char b[32];
    snprintf(b, sizeof b, "%g", v.as<double>());
    return b;
  }
  return "";
}
static bool validLL(double lat, double lon) {
  return !std::isnan(lat) && !std::isnan(lon) && std::fabs(lat) <= 90 && std::fabs(lon) <= 180 && !(lat == 0 && lon == 0);
}
static int64_t daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int64_t)doe - 719468;
}
static int64_t parseTime(JsonVariantConst v) {
  if (v.is<double>() || v.is<long>()) {
    double d = v.as<double>();
    return (int64_t)(d > 1e12 ? d : d * 1000);
  }
  if (!v.is<const char *>()) return 0;
  const char *s = v.as<const char *>();
  int Y, M, D, h = 0, mi = 0;
  double sec = 0;
  if (sscanf(s, "%d-%d-%d%*c%d:%d:%lf", &Y, &M, &D, &h, &mi, &sec) < 3) return 0;
  int64_t t = (daysFromCivil(Y, M, D) * 86400 + h * 3600 + mi * 60) * 1000 + (int64_t)(sec * 1000);
  const char *tz = strpbrk(s + 10, "Z+-");
  if (tz && (*tz == '+' || *tz == '-')) {
    int th = 0, tm = 0;
    if (sscanf(tz + 1, "%d:%d", &th, &tm) >= 1) t -= (*tz == '+' ? 1 : -1) * (int64_t)(th * 60 + tm) * 60000;
  }
  return t;
}
static std::string urlEnc(const std::string &s) {
  std::string o;
  char b[4];
  for (unsigned char c : s) {
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
    else {
      snprintf(b, sizeof b, "%%%02X", c);
      o += b;
    }
  }
  return o;
}
// Radio only: CoreScope is never contacted. Enforced at the two places every CoreScope request goes
// through (getJson for the REST API, startWs for the live feed); tools/privacy_check.py checks both.
static bool coreScopeOff() { return cfg.s.radioOnly(); }

static std::string base() {
  std::string s = st::cleanServer(cfg.s.server);  // settings saved before 3.1.41 may hold a pasted page address
  if (s.rfind("http", 0) != 0) s = "https://" + s;
  return s;
}

// Response bodies are downloaded whole into PSRAM by HTTPClient (which handles Content-Length,
// chunked and close-delimited replies), then parsed from memory.
// A plain PSRAM buffer that grows by asking for a bigger block and gives up cleanly when it can't get one
// (the vector it replaces aborted). No heap-size checks: those walk all of PSRAM and starve the display.
struct PBuf {
  char *p = nullptr;
  size_t n = 0, cap = 0;
  ~PBuf() { heap_caps_free(p); }
  char *data() const { return p; }
  size_t size() const { return n; }
  bool empty() const { return n == 0; }
  bool reserve(size_t c) {
    if (c <= cap) return true;
    char *q = (char *)heap_caps_malloc(c, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);  // PSRAM only, never internal RAM
    if (!q) return false;
    if (n) memcpy(q, p, n);
    heap_caps_free(p);
    p = q;
    cap = c;
    return true;
  }
};

class PsramSink : public Stream {
 public:
  PBuf buf;
  size_t cap = 6 * 1024 * 1024;
  bool overflow = false, noMem = false;
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t *d, size_t n) override {
    if (buf.size() + n > cap) {
      overflow = true;
      return 0;
    }
    if (buf.size() + n > buf.cap && !buf.reserve(std::min(cap, std::max(buf.cap * 2, buf.size() + n)))) {
      overflow = true;  // no room in PSRAM for this reply: give up on it instead of crashing
      noMem = true;
      return 0;
    }
    memcpy(buf.p + buf.n, d, n);
    buf.n += n;
    return n;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
};

// readBody() (reads a reply without starving the other tasks) is in net_int.h: net_card.cpp uses it too.

static int getJson(const std::string &url, JsonDocument &doc, const JsonDocument *filter, int timeoutMs = 15000) {
  if (coreScopeOff() && url.rfind(base(), 0) == 0) return -100;  // radio only: CoreScope stays untouched
  HTTPClient http;
  bool tls = url.rfind("https", 0) == 0;
  // Each secure connection holds ~40 KB of internal RAM. With the live feed open too, a kept-alive tile
  // connection plus this one left Wi-Fi with almost nothing (seen: 288 bytes, then a freeze). Close it first.
  if (tls && tlsTile.connected()) tlsTile.stop();
  if (tls) tlsApi.setCACertBundle(ca_bundle_start, ca_bundle_end - ca_bundle_start);
  http.setReuse(false);
  if (!http.begin(tls ? (NetworkClient &)tlsApi : plainApi, url.c_str())) return -1;
  http.useHTTP10(true);  // no chunked bodies; readBody() reads to Content-Length or close
  http.setUserAgent(UA);
  http.addHeader("Accept", "application/json");
  http.addHeader("Accept-Encoding", "identity");
  http.setTimeout(timeoutMs);
  http.setConnectTimeout(8000);
  uint32_t t0 = millis();
  int code = http.GET();
  if (code == 200) {
    PsramSink sink;
    int len = http.getSize();
    size_t first = len > 0 && len < (int)sink.cap ? len + 1 : 64 * 1024;
    if (!sink.buf.reserve(first)) sink.buf.reserve(64 * 1024);  // grows as it can
    int got = readBody(http, sink, len, timeoutMs);
    DeserializationError err = DeserializationError::EmptyInput;
    if (!sink.buf.empty())
      err = filter ? deserializeJson(doc, (const char *)sink.buf.data(), sink.buf.size(), DeserializationOption::Filter(*filter))
                   : deserializeJson(doc, (const char *)sink.buf.data(), sink.buf.size());
    Serial.printf("[http] %s: %u bytes (expected %d, write %d) in %u ms, JSON %s\n", url.c_str(), (unsigned)sink.buf.size(), len, got,
                  (unsigned)(millis() - t0), err.c_str());
    if (err) {
      if (!sink.buf.empty()) {
        char head[81];
        size_t n = std::min<size_t>(80, sink.buf.size());
        memcpy(head, sink.buf.data(), n);
        head[n] = 0;
        for (size_t i = 0; i < n; i++)
          if ((unsigned char)head[i] < 32) head[i] = '.';
        Serial.printf("[http] starts: %s\n", head);
      }
      code = sink.noMem ? -30 : sink.overflow ? -3 : -2;  // -30: not enough memory for this reply
      // -40: a web page instead of data. Most often a bot check (Anubis and the like) in front of the server, which
      // wants a browser to run its script first (issue #33). Not tried again: it answers the same every time.
      size_t i = 0;
      const char *b = (const char *)sink.buf.data();
      while (i < sink.buf.size() && i < 16 && isspace((unsigned char)b[i])) i++;
      if (!sink.noMem && i < sink.buf.size() && b[i] == '<') code = -40;
    }
  }
  http.end();
  if (code != 200) {
    char tlsErr[100] = "";
    if (tls && code < 0) tlsApi.lastError(tlsErr, sizeof tlsErr);
    Serial.printf("[http] %s -> %d%s%s  internal free %u (largest %u, lowest %u)\n", url.c_str(), code, tlsErr[0] ? "  tls: " : "", tlsErr,
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                  (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
  }
  return code;
}

// What the status line says when the server sent a web page instead of data (code -40)
static const char *BOT_CHECK = "The server sent a web page, not data: it may be asking for a browser check (bot protection). Ask its owners to let /api through.";

// Connection problems (a TLS handshake that didn't finish, a dropped or stalled socket, a busy server)
// are usually momentary: try twice more, a little later, before reporting a failure.
static int getJsonRetry(const std::string &url, JsonDocument &doc, const JsonDocument *filter, int timeoutMs = 15000) {
  int code = 0;
  for (int attempt = 0; attempt < 3; attempt++) {
    if (attempt) {
      Serial.printf("[http] retrying (%d/2) in %d s\n", attempt, attempt * 2);
      vTaskDelay(pdMS_TO_TICKS(2000 * attempt));
    }
    code = getJson(url, doc, filter, timeoutMs);
    bool transient = code == -1 || code == -2 || code == -4 || code == -5 || code == -7 || code == -8 || code == -11 || code >= 500;
    if (!transient) break;
  }
  return code;
}

// ================================================================ parsing
static RawNode rawNode(JsonObjectConst o) {
  RawNode n;
  n.key = str(o["public_key"]);
  if (n.key.empty()) n.key = str(o["pubKey"]);
  for (auto &c : n.key) c = (char)tolower(c);
  n.name = str(o["name"]);
  n.role = str(o["role"]);
  double lat = num(o["lat"]), lon = num(o["lon"]);
  if (validLL(lat, lon)) {
    n.hasLoc = true;
    n.lat = lat;
    n.lon = lon;
  }
  n.last = std::max(parseTime(o["last_heard"]), parseTime(o["last_seen"]));
  return n;
}
static void nodeFilter(JsonDocument &f, const char *arr) {
  JsonObject n = f[arr][0].to<JsonObject>();
  for (const char *k : {"public_key", "name", "role", "lat", "lon", "last_seen", "last_heard"}) n[k] = true;
}
static void strList(JsonVariantConst v, std::vector<std::string> &out) {
  if (v.is<JsonArrayConst>()) {
    for (JsonVariantConst e : v.as<JsonArrayConst>()) out.push_back(str(e));
  } else if (v.is<const char *>()) {
    const char *s = v.as<const char *>();
    if (s[0] == '[') {
      PDoc d;
      if (!deserializeJson(d, s))
        for (JsonVariantConst e : d.as<JsonArrayConst>()) out.push_back(str(e));
    }
  }
}

static void onWsText(const uint8_t *payload, size_t len) {
  if (len == 20 && !memcmp(payload, "{\"type\":\"heartbeat\"}", 20)) return;
  static PDoc filter;
  if (filter.isNull()) {
    filter["type"] = true;
    JsonObject d = filter["data"].to<JsonObject>();
    for (const char *k : {"hash", "observer_id", "observer_name", "snr", "path_json", "resolved_path", "decoded_json"}) d[k] = true;
    d["decoded"]["header"]["payloadTypeName"] = true;
    d["decoded"]["path"]["hops"] = true;
    JsonObject pl = d["decoded"]["payload"].to<JsonObject>();
    for (const char *k : {"pubKey", "name", "lat", "lon", "channel", "sender", "text"}) pl[k] = true;
  }
  PDoc doc;
  if (deserializeJson(doc, payload, len, DeserializationOption::Filter(filter))) return;
  if (strcmp(doc["type"] | "", "packet") != 0) return;
  JsonObjectConst d = doc["data"];
  Event *e = new Event();
  e->type = EV_PACKET;
  st::PacketIn &p = e->pkt;
  p.hash = str(d["hash"]);
  p.observerId = str(d["observer_id"]);
  p.observerName = str(d["observer_name"]);
  double snr = num(d["snr"]);
  if (!std::isnan(snr)) {
    p.hasSnr = true;
    p.snr = (float)snr;
  }
  p.typeName = d["decoded"]["header"]["payloadTypeName"] | "UNKNOWN";
  PDoc pj;
  JsonObjectConst pl = d["decoded"]["payload"];
  if (pl.isNull() && d["decoded_json"].is<const char *>()) {
    if (!deserializeJson(pj, d["decoded_json"].as<const char *>())) pl = pj.as<JsonObjectConst>();
  }
  p.pubKey = str(pl["pubKey"]);
  p.name = str(pl["name"]);
  p.channel = str(pl["channel"]);
  p.sender = str(pl["sender"]);
  p.text = str(pl["text"]);
  double lat = num(pl["lat"]), lon = num(pl["lon"]);
  if (validLL(lat, lon)) {
    p.hasLoc = true;
    p.lat = lat;
    p.lon = lon;
  }
  strList(d["path_json"], p.hops);
  if (p.hops.empty()) strList(d["decoded"]["path"]["hops"], p.hops);
  strList(d["resolved_path"], p.resolved);
  if (p.resolved.size() != p.hops.size()) p.resolved.clear();
  post(e);
}

// ================================================================ CoreScope REST
// A background refresh (the hourly one, while the live feed is up) leaves the top bar alone: the feed is
// still live, and a failed refresh just keeps the node list we have.
static bool dirQuiet = false;
static void startFeedEarly();  // further down, with the live feed
static bool feedLive();
static void dirStatus(st::ConnState c, const std::string &m) {
  if (!dirQuiet) setStatus(c, m);
  else Serial.printf("[corescope] with the live feed up: %s\n", m.c_str());
}
// Your area's centre, once looked up. The node list keeps nodes within your radius plus a margin (and nodes with
// no location, which paths still need): a big regional CoreScope can list thousands of nodes far beyond your map.
static bool haveCenter = false;
static st::LatLon centerLL;
using lim::KEEP_MARGIN_MI;
using lim::NODE_PAGE;
static bool keepNode(const RawNode &n, const std::vector<std::string> &mine) {
  if (!haveCenter || !n.hasLoc) return true;
  if (st::milesBetween(centerLL, {n.lat, n.lon}) <= cfg.s.radiusMi + KEEP_MARGIN_MI) return true;
  for (auto &k : mine)
    if (k == n.key) return true;  // one of My Nodes, wherever it is
  return false;
}

// Map tiles the network task still has to download (the card worker hands them on), oldest first.
static std::deque<Req *> tiles;
static void keepTile(Req *r) {  // the map asks again while a slow download is still queued: keep one
  for (Req *q : tiles)
    if (q->z == r->z && q->x == r->x && q->y == r->y && q->style == r->style && q->gen == r->gen) {
      delete r;
      return;
    }
  tiles.push_back(r);
}
// A few map tiles in between the downloads of a long burst (the pages of the node list, the health of each
// saved node), so the map isn't left waiting for all of it. Until 3.1.38 tiles from the internet came after
// the whole start-up burst, about two minutes in. Tile requests waiting in the request queue are picked out;
// everything else goes back to the front of the queue in its old order. Only called while online.
static void tilesMeanwhile(int max) {
  Req *r;
  std::vector<Req *> others;
  while (xQueueReceive(rqQ, &r, 0) == pdTRUE) {
    if (r->type == RQ_TILE) keepTile(r);
    else others.push_back(r);
  }
  for (auto it = others.rbegin(); it != others.rend(); ++it)
    if (xQueueSendToFront(rqQ, &*it, 0) != pdTRUE) delete *it;
  for (int i = 0; i < max; i++) {
    while (!tiles.empty() && tiles.front()->gen != tileGen) {
      delete tiles.front();
      tiles.pop_front();
    }
    if (tiles.empty()) break;
    Req *t = tiles.front();
    tiles.pop_front();
    doTile(*t, true);
    delete t;
  }
}

// The first line of the node list kept on the card: which server, area and radius it was fetched for
static std::string nodesHead() { return st::nodeFileHead(base(), cfg.s.area, (int)cfg.s.radiusMi); }

static bool loadDirectory() {
  dirStatus(st::CONN_WAIT, "Loading observers...");
  {
    PDoc f, doc;
    JsonObject o = f["observers"][0].to<JsonObject>();
    for (const char *k : {"id", "name", "iata", "lat", "lon", "last_seen", "last_packet_at", "packetsLastHour"}) o[k] = true;
    int code = getJsonRetry(base() + "/api/observers", doc, &f);
    if (code != 200) {
      char tlsErr[100] = "";
      tlsApi.lastError(tlsErr, sizeof tlsErr);
      if (code > 0) tlsErr[0] = 0;  // the server answered: the connection itself was fine
      Serial.printf("[corescope] %s/api/observers -> %d%s%s  internal free %u (largest %u)\n", base().c_str(), code, tlsErr[0] ? "  tls: " : "",
                    tlsErr, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
      std::string why = code == 404 ? "CoreScope says not found - check the server address"
                        : (code == 502 || code == 503 || code == 504) ? "CoreScope server not answering (" + std::to_string(code) + ")"
                        : code > 0 ? "CoreScope server error " + std::to_string(code)
                        : code == -2 ? "CoreScope's reply couldn't be read" : code == -3 ? "CoreScope's reply was too big" : code == -30 ? "not enough memory for CoreScope's reply"
                        : code == -40 ? BOT_CHECK : "can't reach CoreScope";
      if (code < 0 && tlsErr[0]) why += std::string(" - ") + tlsErr;
      dirStatus(st::CONN_ERR, why);
      return false;
    }
    Event *e = new Event();
    e->type = EV_OBSERVERS;
    for (JsonObjectConst ob : doc["observers"].as<JsonArrayConst>()) {
      st::Observer o2;
      o2.id = str(ob["id"]);
      o2.name = str(ob["name"]);
      o2.iata = str(ob["iata"]);
      double la = num(ob["lat"]), lo = num(ob["lon"]);
      if (validLL(la, lo)) {
        o2.hasLoc = true;
        o2.lat = la;
        o2.lon = lo;
      }
      o2.last = std::max(parseTime(ob["last_packet_at"]), parseTime(ob["last_seen"]));
      o2.pkh = (int)num(ob["packetsLastHour"], 0);
      e->observers.push_back(o2);
    }
    post(e);
  }
  PDoc f;
  nodeFilter(f, "nodes");
  f["hasMore"] = true;
  f["has_more"] = true;  // CoreScope's actual field name
  f["total"] = true;
  int total = 0, kept = 0;
  bool whole = true;  // no page was missing: only then does this list take the place of the one saved on the card
  std::vector<std::string> mine;
  for (auto &m : store::listsSnapshot().myNodes) mine.push_back(m.first);
  for (int offset = 0, page = 0; page < 100; page++) {
#if CONFIG_IDF_TARGET_ESP32P4
    const int tilesBetweenPages = 0;  // 4.0.1: a node list, the live feed and tile downloads together ran the link to the C6 out of memory
#else
    const int tilesBetweenPages = 2;
#endif
    if (superseded()) {  // the settings were changed meanwhile: this list is for the server or area before
      Serial.printf("[nodes] stopped before page %d: the settings were changed\n", page);
      dirStopped = true;
      return false;
    }
    if (page) tilesMeanwhile(tilesBetweenPages);  // here, not at the end of the round: the last page's parsed list is gone by now
    dirStatus(st::CONN_WAIT, "Loading nodes... " + std::to_string(total));
    PDoc doc;
    int code = getJsonRetry(base() + "/api/nodes?limit=" + std::to_string(NODE_PAGE) + "&offset=" + std::to_string(offset), doc, &f, 25000);
    int got = 0;
    if (code != 200) {
      if (total == 0) {
        dirStatus(st::CONN_ERR, code == -40 ? std::string(BOT_CHECK) : "Node list failed (HTTP " + std::to_string(code) + ")");
        return false;
      }
      whole = false;
      break;
    }
    Event *e = new Event();
    e->type = EV_NODES;
    nodesSaveOpen(page ? "" : nodesHead());
    for (JsonObjectConst o : doc["nodes"].as<JsonArrayConst>()) {
      RawNode n = rawNode(o);
      if (!n.key.empty()) {
        got++;
        if (keepNode(n, mine)) {
          nodesSaveAdd(n);
          e->nodes.push_back(std::move(n));
        }
      }
      if ((got & 63) == 0) vTaskDelay(1);  // let the UI run between chunks
    }
    nodesSaveClose(false);
    total += got;
    kept += (int)e->nodes.size();
    post(e);
    offset += got;
    st::PageSeen seen;
    seen.hasMoreKnown = doc["has_more"].is<bool>() || doc["hasMore"].is<bool>();
    seen.hasMore = (doc["has_more"] | false) || (doc["hasMore"] | false);
    seen.serverTotal = doc["total"].is<int>() ? (doc["total"] | -1) : -1;
    seen.got = got;
    seen.loaded = total;
    seen.pageSize = NODE_PAGE;
    bool more = st::morePages(seen);
    // some servers give the size of the whole list as "total", others the size of this page: only say "of N"
    // when N can be the whole list
    char ofN[24] = "";
    if (seen.serverTotal > total || (!more && seen.serverTotal == total)) snprintf(ofN, sizeof ofN, " of %d", seen.serverTotal);
    Serial.printf("[nodes] page %d: %d nodes (so far %d%s, kept %d near you, more=%d%s)  internal free %u (lowest %u)\n", page, got, total,
                  ofN, kept, more, seen.hasMoreKnown ? "" : ", worked out: the server doesn't say",
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
    if (!more || got == 0) break;
    // A long list on a slow server takes minutes (NashMesh: 19 pages at 5 to 17 s each). Until 3.1.40 the live
    // feed only started after the last page, and two minutes without it reads as "CoreScope unreachable".
    // Start it after the first page; once it is connected the status stays LIVE and the rest loads quietly.
    if (page == 0) startFeedEarly();
    // Connecting the feed takes many small steps, and this loop only comes round once a page (3 to 5 seconds
    // on NashMesh): in a log of 3.1.44 the feed was still not up when the list was done, over two minutes
    // later. So give it up to a second and a half here, until it is connected.
    for (uint32_t t0 = millis(); !feedLive() && millis() - t0 < 1500;) {
      ws.loop();
      vTaskDelay(pdMS_TO_TICKS(15));
    }
    if (feedLive()) dirQuiet = true;
    ws.loop();
    web::loop();
  }
  nodesSaveClose(true, whole);
  Event *e = new Event();
  e->type = EV_DIR_DONE;
  post(e);
  return true;
}

static bool geocode() {
  Event *e = new Event();
  e->type = EV_CENTER;
  e->text = cfg.s.area;
  double a, b;
  char tail;
  if (sscanf(cfg.s.area.c_str(), "%lf , %lf %c", &a, &b, &tail) == 2 && validLL(a, b)) {
    e->ok = true;
    e->lat = a;
    e->lon = b;
  } else {
    // A bare postcode ("10115", "10115-1234", "K1A 0B1") is ambiguous worldwide (many countries use
    // 5-digit codes). Search it as a postcode in the country the panel's time zone suggests first.
    std::string q = cfg.s.area;
    while (!q.empty() && isspace((unsigned char)q.back())) q.pop_back();
    while (!q.empty() && isspace((unsigned char)q.front())) q.erase(0, 1);
    bool digits = !q.empty(), postcodeLike = q.size() >= 3 && q.size() <= 10;
    for (char c : q) {
      if (!isdigit((unsigned char)c) && c != '-' && c != ' ') digits = false;
      if (!isalnum((unsigned char)c) && c != '-' && c != ' ') postcodeLike = false;
    }
    postcodeLike = postcodeLike && (digits || std::any_of(q.begin(), q.end(), ::isdigit));
    static const char *naZones[] = {"EST5", "CST6", "MST7", "PST8", "AKST9", "HST10", "AST4", "NST3"};
    bool northAmerica = false;
    for (const char *z : naZones) northAmerica |= cfg.tz.rfind(z, 0) == 0;
    std::vector<std::string> tries;
    const std::string api = "https://nominatim.openstreetmap.org/search?format=json&limit=1";
    if (postcodeLike && northAmerica) tries.push_back(api + "&countrycodes=us,ca&postalcode=" + urlEnc(q));
    tries.push_back(api + "&q=" + urlEnc(q));
    for (auto &url : tries) {
      PDoc f, doc;
      f[0]["lat"] = true;
      f[0]["lon"] = true;
      f[0]["display_name"] = true;
      int code = getJson(url, doc, &f, 10000);
      if (code == 200 && doc.size() > 0) {
        double la = num(doc[0]["lat"]), lo = num(doc[0]["lon"]);
        if (validLL(la, lo)) {
          Serial.printf("[area] \"%s\" -> %s (%.4f, %.4f)\n", q.c_str(), str(doc[0]["display_name"]).c_str(), la, lo);
          e->ok = true;
          e->lat = la;
          e->lon = lo;
          break;
        }
      }
    }
  }
  bool ok = e->ok;
  if (ok) {
    centerLL = {e->lat, e->lon};
    haveCenter = true;
  }
  post(e);
  return ok;
}

static void doChannels() {
  PDoc f, doc;
  JsonObject o = f["channels"][0].to<JsonObject>();
  for (const char *k : {"hash", "name", "lastMessage", "lastSender", "messageCount", "lastActivity"}) o[k] = true;
  if (getJson(base() + "/api/channels", doc, &f) != 200) return;
  Event *e = new Event();
  e->type = EV_CHANNELS;
  for (JsonObjectConst c : doc["channels"].as<JsonArrayConst>()) {
    st::ChannelInfo ci;
    ci.hash = str(c["hash"]);
    ci.name = str(c["name"]);
    if (ci.hash.empty()) ci.hash = ci.name;
    if (ci.name.empty()) ci.name = ci.hash;
    if (ci.hash.empty()) continue;
    ci.last = str(c["lastMessage"]).substr(0, 80);
    ci.who = str(c["lastSender"]).substr(0, 30);
    ci.count = (int)num(c["messageCount"], 0);
    ci.ts = parseTime(c["lastActivity"]);
    e->channels.push_back(ci);
  }
  post(e);
}

static void doHistory(const std::string &name, const std::string &hash) {
  PDoc f, doc;
  JsonObject o = f["messages"][0].to<JsonObject>();
  for (const char *k : {"sender", "text", "timestamp", "first_seen", "repeats", "observers", "hops", "snr", "packetHash"}) o[k] = true;
  if (getJson(base() + "/api/channels/" + urlEnc(hash.empty() ? name : hash) + "/messages?limit=60", doc, &f) != 200) return;
  Event *e = new Event();
  e->type = EV_HISTORY;
  e->text = name;
  for (JsonObjectConst m : doc["messages"].as<JsonArrayConst>()) {
    st::ChatMsg c;
    c.id = str(m["packetHash"]);
    c.who = str(m["sender"]).substr(0, 30);
    if (c.who.empty()) c.who = "unknown";
    c.text = str(m["text"]).substr(0, 300);
    c.ts = parseTime(m["timestamp"]);
    if (!c.ts) c.ts = parseTime(m["first_seen"]);
    if (c.id.empty()) c.id = std::to_string(c.ts);
    c.rep = (int)num(m["repeats"], 1);
    double h = num(m["hops"]);
    c.hops = std::isnan(h) ? -1 : (int)h;
    double s = num(m["snr"]);
    if (!std::isnan(s)) {
      c.hasSnr = true;
      c.snr = (float)s;
    }
    for (JsonVariantConst ob : m["observers"].as<JsonArrayConst>())
      if (c.obs.size() < 12) c.obs.push_back(str(ob).substr(0, 30));
    e->msgs.push_back(c);
  }
  std::sort(e->msgs.begin(), e->msgs.end(), [](const st::ChatMsg &a, const st::ChatMsg &b) { return a.ts < b.ts; });
  post(e);
}

// My Nodes asks for every card whenever the list changes; an answer less than a minute old is reused
// instead of downloading the same ~30 KB again.
static std::map<std::string, std::pair<Health, uint32_t>> healthCache;
// Nodes this server said it doesn't know (404). They are not asked for again until the server changes or an
// hour has passed: each question is a secure connection of its own, and My Nodes asks for all of them every
// time. Seen in 3.1.40 after a change of server: seven of them in a row, with internal RAM down to 8 KB.
static std::map<std::string, uint32_t> healthUnknown;
static void doHealth(const std::vector<std::string> &keys) {
  Event *e = new Event();
  e->type = EV_HEALTH;
  if (healthCache.size() > 40) healthCache.clear();
  PDoc f;
  for (const char *k : {"name", "role", "lat", "lon", "last_seen"}) f["node"][k] = true;
  for (const char *k : {"lastHeard", "avgSnr", "packetsToday"}) f["stats"][k] = true;
  f["observers"][0]["id"] = true;
  for (auto &k : keys) {
    auto hit = healthCache.find(k);
    if (hit != healthCache.end() && millis() - hit->second.second < 60000) {
      e->health.push_back(hit->second.first);
      continue;
    }
    PDoc doc;
    Health h;
    h.key = k;
    auto unknown = healthUnknown.find(k);
    if (unknown != healthUnknown.end()) {
      if (millis() - unknown->second < 3600000) {
        e->health.push_back(h);
        continue;
      }
      healthUnknown.erase(unknown);
    }
    int code = getJson(base() + "/api/nodes/" + urlEnc(k) + "/health", doc, &f, 10000);
    if (code == 404) {
      if (healthUnknown.size() > 60) healthUnknown.clear();
      healthUnknown[k] = millis();
      Serial.printf("[health] this server doesn't know node %.8s...: not asking again for an hour\n", k.c_str());
    }
    if (code == 200) {
      h.name = str(doc["node"]["name"]);
      h.role = str(doc["node"]["role"]);
      h.last = std::max(parseTime(doc["stats"]["lastHeard"]), parseTime(doc["node"]["last_seen"]));
      double s = num(doc["stats"]["avgSnr"]);
      if (!std::isnan(s)) {
        h.hasSnr = true;
        h.snr = (float)s;
      }
      double t = num(doc["stats"]["packetsToday"]);
      h.today = std::isnan(t) ? -1 : (int)t;
      if (doc["observers"].is<JsonArrayConst>()) h.observers = (int)doc["observers"].size();
      double la = num(doc["node"]["lat"]), lo = num(doc["node"]["lon"]);
      if (validLL(la, lo)) {
        h.hasLoc = true;
        h.lat = la;
        h.lon = lo;
      }
      healthCache[k] = {h, millis()};
    }
    e->health.push_back(h);
    ws.loop();
    tilesMeanwhile(1);
  }
  post(e);
}

static void doSearch(const std::string &q) {
  PDoc f, doc;
  nodeFilter(f, "nodes");
  if (getJson(base() + "/api/nodes/search?q=" + urlEnc(q), doc, &f, 8000) != 200) return;
  Event *e = new Event();
  e->type = EV_SEARCH;
  e->text = q;
  for (JsonObjectConst o : doc["nodes"].as<JsonArrayConst>()) {
    RawNode n = rawNode(o);
    if (!n.key.empty()) e->nodes.push_back(n);
  }
  post(e);
}

// The SD card, map tiles and the card worker task are in net_card.cpp.

// ================================================================ WebSocket
static uint32_t wsLastMsg = 0;
static bool wsStarted = false;
static bool wsLive = false;  // the live feed is connected right now
static void wsEvent(WStype_t type, uint8_t *payload, size_t len) {
  switch (type) {
    case WStype_CONNECTED:
      wsLive = true;
      wsLastMsg = millis();
      setStatus(st::CONN_LIVE, "Live from " + cfg.s.server.substr(cfg.s.server.find("//") == std::string::npos ? 0 : cfg.s.server.find("//") + 2));
      break;
    case WStype_DISCONNECTED:
      wsLive = false;
      if (wsStarted) setStatus(st::CONN_WAIT, "Live feed disconnected, retrying...");
      break;
    case WStype_TEXT:
      wsLastMsg = millis();
      onWsText(payload, len);
      break;
    default:
      break;
  }
}
static void startWs() {
  if (coreScopeOff()) return;  // radio only: no live feed from CoreScope
  std::string b = base();
  bool tls = b.rfind("https", 0) == 0;
  std::string rest = b.substr(tls ? 8 : 7);
  size_t slash = rest.find('/');
  std::string hostPort = rest.substr(0, slash), path = slash == std::string::npos ? "" : rest.substr(slash);
  int port = tls ? 443 : 80;
  size_t colon = hostPort.find(':');
  std::string host = hostPort.substr(0, colon);
  if (colon != std::string::npos) port = atoi(hostPort.c_str() + colon + 1);
  static std::string sHost, sUrl;
  sHost = host;
  sUrl = path + "/ws";
  ws.disconnect();
  if (tls) ws.beginSslWithBundle(sHost.c_str(), port, sUrl.c_str(), ca_bundle_start, ca_bundle_end - ca_bundle_start, "");
  else ws.begin(sHost.c_str(), port, sUrl.c_str(), "");
  ws.setExtraHeaders((std::string("User-Agent: ") + UA).c_str());
  ws.onEvent(wsEvent);
  ws.setReconnectInterval(5000);
  ws.enableHeartbeat(30000, 10000, 2);
  wsStarted = true;
  wsLastMsg = millis();
  setStatus(st::CONN_WAIT, "Connecting to live feed...");
}
static void startFeedEarly() {
  if (!wsStarted) startWs();
}
static bool feedLive() { return wsStarted && wsLive; }

// ================================================================ Wi-Fi setup helpers
static std::atomic<int> lastReason{0};
// What the router-side reason codes mean in practice (ESP-IDF wifi_err_reason_t). Codes 2 and 4 with a
// strong signal usually mean the router itself was restarting or busy, not that the password is wrong.
static const char *reasonText(int r) {
  switch (r) {
    case 201: case 210: case 211: case 212: return "network not found (out of range, or 5 GHz only?)";
    case 202: case 204: case 205: return "the router didn't accept the login (password, or a security-mode mismatch)";
    case 15: return "the login handshake timed out (wrong password, or the router was busy)";
    case 2: return "the router didn't answer the login (restarting, or busy?)";
    case 3: return "the router ended the connection";
    case 4: return "the router dropped the connection (did it restart?)";
    case 8: return "disconnected";
    case 203: return "the router refused the connection";
    case 200: return "signal lost (router off, or out of range?)";
    case 0: return "no answer from the router";
    default: return "connection failed";
  }
}
// The Wi-Fi transmit power the settings page asks for (3.1.52), in quarter dBm, 0 = the driver's own. Set once the
// panel has its address, and again when the setting changes. Never above what joining the network needed: a
// network that only took the panel at reduced power (lowTxSaved) keeps that.
static std::atomic<int> wifiTxWanted{0};
static int wifiTxQuarter(const std::string &s) { return s == "15" ? 60 : s == "11" ? 44 : s == "8.5" ? 34 : 0; }
static bool lowTxSaved();
static void applyWifiTx(const char *why) {
  int want = wifiTxWanted.load();
  int8_t now = 0;
  esp_wifi_get_max_tx_power(&now);
  int set = want ? want : (lowTxSaved() ? 34 : 78);
  if (want && lowTxSaved()) set = std::min(set, 34);
  if (set != now) WiFi.setTxPower((wifi_power_t)set);
  esp_wifi_get_max_tx_power(&now);
  Serial.printf("[wifi] transmit power %.1f dBm (%s)\n", now / 4.0, why);
}

static void onWifiEvent(arduino_event_id_t ev, arduino_event_info_t info) {
  if (ev == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
    int r = info.wifi_sta_disconnected.reason;
    lastReason = r;
    Serial.printf("[wifi] disconnected, reason %d: %s (rssi %d)\n", r, reasonText(r), info.wifi_sta_disconnected.rssi);
  } else if (ev == ARDUINO_EVENT_WIFI_STA_CONNECTED) {
    Serial.println("[wifi] associated, waiting for an IP address...");
  } else if (ev == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
    Serial.printf("[wifi] got IP %s\n", WiFi.localIP().toString().c_str());
    lastReason = 0;
    if (wifiTxWanted.load()) applyWifiTx("the setting");
  }
}
static void wifiStatus(const std::string &t, bool ok, bool trying) {
  Serial.printf("[wifi] %s\n", t.c_str());
  Event *e = new Event();
  e->type = EV_WIFI_STATUS;
  e->text = t;
  e->ok = ok;
  e->x = trying ? 1 : 0;
  post(e);
}
RTC_NOINIT_ATTR static uint32_t phyHealFlag;  // see healRadioIfDeaf()
static constexpr uint32_t PHY_HEALED = 0x5C0FE11u;

static void doWifiScan() {
  Serial.println("[wifi] scanning...");
  WifiBusy busy;
  int n = WiFi.scanNetworks(false, false);
  Event *e = new Event();
  e->type = EV_WIFI_SCAN;
  for (int i = 0; i < n; i++) {
    std::string ssid = WiFi.SSID(i).c_str();
    if (ssid.empty()) continue;
    bool dup = false;
    for (auto &w : e->wifi) dup |= w.ssid == ssid;
    if (dup) continue;
    WifiNet w;
    w.ssid = ssid;
    w.rssi = WiFi.RSSI(i);
    w.secure = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
    e->wifi.push_back(w);
  }
  WiFi.scanDelete();
  std::sort(e->wifi.begin(), e->wifi.end(), [](const WifiNet &a, const WifiNet &b) { return a.rssi > b.rssi; });
  if (e->wifi.size() > 20) e->wifi.resize(20);
  Serial.printf("[wifi] %d networks\n", (int)e->wifi.size());
  if (n > 0) phyHealFlag = 0;
  post(e);
}
// Connect with the given credentials (saved by the Wi-Fi driver for next boot). Blocks up to ~20 s.
// ---- Wi-Fi receiver self-heal
// The ESP32 saves its Wi-Fi radio calibration in flash and reuses it on every start. If that data is
// corrupted the receiver hears nothing at all (every scan: 0 networks, RSSI -128), even after a power
// cycle. If a scan finds nothing, wipe the calibration once and restart: the chip then recalibrates
// from scratch. The flag lives in RTC memory, so a genuinely Wi-Fi-less room can't cause a loop.
static int quickScanCount() {
  int n = WiFi.scanNetworks(false, true);
  WiFi.scanDelete();
  return n < 0 ? 0 : n;
}
static void healRadioIfDeaf(const char *why) {
  if (quickScanCount() > 0) {
    phyHealFlag = 0;  // receiver is fine
    return;
  }
  if (phyHealFlag == PHY_HEALED) {
    Serial.printf("[wifi] still no networks after recalibrating (%s); leaving it\n", why);
    return;
  }
  Serial.printf("[wifi] %s and a scan hears no networks at all: wiping the radio calibration and restarting\n", why);
  phyHealFlag = PHY_HEALED;
#if !CONFIG_IDF_TARGET_ESP32P4
  esp_phy_erase_cal_data_in_nvs();
#endif
  delay(300);
  ESP.restart();
}

// WiFiManager's stopConfigPortal() dereferences its web server, which is gone once the portal has
// been stopped: calling it twice crashed the panel (v2.1.18-v2.1.25) whenever the saved network was
// slow to appear at boot. Only stop a portal that is actually running.
static void stopPortalSafe() {
  if (wm.getConfigPortalActive()) wm.stopConfigPortal();
}

static bool isHandshakeFail(int r) { return r == 202 || r == 15 || r == 204 || r == 2 || r == 205 || r == 0; }

// Some ESP32-S3 boards can't finish the Wi-Fi handshake at full transmit power (the signal overloads
// nearby routers / the board's own antenna path). Once a lower power is known to work we remember it.
static bool lowTxSaved() {
  // read with the NVS API directly: Preferences prints an alarming "nvs_open failed: NOT_FOUND" when the
  // note was never needed (full power has always worked), which is the usual case
  nvs_handle_t h;
  if (nvs_open("wifi_x", NVS_READONLY, &h) != ESP_OK) return false;
  uint8_t v = 0;
  bool on = nvs_get_u8(h, "lowtx", &v) == ESP_OK && v;  // Preferences stores a bool as u8
  nvs_close(h);
  return on;
}
static void saveLowTx(bool on) {
  Preferences p;
  p.begin("wifi_x", false);
  p.putBool("lowtx", on);
  p.end();
}
// ESP32-P4 panels (4.0.1): the Wi-Fi name and password are kept by MESHtop too. On the S3 the Wi-Fi driver keeps
// them; on the P4 Wi-Fi is the ESP32-C6's, and with the firmware some panels come with it hands nothing back
// after a restart ("No wifi saved"), so every restart, and every crash, ended in the setup screen.
static std::string keptSsid, keptPass;
static void wifiKeepLoad() {
#if CONFIG_IDF_TARGET_ESP32P4
  Preferences p;
  if (!p.begin("scopething", true)) return;
  keptSsid = p.getString("wssid", "").c_str();
  keptPass = p.getString("wpass", "").c_str();
  p.end();
#endif
}
static void wifiKeep(const std::string &ssid, const std::string &pass) {
#if CONFIG_IDF_TARGET_ESP32P4
  if (ssid.empty() || (ssid == keptSsid && pass == keptPass)) return;
  Preferences p;
  if (!p.begin("scopething", false)) return;
  p.putString("wssid", ssid.c_str());
  p.putString("wpass", pass.c_str());
  p.end();
  keptSsid = ssid;
  keptPass = pass;
  Serial.printf("[wifi] %s kept for the next start\n", ssid.c_str());
#else
  (void)ssid;
  (void)pass;
#endif
}
void wifiForgetKept() {
#if CONFIG_IDF_TARGET_ESP32P4
  Preferences p;
  if (p.begin("scopething", false)) {
    p.remove("wssid");
    p.remove("wpass");
    p.end();
  }
  keptSsid.clear();
  keptPass.clear();
#endif
}
static std::string wifiPass() {  // the saved network's password: the Wi-Fi driver's, or (P4) the one MESHtop kept
  std::string p = wm.getWiFiPass(true).c_str();
  return p.empty() ? keptPass : p;
}
static bool tryJoinRaw(const std::string &ssid, const std::string &pass, bool lowTx, int ms);
static bool tryJoin(const std::string &ssid, const std::string &pass, bool lowTx, int ms) {
  bool ok = tryJoinRaw(ssid, pass, lowTx, ms);
  if (ok) wifiKeep(ssid, pass);
  return ok;
}
static bool tryJoinRaw(const std::string &ssid, const std::string &pass, bool lowTx, int ms) {
  WiFi.disconnect(false, false);
  delay(150);
  lastReason = 0;
  WiFi.begin(ssid.c_str(), pass.c_str());
  if (lowTx) WiFi.setTxPower(WIFI_POWER_8_5dBm);
  uint32_t t0 = millis();
  while (millis() - t0 < (uint32_t)ms && WiFi.status() != WL_CONNECTED) delay(100);
  Serial.printf("[wifi] try %s lowTx=%d -> %s (reason %d)\n", ssid.c_str(), lowTx, WiFi.status() == WL_CONNECTED ? "OK" : "fail", lastReason.load());
  return WiFi.status() == WL_CONNECTED;
}

// Connect with the given credentials (saved by the Wi-Fi driver for next boot). Tries normal power,
// then reduced transmit power, then the password with stray spaces trimmed.
static bool doWifiConnect(const std::string &ssid, const std::string &pass, bool &portal) {
  WifiBusy busy;
  if (portal) {
    stopPortalSafe();
    portal = false;
  }
  wifiStatus("Connecting to " + ssid + "...", false, true);
  WiFi.persistent(true);
  WiFi.mode(WIFI_STA);
  bool low = lowTxSaved();
  bool ok = tryJoin(ssid, pass, low, 15000);
  if (!ok && isHandshakeFail(lastReason) && !low) {
    wifiStatus("Retrying " + ssid + " with lower radio power...", false, true);
    ok = tryJoin(ssid, pass, true, 15000);
    if (ok) saveLowTx(true);
  }
  std::string trimmed = pass;
  while (!trimmed.empty() && isspace((unsigned char)trimmed.back())) trimmed.pop_back();
  while (!trimmed.empty() && isspace((unsigned char)trimmed.front())) trimmed.erase(0, 1);
  if (!ok && isHandshakeFail(lastReason) && trimmed != pass) {
    wifiStatus("Retrying without the extra spaces in the password...", false, true);
    ok = tryJoin(ssid, trimmed, true, 15000);
    if (ok) saveLowTx(true);
  }
  if (ok) {
    wifiStatus("Connected to " + ssid, true, false);
    return true;
  }
  int r = lastReason;
  std::string why = reasonText(r);
  if (isHandshakeFail(r))
    why += ". Check the password (it's case-sensitive). If it's right, set the router's 2.4 GHz security to "
           "\"WPA2 Personal (AES)\" rather than WPA2/WPA3 mixed, and turn off \"PMF required\"";
  wifiStatus("Couldn't connect to " + ssid + ": " + why + " (code " + std::to_string(r) + ").", false, false);
  WiFi.disconnect(false, false);
  return false;
}
static void startPortal(bool &portal) {
  wm.setConfigPortalBlocking(false);
  wm.startConfigPortal(PORTAL_SSID);
  portal = true;
  Event *e = new Event();
  e->type = EV_PORTAL;
  e->ok = true;
  e->text = PORTAL_SSID;
  post(e);
}

// ================================================================ the ESP32-C6's firmware (ESP32-P4 panels)
#if CONFIG_IDF_TARGET_ESP32P4
static std::mutex chipMtx;
static std::string chipNoteText;
static void chipCheck() {  // network task, once the link is up
  if (!hostedIsInitialized()) return;
  uint32_t a = 0, b = 0, c = 0, x = 0, y = 0, z = 0;
  hostedGetHostVersion(&a, &b, &c);
  hostedGetSlaveVersion(&x, &y, &z);
  std::string n;
  if (x == 0 && y == 0 && z == 0) n = "Wi-Fi chip firmware is too old for Bluetooth";
  else if (x != a || y != b) n = "Wi-Fi chip firmware " + std::to_string(x) + "." + std::to_string(y) + "." + std::to_string(z) + " (panel expects " + std::to_string(a) + "." + std::to_string(b) + ")";
  std::lock_guard<std::mutex> g(chipMtx);
  chipNoteText = n;
}
std::string chipNote() {
  std::lock_guard<std::mutex> g(chipMtx);
  return chipNoteText;
}
// Download Espressif's matching firmware for the C6 and hand it over the link. The C6 keeps its old firmware
// until the new one is complete and checked, so a failed download changes nothing.
static void doChipUpdate() {
  WifiBusy busy;
  if (WiFi.status() != WL_CONNECTED) {
    wifiStatus("Connect to Wi-Fi first: the update is downloaded.", false, false);
    return;
  }
  const char *url = hostedGetUpdateURL();
  Serial.printf("[c6] updating the ESP32-C6 from %s\n", url);
  wifiStatus("Updating the Wi-Fi chip: downloading. Keep the power on.", false, true);
  tlsApi.stop();
  tlsTile.stop();
  NetworkClientSecure tls;
  tls.setCACertBundle(ca_bundle_start, ca_bundle_end - ca_bundle_start);  // verified, unlike the stock updater
  HTTPClient http;
  http.setUserAgent(UA);
  http.setTimeout(20000);
  if (!http.begin(tls, url)) {
    wifiStatus("Wi-Fi chip update: couldn't start the download.", false, false);
    return;
  }
  int code = http.GET();
  int len = http.getSize();
  if (code != 200 || len <= 0) {
    Serial.printf("[c6] download failed: HTTP %d, size %d\n", code, len);
    wifiStatus("Wi-Fi chip update: download failed (code " + std::to_string(code) + "). Nothing was changed.", false, false);
    http.end();
    return;
  }
  if (!hostedBeginUpdate()) {
    wifiStatus("Wi-Fi chip update: the chip didn't accept an update. Nothing was changed.", false, false);
    http.end();
    return;
  }
  NetworkClient *stream = http.getStreamPtr();
  static uint8_t buf[2048];
  int left = len, lastPct = -1;
  bool ok = true;
  uint32_t idleSince = millis();
  while (left > 0 && ok) {
    int n = stream->available();
    if (n <= 0) {
      if (!http.connected() || millis() - idleSince > 20000) ok = false;
      delay(2);
      continue;
    }
    idleSince = millis();
    n = stream->readBytes(buf, std::min(n, std::min(left, (int)sizeof buf)));
    if (n <= 0 || !hostedWriteUpdate(buf, n)) ok = false;
    left -= n;
    int pct = (int)(100LL * (len - left) / len);
    if (pct / 10 != lastPct / 10) {
      lastPct = pct;
      Serial.printf("[c6] %d%%\n", pct);
      wifiStatus("Updating the Wi-Fi chip: " + std::to_string(pct) + "%. Keep the power on.", false, true);
    }
  }
  http.end();
  if (!ok || left != 0) {
    Serial.println("[c6] the download stopped part way: the C6 keeps its old firmware");
    wifiStatus("Wi-Fi chip update: the download stopped part way. Nothing was changed. Try again.", false, false);
    return;
  }
  if (!hostedEndUpdate()) {
    Serial.println("[c6] the C6 rejected the firmware it was sent");
    wifiStatus("Wi-Fi chip update: the chip rejected the file. Nothing was changed.", false, false);
    return;
  }
  if (!hostedActivateUpdate()) Serial.println("[c6] activate reported an error (older C6 firmware switches by itself on restart)");
  Serial.println("[c6] update sent: restarting the panel");
  wifiStatus("Wi-Fi chip updated. Restarting...", true, false);
  delay(1500);
  ESP.restart();
}
#else
std::string chipNote() { return ""; }
#endif

// ================================================================ task
static void task(void *) {
  sdBegin();
  sdChecked = true;
  logfile::cardThere(sdReady());  // no card: no log file, and what was kept since power-on is dropped
  WiFi.onEvent(onWifiEvent);
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("meshtop");
  wm.setConfigPortalBlocking(false);
  wm.setTitle("MESHtop setup");
  wm.setConnectTimeout(20);
  wm.setDarkMode(true);
  wm.setConfigPortalTimeout(300);  // router down? retry the saved network every 5 minutes
  std::string savedSsid = wm.getWiFiSSID(true).c_str();
  wifiKeepLoad();
  bool fromKept = savedSsid.empty() && !keptSsid.empty();  // P4: the C6 has none, MESHtop has
  if (fromKept) {
    savedSsid = keptSsid;
    Serial.printf("[wifi] the Wi-Fi chip has no saved network: using the one MESHtop kept (%s)\n", savedSsid.c_str());
  }
  bool portal;
  // Radio only needs no Wi-Fi: no setup hotspot, no restarts. Join the saved network if there is one; if that
  // fails, the loop below keeps trying it in the background. STATUS > Wi-Fi sets one up on the screen.
  bool radioOnlyBoot = coreScopeOff() && !cfg.s.demo;
  wifiBusyN++;  // boot-time join: keep Bluetooth quiet until it's done
  if (radioOnlyBoot) {
    portal = false;
    if (!savedSsid.empty()) tryJoin(savedSsid, wifiPass().c_str(), lowTxSaved(), 20000);
    Serial.printf("[wifi] radio only: %s\n", savedSsid.empty() ? "no Wi-Fi set up, staying offline"
                                                   : WiFi.status() == WL_CONNECTED ? "joined the saved network"
                                                                                    : "saved network not there, trying in the background");
    if (WiFi.status() != WL_CONNECTED) setStatus(st::CONN_LIVE, "Radio only: no Wi-Fi");
  } else if ((lowTxSaved() || fromKept) && !savedSsid.empty()) {
    portal = !tryJoin(savedSsid, wifiPass().c_str(), lowTxSaved(), 20000);
    if (portal) portal = !wm.autoConnect(PORTAL_SSID);
  } else {
    portal = !wm.autoConnect(PORTAL_SSID);
    // saved network failed at full power with a handshake error: try once at lower power
    if (portal && !savedSsid.empty() && isHandshakeFail(lastReason)) {
      stopPortalSafe();
      WiFi.mode(WIFI_STA);
      if (tryJoin(savedSsid, wifiPass().c_str(), true, 20000)) {
        saveLowTx(true);
        portal = false;
      } else {
        portal = !wm.autoConnect(PORTAL_SSID);
      }
    }
  }
  // The first join after flashing often fails while the radio calibrates; before showing the setup
  // portal, retry the saved network a couple more times.
  for (int attempt = 0; portal && !radioOnlyBoot && !savedSsid.empty() && attempt < 2; attempt++) {
    Serial.printf("[wifi] retrying saved network %s (%d/2)...\n", savedSsid.c_str(), attempt + 1);
    stopPortalSafe();
    WiFi.mode(WIFI_STA);
    delay(2000);
    if (tryJoin(savedSsid, wifiPass().c_str(), lowTxSaved(), 15000)) portal = false;
  }
  if (portal) {
    stopPortalSafe();
    WiFi.mode(WIFI_STA);
    delay(200);
    healRadioIfDeaf("couldn't join the saved network");  // restarts the panel if the radio is deaf
  }
  if (portal) {  // back to the setup portal (on a new panel too: with nothing saved it was left stopped,
                 // and the loop below restarts the panel whenever the portal isn't running)
    wm.setConnectTimeout(5);
    portal = !wm.autoConnect(PORTAL_SSID);
    wm.setConnectTimeout(20);
  }
  wifiBusyN--;
  if (portal) {
    setStatus(st::CONN_WAIT, std::string("Join Wi-Fi \"") + PORTAL_SSID + "\" to set up");
    Event *e = new Event();
    e->type = EV_PORTAL;
    e->ok = true;
    e->text = PORTAL_SSID;
    post(e);
    if (!savedSsid.empty())
      wifiStatus("Couldn't connect to " + savedSsid + ": " + reasonText(lastReason) +
                     ". Your settings are kept. If the router was restarting, wait a minute and tap it below; if its password changed, retype it.",
                 false, false);
  }
  bool online = false, needCenter = true, needDir = true;
  // The node list of the last run, from the card (3.1.51): on the map now, while CoreScope's is fetched again.
  // Not in demo mode, and not in radio-only mode, where nothing of CoreScope's is shown.
  if (!cfg.s.demo && !coreScopeOff()) {
    int n = nodesLoad(nodesHead());
    if (n >= 0) Serial.printf("[nodes] %d put back from the card, until CoreScope's list has loaded\n", n);
  }
  uint32_t settleUntil = 0;  // after a change on the settings page: nothing is reloaded before this time
  uint32_t lastDir = 0, lastObs = 0, dirRetryAt = 0;
  int dirFails = 0;
  // After losing Wi-Fi we pace the retries ourselves. The Arduino default reconnects instantly after
  // every failure, so a router that is restarting (or briefly blocking a device after failed logins)
  // gets hammered several times a second and may keep refusing: seen as "reason 2" over and over.
  bool reconnecting = false;
  int reconnTry = 0;
  uint32_t reconnAt = 0, reconnStarted = 0;

  for (;;) {
    hasCarto = !cfg.cartoKey.empty();
  cartoDay = cfg.cartoDay;
  mapSrc = cfg.mapSrc;
#if CONFIG_IDF_TARGET_ESP32P4
    {
      static uint32_t lastChip = 0;
      if (millis() - lastChip > 10000) {
        lastChip = millis();
        chipCheck();
      }
    }
#endif
    if (portal) {
      wm.process();
      // setup requests from the panel's own Wi-Fi picker work while the hotspot is up
      Req *wr;
      while (portal && xQueueReceive(rqQ, &wr, 0) == pdTRUE) {
        if (wr->type == RQ_TILE) {  // keep for later (or the SD card)
          tiles.push_back(wr);
          continue;
        }
        if (wr->type == RQ_WIFI_SCAN) doWifiScan();
        else if (wr->type == RQ_WIFI_CONNECT) {
          if (!doWifiConnect(wr->a, wr->b, portal)) startPortal(portal);
        } else if (wr->type == RQ_CONFIG) {
          cfg = wr->cfg;
          wifiTxWanted = wifiTxQuarter(cfg.s.wifiTx);
          activeGen = wr->dataGen;
          if (coreScopeOff() && !cfg.s.demo) {  // "Use without Wi-Fi (radio only)": close the setup hotspot
            Serial.println("[wifi] radio only chosen: closing the setup hotspot, staying offline");
            stopPortalSafe();
            WiFi.mode(WIFI_STA);
            portal = false;
            setStatus(st::CONN_LIVE, "Radio only: no Wi-Fi");
            Event *e = new Event();
            e->type = EV_PORTAL;
            e->ok = false;
            post(e);
          }
        }
        delete wr;
      }
      if (!portal) {
        // Left the hotspot: joined from the panel's own Wi-Fi list, or radio only chosen. Close the Welcome
        // screen. (3.1.6 to 3.1.27 forgot this after a join from the list, so the screen stayed on
        // "Connected to ..." until a restart.)
        Event *e = new Event();
        e->type = EV_PORTAL;
        e->ok = false;
        post(e);
        continue;
      }
      while (tiles.size() > 40) {
        delete tiles.front();
        tiles.pop_front();
      }
      if (portal && !wm.getConfigPortalActive() && WiFi.status() != WL_CONNECTED) {
        Serial.println("[wifi] setup portal closed without a connection: restarting");
        delay(100);
        ESP.restart();
      }
      if (WiFi.status() == WL_CONNECTED) {
        if (portal) wifiStatus("Connected to " + std::string(WiFi.SSID().c_str()), true, false);
        portal = false;
        Event *e = new Event();
        e->type = EV_PORTAL;
        e->ok = false;
        post(e);
      } else {
        vTaskDelay(pdMS_TO_TICKS(10));
        continue;
      }
    }
    // requests from the UI
    Req *r;
    while (xQueueReceive(rqQ, &r, 0) == pdTRUE) {
      if (r->type == RQ_TILE) {
        keepTile(r);
        continue;
      }
      if (r->type == RQ_WIFI_SCAN) {
        doWifiScan();
        delete r;
        continue;
      }
      if (r->type == RQ_CHIP_UPDATE) {
#if CONFIG_IDF_TARGET_ESP32P4
        doChipUpdate();
#endif
        delete r;
        continue;
      }
      if (r->type == RQ_WIFI_CONNECT) {
        bool p = false;
        if (!doWifiConnect(r->a, r->b, p)) WiFi.begin();  // fall back to the saved network
        delete r;
        continue;
      }
      if (r->type == RQ_CONFIG) {
        bool serverChanged = r->cfg.s.server != cfg.s.server || r->cfg.s.demo != cfg.s.demo || r->cfg.s.useCoreScope != cfg.s.useCoreScope;
        bool areaChanged = r->cfg.s.area != cfg.s.area || r->cfg.s.radiusMi != cfg.s.radiusMi;  // either one: reload nodes near you
        bool tzChanged = r->cfg.tz != cfg.tz;
        bool txChanged = r->cfg.s.wifiTx != cfg.s.wifiTx;
        cfg = r->cfg;
        wifiTxWanted = wifiTxQuarter(cfg.s.wifiTx);
        if (txChanged && WiFi.status() == WL_CONNECTED) applyWifiTx("setting changed");
        activeGen = r->dataGen;
        // A change made on the settings page: the browser is still being answered, and loads the page again
        // straight away. Starting the look-up of the area, the new live feed and the node list in that same
        // moment is what took internal memory lowest in the logs (479 bytes once, with three changes in a row).
        // Let the page finish first.
        if (areaChanged || serverChanged) settleUntil = st::stamp(millis() + 2000);
        if (areaChanged) needCenter = true;
        if (serverChanged) {
          needDir = true;
          dirFails = 0;
          dirRetryAt = millis();
          wsStarted = false;
          ws.disconnect();
          healthCache.clear();  // answers and "don't know" belong to the old server
          healthUnknown.clear();
        }
        if (tzChanged && online) configTzTime(cfg.tz.c_str(), "pool.ntp.org", "time.nist.gov");
        delete r;
        continue;
      }
      if (!online || cfg.s.demo || coreScopeOff()) {  // the rest all go to CoreScope
        delete r;
        continue;
      }
      if (r->type == RQ_CHANNELS) doChannels();
      else if (r->type == RQ_HISTORY) doHistory(r->a, r->b);
      else if (r->type == RQ_HEALTH) doHealth(r->keys);
      else if (r->type == RQ_SEARCH) doSearch(r->a);
      delete r;
    }

    if (WiFi.status() != WL_CONNECTED) {
      if (online) {
        setStatus(st::CONN_ERR, "Wi-Fi lost, reconnecting...");
        WiFi.setAutoReconnect(false);
        reconnecting = false;
        reconnTry = 0;
        reconnAt = millis() + 3000;
      }
      online = false;
      bool quietRadioOnly = coreScopeOff() && !cfg.s.demo;
      if (savedSsid.empty()) {
        // no Wi-Fi set up (radio only): nothing to reconnect to. STATUS > Wi-Fi joins one.
      } else if (!reconnecting && (int32_t)(millis() - reconnAt) >= 0) {
        Serial.printf("[wifi] reconnect attempt %d\n", reconnTry + 1);
        WiFi.reconnect();  // the saved network
        reconnecting = true;
        reconnStarted = millis();
      } else if (reconnecting && millis() - reconnStarted > 15000) {
        static const uint16_t gaps[] = {10, 20, 40, 60};  // seconds between tries, then every minute
        uint16_t gap = gaps[std::min(reconnTry, 3)];
        reconnecting = false;
        reconnTry++;
        reconnAt = millis() + gap * 1000u;
        Serial.printf("[wifi] still not back (%s); next try in %u s\n", reasonText(lastReason), (unsigned)gap);
        if (quietRadioOnly) setStatus(st::CONN_LIVE, "Radio only: no Wi-Fi (trying " + savedSsid + " again in " + std::to_string(gap) + " s)");
        else setStatus(st::CONN_ERR, std::string("Wi-Fi lost: ") + reasonText(lastReason) + ". Trying again in " + std::to_string(gap) + " s");
      }
      // offline: the map still works from tiles saved on the SD card
      while (!tiles.empty()) {
        Req *t = tiles.front();
        tiles.pop_front();
        doTile(*t, false);
        delete t;
      }
      vTaskDelay(pdMS_TO_TICKS(200));
      continue;
    }
    if (!online) {
      online = true;
      savedSsid = WiFi.SSID().c_str();  // joined from the screen: reconnect to it if it drops
      if (WiFi.psk().length()) wifiKeep(savedSsid, WiFi.psk().c_str());  // P4: joined through the setup hotspot
      if (reconnTry || reconnecting) Serial.printf("[wifi] back after %d paced tries\n", reconnTry + (reconnecting ? 1 : 0));
      reconnecting = false;
      reconnTry = 0;
      configTzTime(cfg.tz.c_str(), "pool.ntp.org", "time.nist.gov");
      static bool mdnsUp = false;
      if (!mdnsUp) {
#ifdef ST_HAS_MDNS
        mdnsUp = MDNS.begin("meshtop");
        if (mdnsUp) MDNS.addService("http", "tcp", 80);
#else
        mdnsUp = true;
#endif
      }
      web::begin();
      if (!wsStarted) setStatus(st::CONN_WAIT, "Wi-Fi connected, syncing clock...");
    }
    web::loop();
    if (!clockOk && time(nullptr) > 1700000000) {
      clockOk = true;
      Event *e = new Event();
      e->type = EV_TIME;
      post(e);
    }

    {  // The UI said the settings changed, and the change itself never arrived (a full queue): don't wait for ever
      static uint32_t waitingSince = 0;
      if (!superseded()) waitingSince = 0;
      else if (!waitingSince) waitingSince = st::stamp(millis());
      else if (millis() - waitingSince > 15000 && uxQueueMessagesWaiting(rqQ) == 0) {
        Serial.println("[net] a settings change did not arrive here: carrying on with the settings before");
        activeGen = wantedGen.load();
        waitingSince = 0;
      }
    }
    bool settled = !settleUntil || (int32_t)(millis() - settleUntil) >= 0;
    if (settled) settleUntil = 0;
    if (needCenter && settled) {
      needCenter = false;
      if (geocode() && lastDir && !needDir) {  // new area: fetch the node list again for it
        needDir = true;
        dirFails = 0;
        dirRetryAt = millis();
      }
    }
    if (cfg.s.demo) {
      if (wsStarted) {
        ws.disconnect();
        wsStarted = false;
      }
      setStatus(st::CONN_DEMO, "Demo mode (no network data)");
    } else if (coreScopeOff()) {
      if (wsStarted) {
        ws.disconnect();
        wsStarted = false;
      }
      setStatus(st::CONN_LIVE, "Radio only: CoreScope is off");
    } else if (clockOk) {
      uint32_t now = millis();
      // The node list: at start (needDir), then refreshed hourly. Failures back off instead of asking a
      // struggling server again straight away: 30 s, 1, 2, 4, then every 5 min at start; 5, 10, 20, then
      // every 30 min for the hourly refresh (the old list stays in use meanwhile).
      bool due = settled && !superseded() && (int32_t)(now - dirRetryAt) >= 0 && (needDir || (lastDir && now - lastDir > 60 * 60000));
      if (due) {
        dirQuiet = !needDir && wsLive;
        dirStopped = false;
        bool ok = loadDirectory();
        dirQuiet = false;
        if (!ok && dirStopped) {  // stopped for new settings: load again under those, with no wait and no failure counted
          needDir = true;
          dirRetryAt = millis();
        } else if (ok) {
          needDir = false;
          dirFails = 0;
          lastDir = lastObs = millis();
          if (!wsStarted) startWs();
          else if (wsLive) setStatus(st::CONN_LIVE, "Live from " + cfg.s.server.substr(cfg.s.server.find("//") == std::string::npos ? 0 : cfg.s.server.find("//") + 2));
        } else {
          int n = std::min(dirFails++, 4);
          uint32_t wait = needDir ? std::min<uint32_t>(30000u << n, 300000u) : std::min<uint32_t>(300000u << n, 1800000u);
          dirRetryAt = millis() + wait;
          Serial.printf("[corescope] node list: try again in %u s\n", (unsigned)(wait / 1000));
          if (!needDir && wsLive) {  // the feed is fine: keep showing LIVE
            setStatus(st::CONN_LIVE, "Live from " + cfg.s.server.substr(cfg.s.server.find("//") == std::string::npos ? 0 : cfg.s.server.find("//") + 2));
          }
        }
      }
      if (wsStarted) {
        ws.loop();
        if (millis() - wsLastMsg > 120000) {  // stale: force a reconnect
          wsLastMsg = millis();
          ws.disconnect();
        }
      }
    }
    // one tile per pass keeps the live feed flowing
    while (!tiles.empty() && tiles.front()->gen != tileGen) {
      delete tiles.front();
      tiles.pop_front();
    }
    if (!tiles.empty()) {
      Req *t = tiles.front();
      tiles.pop_front();
      doTile(*t, true);
      delete t;
      // An idle kept-alive TLS session still holds internal RAM; let it go once the burst is done.
      if (tiles.empty() && tlsTile.connected()) tlsTile.stop();
    }
    vTaskDelay(pdMS_TO_TICKS(tiles.empty() ? 5 : 1));
  }
}

void start(const store::DeviceCfg &c) {
  cfg = c;
  wifiTxWanted = wifiTxQuarter(cfg.s.wifiTx);
  hasCarto = !cfg.cartoKey.empty();
  cartoDay = cfg.cartoDay;
  mapSrc = cfg.mapSrc;
  ensureQueues();
  // Core 1, same priority as the UI. The display's refill interrupt lives on core 1 and pre-empts
  // anything there; JSON parsing and PNG decoding on core 0 used to compete with it for PSRAM and
  // starve the screen (lines, shaking). Core 0 is left to Wi-Fi and Bluetooth, which use internal RAM.
  // 12 KB: measured on a real panel (3.1.33), this task never used more than 6.2 KB of the 20 KB it had.
  // The 8 KB given back is internal memory, the scarce kind, and more than covers the screen task's larger stack.
  xTaskCreatePinnedToCore(task, "net", 12288, nullptr, 1, nullptr, 1);
  xTaskCreatePinnedToCore(cardTask, "card", 8192, nullptr, 1, nullptr, 1);  // map tiles from the SD card
}

void resetWifi() {
  wifiForgetKept();
  wm.resetSettings();
}

}  // namespace net
