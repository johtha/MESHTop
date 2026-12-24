# MESHtop FAQ

Short answers to the questions that come up most. Step-by-step instructions are in the
[beginner's guide](GUIDE.md).

**Before you ask for help, check which version your panel is running.** It is on the **STATUS** tab and at the
bottom of the settings page. Many problems are already fixed in a newer release.

Jump to: [Getting it running](#getting-it-running) · [Updating](#updating) · [The map](#the-map) ·
[Traffic and CoreScope](#traffic-and-corescope) · [Your radio and messages](#your-radio-and-messages) ·
[The screen](#the-screen) · [ESP32-P4 panels](#esp32-p4-panels) · [Problems and requests](#problems-and-requests)

## Getting it running

### Which panel does MESHtop run on?
Two, and only these two:
- **Elecrow CrowPanel Advance 7"** (ESP32-S3, 800 x 480), hardware V1.3, V1.4 or V1.5. The version is on the
  board's label. This is the main one, and what the guide describes.
  Not the plain "CrowPanel 7.0 HMI" (SKU DIS08070H, hardware up to V3.0, module marked N4R8): that is a
  different board with 4 MB of storage, and MESHtop does not run on it. The Advance is SKU DIS02170A, with a
  module marked N16R8.
- **Elecrow CrowPanel Advanced 7" with ESP32-P4** (1024 x 600, also the 9" and 10.1"). Supported from 4.0.0. A user has
  tested 4.0.2 on the 7", 9" and 10.1" (issue #29), all with chips before revision 3. The rev3 file is untested.

### Does it work with Meshtastic?
No. MESHtop is for [MeshCore](https://meshcore.io). MeshCore and Meshtastic are two different mesh systems that
don't talk to each other, even though they often run on the same radios.
- **Your radio:** many radios sold for Meshtastic can run MeshCore instead. [flasher.meshcore.io](https://flasher.meshcore.io)
  lists the supported boards. A radio runs one or the other, not both at once.
- **Your map card:** map tiles in the `/maps/osm/z/x/y.png` folder layout, which Meshtastic devices also use,
  work in MESHtop as they are.

### Which file do I flash?
| | File | Address | Erase first? |
|---|---|---|---|
| A new panel | `...-FULL-at-0x0.bin` | `0x0` | Yes |
| Updating | `...-UPDATE-at-0x10000.bin` | `0x10000` | **No** |

Files for the ESP32-S3 panel start with `meshtop-v3`, files for the ESP32-P4 panels with `meshtop-p4-v4`. They
are not interchangeable. The wrong file does no harm: the panel won't start, and flashing the right file fixes it.

### The panel keeps restarting after I flashed it
It was flashed at the wrong address. Some flashers default to `0x1000`. Erase, then flash the FULL file at `0x0`.

### Do I need a MeshCore radio?
No. Without a radio, MESHtop shows your area's map, traffic and channels from a CoreScope server. With a radio
(a MeshCore companion with the **Companion Radio (BLE)** firmware from
[flasher.meshcore.io](https://flasher.meshcore.io)) you can also read and send messages.

### Do I need Wi-Fi?
No. On the welcome screen, tap **Use without Wi-Fi (radio only)** and pair your radio. Add an offline map pack
and the panel needs no internet at all. The guide's section 5 has the details.

### My area's CoreScope server isn't in the list
On the settings page, choose **Not listed: enter it here** and type its address. Your local mesh group will know
it. Only the server is needed, like `https://analyzer.example.org`. If you paste the address of a page from your
browser (`https://analyzer.example.org/live#/live`), MESHtop 3.1.41 and later cut it down to the server for you.
On 3.1.40 and earlier the extra part must be removed by hand, or the panel shows almost no traffic and keeps
losing the connection. To check an address, add `/api/observers` to it in a browser: if you see a list of observers, MESHtop can
use it. To get a server added to the list, open an issue with its address.

### Where are the case files?
STEP files are in [`case/`](case). Printable STL files are on Printables; the link is in the release notes.
Print settings and assembly are in the guide's section 2.

## Updating

### Which version do I have?
Look at the **STATUS** tab on the panel, or at the bottom of the settings page.

### How do I update without losing my settings?
Flash the **UPDATE** file at `0x10000` and **don't press Erase**. Wi-Fi, area, PIN and all other settings stay.

### My settings were gone after an update
The flasher erased the panel first, or the FULL file was used. For updates, use the UPDATE file at `0x10000`
without Erase.

### Are there known problems in the current release?
**3.1.32:** with some map views, map tiles go black one after another and come back, and the panel can restart
now and then. Both are fixed in the 3.1.x release that follows it. The [changelog](CHANGELOG.md) lists what
each version fixed.

## The map

### Part of my map is a different colour, like a rectangle laid over it
Nothing is broken. The map can come from three places, and each looks different:
- **OpenStreetMap tiles from the internet.** At night the panel darkens them itself and keeps their colours.
- **CARTO's night map** (only with a CARTO key): black with grey roads.
- **A map pack on your memory card**, which the pack maker draws in its own, simpler style.

The panel looks on the memory card first and goes to the internet only for what the card doesn't have. So a map
pack shows as a block next to internet tiles. For one look everywhere:
- **Panel with Wi-Fi:** use no map pack.
- **Panel without internet:** make the map pack big enough for everything you look at.

**With a CARTO key, up to 3.1.32:** CARTO only showed where the card had nothing saved, which gave a night map
that was half black and half coloured. On those versions, clear the key for one look everywhere. In later
releases a CARTO key wins wherever CARTO can be reached: a new area starts in the panel's own colours and turns
black and grey in the first half minute, while CARTO's tiles download.

### Do I need a memory card or a map pack?
No. With Wi-Fi, the map comes from the internet as you look around. With a card in, the panel saves those
tiles, so places you have looked at keep working offline. A map pack is for a panel with no internet.

### What is the CARTO key for?
It is optional. With a key, the night map uses CARTO's dark style (black with grey roads) instead of the
panel's own darkened, coloured map. The panel downloads CARTO's tiles as you look and saves them on the card.
If you are not sure you want that look, leave the field empty.

### The panel says "no card found"
Set the two switches on the back of the panel: the first to **1 1**, the second to **1 0**. The card must be
FAT32 or exFAT.

### The map is blank or just a grid
Give it a moment, especially while the panel says CONNECTING. If you use a map pack, check that it covers the
area and zoom you are looking at. Also check **Night map style** on the settings page: one of its choices is
"No map (grid only)".

## Traffic and CoreScope

### MESHtop shows less traffic than my CoreScope's live page. Which one is right?
Both use the same live feed. MESHtop draws less on purpose:
- only traffic that touches your **Radius** around your **Area**
- at most six paths for one transmission, and the same path only once a minute
- no nodes without a position, and no hops longer than 250 miles
- control traffic is switched off until you turn it on in FEED's filters

They can also disagree about which repeater a packet went through. A packet names each repeater by a very
short ID, and several repeaters can share one. Where the two disagree, trust the CoreScope page: it knows
every node, and MESHtop only loads the nodes inside your Radius.

If MESHtop shows only a small part of the traffic, check two things. The server address must be the server only
(see "My area's CoreScope server isn't in the list"). And on 3.1.40 and earlier, some servers (NashMesh was
one) gave the panel only their first 100 nodes; 3.1.41 fixes that.

### How do I watch a mesh that is far from me?
On the settings page, set **Area** to a place in that mesh, set **Radius** to cover it (up to 300 miles), and
pick that mesh's CoreScope server.

### Does MESHtop send anything from my radio to the internet?
No. MESHtop only reads from CoreScope. Nothing your radio hears or sends is passed on. With **Data source** set
to *My radio only*, CoreScope is never contacted at all. Every build is checked for this.

### The map is empty for a few minutes after a restart
From 3.1.51 (P4: 4.0.2), with a memory card in the panel, the node list is kept on the card and shown again at
once after a restart, while CoreScope's list is fetched afresh. Without a card the map fills in as the list
downloads, which takes a few minutes on a big server. The saved list is only used for the same server, area
and radius.

### It says CONNECTING for a long time
The panel can't reach the CoreScope server. Check the server address on the settings page and your internet.
The map and your radio still work.

## Your radio and messages

### My radio won't connect
1. Disconnect it from the MeshCore phone app, or turn off your phone's Bluetooth.
2. Check the PIN (MeshCore's default is 123456).
3. Make sure the radio has the **Companion Radio (BLE)** firmware.
4. Restart the panel.

### People in the next region can't hear me (region scopes)
Some meshes, in the UK for one, have repeaters that only pass on messages marked for their region. From 3.1.51
(P4: 4.0.2), with MeshCore 1.15 or later on your radio: MESH, My radio, **Region scope**, and type the region
name your local group uses. The radio keeps it, so the MeshCore phone app shows the same one. If the Region
scope box isn't there, your radio's firmware is older than 1.15.

### Can the panel and the phone app use the radio at the same time?
No. A companion radio talks to one device at a time. Whichever connects first has it.

### Why doesn't the phone app show messages I sent from MESHtop?
The radio keeps no copy of what it sends, so the phone app has nothing to pick up. That is how MeshCore works
today. Messages you *receive* can wait on the radio for the phone: switch on **Leave messages for my phone** on
the settings page.

### Who can read my saved chats?
Anyone who has the memory card. Saved chats are plain text on the card, private channels and direct messages
included. The Messages page asks for a PIN. To stop saving, untick **Keep my chats on the SD card** on the
settings page.

### Emoji show as empty rectangles
Your panel is running a version older than 3.1.32, which is when colour emoji arrived. Update to the latest
release.

### Some emoji look different from my phone
Combined emoji show as their parts: a flag as its two letters, a skin tone as the plain yellow version, a
family as separate faces.

## The screen

### Can the screen dim or switch off by itself?
Yes, both. On the settings page, **When untouched** has five choices: dim at night, dim always, turn the screen
off at night, turn the screen off always, or never. After the idle time (**Go back to the map when untouched
for**, on the same page; 0 means never) the panel returns to the map and dims or goes dark. A touch brings it
back. With the screen off, the first touch only turns it on, so you can't press something you couldn't see.
MESHtop keeps running while the screen is dark. Screen off is new in 3.1.41; the same choice is on the panel
under STATUS > Dimming.

### The picture jitters at high brightness (ESP32-S3 panel)
Some V1.5 boards do this: after a few minutes at full brightness part of the screen shakes, and it stops the moment
the screen dims. Elecrow's own demo doesn't do it. It looks like the board's power supply: full backlight plus the
short bursts of power Wi-Fi draws (issue #23). What has worked for owners:
- **Wi-Fi transmit power at 15 dBm** (settings page, from 3.1.52). Two owners run at full brightness with it and
  no jitter; at full Wi-Fi power it came back after about 20 minutes. Lower power reaches a little less far.
- **Brightness at 90% or lower** (settings page, "Brightness (%)"). One owner needed 40%.
- **A battery on the port at the back.** One owner found this cured it completely.

### Will the picture burn in?
The panel is an LCD, which does not burn in the way an OLED screen does.

## ESP32-P4 panels

### Does the radio work on the P4?
Yes, from 4.0.0. Bluetooth on these panels goes through a second chip (an ESP32-C6), and some panels come with
firmware on it that is too old. If the STATUS tab shows a note about the Wi-Fi chip, press **Update the Wi-Fi
chip** there and keep the power on until the panel restarts. If there is no note, nothing needs doing.

### What kind of SD card does the P4 need?
FAT32. An exFAT card is not seen on these panels, so cards over 32 GB usually need formatting as FAT32 first.
The card holds map tiles, your saved chats and the log.

### There are two P4 files. Which one?
They are for different chip revisions: `chip-before-rev3` and `chip-rev3-or-later`. The flasher prints the
chip's revision when it connects. If you can't tell, try one: the wrong one won't start, and flashing the other
fixes it.

## Problems and requests

### How do I report a problem?
**First, make sure you are on the latest release.** Much of what gets reported is already fixed, and updating
keeps your settings. Your version is on the STATUS tab; the latest is on the
[releases page](https://github.com/HamRadioDude/MESHTop/releases/latest).

If it still happens on the latest release, open an issue on the **Issues** tab, **one problem per issue**, and
say:
- your MESHtop version (STATUS tab)
- your panel and its hardware version (on the board's label)
- what you did, what you expected and what happened
- a log, if you can get one

**Take private lines out of a log before you post it:** your Wi-Fi name, the `[area]` line and the address
lookup line above it (they give your location), lines with an IP address, and `wifi:` lines with MAC addresses.

### How do I get a log?
With a microSD card in the panel (3.1.49 and later): open the settings page, scroll to **LOG** and click
**Download the log**. No cable needed. Without a card, or on an older version: plug the panel into a computer
by USB-C and open a serial monitor at 115200 baud. The [guide](GUIDE.md#getting-a-log-for-bug-reports) has the
steps for both.

### Lines in the log that look worse than they are
- `wifi:CCMP replay detected`: your router sent the same packet twice. Harmless unless Wi-Fi also keeps dropping.
- `sdSelectCard(): Select Failed`, now and then: the memory card was slow to answer and one map tile was not
  saved. If you see it often, try another card.
- `esp-aes: Failed to allocate memory`: the panel was short of memory for a moment and one download failed. It
  is tried again by itself. If you see many of these, please open an issue.

### Can you add a feature?
Open an issue that says what you would like and why, one request per issue. MESHtop is open source, so you can
also build it yourself: see [CONTRIBUTING.md](CONTRIBUTING.md).

### Can I ask on YouTube instead?
Please ask here, on the Issues tab. An answer on GitHub can be found by the next person with the same
question. A YouTube comment gets buried.
