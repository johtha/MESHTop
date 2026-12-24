// MESHtop core model: portable C++ (no Arduino), shared by the panel firmware and the desktop simulator.
// Everything here runs on ONE thread (the UI loop). The network task only hands over parsed data.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "pstr.h"

namespace st {

struct LatLon {
  double lat = 0, lon = 0;
};

enum Role : uint8_t { ROLE_UNKNOWN = 0, ROLE_COMPANION, ROLE_REPEATER, ROLE_ROOM, ROLE_SENSOR, ROLE_OBSERVER };
Role parseRole(const std::string &r);
const char *roleName(Role r);

// Packet groups used by the feed filter (same as the Car Thing version)
enum Group : uint8_t { G_ADVERT = 0, G_CHANNEL, G_DM, G_TRACE, G_PATH, G_CONTROL, G_COUNT };
const char *groupName(Group g);
uint32_t groupColor(Group g);  // 0xRRGGBB

struct Node {
  PStr key;  // full public key, lower-case hex (stored in external RAM)
  PStr name;
  Role role = ROLE_UNKNOWN;
  bool hasLoc = false;
  double lat = 0, lon = 0;
  int64_t last = 0;  // epoch ms, 0 = unknown
};

struct Observer {
  std::string id, name, iata;
  bool hasLoc = false;
  double lat = 0, lon = 0;
  int64_t last = 0;
  int pkh = 0;  // packets last hour
};

// One decoded packet from CoreScope's live feed (already parsed from JSON)
struct PacketIn {
  std::string hash, typeName, observerId, observerName;
  std::vector<std::string> hops;      // hop prefixes (hex)
  std::vector<std::string> resolved;  // full keys per hop, "" when unknown
  bool hasSnr = false;
  float snr = 0;
  // decoded payload
  std::string pubKey, name, channel, sender, text;
  bool hasLoc = false;
  double lat = 0, lon = 0;
  bool noChatter = false;  // radio only: CHATTER is hidden, so the message isn't added there (alerts still run)
};

struct Route {
  std::vector<LatLon> pts;
  Group group = G_CONTROL;
  std::string label, who, txt, obs, senderKey;
  int hops = 0;
  bool hasSnr = false;
  float snr = 0;
  bool mine = false;
  bool feed = true;  // first copy of this transmission (others only draw streaks)
  int64_t ts = 0;
};

struct ChannelInfo {
  std::string hash, name, last, who;
  int count = 0;
  int64_t ts = 0;
  int unread = 0;
  uint32_t histAsked = 0;  // screen clock when its messages were last asked for (0: never); see selectChannel
};

struct ChatMsg {
  std::string id, who, text;
  int64_t ts = 0;
  int rep = 1, hops = -1;
  bool hasSnr = false;
  float snr = 0;
  std::vector<std::string> obs;
  bool fresh = false;
};

enum AlertKind : uint8_t { A_BACK = 0, A_SILENT, A_KEYWORD, A_NEWNODE, A_MENTION, A_TEST };
struct Alert {
  AlertKind kind = A_TEST;
  std::string title, body, channel, key;
  bool hasLoc = false;
  double lat = 0, lon = 0;
  uint32_t color = 0xE6EDF3;
  int64_t ts = 0;
  bool openChannel = false;
  std::string radioConv;  // MeshThing conversation to open
};

struct MyNodeCard {
  std::string key, name;
  Role role = ROLE_UNKNOWN;
  int64_t last = 0;
  bool hasSnr = false;
  float avgSnr = 0;
  int today = -1, observers = -1;
  bool hasLoc = false;
  double lat = 0, lon = 0;
  int status = 2;  // 0 active, 1 degraded, 2 silent
};

struct Watch {  // a node watched for @mentions
  std::string key, name;
  int src = 0;  // 0 picked, 1 settings, 2 my node
};

struct Settings {
  std::string server = "https://corescope.chicagolandmesh.org";
  std::string area = "Chicago, IL";
  // The user has set the area (3.1.53): saved the settings page, or had an area other than the default before.
  // Until then the area is only the default, and "Share my area" would put the user in Chicago (issue #31).
  bool areaChosen = false;
  int radiusMi = 60;
  std::string watchRepeater;
  std::string myNodesText;   // comma list from the setup page
  std::string keywords;      // comma list
  std::string mentionNames;  // comma list
  std::string mapStyle = "dark";  // dark | light | none
  bool showControl = false;
  bool alertMyNodes = true;
  int quietMin = 60;
  int silentHours = 6;
  bool alertNewNodes = false;
  bool mentionMyNodes = true;
  int idleMin = 5;                // minutes untouched before going back to the map and dimming (0 = never)
  std::string dimMode = "auto";  // when idle: auto (at night) | always | off
  bool feedFolded = false;       // the map's live traffic panel folded down to one line
  std::string theme = "auto";    // auto (day after sunrise) | dark | day
  bool radioOn = false;          // connect to a MeshCore companion radio over Bluetooth
  bool useCoreScope = true;      // false = radio only: CoreScope is never contacted (forces radioOn)
  bool radioOnly() const { return !useCoreScope; }
  int radioPin = 123456;
  std::string radioName;         // optional BLE name filter
  // The quick-message buttons under a chat, separated by | (3.1.54, issue #36). Empty: MESHtop's own set.
  std::string quickMsgs;
  bool chatsToSd = true;         // keep your radio's chats on the SD card (survive restarts; the web page shows them)
  bool nameEmoji = true;         // show the emoji in node, contact and channel names (off: names are shown without them)
  bool phoneMode = false;        // leave messages in the radio's inbox for the phone app
  bool alertSound = true;
  bool logToSd = true;  // keep the log on the SD card too (the settings page hands it out)
  // Wi-Fi transmit power (3.1.52): "full" (the driver's own, 19.5 dBm) | "15" | "11" | "8.5" dBm. Lower draws less
  // power in each burst; on some panels full brightness plus Wi-Fi made the picture jitter (issue #23).
  std::string wifiTx = "full";
  std::string kbLayout = "en";  // on-screen keyboard layout: an id from core/kblayouts.h ("en" = LVGL's QWERTY)
  bool demo = false;
  std::string mutedChannels;  // comma list of channel names that never alert (CoreScope chatter and your radio alike)
  // Chats that are not written to the SD card (v3.1.30): comma list of "c:<channel name>" and "d:<first 12
  // of the contact's key>". Everything else is saved while chatsToSd is on.
  std::string unsavedChats;
  int webPin = 0;  // PIN for the settings page's Messages view; 0 = not made yet (made at first start)
};

double milesBetween(const LatLon &a, const LatLon &b);
std::string lower(std::string s);
std::vector<std::string> splitList(const std::string &s);
bool mentionMatch(const std::string &text, const std::string &name);

class Model {
 public:
  Settings cfg;
  LatLon center{41.8781, -87.6298};
  std::string areaLabel = "Chicago, IL";
  bool centerKnown = false;  // `center` is the area's (looked up, or typed as lat, lon) or the radio's, not the default
  std::string repeaterKey, repeaterName;
  bool directoryReady = false;
  // CoreScope is on but hasn't been reachable for a while: the map shows what your radio knows until it's back
  bool radioFallback = false;
  bool radioFeedsMap() const { return (cfg.radioOnly() || radioFallback) && !cfg.demo; }

  std::vector<Node, ExtAlloc<Node>> nodes;
  std::unordered_map<uint64_t, int, std::hash<uint64_t>, std::equal_to<uint64_t>, ExtAlloc<std::pair<const uint64_t, int>>> nodeIndex;
  std::vector<Observer> observers;

  std::vector<Route> feed;  // newest first, max 60
  std::vector<ChannelInfo> channels;
  std::unordered_map<std::string, std::vector<ChatMsg>> messages;  // by lower(channel name without #)
  std::vector<Alert> alerts;                                       // newest first
  std::vector<MyNodeCard> myCards;
  std::vector<std::pair<std::string, std::string>> savedMyNodes;   // key, name
  std::vector<std::pair<std::string, std::string>> savedMentions;  // key, name
  std::vector<std::string> myKeys;  // resolved My Nodes keys
  bool groupOn[G_COUNT] = {true, true, true, true, true, false};

  // stats
  std::vector<int64_t> pktTimes;
  int pktPerMin(int64_t now);

  // callbacks to the UI / platform
  std::function<void(const Route &)> onRoute;
  std::function<void(const Alert &)> onAlert;
  std::function<void(const std::string &channel, const ChatMsg &)> onChatMsg;
  std::function<void()> onSaveLists;  // persist savedMyNodes / savedMentions
  std::function<int64_t()> nowMs;

  // directory
  Node *findKey(const std::string &key);
  Node *upsertNode(const std::string &key, const std::string &name, const std::string &role, bool hasLoc, double lat,
                   double lon, int64_t last);
  void setObservers(std::vector<Observer> obs);
  Observer *findObserver(const std::string &id);
  Node *findByName(const std::string &q);
  std::vector<Node *> search(const std::string &q, size_t max = 40);
  void markDirectoryReady();

  // live packets
  void handlePacket(const PacketIn &p);

  // my nodes + mentions
  void resolveMyNodes();
  bool isMine(const std::string &key) const;
  void setMyNode(const std::string &key, const std::string &name, bool on);
  std::vector<Watch> watches();
  const Watch *watchFor(const std::string &key, const std::string &name);
  void setMention(const std::string &key, const std::string &name, bool on);
  void setMyCards(std::vector<MyNodeCard> cards);  // from health API (or demo)
  void checkSilent();
  size_t pathsKept() const { return recentPaths_.size() + hashCount_.size(); }  // for the [mem] log line and the tests
  void resetLive() {  // forget heard-times, packet rates and de-duplication (switching data source)
    recentPaths_.clear();
    hashCount_.clear();
    myLastHeard_.clear();
    silentAlerted_.clear();
    pktTimes.clear();
  }
  int64_t lastHeardMine(const std::string &key) const {  // when one of My Nodes was last heard on any path (0 = not yet)
    auto it = myLastHeard_.find(key);
    return it == myLastHeard_.end() ? 0 : it->second;
  }

  // channels
  void setChannels(std::vector<ChannelInfo> ch);
  void setHistory(const std::string &channel, std::vector<ChatMsg> msgs);
  size_t chatCount() const;  // CHATTER messages kept, all channels
  static std::string chKey(const std::string &name);

  void raiseAlert(Alert a, const std::string &dedupe);
  // a muted channel raises no alerts or sounds (keywords and @mentions included); one list for the
  // CoreScope chatter and your radio's channels, matched by name ("Public", "#test")
  bool isMuted(const std::string &channel) const;
  void setMuted(const std::string &channel, bool muted);
  // one of your radio's chats that is kept off the SD card: a channel by name, or a contact by key
  static std::string chatKey(bool isChannel, const std::string &nameOrKey);
  bool isUnsaved(const std::string &chatKey) const;
  void setUnsaved(const std::string &chatKey, bool unsaved);
  void testAlert();

  // filters
  static Group groupOfType(const std::string &typeName, std::string &label);

  // tests: the node a hop's prefix stands for, found the quick way (drawers) or by going through all nodes
  Node *nodeByPrefixForTest(const std::string &prefix, const LatLon &near, bool allNodes) {
    return allNodes ? nodeByPrefixScan(lowerForTest(prefix), near, nullptr) : nodeByPrefix(prefix, &near);
  }
  static std::string lowerForTest(std::string s) {
    for (char &c : s) c = (char)tolower((unsigned char)c);
    return s;
  }

 private:
  void trimChats(const std::string &keep);
  // Routes already drawn, so the same one isn't drawn again: each path (kept a minute), and how many per
  // transmission (kept five minutes). Swept every 20 seconds (handlePacket).
  struct HashSeen {
    int count = 0;
    int64_t at = 0;
  };
  std::unordered_map<std::string, int64_t> recentPaths_;
  std::unordered_map<std::string, HashSeen> hashCount_;
  int64_t pathsSweptAt_ = 0;
  std::unordered_map<std::string, int64_t> alertCooldown_;
  std::unordered_map<std::string, int64_t> myLastHeard_;
  std::unordered_map<std::string, bool> silentAlerted_;
  int routeBudget_ = 12;
  int64_t budgetAt_ = 0;

  Node *nodeByPrefix(const std::string &prefix, const LatLon *near);
  Node *nodeByPrefixScan(const std::string &p, const LatLon &ref, const std::vector<int> *only);
  // Nodes with a position, sorted into 256 drawers by the first byte of their key (3.1.44). A hop in a packet
  // is the first one to three bytes of a repeater's key, and every hop of every copy of every packet was looked
  // up by going through all nodes: on NashMesh (775 nodes kept, 28 observers) that took up to half of the
  // panel's time. Now a lookup opens one drawer of about three nodes.
  std::vector<std::vector<int>> prefixIdx_;
  size_t prefixBuiltFor_ = (size_t)-1;
  bool prefixDirty_ = true;
  void noteHeard(const std::string &key);
  void checkKeywords(const PacketIn &p);
  void checkMentions(const PacketIn &p);
  void addChatMsg(const PacketIn &p);
};

}  // namespace st
