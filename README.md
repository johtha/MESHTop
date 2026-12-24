# MESHtop
Got a question? The **[FAQ](FAQ.md)** probably answers it. Please....
![MESHtop on the desk](images/meshtop-desk.jpg)

**A desk screen for your MeshCore mesh.** MESHtop turns an Elecrow CrowPanel 7" touch screen (the ESP32-S3
"Advance" or the ESP32-P4 "Advanced"), or a Raspberry Pi, into a live map and messenger for [MeshCore](https://github.com/meshcore-dev/MeshCore). It pairs with your own
MeshCore companion radio over Bluetooth, so you can read and send messages without picking up your phone, and it
pulls in live traffic from a [CoreScope](https://github.com/Kpa-clawbot/CoreScope) server, so you see what your
radio hears and what the whole network hears, on one screen. No computer needed once it's set up.

Free and open source (MIT). By DudeTested (HamRadioDude). https://www.youtube.com/@DudeTested

New to this? Start with the step-by-step **[beginner's guide](GUIDE.md)**.

## Which file do I need?

MESHtop runs on two panels, and on Linux. The panels' firmware files are **not** interchangeable.

| Your panel | Screen | Chip | Get | File names start with |
|---|---|---|---|---|
| Elecrow CrowPanel **Advance** 7" | 800 x 480 | ESP32-S3 | the latest **3.1.x** release (stable) | `meshtop-v3...` |
| Elecrow CrowPanel **Advanced** 7" (also 9", 10.1") with ESP32-P4 | 1024 x 600 | ESP32-P4 + ESP32-C6 | the latest **4.0.x** release (newer and less tested: Wi-Fi, CoreScope and Bluetooth to the radio work) | `meshtop-p4-v4...` |
| Raspberry Pi or a Linux PC | your own HDMI or DSI screen, or a window | - | build it from the [`linux`](linux/README.md) folder | - |

A file flashed on the wrong panel does no harm. It won't start, and flashing the right file fixes it.

**Buying an ESP32-S3 panel? Check that it is the Advance.** Elecrow sells two 7" ESP32-S3 panels with almost
the same name. MESHtop needs the CrowPanel **Advance** 7.0 (SKU DIS02170A, module marked **N16R8**, hardware
V1.3, V1.4 or V1.5). The plain CrowPanel 7.0 HMI (SKU DIS08070H, module marked N4R8, hardware up to V3.0) is a
different board with less storage, and MESHtop does not run on it. Check the SKU before you order.

Everything below, and the guide, describe the ESP32-S3 panel. What's different on the others:

**ESP32-P4 panels.** Same screens and features, on a bigger screen with far more memory. Three things differ:
- There are two builds, one per chip generation. The flasher shows your chip revision when it connects:
  **v1.x or v2.x** takes the `chip-before-rev3` file, **v3 and newer** takes the `chip-rev3-or-later` file.
  The wrong one won't start, and flashing the other fixes it.
- The memory card must be **FAT32**. exFAT cards are not seen, so cards over 32 GB usually need reformatting.
- 4.0.2 has been tested on the 7", 9" and 10.1", all with chips before revision 3 (issue #29). The `chip-rev3-or-later`
  file is untested: if you have a newer chip, please open an issue and say how it went.

**Raspberry Pi and Linux.** Thanks to Symo, the same MESHtop runs in a window on a Linux PC, or full screen on
a Raspberry Pi with an HDMI or DSI touch screen. Your radio connects by USB or Bluetooth. See
[linux/README.md](linux/README.md).

☕ **Like MESHtop?** [Buy me a coffee](https://buymeacoffee.com/hamradiodude). It helps keep the updates coming.

## Features
- **Live map**: every packet drawn as a streak from the sender, through the repeaters, to whoever heard it.
  Tap a repeater to see who it is, save it, or watch it. Day and night modes.
- **Offline maps** from a microSD card, so the map works without internet and zooms instantly
  (see [Offline maps](#offline-maps)).
- **FEED**: all traffic as a list, with filters (adverts, channel, DM, trace, path, control).
- **CHATTER**: your area's channels from CoreScope, so you can catch messages your own radio missed.
- **MY NODES**: your saved nodes at a glance (packets today, observers that heard them). Watch a node and get a
  pop-up when it goes quiet or comes back.
- **MESH**: a MeshCore companion on the panel, connected to your radio over Bluetooth:
  - chats and channels with a full keyboard, delivery ticks, "heard by N repeaters" with signal and path
  - **colour emoji** in messages and names, and an emoji keyboard to send them
  - people and repeaters, login and status, **repeater neighbours** and **remote admin** for repeaters you run
  - trace route, **find a route**, "who can hear me?", radio health
  - join hashtag and private channels, region presets, transmit power, Bluetooth PIN
  - chats **saved on the SD card**, so they survive restarts and updates, and a **Messages page** to read them
    in your phone's browser
  - **"Leave messages for my phone"**: messages stay waiting on your radio for the MeshCore phone app
- **STATUS**: connection, packets per minute, nodes known, data source, map card, dimming. The screen can dim
  or turn off when untouched.
- **Data source**: CoreScope and your radio, CoreScope only, or your radio only.
- **Settings page** in your browser (scan the QR code on STATUS): CoreScope server, your area and radius, night
  map style, alerts and more.
- **Log file on the memory card**: download it from the settings page, no USB cable needed. Useful when
  reporting a problem.

### Reporting a problem
Open an [issue](https://github.com/HamRadioDude/MESHTop/issues), one per problem, and attach the log from the
settings page if you can. Before you post a log, take out anything personal: the line naming your area, your
Wi-Fi network name and the addresses on your home network.

### Privacy
Nothing from your own radio is ever sent to CoreScope or anywhere else on the network: MESHtop only *reads* from
CoreScope. In radio-only mode CoreScope is never contacted at all. This is checked on every build by
`tools/privacy_check.py`.

## What you need
*Shopping links in the [guide](GUIDE.md) may be affiliate links: buying through them can earn me a small
commission at no extra cost to you, which helps me eat and keeps MESHtop free.*

- **Elecrow CrowPanel Advance 7" (ESP32-S3)**, hardware V1.3, V1.4 or V1.5 (on the board's label), **or** an
  Elecrow CrowPanel Advanced 7" with the ESP32-P4.
- **A MeshCore companion radio (optional)** with the **Companion Radio (BLE)** firmware from
  [flasher.meshcore.io](https://flasher.meshcore.io). Either:
  - **the companion you already have**, the one you use with the MeshCore phone app. MESHtop connects to it over
    Bluetooth the same way the app does (one at a time, so disconnect the phone first), or
  - **a dedicated radio for your desk**, such as a Seeed XIAO nRF52840 with a Wio-SX1262, which fits in the
    case's radio pod.

  Without a radio, MESHtop still shows CoreScope's map and channels.
- **Optional microSD card** for offline maps, saved chats and the log file. FAT32 or exFAT on the ESP32-S3
  panel, FAT32 only on the ESP32-P4.
- **Optional case**: STEP files for the ESP32-S3 case in [`case/`](case), and printable files on Printables:
  - ESP32-S3: [V2.3 case](https://www.printables.com/model/1937221-meshtop-v23-crowpanel-advance-7-esp32-s3-desk-case),
    or the [original case and stand](https://www.printables.com/model/1926746-meshtop-elecrow-crowpanel-7-desk-case-stand-for-me)
  - ESP32-P4: [P4 case](https://www.printables.com/model/1942511-meshtop-p4-crowpanel-advanced-7-esp32-p4-desk-case)
    (not test printed yet)

  Print settings and assembly are in the [guide](GUIDE.md).

## Install
Use Chrome or Edge with the panel plugged in by USB-C, and a web flasher that lets you set the address, such as
[esptool-js](https://espressif.github.io/esptool-js/) or
[Adafruit WebSerial ESPTool](https://adafruit.github.io/Adafruit_WebSerial_ESPTool/). On Windows, Espressif's
Flash Download Tool works too. Download the files from the GitHub release:
- **New panel:** `meshtop-vX.Y.Z-FULL-at-0x0.bin` at **0x0**. Erasing first is a good idea. This wipes saved settings.
- **Updating:** `meshtop-vX.Y.Z-UPDATE-at-0x10000.bin` at **0x10000**. **Don't press Erase.** Keeps Wi-Fi, area,
  PIN and all settings.

On an ESP32-P4 panel the file names start with `meshtop-p4-` and end with your chip generation (see
[Which file do I need?](#which-file-do-i-need)). The addresses are the same.

The address matters: some flashers default to 0x1000, which leaves the panel in a boot loop ("Invalid image block,
can't boot"). To recover, erase and flash the FULL file at 0x0.

### First start
1. The panel shows a Wi-Fi setup screen. Pick your network on the screen and type the password, or join the
   panel's setup hotspot from your phone.
2. Set your area (ZIP or postcode) and how far around it to watch. If you're not near Chicago, set your own
   area's CoreScope server on the settings page (the default is the Chicagoland Mesh server).
3. To use your radio: disconnect it from the phone app first (a companion talks to one device at a time), then
   go to MESH and enter the radio's Bluetooth PIN (default 123456).

## Offline maps
1. **Set the switches on the back of the panel** so the SD card slot is connected: the first switch to
   **1 1**, the second to **1 0**. Without this the panel reports "no card found".
2. Make a map pack for your area on your computer with the [map pack maker](tools/mappack/README.md): double-click
   **make-my-map-pack** and answer two questions (where, and how many miles). It draws the map tiles on your
   computer from OpenStreetMap data.
3. Copy its folder into `/maps/` on the card, so you have `/maps/<name>/<name>.pmtiles`, and put the card in.
   STATUS › Map card shows the packs found.

The panel also reads `/maps/osm/z/x/y.png` and WadaMesh's `/tiles/z/x/y.jpg`, so one card works in both. Tiles the
panel downloads while online are saved in `/maps/osm`, so places you've looked at keep working offline.

## Build
[PlatformIO](https://platformio.org) with the pioarduino platform (pinned in `platformio.ini`):

    pio run -e crowpanel7                  # build
    pio run -e crowpanel7 -t upload        # build and flash over USB
    pio run -e crowpanel_p4                # ESP32-P4, chip before revision 3
    pio run -e crowpanel_p4_r3             # ESP32-P4, chip revision 3 or later

The first build takes a while (10-20 minutes): `custom_sdkconfig` makes pioarduino recompile the ESP-IDF libraries
with this project's settings, and `tools/fatfs_exfat.py` switches on exFAT in FatFs first. Later builds are quick.
`tools/privacy_check.py` runs before every build and fails it if radio code could reach the network.

Outputs in `.pio/build/crowpanel7/`: `firmware.bin` (the UPDATE file, at 0x10000) and `firmware.factory.bin`
(the FULL install, at 0x0).

Tests:
- Simulator (Linux, demo mode, fake MeshCore radio; uses the LVGL that `pio run` or `pio pkg install -e crowpanel7`
  downloads): `make -C sim -j8 && ./sim/build/scopething-sim`, run from the project folder. It runs the
  self-checks and writes screenshots to `sim/out` (`python3 tools/frames_to_png.py sim/out` turns them into PNGs).
- Map pack reader and decoders: `make -C sim tiles-test` (needs Python with `pmtiles` and `Pillow`).
- Map pack maker, end to end: `tools/mappack/test/run-test.sh`.

TLS uses the Mozilla CA bundle in `data/x509_crt_bundle` (regenerate with
`python3 tools/gen_crt_bundle.py -i cacert.pem` using a fresh certifi `cacert.pem`, then copy `x509_crt_bundle`
into `data/`).

The emoji pictures in `src/ui/emoji_data.c` are made from Google's Noto Color Emoji font. To regenerate them
(another font version, other sizes), get `fonts/NotoColorEmoji.ttf` from
[googlefonts/noto-emoji](https://github.com/googlefonts/noto-emoji) and run
`python3 tools/make_emoji.py NotoColorEmoji.ttf` (needs Pillow and fontTools). It also rewrites
`src/core/emoji_ranges.h`, the list of characters that have a picture.

Settings live in the `scopething` NVS namespace and the `/scopething` SD folder (names from before the MESHtop
rename). Keep them, so updates keep everyone's settings.

## Layout
- `src/core` - model: packet paths, hop resolution, feed, channels, alerts, My Nodes, map tiles;
  `companion.*` is the MeshCore companion protocol (portable C++)
- `src/ui` - LVGL 9.1 UI (map canvas + streak overlay, screens, overlays)
- `src/device` - board (display, touch, backlight, buzzer), network task, Bluetooth radio link, settings storage,
  settings web page
- `src/app` - platform interface and demo mode
- `sim` - desktop simulator (with a fake MeshCore radio speaking the real frame format); `make -C sim windows`
  builds **MESHtop Desktop**, the screens in a window on Windows for screen recording (demo traffic, real maps)
- `tools` - build checks (privacy, exFAT), CA bundle generator, screenshot converter, emoji table maker
- `licenses` - licences of artwork compiled into the firmware (the emoji)
- `tools/mappack` - map pack maker for the memory card (Node.js)
- `linux` - MESHtop for Linux and Raspberry Pi (same `src/`, Linux versions of the hardware parts)
- `case` - 3D-printable case: bezel, back cover, radio pod, stand, and the full assembly (STEP)

## Map data
Map tiles © [OpenStreetMap](https://www.openstreetmap.org/copyright) contributors. Online tiles come from the
OpenStreetMap tile servers, only for the area on screen, and are kept on the card. Please respect the
[OSM tile usage policy](https://operations.osmfoundation.org/policies/tiles/): for offline maps of a whole area,
use the map pack maker rather than downloading tiles in bulk.

## Contributors
Thank you to everyone who has helped make MESHtop better:
[Symo](https://github.com/Symo) (the Linux and Raspberry Pi build),
[OE9MHV](https://github.com/OE9MHV) (the fix for a radio stuck on "Syncing", the map source setting, and accented letters and keyboard layouts),
[alekm](https://github.com/alekm) (testing the ESP32-P4 panels),
[mopwr](https://github.com/mopwr), [thufer2002](https://github.com/thufer2002),
[skykingisepic](https://github.com/skykingisepic), [grumpyMutant](https://github.com/grumpyMutant),
[OutwittedSquirrel](https://github.com/OutwittedSquirrel), [SHEDCETERA](https://github.com/SHEDCETERA) and
[iTracMan](https://github.com/iTracMan).
What each of them did is in [CREDITS.md](CREDITS.md). Helped and not listed, or listed and would rather not be?
Open an issue.

## Credits and licence
MESHtop is MIT-licensed (see `LICENSE`). It builds on a lot of other people's work: MeshCore, CoreScope, LVGL,
NimBLE and more, all listed with their licences in [CREDITS.md](CREDITS.md), along with the people who have
contributed. It's an independent project, not affiliated with MeshCore, CoreScope, Elecrow, Seeed Studio or Google.

One file is not MIT: the emoji pictures (`src/ui/emoji_data.c`) are made from Google's Noto Color Emoji and
stay under its SIL Open Font License 1.1, in [licenses/NotoColorEmoji-OFL.txt](licenses/NotoColorEmoji-OFL.txt).

See [CHANGELOG.md](CHANGELOG.md) for what's new, and [CONTRIBUTING.md](CONTRIBUTING.md) to help.

Enjoying it? [Buy me a coffee](https://buymeacoffee.com/hamradiodude) ☕
