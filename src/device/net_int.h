// What net.cpp (Wi-Fi, CoreScope, the live feed, the network task) and net_card.cpp (the memory card, map tiles,
// the card worker) share. Only those two files include this.
#pragma once
#include <Arduino.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include <atomic>
#include <mutex>
#include <string>

#include "net.h"
#include "store.h"
#include "web.h"

namespace net {

// net.cpp
extern const char *UA;                 // the User-Agent sent with every request
extern QueueHandle_t evQ, rqQ, sdQ;    // events to the screen, requests to the network task, to the card worker
extern std::atomic<uint32_t> tileGen;  // bumped when the map view changes: older tile requests are dropped
extern store::DeviceCfg cfg;           // belongs to the network task
extern NetworkClientSecure tlsApi, tlsTile;
extern NetworkClient plainApi, plainTile;
void ensureQueues();
extern std::atomic<bool> sdOkPub;  // the card state for the screen
extern std::mutex sdInfoMtx;
extern std::string sdInfo;         // the card line on the status screen (sdInfoMtx)

// net_card.cpp
extern std::atomic<bool> sdOk;       // a card is mounted
extern std::atomic<bool> sdChecked;  // the card has been looked for (mounted or not)
extern std::atomic<bool> cartoDay;   // ...and CARTO's light map is wanted by day too
extern std::atomic<int> mapSrc;     // Map source: 0 SD first, 1 online first, 2 SD only
extern std::atomic<bool> hasCarto;   // a CARTO key is set
void sdBegin();
void doTile(const Req &r, bool online);  // network task: one tile from the card or the internet
void cardTask(void *);                   // the card worker
// The node list kept on the card (3.1.51, core/nodefile.h). Network task only.
void nodesSaveOpen(const std::string &head);  // head: the file's first line when a new list starts, "" to carry on
void nodesSaveAdd(const RawNode &n);
void nodesSaveClose(bool done, bool whole = true);  // done: the list is finished; whole: and none of it is missing
int nodesLoad(const std::string &head);  // posts the saved list as EV_NODES; how many, or -1: none for these settings

// Read the response body ourselves instead of HTTPClient::writeToStream(): that loop spins on the TLS
// socket without ever yielding, and on a slow transfer it starved the idle task long enough for the
// task watchdog to reboot the panel (v2.1.29). We ask for HTTP/1.0 so the body is never chunked: it
// ends at Content-Length, or when the server closes the connection.
template <class Sink>
int readBody(HTTPClient &http, Sink &sink, int len, int timeoutMs) {
  NetworkClient *s = http.getStreamPtr();
  if (!s) return -1;
  static uint8_t *tmp = (uint8_t *)heap_caps_malloc(4096, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!tmp) return -1;
  uint32_t last = millis();
  size_t sinceYield = 0;
  while (true) {
    int a = s->available();
    if (a > 0) {
      int r = s->read(tmp, std::min(a, 4096));
      if (r > 0) {
        if (sink.write(tmp, r) != (size_t)r) return -3;  // too big
        last = millis();
        sinceYield += r;
        if (len > 0 && (int)sink.buf.size() >= len) break;
        if (sinceYield >= 16 * 1024) {  // let other tasks (and the idle task) run on long downloads
          sinceYield = 0;
          web::loop();  // and answer the settings page, so it isn't stuck behind a big node list
          vTaskDelay(1);
        }
        continue;
      }
    }
    if (!s->connected()) break;
    if (millis() - last > (uint32_t)timeoutMs) return -11;  // stalled
    vTaskDelay(pdMS_TO_TICKS(2));
  }
  return (int)sink.buf.size();
}

}  // namespace net
