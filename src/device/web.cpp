// Settings page served by the panel itself: http://meshtop.local (or the IP shown on STATUS)
#include "web.h"
#include "core/clockfmt.h"
#include "core/wakeflag.h"

#include <Arduino.h>
#include <WebServer.h>

#include "ble_radio.h"
#include "net.h"
#include "store.h"
#include "core/chatlog.h"
#include "core/kblayouts.h"
#include "core/server.h"
#include "app/board_name.h"

#include <algorithm>
#include <map>
#include <time.h>
#include "device/serial_log.h"  // last: Serial is the tee that also keeps the log for the SD card

#ifndef SCOPETHING_VERSION
#define SCOPETHING_VERSION "2.1.2"
#endif

namespace web {

static WebServer server(80);
static bool started = false;

static String esc(const std::string &s) {
  String o;
  for (char c : s) {
    if (c == '<') o += "&lt;";
    else if (c == '>') o += "&gt;";
    else if (c == '&') o += "&amp;";
    else if (c == '"') o += "&quot;";
    else o += c;
  }
  return o;
}
static String text(const char *name, const char *label, const std::string &v, const char *hint = "") {
  return String("<label>") + label + "<input name='" + name + "' value=\"" + esc(v) + "\"></label>" +
         (*hint ? String("<p class=h>") + hint + "</p>" : String());
}
static String numF(const char *name, const char *label, int v, int mn, int mx, const char *hint = "") {
  return String("<label>") + label + "<input type=number name='" + name + "' value='" + v + "' min='" + mn + "' max='" + mx + "'></label>" +
         (*hint ? String("<p class=h>") + hint + "</p>" : String());
}
static String check(const char *name, const char *label, bool v) {
  return String("<label class=c><input type=checkbox name='") + name + "' value=1" + (v ? " checked" : "") + "> " + label + "</label>";
}
static String select(const char *name, const char *label, const std::string &v, const std::vector<std::pair<const char *, const char *>> &opts) {
  String s = String("<label>") + label + "<select name='" + name + "'>";
  bool found = false;
  for (auto &o : opts) {
    bool sel = v == o.first;
    found |= sel;
    s += String("<option value=\"") + o.first + "\"" + (sel ? " selected" : "") + ">" + o.second + "</option>";
  }
  if (!found && !v.empty()) s += "<option value=\"" + esc(v) + "\" selected>" + esc(v) + "</option>";
  return s + "</select></label>";
}

// Public CoreScope servers run by local meshes. Checked against MESHtop's API (Nov 2026; NashMesh,
// NodakMesh, Michigan, Mesh Rheinland and Mayo Mesh Dec 2026: node list, observers and channels).
static const std::vector<std::pair<const char *, const char *>> KNOWN_SERVERS = {
    {"https://corescope.chicagolandmesh.org", "Chicagoland Mesh (Chicago, IL)"},
    {"https://analyzer.cascadiamesh.org", "CascadiaMesh (Pacific Northwest: Portland, Eugene)"},
    {"https://analyzer.mc.flmesh.us", "Florida Mesh (Florida)"},
    {"https://corescope.timmins.net", "Michigan (Detroit, Grand Rapids, Flint, Saginaw)"},
    {"https://corescope.mspmesh.org", "MSP Mesh (Minneapolis-St. Paul, MN)"},
    {"https://analyzer.nashme.sh", "NashMesh (Nashville, TN)"},
    {"https://mqtt.nodakmesh.org", "NodakMesh (North Dakota)"},
    {"https://analyzer.meshcore.cz", "MeshCore CZ (Czech Republic)"},
    {"https://corescope.mayomesh.net", "Mayo Mesh (Ireland, Scotland, Isle of Man)"},
    {"https://corescope.meshrheinland.de", "Mesh Rheinland (Germany: Cologne, D\xC3\xBCsseldorf, Ruhr)"},
    {"https://core.eastmesh.au", "EastMesh (East Coast Australia)"},
};

// A list of known servers, plus "Not listed" to type your own. The address box is what gets saved, so the page
// still works without scripts: the list only fills the box in.
static String serverPicker(const std::string &v) {
  std::string cur = v;
  while (!cur.empty() && cur.back() == '/') cur.pop_back();
  bool known = false;
  String s = "<label>CoreScope server<select id=srvpick onchange=\"var b=document.getElementById('srvbox'),i=document.getElementById('srv');"
             "if(this.value){i.value=this.value;b.style.display='none'}else{b.style.display='';i.focus()}\">";
  for (auto &o : KNOWN_SERVERS) {
    bool sel = cur == o.first;
    known |= sel;
    s += String("<option value=\"") + o.first + "\"" + (sel ? " selected" : "") + ">" + o.second + "</option>";
  }
  s += String("<option value=\"\"") + (known ? "" : " selected") + ">Not listed: enter it here</option></select></label>";
  s += String("<div id=srvbox") + (known ? " style='display:none'" : "") + "><label>Server address<input id=srv name='server' value=\"" +
       esc(v) + "\" placeholder='https://corescope.example.org'></label></div>";
  s += "<p class=h>Pick your region's CoreScope. Not on the list? Choose \"Not listed\" and type its address (ask your local "
       "mesh group). Only the server is needed, like https://analyzer.example.org: anything after it is removed. No CoreScope near you? Set Data source to \"My radio only\".</p>";
  return s;
}

static const char *CSS =
    "<style>body{margin:0;background:#0A0E13;color:#E6EDF3;font:16px system-ui,sans-serif}main{max-width:640px;margin:auto;padding:16px}"
    "h1{font-size:24px;margin:8px 0 2px}h1 span{color:#39D0FF}h2{font-size:14px;letter-spacing:.08em;color:#9FB0C2;margin:26px 0 8px;border-top:1px solid #1C2633;padding-top:16px}"
    "label{display:block;margin:10px 0 0;color:#C3CFDB;font-size:14px}input,select{display:block;width:100%;box-sizing:border-box;margin-top:4px;padding:10px;border-radius:8px;"
    "border:1px solid #263445;background:#0F151D;color:#E6EDF3;font-size:16px}label.c{display:flex;align-items:center;gap:8px}label.c input{width:auto;margin:0}"
    ".h{color:#7D8A9A;font-size:13px;margin:4px 0}button{margin-top:18px;padding:12px 18px;border:0;border-radius:10px;background:#39D0FF;color:#06202B;font-weight:700;font-size:16px}"
    "button.g{background:#16202C;color:#E6EDF3;border:1px solid #263445}.ok{background:#10251C;color:#3DDC97;padding:10px;border-radius:8px}"
    ".row{display:flex;justify-content:space-between;align-items:center;padding:8px 0;border-bottom:1px solid #1C2633}.row button{margin:0;padding:6px 10px}"
    "a{color:#39D0FF}footer{color:#7D8A9A;font-size:13px;margin:30px 0}</style>";

// ---- the Messages page is behind a PIN (v3.1.30)
// Saved chats include private channels and direct messages, and anyone on the same Wi-Fi can open this page.
// The PIN is shown on the panel (MESH > My radio > Saved chats). A browser that entered it gets a cookie
// that lasts until the panel restarts. Five wrong tries lock the page for five minutes.
static char unlockToken[20] = "";
static int pinFails = 0;
static uint32_t pinLockedAt = 0;
static bool messagesUnlocked() {
  if (!unlockToken[0]) return false;
  String c = server.header("Cookie");
  return c.indexOf(String("mtmsg=") + unlockToken) >= 0;
}
static bool pinLocked() {
  if (pinFails < 5) return false;
  if (millis() - pinLockedAt > 5 * 60 * 1000UL) {
    pinFails = 0;
    return false;
  }
  return true;
}
static void sendPinPage(const char *note) {
  String h = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><title>MESHtop messages</title>";
  h += CSS;
  h += "<main><h1><span>MESH</span>top messages</h1>";
  h += "<p class=h>Saved chats can include private channels and direct messages, so this page asks for a PIN. "
       "It is shown on the panel: <b>MESH &gt; My radio &gt; Saved chats &gt; Show PIN</b>.</p>";
  if (note && *note) h += String("<p style='color:#FFB547'>") + note + "</p>";
  if (!pinLocked())
    h += "<form method=post action=/unlock><label>PIN<input name=pin inputmode=numeric autocomplete=off maxlength=6 autofocus></label>"
         "<button type=submit>Open messages</button></form>";
  h += "<p><a href=/>Settings</a></p></main>";
  server.send(200, "text/html", h);
}
static void handleUnlock() {
  if (pinLocked()) {
    sendPinPage("Too many wrong tries. Wait five minutes.");
    return;
  }
  store::DeviceCfg c = store::snapshot();
  String pin = server.arg("pin");
  pin.trim();
  if (c.s.webPin >= 100000 && pin == String(c.s.webPin)) {
    pinFails = 0;
    if (!unlockToken[0]) snprintf(unlockToken, sizeof unlockToken, "%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random());
    server.sendHeader("Set-Cookie", String("mtmsg=") + unlockToken + "; Path=/; HttpOnly; SameSite=Strict");
    server.sendHeader("Location", "/messages");
    server.send(303);
    return;
  }
  if (++pinFails >= 5) pinLockedAt = millis();
  Serial.printf("[web] wrong Messages PIN (%d of 5)\n", pinFails);
  sendPinPage(pinLocked() ? "Too many wrong tries. Wait five minutes." : "That PIN isn't right.");
}

// Your radio's chats as saved on the SD card, newest conversation first (read-only).
static void handleMessages() {
  if (!messagesUnlocked()) {
    sendPinPage(pinLocked() ? "Too many wrong tries. Wait five minutes." : "");
    return;
  }
  String h = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><meta http-equiv=refresh content=30>"
             "<title>MESHtop messages</title>";
  h += CSS;
  h += "<style>.m{padding:8px 10px;margin:6px 0;border-radius:10px;background:#111922}.m.me{background:#0F2A36;margin-left:40px}"
       ".m .w{color:#39D0FF;font-size:13px}.m .t{color:#7D8A9A;font-size:12px;float:right}.m .x{white-space:pre-wrap;word-wrap:break-word;margin-top:2px}</style>";
  h += "<main><h1><span>MESH</span>top messages</h1><p class=h>Saved on the panel's memory card, as plain text (not encrypted). Refreshes every 30 seconds. <a href=/>Settings</a></p>";
  struct Conv {
    std::string title;
    bool isChannel = true;
    std::vector<st::ChatLine> msgs;
    long long last = 0;
  };
  std::map<std::string, Conv> convs;
  for (auto &name : net::sdListFiles("/scopething/chats")) {
    std::string path = "/scopething/chats/" + std::string(name.c_str() + (name.rfind('/') == std::string::npos ? 0 : name.rfind('/') + 1));
    std::string data;
    if (!net::sdReadTail(path, 60000, data)) continue;
    for (auto &l : st::chatParseAll(data)) {
      std::string k = (l.isChannel ? "c:" + l.chanName : "d:" + l.dmKey.substr(0, 12));
      Conv &c = convs[k];
      c.title = l.title.empty() ? (l.isChannel ? l.chanName : l.dmKey.substr(0, 8)) : l.title;
      c.isChannel = l.isChannel;
      c.last = std::max(c.last, l.ts);
      c.msgs.push_back(l);
    }
  }
  if (convs.empty()) h += "<p>No saved messages yet. They're saved while <b>Keep my chats on the SD card</b> is on, a memory card is in the panel, and your radio is connected.</p>";
  std::vector<Conv *> order;
  for (auto &kv : convs) order.push_back(&kv.second);
  std::sort(order.begin(), order.end(), [](Conv *a, Conv *b) { return a->last > b->last; });
  for (Conv *c : order) {
    std::stable_sort(c->msgs.begin(), c->msgs.end(), [](const st::ChatLine &a, const st::ChatLine &b) { return a.ts < b.ts; });
    h += "<h2>" + esc((c->isChannel ? "" : "@ ") + c->title) + "</h2>";
    size_t from = c->msgs.size() > 60 ? c->msgs.size() - 60 : 0;
    for (size_t i = from; i < c->msgs.size(); i++) {
      auto &m = c->msgs[i];
      time_t t = (time_t)(m.ts / 1000);
      struct tm lt;
      localtime_r(&t, &lt);
      char when[32];
      strftime(when, sizeof when, use12hClock() ? "%b %d, %I:%M %p" : "%b %d, %H:%M", &lt);
      h += String("<div class='m") + (m.mine ? " me" : "") + "'><span class=t>" + when + "</span><div class=w>" + esc(m.mine ? "You" : m.who) + "</div><div class=x>" +
           esc(m.text) + "</div></div>";
    }
  }
  h += "<footer>MESHtop " SCOPETHING_VERSION "</footer></main>";
  server.send(200, "text/html", h);
}

static void handleRoot() {
  store::DeviceCfg c = store::snapshot();
  store::Lists l = store::listsSnapshot();
  const st::Settings &s = c.s;
  String h;
  h.reserve(14000);
  h += "<!doctype html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>MESHtop</title>";
  h += CSS;
#ifdef MESHTOP_BOARD_NAME
  h += "</head><body><main><h1>MESH<span>top</span></h1><div class=h>" MESHTOP_BOARD_NAME " | v" SCOPETHING_VERSION " | ";
#else  // Linux: the computer's own name for its board
  h += "</head><body><main><h1>MESH<span>top</span></h1><div class=h>";
  h += esc(boardName());
  h += " | v" SCOPETHING_VERSION " | ";
#endif
  h += esc(store::statusSnapshot());
  h += "</div>";
  if (server.hasArg("saved")) h += "<p class=ok>Saved. The panel is applying your settings.</p>";
  h += "<form method=post action=/save>";
  h += "<h2>DATA SOURCE</h2>";
  h += select("data", "Show live data from", s.radioOnly() ? "radio" : s.radioOn ? "both" : "corescope",
              {{"both", "CoreScope and my radio"}, {"corescope", "CoreScope only (no radio)"}, {"radio", "My radio only (CoreScope off)"}});
  h += "<p class=h>My radio only never contacts CoreScope. The map shows your radio's contacts and the packets it hears; FEED and CHATTER are hidden.</p>";
  h += "<h2>WHERE TO WATCH</h2>";
  h += serverPicker(s.server);
  h += text("area", "Area", s.area, "City, zip code, or \"lat, lon\". Example: Naperville, IL  or  41.88, -87.63");
  h += numF("radius", "Radius (miles)", s.radiusMi, 5, 300);
  h += text("rpt", "Watch one repeater (optional)", s.watchRepeater, "Repeater name. When set, only traffic through that repeater is shown.");
  h += check("demo", "Demo mode (fake traffic, no network needed)", s.demo);
  h += "<h2>MAP + THEME</h2>";
  h += select("theme", "Theme", s.theme, {{"auto", "Auto: day mode from sunrise to sunset"}, {"dark", "Always dark"}, {"day", "Always day"}});
  h += select("style", "Night map style", s.mapStyle, {{"dark", "Dark"}, {"light", "Light (dimmed)"}, {"none", "No map (grid only)"}});
  h += text("carto", "CARTO API key (optional)", c.cartoKey,
            "Leave empty for the panel's own night map: OpenStreetMap, darkened here, in colour. With a key the night map is CARTO's instead: black with grey roads.");
  h += select("mapsrc", "Map source", std::to_string(c.mapSrc),
              {{"0", "SD card first, download what is missing"}, {"1", "Online first, SD card as backup"}, {"2", "SD card only (no downloads)"}});
  h += "<p class=h>Online first suits a card with an older or coarser map: the panel shows the newest tiles and falls back to the card "
       "when a download fails. After three failures in a row it uses the card for 3 minutes before it tries online again. "
       "SD card only never downloads a tile.</p>";
  h += check("cartoday", "Use CARTO for the day map too (needs the key)", c.cartoDay);
  h += check("ctrl", "Show CONTROL packets (ACKs etc.)", s.showControl);
  h += "<h2>MY NODES + ALERTS</h2>";
  h += text("mynodes", "My Nodes (names or key prefixes, comma separated)", s.myNodesText, "You can also add nodes on the panel: tap a node on the map, or use Find node.");
  h += check("almine", "Alert when My Nodes come back on the air or go silent", s.alertMyNodes);
  h += numF("quiet", "Back-on-air after quiet for (minutes)", s.quietMin, 5, 1440);
  h += numF("silent", "Gone silent after (hours)", s.silentHours, 1, 72);
  h += text("mentions", "Watch @mentions of these names", s.mentionNames, "Comma separated. A pop-up shows when someone @'s them in a public channel.");
  h += check("menmine", "Also watch @mentions of My Nodes", s.mentionMyNodes);
  h += text("keywords", "Keyword alerts", s.keywords, "Comma separated words to watch for in channel messages.");
  h += check("alnew", "Alert on new nodes inside the radius", s.alertNewNodes);
  h += check("sound", "Beep on alerts", s.alertSound);
  h += "<h2>YOUR RADIO</h2><p class=h>Send and receive on the mesh through your own MeshCore companion radio (e.g. XIAO nRF52840 + Wio-SX1262 with Companion Radio BLE firmware). Turn it on or off with the data source above. Disconnect the phone app from it first.</p>";
  h += text("rname", "Radio name (optional)", s.radioName, "Part of the Bluetooth name, e.g. MeshCore-DudeXIAO. Empty = nearest MeshCore radio.");
  h += numF("rpin", "Radio Bluetooth PIN", s.radioPin, 0, 999999, "MeshCore default is 123456.");
  h += text("quick", "Quick messages (optional)", s.quickMsgs,
            "The buttons under a chat, separated by |. Example: Test|73!|Copy that. Empty = MESHtop's own set.");
  h += check("chatsd", "Keep my chats on the SD card", s.chatsToSd);
  h += "<p class=h>Messages you send and receive on MESHtop are saved on the memory card, so they're still there after a restart. Read them on the <a href=/messages>Messages page</a>.</p>";
  h += check("phone", "Leave messages for my phone", s.phoneMode);
  h += "<p class=h>Messages stay waiting on your radio, so the MeshCore phone app still gets them. MESHtop shows channel messages from what your radio hears; direct messages only reach the phone app. Messages you send from MESHtop never appear in the phone app.</p>";
  h += "<h2>DISPLAY</h2>";
  h += check("nemoji", "Show emoji in names", s.nameEmoji);
  {
    std::vector<std::pair<const char *, const char *>> kb;
    for (const st::KbLayout &l : st::KB_LAYOUTS) kb.push_back({l.id, l.name});
    h += select("kblayout", "Keyboard layout", s.kbLayout, kb);
  }
  h += "<p class=h>Names of nodes, people and channels are shown with their emoji. Untick this for plain names. Emoji in messages are always shown.</p>";
  h += numF("bright", "Brightness (%)", c.brightness, 10, 100);
  h += numF("ambient", "Go back to the map when untouched for (minutes, 0 = never)", s.idleMin, 0, 240);
  h += select("dim", "When untouched", s.dimMode, {{"auto", "Dim at night (sunset to sunrise)"}, {"always", "Dim always"}, {"blanknight", "Turn the screen off at night"},
               {"blank", "Turn the screen off always"}, {"off", "Never (stay bright)"}});
  h += "<p class=h>\"Untouched\" is the number of minutes above (0 = never). With the screen off, the first touch only turns it "
       "back on. MESHtop keeps running while the screen is dark.</p>";
  h += select("tz", "Time zone", c.tz,
              {{"EST5EDT,M3.2.0,M11.1.0", "US Eastern"},
               {"CST6CDT,M3.2.0,M11.1.0", "US Central"},
               {"MST7MDT,M3.2.0,M11.1.0", "US Mountain"},
               {"MST7", "US Arizona"},
               {"PST8PDT,M3.2.0,M11.1.0", "US Pacific"},
               {"AKST9AKDT,M3.2.0,M11.1.0", "Alaska"},
               {"HST10", "Hawaii"},
               {"GMT0BST,M3.5.0/1,M10.5.0", "UK"},
               {"CET-1CEST,M3.5.0,M10.5.0/3", "Central Europe"},
               {"AEST-10AEDT,M10.1.0,M4.1.0/3", "Australia East"},
               {"UTC0", "UTC"}});
  h += select("wifitx", "Wi-Fi transmit power", s.wifiTx, {{"full", "Full (19.5 dBm)"}, {"15", "15 dBm"}, {"11", "11 dBm"}, {"8.5", "8.5 dBm"}});
  h += "<p class=h>Leave it on Full unless the picture jitters at high brightness: on some panels the power drawn for Wi-Fi "
       "disturbs the screen, and less of it helps. Lower power reaches less far, so try 15 first.</p>";
  h += "<h2>LOG</h2>";
  h += check("logsd", "Keep a log on the SD card", s.logToSd);
  h += "<p class=h>What the panel is doing, written to the memory card as it runs, in two files of about 1 MB (some hours each). "
       "Attach it when you report a problem: no USB cable needed.";
  if (!net::sdReady()) h += " <b>No memory card found, so no log is being kept.</b>";
  else if (s.logToSd) h += " <a href=/log download>Download the log</a> | <a href='/log?previous=1' download>the one before it</a>";
  h += "<br>The log names your area, your Wi-Fi network and addresses on your network. Remove those before posting it in public.</p>";
  h += "<button>Save settings</button></form>";

  h += "<h2>SAVED ON THE PANEL</h2>";
  if (l.myNodes.empty() && l.mentions.empty()) h += "<p class=h>Nothing yet. Nodes you add on the touchscreen show up here.</p>";
  for (auto &m : l.myNodes)
    h += "<form method=post action=/rm class=row><span>" + esc(m.second) + " <span class=h>My Node</span></span><input type=hidden name=k value=\"" + esc(m.first) +
         "\"><input type=hidden name=t value=n><button class=g>Remove</button></form>";
  for (auto &m : l.mentions)
    h += "<form method=post action=/rm class=row><span>@" + esc(m.second) + " <span class=h>mention watch</span></span><input type=hidden name=k value=\"" + esc(m.first) +
         "\"><input type=hidden name=t value=m><button class=g>Remove</button></form>";

  h += "<form method=post action=/radioforget class=row><span class=h>Paired with a different radio? Forget the saved one.</span><button class=g>Forget radio</button></form>";
  h += "<h2>WI-FI</h2><p class=h>Forget this Wi-Fi network and start the setup hotspot (MESHtop-Setup) again.</p>";
  h += "<form method=post action=/wifireset onsubmit=\"return confirm('Forget Wi-Fi and restart?')\"><button class=g>Reset Wi-Fi</button></form>";
  h += "<footer>Data: CoreScope | Map &copy; OpenStreetMap contributors | Enjoying MESHtop? <a href='https://buymeacoffee.com/hamradiodude'>Buy DudeTested a coffee</a></footer>";
  h += "</main></body></html>";
  server.send(200, "text/html; charset=utf-8", h);
}

static std::string arg(const char *n) { return std::string(server.arg(n).c_str()); }
static int argInt(const char *n, int def, int mn, int mx) {
  if (!server.hasArg(n)) return def;
  int v = server.arg(n).toInt();
  return v < mn ? mn : v > mx ? mx : v;
}

static void handleSave() {
  store::DeviceCfg c = store::snapshot();
  st::Settings &s = c.s;
  s.server = st::cleanServer(arg("server"));  // a pasted page address ("…/live#/live") becomes the server's
  if (s.server.empty()) s.server = st::Settings().server;
  s.area = arg("area");
  s.areaChosen = true;  // the settings page shows the area: saving it is choosing it
  if (s.area.empty()) s.area = st::Settings().area;
  s.radiusMi = argInt("radius", s.radiusMi, 5, 300);
  s.watchRepeater = arg("rpt");
  s.demo = server.hasArg("demo");
  s.mapStyle = arg("style");
  if (server.hasArg("theme")) s.theme = arg("theme");
  c.cartoKey = arg("carto");
  c.cartoDay = server.hasArg("cartoday");
  c.mapSrc = argInt("mapsrc", c.mapSrc, 0, 2);
  s.showControl = server.hasArg("ctrl");
  s.myNodesText = arg("mynodes");
  s.alertMyNodes = server.hasArg("almine");
  s.quietMin = argInt("quiet", s.quietMin, 5, 1440);
  s.silentHours = argInt("silent", s.silentHours, 1, 72);
  s.mentionNames = arg("mentions");
  s.mentionMyNodes = server.hasArg("menmine");
  s.keywords = arg("keywords");
  s.alertNewNodes = server.hasArg("alnew");
  s.alertSound = server.hasArg("sound");
  s.logToSd = server.hasArg("logsd");
  if (server.hasArg("wifitx")) s.wifiTx = arg("wifitx");
  if (server.hasArg("kblayout")) s.kbLayout = st::kbLayout(arg("kblayout")).id;
  c.brightness = argInt("bright", c.brightness, 10, 100);
  s.idleMin = argInt("ambient", s.idleMin, 0, 240);
  s.dimMode = arg("dim");
  if (server.hasArg("tz")) c.tz = arg("tz");
  std::string data = arg("data");
  if (data == "radio") s.useCoreScope = false, s.radioOn = true;
  else if (data == "corescope") s.useCoreScope = true, s.radioOn = false;
  else if (data == "both") s.useCoreScope = true, s.radioOn = true;
  s.radioName = arg("rname");
  if (server.hasArg("quick")) s.quickMsgs = arg("quick");
  s.radioPin = argInt("rpin", s.radioPin, 0, 999999);
  s.chatsToSd = server.hasArg("chatsd");
  s.nameEmoji = server.hasArg("nemoji");
  s.phoneMode = server.hasArg("phone");
  net::Event *e = new net::Event();
  e->type = net::EV_SETTINGS;
  e->cfg = c;
  net::post(e);
  server.sendHeader("Location", "/?saved=1");
  server.send(303);
}

static void handleRemove() {
  net::Event *e = new net::Event();
  e->type = net::EV_LIST_REMOVE;
  e->text = arg("k");
  e->ok = arg("t") == "m";
  net::post(e);
  server.sendHeader("Location", "/?saved=1");
  server.send(303);
}

static void handleWifiReset() {
  server.send(200, "text/html", "<meta name=viewport content='width=device-width'><body style='background:#0A0E13;color:#E6EDF3;font:18px sans-serif;padding:20px'>"
                                "Wi-Fi forgotten. The panel is restarting. Join the <b>MESHtop-Setup</b> hotspot to connect it again.");
  delay(500);
  net::resetWifi();
  delay(300);
  ESP.restart();
}

// The log file from the SD card (3.1.49). Sent whole, by the network task: lim::LOG_FILE_MAX keeps that short.
static void handleLog() {
  bool previous = server.hasArg("previous");
  if (!previous) {  // have the card task write what is still waiting, so the file ends at "now"
    uint32_t before = logfile::flushCount(), t0 = millis();
    logfile::askFlush();
    while (logfile::flushCount() == before && millis() - t0 < 1500) delay(20);
  }
  size_t size = 0;
  void *f = net::logOpen(previous, size);
  uint8_t *buf = f ? (uint8_t *)heap_caps_malloc(4096, MALLOC_CAP_SPIRAM) : nullptr;
  if (!f || !buf) {
    if (f) net::logClose(f);
    server.send(404, "text/plain; charset=utf-8",
                !net::sdReady() ? "No memory card in the panel, so no log is kept.\n"
                                : previous ? "There is no earlier log file yet.\n" : "No log file yet. Is \"Keep a log on the SD card\" ticked on the settings page?\n");
    return;
  }
  server.setContentLength(size);
  server.sendHeader("Content-Disposition", previous ? "attachment; filename=\"meshtop-log-previous.txt\"" : "attachment; filename=\"meshtop-log.txt\"");
  server.send(200, "text/plain; charset=utf-8", "");
  uint32_t t0 = millis();
  for (size_t sent = 0; sent < size && server.client().connected() && millis() - t0 < 30000;) {
    size_t n = net::logRead(f, buf, std::min<size_t>(4096, size - sent));
    if (!n) break;
    server.sendContent((const char *)buf, n);
    sent += n;
  }
  heap_caps_free(buf);
  net::logClose(f);
  Serial.printf("[web] log file sent (%s, %u bytes, %u ms)\n", previous ? "the one before" : "current", (unsigned)size, (unsigned)(millis() - t0));
}

void begin() {
  if (started) return;
  started = true;
  server.on("/", HTTP_GET, handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.on("/messages", HTTP_GET, handleMessages);
  server.on("/unlock", HTTP_POST, handleUnlock);
  server.on("/log", HTTP_GET, handleLog);
  server.on("/wake", [] {  // for a motion sensor: lights the screen like a touch, changes nothing else
    wakeRequested = true;
    Serial.println("[web] wake");
    server.send(200, "text/plain", "ok");
  });
  {
    static const char *HEADERS[] = {"Cookie"};
    server.collectHeaders(HEADERS, 1);
  }
  server.on("/rm", HTTP_POST, handleRemove);
  server.on("/wifireset", HTTP_POST, handleWifiReset);
  server.on("/radioforget", HTTP_POST, [] {
    bleradio::forget();
    server.sendHeader("Location", "/?saved=1");
    server.send(303);
  });
  server.onNotFound([] { server.send(404, "text/plain", "Not found"); });
  server.begin();
}

// Called by the network task, and also from INSIDE its long downloads (readBody in net_int.h, between node
// pages in net.cpp) so the page isn't stuck behind a big node list. So a handler runs in the middle of another
// network call and must stay quick and never make a network call itself: hand work to the network task
// with net::post() (as /save and /rm do). Reading the card is fine (FatFs has its own lock); /wifireset
// restarts the panel, so nothing is left half done.
void loop() {
  if (started) server.handleClient();
}

}  // namespace web
