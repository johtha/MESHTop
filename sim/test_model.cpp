#include "core/model.h"
#include "core/textfix.h"
#include "core/tilemem.h"
#include "core/server.h"
#include "core/stamp.h"
#include "device/limits.h"
#include <vector>
#include <algorithm>
#include <cstdio>
#include <cassert>
using namespace st;
static int64_t T = 1794800000000LL;
int main() {
  Model m; m.nowMs = [] { return T; };
  int routes = 0; std::vector<Alert> alerts; Route last;
  m.onRoute = [&](const Route &r) { routes++; last = r; };
  m.onAlert = [&](const Alert &a) { alerts.push_back(a); };
  m.cfg.radiusMi = 40; m.cfg.keywords = "anyone"; m.cfg.mentionNames = "Bravo-RPT"; m.cfg.alertNewNodes = true;
  auto K = [](char c, char d) { return std::string(1, c) + std::string(1, d) + std::string(62, d); };
  m.upsertNode(K('a','1'), "Alpha-RPT", "repeater", true, 41.90, -87.70, 0);
  m.upsertNode(K('b','2'), "Bravo-RPT", "repeater", true, 41.80, -87.90, 0);
  m.upsertNode(K('c','3'), "Charlie", "companion", true, 41.70, -87.60, T - 3*3600000LL);
  m.upsertNode(K('d','4'), "FarAway", "repeater", true, 34.05, -118.24, 0);
  Observer o; o.id = K('f','6'); o.name = "Obs-Home"; o.hasLoc = true; o.lat = 41.88; o.lon = -87.63; m.setObservers({o});
  m.cfg.myNodesText = "Charlie"; m.markDirectoryReady();
  MyNodeCard c; c.key = K('c','3'); c.name = "Charlie"; c.last = T - 3*3600000LL; m.setMyCards({c});
  T += 1000;
  // 1 advert via resolved path
  PacketIn p; p.hash="h1"; p.typeName="ADVERT"; p.pubKey=K('a','1'); p.name="Alpha-RPT"; p.hasLoc=true; p.lat=41.9; p.lon=-87.7;
  p.hops={"b2"}; p.resolved={K('b','2')}; p.observerId=K('f','6'); p.observerName="Obs-Home"; m.handlePacket(p);
  printf("advert route pts=%zu (expect 3)\n", last.pts.size());
  // 2 channel msg via prefixes, keyword + mention
  PacketIn q; q.hash="h2"; q.typeName="GRP_TXT"; q.channel="#chicago"; q.sender="KB9"; q.text="anyone hear @[Bravo-RPT]?"; q.hops={"a1","b2"}; q.observerId=K('f','6'); m.handlePacket(q);
  printf("channel route who=%s txt=%s pts=%zu\n", last.who.c_str(), last.txt.c_str(), last.pts.size());
  // 3 far away advert dropped (LA hop to Chicago observer > 250mi)
  int before = routes; PacketIn f; f.hash="h3"; f.typeName="ADVERT"; f.pubKey=K('d','4'); f.observerId=K('f','6'); m.handlePacket(f);
  printf("far advert routes added=%d (expect 0)\n", routes - before);
  // 4 control filtered by default
  before = routes; PacketIn a; a.hash="h4"; a.typeName="ACK"; a.hops={"a1"}; a.observerId=K('f','6'); m.handlePacket(a);
  printf("ack routes added=%d (expect 0)\n", routes - before);
  // 5 duplicate same path dropped
  before = routes; m.handlePacket(q); printf("dup routes added=%d (expect 0)\n", routes - before);
  // 6 trace with Charlie (my node, quiet 3h) -> back alert
  PacketIn t; t.hash="h5"; t.typeName="TRACE"; t.hops={"c3","a1"}; t.observerId=K('f','6'); m.handlePacket(t);
  // 7 new node advert
  PacketIn n; n.hash="h6"; n.typeName="ADVERT"; n.pubKey=K('a','7'); n.name="Brand-New"; n.hasLoc=true; n.lat=41.85; n.lon=-87.65; n.observerId=K('f','6'); m.handlePacket(n);
  for (auto &al : alerts) printf("ALERT [%d] %s | %s\n", al.kind, al.title.c_str(), al.body.c_str());
  printf("mentionMatch: %d %d %d %d\n", mentionMatch("@[Ridge-RPT] up?","Ridge-RPT"), mentionMatch("hi @ridge-rpt!","Ridge-RPT"), mentionMatch("@Ridge-RPT2","Ridge-RPT"), mentionMatch("Ridge-RPT","Ridge-RPT"));
  printf("channels=%zu first=%s unread=%d msgs=%zu feed=%zu\n", m.channels.size(), m.channels[0].name.c_str(), m.channels[0].unread, m.messages["chicago"].size(), m.feed.size());
  // silent check: NoGps-like node never heard -> uses lastHeard from card
  T += 7*3600000LL; m.checkSilent(); printf("after 7h silent alerts total=%zu last=%s\n", alerts.size(), alerts.back().title.c_str());
  // CHATTER memory budget: 50 channels x 60 messages -> each channel <= 40, total <= 800, newest channel kept whole
  for (int c = 0; c < 50; c++)
    for (int i = 0; i < 60; i++) {
      T += 1000;
      PacketIn g; g.hash = "c" + std::to_string(c) + "m" + std::to_string(i); g.typeName = "GRP_TXT";
      g.channel = "#ch" + std::to_string(c); g.sender = "S" + std::to_string(i); g.text = "msg " + std::to_string(i);
      g.observerId = K('f','6'); m.handlePacket(g);
    }
  size_t maxPer = 0;
  for (auto &kv : m.messages) maxPer = std::max(maxPer, kv.second.size());
  printf("chat budget: total=%zu (<=800) max per channel=%zu (<=40) newest channel=%zu (expect 40)\n", m.chatCount(), maxPer, m.messages["#ch49"].size());
  if (m.chatCount() > 800 || maxPer > 40 || m.messages["#ch49"].size() != 40) { printf("FAIL chat budget\n"); return 1; }
  {  // names on screen: tidied, never blank; the stored name is not touched. With "emoji in names" off the
     // emoji are left out; with it on (the default) they stay and only the marks that draw nothing go.
    struct Case { const char *in, *id, *want; };
    Case plain[] = {
        {"\xE2\x9A\xBE\xEF\xB8\x8FTown Ctr Prk\xF0\x9F\x8D\x93", "", "Town Ctr Prk"},  // baseball + variation selector, strawberry
        {"Base\xF0\x9F\x94\xB5", "", "Base"},
        {"Joe \xF0\x9F\x93\xA1 Repeater", "", "Joe Repeater"},  // no doubled space where the emoji was
        {"\xF0\x9F\x8D\x93\xF0\x9F\x8D\x93", "a1b2c3d4e5f60718", "a1b2c3d4"},  // all emoji: the start of the ID
        {"\xF0\x9F\x8D\x93", "", "(unnamed)"},
        {"#nwburbs", "", "#nwburbs"},
        {"Caf\xC3\xA9 Node", "", "Caf\xC3\xA9 Node"},  // accented letters are drawn from 3.1.53 (#34), no longer made plain
        {"", "abcd", ""},
    };
    Case withEmoji[] = {
        {"\xE2\x9A\xBE\xEF\xB8\x8FTown Ctr Prk\xF0\x9F\x8D\x93", "", "\xE2\x9A\xBETown Ctr Prk\xF0\x9F\x8D\x93"},  // the selector goes, the emoji stay
        {"Joe \xF0\x9F\x93\xA1 Repeater", "", "Joe \xF0\x9F\x93\xA1 Repeater"},
        {"\xF0\x9F\x8D\x93\xF0\x9F\x8D\x93", "a1b2c3d4e5f60718", "\xF0\x9F\x8D\x93\xF0\x9F\x8D\x93"},
        {"\xF0\x9F\x91\x8D\xF0\x9F\x8F\xBD Base", "", "\xF0\x9F\x91\x8D Base"},  // skin tone dropped
        {"\xE4\xB8\xAD\xE6\x96\x87", "abcd1234ef", "abcd1234"},  // no pictures for these: the start of the ID
        {"Caf\xC3\xA9 \xE2\x98\x95", "", "Caf\xC3\xA9 \xE2\x98\x95"},
        {"\xEF\xB8\x8F", "", "(unnamed)"},  // nothing but a mark that draws nothing
        {"#nwburbs", "", "#nwburbs"},
    };
    int bad = 0, n = 0;
    for (int pass = 0; pass < 2; pass++) {
      emojiInNames() = pass == 1;
      for (auto &c : pass ? withEmoji : plain) {
        if (!c.in) continue;
        n++;
        std::string got = displayName(c.in, c.id);
        if (got != c.want) {
          printf("FAIL displayName(\"%s\") with emoji %s = \"%s\", wanted \"%s\"\n", c.in, pass ? "on" : "off", got.c_str(), c.want);
          bad++;
        }
      }
    }
    printf("names on screen: %d of %d cases right\n", n - bad, n);
    if (bad) return 1;
    // message text: emoji stay whatever the names setting is; characters without a picture still go
    struct { const char *in, *want; } texts[] = {
        {"@[\xF0\x9F\xA6\x8A" "FoxNet] hi \xE2\x9D\xA4\xEF\xB8\x8F", "@\xF0\x9F\xA6\x8A" "FoxNet hi \xE2\x9D\xA4"},
        {"\xE2\x9E\xA1 go", "\xE2\x9E\xA1 go"},  // an arrow that has a picture
        {"a \xE2\x86\x92 b", "a -> b"},           // one that hasn't: still written out
        {"\xE4\xB8\xAD ok", "ok"},
        {"1\xEF\xB8\x8F\xE2\x83\xA3 first", "1 first"},  // a keycap: the digit stays
    };
    emojiInNames() = false;
    for (auto &t : texts)
      if (displayText(t.in) != t.want) {
        printf("FAIL displayText(\"%s\") = \"%s\", wanted \"%s\"\n", t.in, displayText(t.in).c_str(), t.want);
        bad++;
      }
    emojiInNames() = true;
    // UTF-8 helpers used when a message is typed and sent
    std::string s = "a\xF0\x9F\x91\x8D" "b";
    bool u = utf8(0x1F44D) == "\xF0\x9F\x91\x8D" && utf8('A') == "A" && utf8(0xE9) == "\xC3\xA9" && utf8(0x2764) == "\xE2\x9D\xA4" &&
             utf8Offset(s, 0) == 0 && utf8Offset(s, 1) == 1 && utf8Offset(s, 2) == 5 && utf8Offset(s, 9) == 6 &&
             utf8Before(s, 5) == 0x1F44D && utf8Before(s, 1) == 'a' && utf8Before(s, 0) == 0 && utf8Before(s, 6) == 'b' &&
             utf8Clip(s, 6) == s && utf8Clip(s, 5) == "a\xF0\x9F\x91\x8D" && utf8Clip(s, 4) == "a" && utf8Clip(s, 1) == "a" && utf8Clip(s, 0).empty() &&
             isEmoji(0x1F44D) && isEmoji(0xA9) && !isEmoji('A') && !isEmoji(0xFE0F) && isEmojiModifier(0xFE0F) && isEmojiModifier(0x1F3FD) && !isEmojiModifier(0x1F44D);
    if (!u) printf("FAIL UTF-8 helpers\n"), bad++;
    printf("message text and UTF-8 helpers: %s\n", bad ? "FAILED" : "ok");
    if (bad) return 1;
  }
  {  // Where a map tile comes from (core/tilemem.h), played through the way the card worker, the network task
     // and the map's own upgrade requests work together. With a CARTO key the night map ends up CARTO's
     // wherever CARTO can be had, and a square is never left empty while the card has any tile for it.
    enum Src { NONE, CARTO_SAVED, CARTO_NET, CARD_OTHER, OSM_NET };
    struct Shown {
      Src first, last;  // what the square shows at once, and in the end
      bool standIn;     // the map still treats it as a stand-in
      bool toldOfMiss;  // a failed upgrade was reported to the map (it must not be)
    };
    auto play = [](bool night, bool key, bool online, bool cartoOnCard, bool otherOnCard, bool cartoReachable) {
      // one request, as the card worker and then the network task treat it
      auto one = [&](bool upgrade, bool &standIn, bool &told) {
        st::TileAsk ask = {night, key, upgrade};
        standIn = false;
        told = true;
        if (st::tileWantsCarto(ask) && cartoOnCard) return CARTO_SAVED;  // the card worker
        if (st::tileCardOthers(ask) && otherOnCard) {
          standIn = st::tileStandIn(ask, false);
          return CARD_OTHER;
        }
        if (online) {  // the network task
          if (!st::tileWantsCarto(ask)) return OSM_NET;
          if (cartoReachable) return CARTO_NET;
        }
        told = st::tileReportMiss(ask);
        return NONE;
      };
      Shown s = {NONE, NONE, false, false};
      bool told = true;
      s.first = s.last = one(false, s.standIn, told);
      for (int i = 0; i < 3 && s.standIn && online; i++) {  // the map asks for CARTO's own tile while it shows a stand-in
        bool standIn = false;
        Src got = one(true, standIn, told);
        if (got != NONE) {
          s.last = got;
          s.standIn = standIn;
        } else if (told) s.toldOfMiss = true;
      }
      return s;
    };
    int wrong = 0, empty = 0, mismarked = 0, noisy = 0;
    for (int m = 0; m < 64; m++) {
      bool night = m & 1, key = m & 2, online = m & 4, cartoOnCard = m & 8, otherOnCard = m & 16, cartoReachable = m & 32;
      bool wants = night && key;
      Src want = !wants ? (otherOnCard ? CARD_OTHER : online ? OSM_NET : NONE)
                 : cartoOnCard ? CARTO_SAVED : (online && cartoReachable) ? CARTO_NET : otherOnCard ? CARD_OTHER : NONE;
      Shown s = play(night, key, online, cartoOnCard, otherOnCard, cartoReachable);
      wrong += s.last != want;                                                   // what the square shows in the end
      empty += ((wants && cartoOnCard) || otherOnCard) && s.first == NONE;       // the card had a tile, yet the square began empty
      mismarked += s.standIn != (wants && s.last == CARD_OTHER);                 // marked a stand-in exactly while it is one
      noisy += s.toldOfMiss;
    }
    bool waits = st::tileUpgradeWaitMs(0) <= 5000 && st::tileUpgradeWaitMs(250) <= 600000 && st::tileUpgradeWaitMs(1) >= 20000;
    for (int i = 0; i < 20; i++) waits = waits && st::tileUpgradeWaitMs(i) <= st::tileUpgradeWaitMs(i + 1);
    printf("map tile sources: 64 cases; wrong in the end %d, began empty though the card had a tile %d, stand-in marked wrongly %d, "
           "failed upgrade reported %d; waits between upgrade requests %s\n", wrong, empty, mismarked, noisy, waits ? "ok" : "WRONG");
    if (wrong || empty || mismarked || noisy || !waits) {
      printf("FAIL map tile sources\n");
      return 1;
    }
  }
  {  // Hop lookup (3.1.44): the quick way must name the same node as going through all of them, always:
     // after nodes are added, when a node gets its position later, and after the list is emptied and refilled.
    st::Model m;
    m.center = {36.16, -86.78};
    uint32_t seed = 777;
    auto rnd = [&]() {
      seed = seed * 1664525u + 1013904223u;
      return seed >> 8;
    };
    auto key = [&]() {
      static const char *hx = "0123456789abcdef";
      std::string k;
      // few different first bytes, so that prefixes collide the way one-byte hops do on a real mesh
      k += hx[rnd() % 4];
      k += hx[rnd() % 16];
      for (int i = 0; i < 62; i++) k += hx[rnd() % 16];
      return k;
    };
    int wrong = 0, asked = 0, found = 0;
    std::vector<std::string> keys;
    auto compare = [&]() {
      for (int q = 0; q < 400; q++) {
        std::string k = keys[rnd() % keys.size()];
        size_t len = (size_t[]){2, 2, 4, 6, 1, 3}[rnd() % 6];
        std::string pre = k.substr(0, len);
        if (rnd() % 7 == 0) pre[0] = (char)toupper(pre[0]);
        if (rnd() % 11 == 0) pre = "zz";
        st::LatLon near = {36.16 + (int)(rnd() % 400) / 100.0 - 2, -86.78 + (int)(rnd() % 400) / 100.0 - 2};
        st::Node *a = m.nodeByPrefixForTest(pre, near, false), *b = m.nodeByPrefixForTest(pre, near, true);
        asked++;
        if (a) found++;
        if (a != b) wrong++;
      }
    };
    for (int round = 0; round < 3; round++) {
      for (int i = 0; i < 300; i++) {
        std::string k = key();
        keys.push_back(k);
        bool loc = rnd() % 5 != 0;
        m.upsertNode(k, "n", "repeater", loc, 36.16 + (int)(rnd() % 600) / 100.0 - 3, -86.78 + (int)(rnd() % 600) / 100.0 - 3, 1);
        if (i % 50 == 0) compare();
      }
      compare();
      for (int i = 0; i < 60; i++)  // a node heard of without a position gets one later
        m.upsertNode(keys[rnd() % keys.size()], "", "", true, 36.5, -86.5, 2);
      compare();
      if (round == 1) {  // a change of server: the list is emptied and filled again
        m.nodes.clear();
        m.nodeIndex.clear();
        keys.clear();
        for (int i = 0; i < 300; i++) {
          std::string k = key();
          keys.push_back(k);
          m.upsertNode(k, "n", "repeater", true, 36.0 + (int)(rnd() % 100) / 100.0, -86.9 + (int)(rnd() % 100) / 100.0, 1);
        }
        compare();
      }
    }
    printf("hop lookup: %d lookups, %d found a node, quick way differs from the long way %d\n", asked, found, wrong);
    if (wrong || found < asked / 10) {
      printf("FAIL hop lookup\n");
      return 1;
    }
  }
  {  // Time stamps (3.1.41): a wait that has just begun must not look finished. The old stamp (now | 1) was a
     // millisecond in the future on every even millisecond, and "now - stamp" then came out as four billion.
    int future = 0, oldFuture = 0, zero = 0, n = 0;
    for (uint32_t now : {0u, 1u, 2u, 3u, 1000u, 1001u, 71015158u, 71015159u, 0x7FFFFFFFu, 0x80000000u, 0xFFFFFFFEu, 0xFFFFFFFFu}) {
      n++;
      uint32_t s = st::stamp(now);
      if (!s) zero++;
      if ((uint32_t)(now - s) > 1) future++;  // elapsed time right after stamping: 0 or 1 ms, never "ages ago"
      if ((uint32_t)(now - (now | 1)) > 120000) oldFuture++;
    }
    printf("time stamps: %d times; a fresh stamp looks old %d (the old way: %d), stamp is 0 %d\n", n, future, oldFuture, zero);
    if (future || zero || !oldFuture) {
      printf("FAIL time stamps\n");
      return 1;
    }
  }
  {  // Server address and node list paging (3.1.41). A pasted page address must come down to the server, and a
     // server that doesn't say "has_more" must still be read to the end (NashMesh: 1,895 nodes, the panel took 100).
    struct { const char *in, *out; } addr[] = {
        {"https://analyzer.nashme.sh/live#/live", "https://analyzer.nashme.sh"},
        {"https://analyzer.nashme.sh/#/live", "https://analyzer.nashme.sh"},
        {"https://analyzer.nashme.sh/", "https://analyzer.nashme.sh"},
        {"  https://Analyzer.NashMe.sh/map?x=1  ", "https://analyzer.nashme.sh"},
        {"HTTPS://corescope.chicagolandmesh.org", "https://corescope.chicagolandmesh.org"},
        {"https://corescope.chicagolandmesh.org/api/nodes", "https://corescope.chicagolandmesh.org"},
        {"analyzer.example.org/live", "analyzer.example.org"},
        {"https://example.org/corescope", "https://example.org/corescope"},
        {"https://example.org/corescope/live#/live", "https://example.org/corescope"},
        {"https://example.org/Mesh/", "https://example.org/Mesh"},
        {"http://192.168.1.50:8080/#/nodes", "http://192.168.1.50:8080"},
        {"https://mqtt.nodakmesh.org/", "https://mqtt.nodakmesh.org"},
        {"", ""},
    };
    int badAddr = 0;
    for (auto &a : addr) {
      std::string got = st::cleanServer(a.in);
      if (got != a.out || st::cleanServer(got) != got) {
        badAddr++;
        printf("  address \"%s\" -> \"%s\", expected \"%s\"\n", a.in, got.c_str(), a.out);
      }
    }
    // Read a list of n nodes page by page from three kinds of server, and count what the panel ends up with.
    int badPages = 0, cases = 0;
    for (int kind = 0; kind < 3; kind++)  // 0: says has_more, 1: only gives total, 2: gives neither
      for (int n : {0, 1, 99, 100, 101, 200, 765, 1895, 2500}) {
        int loaded = 0, pages = 0;
        for (; pages < 100; pages++) {
          int got = std::min(100, n - loaded);
          loaded += got;
          st::PageSeen p;
          p.got = got;
          p.loaded = loaded;
          p.pageSize = 100;
          if (kind == 0) p.hasMoreKnown = true, p.hasMore = loaded < n;
          if (kind <= 1) p.serverTotal = n;
          if (!st::morePages(p)) {
            pages++;
            break;
          }
        }
        cases++;
        int most = n / 100 + 2;  // at most one extra request (an empty page) to find the end
        if (loaded != n || pages > most) {
          badPages++;
          printf("  kind %d, %d nodes: loaded %d in %d requests\n", kind, n, loaded, pages);
        }
      }
    // a server whose "total" is wrong must not make the panel ask forever
    st::PageSeen stuck;
    stuck.serverTotal = 5000;
    stuck.got = 0;
    stuck.loaded = 300;
    bool stops = !st::morePages(stuck);
    printf("server address and node pages: %d addresses, wrong %d; %d lists, wrong %d; an empty page ends it %s\n",
           (int)(sizeof addr / sizeof addr[0]), badAddr, cases, badPages, stops ? "yes" : "NO");
    if (badAddr || badPages || !stops) {
      printf("FAIL server address and node pages\n");
      return 1;
    }
  }
  {  // The lists that stop a route being drawn twice only matter for a few minutes, so they must stay small.
     // Until 3.1.35 they grew to 1,500 paths (about 250 KB of the panel's PSRAM) before they were swept.
    Model rm;
    rm.nowMs = [] { return T; };
    int drawn = 0;
    rm.onRoute = [&](const Route &) { drawn++; };
    rm.cfg.radiusMi = 40;
    rm.upsertNode(K('a','1'), "Alpha-RPT", "repeater", true, 41.90, -87.70, 0);
    rm.upsertNode(K('b','2'), "Bravo-RPT", "repeater", true, 41.80, -87.90, 0);
    rm.upsertNode(K('c','3'), "Charlie", "repeater", true, 41.70, -87.60, 0);
    Observer ro; ro.id = K('f','6'); ro.name = "Obs-Home"; ro.hasLoc = true; ro.lat = 41.88; ro.lon = -87.63;
    rm.setObservers({ro});
    rm.markDirectoryReady();
    auto heard = [&](const std::string &hash, std::vector<std::string> hops) {
      PacketIn x;
      x.hash = hash;
      x.typeName = "ADVERT";
      x.hops = std::move(hops);
      x.observerId = K('f','6');
      rm.handlePacket(x);
    };
    size_t most = 0;
    for (int sec = 0; sec < 1800; sec++) {  // half an hour, three new transmissions a second
      T += 1000;
      heard("r" + std::to_string(sec) + "a", {"a1", "b2"});
      heard("r" + std::to_string(sec) + "b", {"b2", "c3"});
      heard("r" + std::to_string(sec) + "c", {"c3", "a1"});
      most = std::max(most, rm.pathsKept());
    }
    int steady = drawn;
    T += 1000;
    heard("dup", {"a1", "b2"});
    T += 30000;
    heard("dup", {"a1", "b2"});  // the same path of the same transmission half a minute later: not drawn again
    int dup = drawn - steady;
    steady = drawn;
    const std::vector<std::vector<std::string>> ways = {{"a1"}, {"b2"}, {"c3"}, {"a1", "b2"}, {"b2", "a1"}, {"b2", "c3"}, {"c3", "b2"}, {"c3", "a1"}};
    for (auto &w : ways) {  // one transmission heard over eight different paths: six are drawn
      T += 1000;
      heard("many", w);
    }
    int many = drawn - steady;
    // three a second: a path is kept 60 to 80 seconds (240 at most), a transmission's count 300 to 320 (960 at most)
    printf("route memory: %zu entries at the most in half an hour (must stay under 1300); a repeat drawn %d time (1); eight paths of one transmission drawn %d times (6)\n",
           most, dup, many);
    if (most > 1300 || most < 900 || dup != 1 || many != 6) {
      printf("FAIL route memory\n");
      return 1;
    }
  }
  {  // Map tiles and memory, played through the way main.cpp does it, for every amount of memory the panel
     // could have. Whatever is free: the tiles of the screen load, as many as fit, and then stay. Nothing is
     // let go and loaded again for ever (3.1.26 and 3.1.27-34 did that: tiles going black in turn), and a map
     // that is showing keeps its tiles however long it goes without a redraw (3.1.35 let one go).
    const size_t KB = 1024, TILE = 132 * KB, FILEB = 50 * KB;  // a tile in memory, and its file while it is decoded
    const st::TileLimits &L = lim::TILE_LIMITS;
    const int SHOWN = 15;  // 800 x 480 shows up to 5 x 3 tiles
    struct T2 {
      int id;
      uint32_t used, pass;
    };
    struct Result {
      int heldEnd = 0, heldAfterMove = 0, lateLoads = 0, shownDrops = 0, refused = 0;
      size_t lowestSteady = (size_t)-1;
      bool gaveBackWhileHidden = true;
    };
    // what: 0 nothing else happens
    //       1 the map is moved three tiles sideways at second 100
    //       2 something else takes 300 KB for one second at second 60;  3 the same for six seconds
    //       4 a quiet map: from second 60 it is only redrawn every two minutes, while the rest of the panel
    //         slowly takes 300 KB more
    //       5 another tab is up from second 100 to second 220, then the map again
    auto play = [&](size_t base, int what) {
      Result r;
      std::vector<T2> cache = {{100, 1, 0}, {101, 2, 0}, {102, 3, 0}};  // three tiles left from another view
      std::vector<std::pair<int, int>> pending;                        // tile -> the second it may be asked for again
      st::TileCritical low;
      bool critical = false;
      uint32_t pass = 0, tilePass = 0, hiddenFor = 0;
      size_t other = 0;  // memory something else is using just now
      auto freeNow = [&](size_t extra) {
        size_t used = cache.size() * TILE + other + extra;
        return base > used ? base - used : (size_t)0;
      };
      auto trim = [&](bool tick) {
        if (tick) critical = low.check(freeNow(0), L);
        for (;;) {
          auto shown = [&](size_t i) { return st::tileOnScreen(cache[i].pass, tilePass, hiddenFor); };
          int i = st::tileToDrop(cache.size(), freeNow(0), critical, L, shown, [&](size_t k) { return cache[k].used; });
          if (i < 0) break;
          r.shownDrops += shown((size_t)i);
          cache.erase(cache.begin() + i);
        }
      };
      const int END = what == 4 ? 600 : what == 5 ? 420 : 260;
      for (int sec = 0; sec < END; sec++) {
        uint32_t now = 10 + 1000u * sec;
        int first = what == 1 && sec >= 100 ? 3 : 0;  // the view: tiles first .. first + SHOWN - 1
        other = (what == 2 && sec == 60) || (what == 3 && sec >= 60 && sec < 66) ? 300 * KB : 0;
        if (what == 4) other = (size_t)std::clamp(sec - 60, 0, 300) * KB;
        bool hidden = what == 5 && sec >= 100 && sec < 220;
        hiddenFor = hidden ? 1000u * (sec - 100 + 1) : 0;
        bool redraw = !hidden && (what != 4 || sec < 60 || sec % 120 == 0);
        std::vector<int> wanted;
        if (redraw) {  // the map uses the tiles it has and notes the ones it lacks
          tilePass = ++pass;
          for (int id = first; id < first + SHOWN; id++) {
            bool have = false;
            for (auto &t : cache)
              if (t.id == id) {
                t.used = now;
                t.pass = pass;
                have = true;
              }
            if (have) continue;
            bool waits = false;
            for (auto &p : pending) waits = waits || (p.first == id && sec < p.second);
            if (waits) continue;
            std::erase_if(pending, [&](auto &p) { return p.first == id; });
            pending.push_back({id, sec + 90});
            wanted.push_back(id);
          }
        }
        // the next round of loop(): make room first, then ask
        if (!wanted.empty()) trim(false);
        for (int id : wanted) {
          std::erase_if(pending, [&](auto &p) { return p.first == id; });
          if (!st::tileAdmit(freeNow(0), L)) {  // refused: asked again in a minute
            pending.push_back({id, sec + 60});
            r.refused++;
            continue;
          }
          // while a tile is decoded its file is in memory too; the once-a-second check may fall right then
          if (id % 4 == 0) critical = low.check(freeNow(TILE + FILEB), L);
          if (cache.size() >= 16) {  // the cache is full: the tile used longest ago goes
            size_t lru = 0;
            for (size_t i = 1; i < cache.size(); i++)
              if ((int32_t)(cache[i].used - cache[lru].used) < 0) lru = i;
            cache.erase(cache.begin() + lru);
          }
          cache.push_back({id, now, tilePass});
          if (sec >= END - 60) r.lateLoads++;
          trim(false);
        }
        trim(true);  // the once-a-second check
        int held = 0;
        for (auto &t : cache) held += t.id >= first && t.id < first + SHOWN;
        if (sec == 100) r.heldAfterMove = held;
        if (sec == END - 1) r.heldEnd = held;
        if (what <= 1 && sec > 30) r.lowestSteady = std::min(r.lowestSteady, freeNow(0));
        if (what == 5 && sec == 215) r.gaveBackWhileHidden = freeNow(0) >= L.trimBelow || cache.empty();
      }
      return r;
    };
    int cases = 0, bad[7] = {0};
    for (size_t base = 300 * KB; base <= 3600 * KB; base += 4 * KB) {  // free PSRAM with no tile held
      int fit = base >= L.admitAt ? (int)std::min<size_t>(SHOWN, (base - L.admitAt) / TILE + 1) : 0;
      bool calm4 = base >= fit * TILE + 300 * KB + L.criticalBelow;  // in case 4, memory never gets critically short
      for (int what = 0; what < 6; what++) {
        Result r = play(base, what);
        cases++;
        bad[0] += r.lateLoads > 0;                             // still loading in the last minute: something keeps being thrown out
        bad[1] += (what != 4 || calm4) && r.heldEnd != fit;    // as many of the screen's tiles as fit, no fewer: also after a dip, a move, a quiet spell, another tab
        bad[2] += (what <= 1 || what == 5 || (what == 4 && calm4)) && r.shownDrops > 0;  // a tile on the screen is never let go without real need
        bad[3] += what == 1 && fit == SHOWN && r.heldAfterMove != SHOWN;                   // moved: the new tiles come at once, not a minute later
        bad[4] += what == 2 && base >= SHOWN * TILE + 300 * KB + L.criticalBelow / 2 && r.shownDrops > 0;  // a short dip that stays above the last-resort line costs nothing
        bad[5] += what <= 1 && fit > 0 && r.lowestSteady + TILE < L.admitAt;               // tiles alone never take memory under admitAt less one tile
        bad[6] += !r.gaveBackWhileHidden;                      // with another tab up for a minute, tiles give memory back
      }
    }
    printf("map tile memory: %d cases; kept reloading %d, wrong number of tiles %d, lost a shown tile without need %d, slow after a move %d, "
           "lost tiles to a short dip %d, went too low %d, kept memory while hidden %d\n", cases, bad[0], bad[1], bad[2], bad[3], bad[4], bad[5], bad[6]);
    for (int b : bad)
      if (b) {
        printf("FAIL map tile memory\n");
        return 1;
      }
  }
}
