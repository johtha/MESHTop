# MESHtop beginner's guide

Everything from unboxing to a working desk screen, one step at a time. If you get stuck, see
[Troubleshooting](#8-troubleshooting) at the end.

> **Affiliate links:** some of the shopping links in this guide are affiliate links. If you buy through them I
> may earn a small commission, at no extra cost to you. It helps me eat, and keeps MESHtop free. Thank you!

## 1. What you need

| Item | Notes | Link |
|---|---|---|
| Elecrow CrowPanel Advance 7" (ESP32-S3) | The screen. Hardware V1.3, V1.4 or V1.5 (on the board's label). Comes with acrylic spacers. | *add link* |
| USB-C cable (data, not charge-only) | To install MESHtop from your computer, and to power the panel. | *add link* |
| MeshCore companion radio (optional) | **The companion you already use with the phone app works.** Or build a dedicated desk radio: a Seeed XIAO nRF52840 with a Wio-SX1262 fits in the case's radio pod. Without a radio, MESHtop still shows your area's CoreScope map and channels. | *add link* |
| Antenna for your radio (915 MHz in the US) | Never power a radio without its antenna. | *add link* |
| microSD card (optional) | For offline maps. Any size; FAT32 or exFAT. 16 GB is plenty. | *add link* |
| 3D-printed case (optional) | Files on Printables (link in the release notes). | |
| M3 hardware for the case | 4 × M3 × 25 mm countersunk (flat-head) screws, 4 × M3 hex nuts (plain, not nylon lock nuts), 2 × M3 × 10 mm pan or socket head, 2 × M3 × 8 mm pan or socket head. | *add link* |

You also need a computer with **Chrome or Edge** (for installing), and Wi-Fi at your desk (2.4 GHz).

## 2. Print and assemble the case (optional)

The STEP files (for editing) are in the [`case`](case) folder of this repository; the STL files for printing are
on Printables (link in the release notes). The
panel is bolted in through its own corner holes, so nothing rattles, and there are no clips to break.

### Print settings
- **No supports needed** on any part. Print each part in the orientation it comes in.
- 0.2 mm layers, 3 walls, 20 % infill.
- **Material:** PLA is fine indoors. PETG is a good middle ground. ASA if it'll sit somewhere hot or sunny
  (it resists UV and heat better).
- Use a **brim** on the stand so it stays put on the bed.

| Part | Print it | Roughly (PLA) |
|---|---|---|
| Front bezel | face down | 25 g |
| Back cover | back face down | 36 g |
| Radio pod (only for a dedicated XIAO radio) | outer face down | 6 g |
| Stand | on its side, as exported (stronger that way) | 76 g |

### Hardware
- 4 × M3 × 25 mm **countersunk (flat-head)** screws: front corners (20 to 25 mm works; 25 grips best)
- 4 × M3 **hex nuts**, plain (not nylon lock nuts, which are too thick for the pockets)
- 2 × M3 × 10 mm pan or socket head: the radio pod
- 2 × M3 × 8 mm pan or socket head: the stand
- Optional: rubber feet for the stand, double-sided foam tape for the radio

The panel's own 8 corner screws aren't used. Keep them in case you ever go back to the acrylic case.

### Assemble
1. **Nuts into the back cover:** press the 4 hex nuts into the corner pockets. They should push in fairly
   easily. If they're loose and fall out, put a drop of glue in the pocket, or reprint the cover scaled down
   slightly; if they're too tight, press them in with a flat tool.
2. **Panel into the front bezel:** leave the panel's acrylic spacer on. Line the panel's USB-C port up with the
   opening in the bezel.
3. **Stand onto the back cover:** two M3 × 8 mm screws through the cover into the stand. Add rubber feet if you
   have them.
4. **Radio pod (optional):** stick the XIAO + Wio-SX1262 into the pod with foam tape, fit the SMA antenna
   connector through its hole, then fix the pod to the back cover with the two M3 × 10 mm screws. Power the radio
   with its own USB-C cable for now. **Never power the radio without its antenna.**
5. **Close it up:** put the back cover on the panel and drive the four M3 × 25 mm countersunk screws through the
   front bezel corners into the nuts. Snug, not tight.
6. Set it on the desk and plug the panel in by USB-C.

## 3. Install MESHtop on the panel

1. Download the latest release from the GitHub **Releases** page:
   - a **new panel**: `meshtop-vX.Y.Z-FULL-at-0x0.bin`
   - **updating** a panel that already runs MESHtop: `meshtop-vX.Y.Z-UPDATE-at-0x10000.bin`
2. Plug the panel into your computer with the USB-C cable.
3. Open a web flasher in Chrome or Edge:
   [Adafruit WebSerial ESPTool](https://adafruit.github.io/Adafruit_WebSerial_ESPTool/) or
   [esptool-js](https://espressif.github.io/esptool-js/).
4. Click **Connect** and pick the panel's port (often "USB Serial" or "CH340").
5. Set the address and choose the file:

   | Installing | Address (offset) | File | Erase first? |
   |---|---|---|---|
   | New panel | `0x0` (type `0`) | FULL file | Yes, it's a good idea |
   | Update | `0x10000` (type `10000`) | UPDATE file | **No.** Erasing wipes your settings |

6. Click **Program** and wait for it to finish (a minute or two), then unplug and replug the panel.

**Get the address right.** Some flashers start at `0x1000`, which leaves the panel restarting over and over
("Invalid image block, can't boot"). If that happens, erase and flash the FULL file at `0x0`.

## 4. First start

1. **Wi-Fi.** The panel shows *Welcome to MESHtop* with a list of networks. Tap yours and type the password
   on the screen keyboard. Or, from your phone, scan the QR code (or join the **MESHtop-Setup** Wi-Fi) and pick
   your network on the page that opens.
2. The panel connects, sets its clock and starts loading the map. The first load of nodes can take a minute.
3. **Your area.** On the panel, go to **STATUS** and scan the settings QR code with your phone (or type the
   address shown into a browser on the same Wi-Fi). On the settings page:
   - **Area**: your city, zip code, or "lat, lon"
   - **Radius**: how many miles around it to watch
   - **CoreScope server**: pick your region from the list (Chicagoland, CascadiaMesh, Florida Mesh, Michigan, MSP Mesh,
     NashMesh, NodakMesh, MeshCore CZ, Mesh Rheinland, EastMesh). If your area's CoreScope isn't listed, choose **Not listed: enter it here** and
     type its address: only the server, like `https://analyzer.example.org` (a pasted page address is cut down to it).
     Ask your local mesh group. To check an address, add `/api/observers` to it in a browser: if you see a list
     of observers, MESHtop can use it.
   - **Time zone**, **theme** (auto day/night), **dimming or screen off when untouched**, **alerts**
   - Press **Save**.

## 5. Connect your MeshCore radio (optional)

You can use **the MeshCore companion you already have** (the one paired with your phone app), or a **dedicated
radio** just for the desk, such as a Seeed XIAO nRF52840 + Wio-SX1262 in the case's radio pod (powered by its
own USB-C cable). The steps are the same either way. With your existing companion, the panel and the phone app
take turns: whichever connects first has it.

1. Your radio needs the **Companion Radio (BLE)** firmware. Install it from
   [flasher.meshcore.io](https://flasher.meshcore.io) if it doesn't have it.
2. **Disconnect the radio from the MeshCore phone app** (or turn off your phone's Bluetooth). A companion
   radio talks to one device at a time.
3. On the panel, open **MESH** and tap **Find my radio**. It connects to the nearest MeshCore radio using the
   radio's **Bluetooth PIN**: MeshCore's default is 123456. If you changed your radio's PIN, tap **Change PIN**
   and enter yours.
4. Once it says the radio is connected, the setup guide walks you through your name, region preset and saying
   hello to the mesh.
5. Your radio's battery shows on the top bar while it's connected.

### Your messages, the panel and the phone app
- **Saved chats:** with an SD card in, everything you send and receive through the panel is saved on the card
  and comes back after a restart. Read it all on the **Messages page**: the link is in the settings page's
  "Your radio" section, or add `/messages` to the panel's address.
- **Saved chats are not encrypted.** They are plain text on the card, private channels and direct messages
  included, so anyone who has the card can read them. The settings page's Messages view asks for a PIN (shown
  on the panel: MESH > My radio > Saved chats). To keep one chat off the card or delete its history, open the
  chat and tap the card button at the top. To stop saving altogether, untick **Keep my chats on the SD card**
  on the settings page.
- **The phone app won't see messages sent from MESHtop.** The radio doesn't keep a copy of what it sends, so
  the phone app has nothing to pick up. That's how MeshCore works today.
- **"Leave messages for my phone"** (settings page, Your radio): with it on, messages *you receive* stay waiting
  on the radio, so the phone app still gets them when it connects. MESHtop shows channel messages from what your
  radio hears; direct messages only reach the phone app in this mode.

### Emoji
- **Reading:** emoji in messages and names are drawn in colour on every screen.
- **Sending:** in the message box, tap **Emoji** above the keyboard. There are four pages; the row at the
  bottom switches between them, and **abc** goes back to the letters.
- **Room:** a message has room for 140 letters. An emoji takes the room of 4 or more, and the box shows how
  much is left.
- **Plain names:** to see names without their emoji, untick **Show emoji in names** on the settings page.
- **What looks different from a phone:** combined emoji show as their parts. A flag shows as its two
  letters, a skin tone as the plain yellow version, and a family as separate faces.

If you have more than one MeshCore radio nearby, put part of your radio's Bluetooth name in **Radio name** on
the settings page so the panel picks the right one.

### Keyboard layout and letters with accents
- **Layout:** pick yours under **Keyboard layout** on the settings page: English (the default), Deutsch,
  Français, Español, Svenska / Suomi, Norsk / Dansk, Polski or Magyar. The message box and the search use it.
- **More letters:** hold a letter for its accents, as on a phone: **s** gives **ß**, **e** gives **é è ê ë**,
  and so on. Slide onto one and let go, or let go and tap it. A small letter in a key's corner shows that your
  language has a letter behind it.
- **Capitals:** **ABC** gives one capital. Tap it twice or hold it for caps lock: the arrow gets a bar under it;
  tap it again to end it.
- Letters with accents in messages and names are drawn on every screen, whichever layout you use.

### No CoreScope in your area? No Wi-Fi?
- **No Wi-Fi at all:** on the welcome screen, tap **Use without Wi-Fi (radio only)** and pair your radio on MESH.
  The panel takes its clock from your radio and centres the map on your radio's position (set one in MESH > My
  radio, or type your Area as "lat, lon" once you have the settings page). Join Wi-Fi later from **STATUS > Wi-Fi**.
- **Data source** on the settings page decides where the map's data comes from: *CoreScope and my radio*,
  *CoreScope only*, or *My radio only*. With **My radio only**, the panel never contacts CoreScope: the map shows
  your radio's contacts (those that share a location) and a streak for every packet your radio hears. FEED and
  CHATTER are hidden. Add an offline map pack (section 6) and the panel needs no internet at all.
- **Automatic fallback:** with *CoreScope and my radio*, if CoreScope can't be reached for 2 minutes (no Wi-Fi,
  wrong server address, server down) and your radio is connected, the map switches to what your radio knows.
  The map's corner says "Data: your radio (CoreScope unreachable)", and it switches back by itself as soon as
  CoreScope is live again.

## 6. Offline maps (optional)

Offline maps make zooming instant and keep the map working without internet.

### Set the switches
The panel's microSD slot shares wiring with other features, chosen by the small switches on the back (toward the
middle of the board). The card needs **S1 = 1**:
- **1 1**: microphone and card
- **1 0**: card only
- **0 1** connects the UART port instead and **turns the card off**

The setting used on the developer's panel: first switch **1 1**, second switch **1 0**. If the panel says
"no card found ... switches", check these first.

### Make a map pack for your area
1. On your computer, install [Node.js](https://nodejs.org) (the LTS version).
2. Download the **map pack maker** (`tools/mappack` in this repository, also in the release).
3. Double-click **make-my-map-pack** (`-windows.bat`, `-mac.command` or `-linux.sh`). It asks **where** (a city,
   zip code or "lat, lon") and **how many miles around it**, shows the size, then draws the maps on your
   computer from OpenStreetMap data (a few minutes for 40 miles). Details in its [README](tools/mappack/README.md).
4. Copy the **`maps`** folder it makes to the top level of the microSD card.
5. Put the card in the panel and restart it. **STATUS › Map card** should list your pack.

Even without a pack, map tiles the panel downloads while online are saved to the card, so places you've looked
at keep working offline.

## 7. A tour of the screen

- **Top bar**: alerts bell, connection (LIVE / CONNECTING / OFFLINE, or RADIO in radio-only mode), your area,
  your radio's battery, packets per minute, the time and UTC.
- **MAP**: live traffic as streaks from the sender, through the repeaters, to whoever heard it. Use + / − to
  zoom, tap a node for details (save it to My Nodes, or watch it). The **DAY / NIGHT** button switches
  the theme. The traffic list on the left folds down to one line.
- **FEED**: the same traffic as a list. Filter out adverts, channel messages and so on.
- **CHATTER**: your area's channels as heard by CoreScope's observers. Handy for catching messages your own
  radio missed.
- **MY NODES**: your saved nodes with packets today and how many observers heard them. Watched nodes give a
  pop-up when they go quiet or come back. **Show on map** takes you there.
- **MESH**: your own radio. Chats and channels with a keyboard; tap a message you sent to see which repeaters
  heard it and the path it took. People, repeaters (log in, neighbours, remote admin), find a route, trace route,
  "who can hear me?", radio health, and your radio's settings.
- **STATUS**: connection, packets per minute, nodes known, where the data comes from (CoreScope, your radio, or
  both), the map card, dimming, and the settings QR code.

Not every packet becomes a streak on the map: it needs at least part of its path to have a known location.
CHATTER and FEED show everything.

## 8. Troubleshooting

More answers, to the questions people ask most, are in the [FAQ](FAQ.md).

| Problem | What to try |
|---|---|
| The panel keeps restarting after install | Flashed at the wrong address. Erase, then flash the FULL file at `0x0`. |
| Settings gone after an update | The flasher erased first. For updates, flash the UPDATE file at `0x10000` without Erase. |
| "No card found" | Check the switches (section 6), and that the card is FAT32 or exFAT. |
| The radio won't connect | Disconnect it from the phone app, check the PIN, and restart the panel. Make sure the radio has Companion Radio **(BLE)** firmware. |
| CONNECTING for a long time | The panel can't reach the CoreScope server. Check the server address on the settings page and your internet. The map and your radio still work. |
| The map is blank or just a grid | Give it a moment, especially while it says CONNECTING. Check that your pack covers the area and zoom you're looking at. |
| Wi-Fi keeps dropping | MESHtop needs 2.4 GHz Wi-Fi. Restarting the router often clears it. |

### Getting a log (for bug reports)
**From the memory card, no cable (3.1.49 and later, with a microSD card in the panel):**
1. Open the settings page (the address is on the STATUS tab) and scroll to **LOG**.
2. Click **Download the log**. If the problem happened some hours ago, also take **the one before it**.
3. **Before posting it, remove your Wi-Fi name, location and anything else private.**

The panel writes the log to the card as it runs, in two files of about 1 MB (some hours each), in
`/scopething/logs`. Each line starts with the date and time, or with the time since power-on until the
clock is set. The first lines after a start say why the panel started (power on, crash, watchdog), which is
the thing to look for after "it restarted by itself". Untick **Keep a log on the SD card** to switch it off.

**By USB cable (any version, or without a card):**
1. Plug the panel into your computer by USB-C.
2. Open a serial monitor at **115200** baud (the web flashers above have one, or use the Arduino IDE).
3. Restart the panel and reproduce the problem, then copy the text.
4. **Before posting it, remove your Wi-Fi name, location and anything else private.**

Then open an issue on GitHub with the log, your MESHtop version (on STATUS) and what happened.
