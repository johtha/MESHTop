# Changelog

Updates keep your settings: flash the UPDATE file at 0x10000 without erasing. A new panel needs the FULL file at 0x0.

## 3.1.54 for the CrowPanel 7" (ESP32-S3) and 4.0.5 for the ESP32-P4 panels (test builds)
3.1.53 / 4.0.4 were test builds that weren't published; everything in them is here, and the two items on quick
messages and the watched repeater are new.
- **Touch: quick taps and fast typing are no longer lost** (S3, issue #32, iTracMan). Touch was read only between
  passes of the screen loop, and a pass that draws the map or handles a burst of the live feed can outlast a
  quick tap: the tap came and went unseen, or two key presses read as one finger sliding. A task of its own now
  reads the touch controller every 10 ms and keeps each press and release in order, and LVGL is handed them one
  by one. The coprocessor (backlight, buzzer) shares the I2C bus and now takes turns with it. Not yet tried on a
  panel; the P4 reads its touch the old way still.
- **"Share my area" only shares a real area** (issue #31, iTracMan). During the first setup it could send the
  default area, Chicago, to the radio before the user had set theirs, which put a radio in Wigan on the map in
  Chicago. Now the button is offered only once the area has been set on the settings page and found, and shows
  its name. Until then the panel says what to do instead. Settings saved before 3.1.53 count as set when the area
  isn't the default; with the default, save the settings page once.
- **A bot check in front of a server is named** (issue #33, iTracMan). The UK Mesh CoreScope sits behind one, and
  the panel got a web page instead of data and showed 0 nodes. The status line now says the server sent a web
  page, probably a browser check, and to ask its owners to let /api through. Not tried again in a loop.
- **Your own quick-message buttons** (issue #36, iTracMan): settings page, YOUR RADIO, "Quick messages", separated
  by |, for example `Test|73!|Copy that`. Empty keeps MESHtop's own set. Up to 12; the chat screen picks up a
  change without a restart.
- **A watched repeater the server doesn't know is searched for once, then every 5 minutes** (issue #37, iTracMan).
  The search's answer started the next search, about 8 a second without end, and the queue of searches kept the
  settings page from answering, so the repeater couldn't even be cleared there.
- FAQ: Wi-Fi power at 15 dBm cures the jitter for two owners (issue #23, thufer2002 and mopwr).
- **Map source on the settings page** (issue #28, OE9MHV): SD card first (as before), online first with the SD card
  as backup, or SD card only. Online first: a tile is downloaded even when the card has it, and the card answers when
  the download fails. When the panel starts, Wi-Fi is not up yet and the first tiles come from the card; a few
  seconds after Wi-Fi is up they are loaded again, online. After three failed downloads in a row the card is used
  for 3 minutes before online is tried again, so a dead internet line doesn't cost about 5 s a tile. Kept in the
  settings as `mapsrc`; without it the panel works as before. Tested on a 9" P4 (4.0.3): switching, online first
  with Wi-Fi, and the backup with the internet blocked at the router.
- **Letters with accents, keyboard layouts, more letters on a held key, shift as on a phone** (issue #27, OE9MHV).
  - Ä Ö Ü ß, é è à ç, ñ, å ø æ and the other Latin-1 letters (U+00C0-U+00FF), and Polish and Hungarian ą ć ę ł ń ś
    ź ż ő ű, are drawn in every text size instead of being left out: `src/ui/font_latin_NN.c` holds just those,
    made with lv_font_conv from the same Montserrat as LVGL's fonts (about 57 KB of flash in all), and they sit
    between the text font and the emoji.
  - New setting **Keyboard layout**: English (QWERTY, LVGL's own, the default), Deutsch (QWERTZ with Ü Ö Ä),
    Français (AZERTY), Español (with Ñ), Svenska / Suomi (Å Ö Ä), Norsk / Dansk (Å Ø Æ), Polski (QWERTY),
    Magyar (QWERTZ). The layouts are a table in
    `src/core/kblayouts.h`, three letter rows each: a new one is one line. Kept as `kblayout`; without it the
    keyboard is as before. Used by the message box and Find.
  - Hold a letter for more: s → ß, e → é è ê ë, a → à á â ä æ å ã, and so on. The Western European accents are
    behind the keys in every layout (café); the Polish and Hungarian letters only in their own layouts. Slide onto
    one and let go, or let go and tap it. The language's own letters without a key are marked small on their key and
    come first: ß on s in German; é à ç ù î ô in French; á é í ó ú in Spanish; ą ć ę ł ń ó ś ż ź in Polish;
    á é í ö ó ő ü ú ű in Hungarian.
  - Shift as on a phone: ABC gives one capital, then lower case again; tapped twice quickly, or held, it is caps
    lock until it is tapped again. Its arrow is drawn as on a phone: an outline for lower case, filled for one
    capital, filled with a bar under it (and the key lit a little) for caps lock.
  - Day mode: the keys of both keyboards get a thin edge, so the white keys show on the light keyboard.

## 3.1.52 for the CrowPanel 7" (ESP32-S3) and 4.0.3 for the ESP32-P4 panels (test builds)
- **Fixed: the radio stuck on "Syncing" / NO RADIO with a long contact list** (issue #26, found and fixed by
  OE9MHV). A command is given up after 8 s without an answer, and the contact list counted as one command
  however long it took: a full list (350) over Bluetooth takes about 30 s. The request was dropped half way,
  the list's end was then ignored, the channels were never asked for and the radio never became ready. Each
  contact that arrives now restarts the clock, and if the last command of the start-up sync gets no answer the
  radio is marked ready anyway. A stand-in radio with 350 contacts arriving over 28 s is in `sim/test_radio.cpp`:
  it fails on 3.1.51 and passes now. Both panels have this fault in 3.1.51 / 4.0.2.
- **Repeater login: the password box takes up to 31 characters** (issue #25). It stopped at 15, which looked like
  a fault. MeshCore itself uses only the first 15: the radio sends no more, and a repeater keeps no more (a
  longer password set on a repeater is stored as its first 15). So the panel still sends 15, as the phone app's
  radio does, and the box now says so. "No answer to the login" now also says a repeater doesn't answer a wrong
  password.
- **Wi-Fi transmit power on the settings page** (issue #23): Full (the default, as before), 15, 11 or 8.5 dBm. For
  S3 panels whose picture jitters at full brightness: owners found that a battery cures it and lower brightness
  helps, which points at the board's supply, and Wi-Fi draws its power in short bursts. Not yet known to help.
  A network that only took the panel at reduced power keeps that. The log says `[wifi] transmit power N dBm`.
- FAQ: the jitter and its workarounds. README and FAQ: the P4 build is tested on the 7", 9" and 10.1" (issue #29).
- Not run on a panel. The simulator and the host tests pass.

## 3.1.51 for the CrowPanel 7" (ESP32-S3) and 4.0.2 for the ESP32-P4 panels (test builds)
One source for both. Neither has run on a panel yet.
- **The node list is kept on the memory card** (issue #14). After a restart the map shows the nodes of the last
  run straight away, while CoreScope's list is fetched again (minutes on a big server). The file is
  `/scopething/nodes.txt`. It is written page by page under another name while a list downloads and only takes
  the place of the one before when the whole list has arrived, so a download that fails half way, a settings
  change in the middle or a power cut leaves the last whole list. A list is only used for the server, area and
  radius it was fetched for. It holds what CoreScope's list gave and nothing a radio connected to the panel
  heard. Not used in demo mode or radio-only mode. Needs a card; without one nothing changes.
  The list is put back a few nodes at a time, each lot once the screen has taken the one before: all at once
  would be more internal memory than the S3 has.
- **Region scope** (issue #18): MESH, My radio, "Region scope", when the radio's firmware has it (MeshCore
  1.15 or later). It sets the radio's own default scope, the region everything it floods is marked for, which
  is what repeaters that only pass on their own region's traffic look at. Type the region's name, like `sco`.
  The radio keeps it (in its own settings, like the MeshCore app's "default scope"), so it also applies to
  what the phone app sends, and a region set in the app shows here. Public regions only: a private region
  (`$name`) has a key that can't be made from its name. From MeshCore's source (`CMD_SET_DEFAULT_FLOOD_SCOPE`
  63, `CMD_GET_DEFAULT_FLOOD_SCOPE` 64, the key being the first 16 bytes of SHA-256 of `#name`), tested against
  a stand-in radio (`sim/test_radio.cpp`). **Not tried with a real radio or a scoped repeater.**
- **Mayo Mesh** (`corescope.mayomesh.net`: Ireland, Scotland, Isle of Man, the north of England) is in the
  server list. Its node list, observers and channels answer as MESHtop asks for them; the live feed was not
  tried from here.
- **The Status tab only redraws what changed.** Every line was set again on each update, and setting a label
  redraws it even when the text is the same. The observers list too.
- **The board's name is fixed text again on the panels.** Putting it together while running (the change for
  Linux, PR #20) cost the S3 632 bytes of program space. On Linux nothing changes.
- **P4: the start-up log no longer says the Wi-Fi chip is "too old for Bluetooth" when it isn't.** The C6
  gives its version a moment after the link comes up and reads 0.0.0 until then; 4.0.1 looked once, straight
  away. Bluetooth itself worked (it looked again five seconds later). The `[c6]` line now waits for the
  version too. This is worked out from one log; the next P4 log shows whether it is right.
- **The S3 program now needs one more 64 KB page.** It is about 1 KB over the 27 pages it had, so it takes 64 KB
  more of the 8 MB of PSRAM the program is copied into at start (under 1 %). There is about 64 KB of program
  space to grow into again. Constants: about 3 KB left before they need another page too.
- Not done: the Mesh tab redrawing while a node list loads, and the pause when a channel is opened in
  Chatter. Both need measuring first.
- The simulator: 96 checks pass at 800 x 480; at 1024 x 600, 94 pass and the same one fails as before
  ("trace pop-up keeps counting").

## 4.0.1 for the ESP32-P4 panels (test build)
4.0.0 on NashMesh, with a radio on Bluetooth and no SD card: internal memory ran out (lowest 232 bytes) while
the node list loaded with the live feed up and map tiles downloading; the driver of the link to the ESP32-C6
could not get a 9 KB block and stopped the panel ("assert failed: sdio_rx_get_buffer"). After the restart the
panel asked for Wi-Fi again. Before the crash it showed 77 nodes where the S3 shows about 770.
- **Ordinary allocations of 128 bytes and more go to PSRAM on the P4** (24 MB of it is free), which leaves
  internal memory to the link to the C6. Connections' secure buffers were there already.
- **No map tiles are downloaded between the pages of a node list** on the P4.
- **MESHtop keeps the Wi-Fi name and password itself on the P4** and uses them when the Wi-Fi chip has none
  after a restart. With the firmware some panels come with, the C6 hands nothing back ("No wifi saved"), so
  every restart ended in the setup screen. Forgetting Wi-Fi (STATUS, or a finger on the screen at power-on)
  forgets this copy too. The password is in the panel's settings storage, like the S3's Wi-Fi driver keeps it.
- **Not run on a panel.** Whether the first change is enough is what the "lowest" in the `[mem]` line of the
  next log says. Join Wi-Fi once more after flashing: this build only starts keeping it from then on.
- Not looked into yet: hundreds of `setSocketOption(): fail` lines while a download was stalling.
- The S3 build is unchanged by this (3.1.50).

## 4.0.0 for the ESP32-P4 panels (the first build not called a test build)
The same source as 4.0.0-alpha12 and 3.1.50, with the version name changed and nothing else.
- On a panel, with alpha12: Wi-Fi, the CoreScope connection and Bluetooth to a MeshCore companion radio work,
  and the panel is much more responsive than alpha11. That is one panel and a short session.
- Not yet tried on a P4: the log on the SD card (needs a FAT32 card), changing the settings while a node list
  loads, and a night of running. The release notes say so.

## 4.0.0-alpha12 (test build, CrowPanel Advanced ESP32-P4 only)
The P4 build brought up to the same source as 3.1.50. Since alpha11 (which was 3.1.40) that is everything in
3.1.41 to 3.1.50: the node list in pages on servers that don't say "more", the server address cleaned up, the
new servers in the list, the screen that can turn off, the map routes drawn by MESHtop itself, the traffic
panel and Chatter only drawn where they change, the alert flash as four bars, channel downloads once, the
two-second wait after a settings change, the log on the SD card, and a node list stopped when the settings
change.
- **Built, not run.** Both variants compile (chips before revision 3, and revision 3 or later). Nobody has had
  any of the 3.1.41 to 3.1.50 work on a P4 panel. The drawing work was measured on the S3 only: the P4 draws
  its screen differently, so the gains there may be smaller, or not there.
- The log on the card needs a FAT32 card on these panels, like the map tiles.
- The simulator at 1024 x 600: 94 checks pass. One fails ("trace pop-up keeps counting": it reads "0 s" where
  the check expects "1 s" after 1.2 seconds; the pop-up is otherwise the same as at 800 x 480, where it
  passes). Whether that also failed on alpha11 was not checked. The new Chatter download check is left out at
  this size because its taps are placed for 800 x 480.

## 3.1.50 (test build, CrowPanel 7" only; the P4 build stays 4.0.0-alpha11)
3.1.48 with the settings saved five times in a row, across three servers, while node lists were still loading:
no failed allocation, no restart, internal memory no lower than 2,491 bytes (479 with three in a row on
3.1.46). The two-second wait of 3.1.47 helps; it is not a floor. The same log showed a fault:
- **A node list that is loading is stopped when the server, area or radius is changed, and what it had still
  to deliver is left out.** Until now the network task finished the list it was loading before it looked at
  the new settings, while the screen side had already emptied its node list for the new server. So the last
  pages of the old server's list landed in the emptied list. In the log: 427 nodes on the panel where
  Chicagoland's list had delivered 727 (the first 300 were emptied out by the next save), and 881 where
  Michigan's delivered 472 (those 427 from Chicagoland were still there, on the map of another server).
  Anyone who corrects a setting within the 40 to 80 seconds a list takes to load could get this: too few
  nodes, or nodes of the server before, until the next change of server.
- How: the settings that decide what is fetched (server, area, radius, data source) are numbered. The network
  task stops between pages when the number has moved on, without counting it as a failure or waiting before
  it loads again, and everything it posts carries the number it was fetched under; the screen side leaves out
  nodes, observers, channels, messages, packets and area look-ups with an old number.
- It also saves the time: a list nobody wants any more was loaded to the end first, 40 to 80 seconds on a
  large server, before the new one started.
- New log line: `[nodes] stopped before page N: the settings were changed`.
- **Not tested on a panel.** It builds and the checks pass, but nothing here can change settings in the
  middle of a node list. To try it: change the server, and while "Loading nodes" still shows, change it again.
  The node count in the `[mem]` line should then match "kept ... near you" of the last list, give or take the
  few the live feed adds.
- Everything in 3.1.49 is included (the log on the SD card), also not yet run on a panel.

## 3.1.49 (test build, CrowPanel 7" only; the P4 build stays 4.0.0-alpha11)
3.1.48 ran for 18 hours on Chicagoland: no restart, no failed allocation, internal memory at rest the same at the
end as at the start (33.6 KB, lowest 5,883 bytes), and on the map hardly a redraw over 0.05 seconds. It is the
release. This build adds one thing to it.
- **The log is kept on the SD card too, and the settings page hands it out.** Until now a log needed a USB
  cable and a serial monitor, and a panel on a power bank had to be unplugged and started again to get one,
  which loses what led up to the problem. Everything the panel prints now also goes to
  `/scopething/logs/meshtop-log.txt` on the card, written every few seconds by the task that reads map tiles.
  At about 1 MB the file becomes `meshtop-log-previous.txt` and a new one starts, so the log never takes more
  than about 2 MB. Under LOG on the settings page: "Download the log" and "the one before it", and a tick box
  to switch it off (it is on unless you untick it).
- Each line in the file starts with the date and time (the time since power-on until the clock is set). The
  USB log is exactly as before.
- **The first lines after a start say why the panel started:** power on, restart asked for, crash, watchdog,
  brownout. After "it restarted by itself", that is the line to look for.
- The lines waiting to be written are held in PSRAM (two buffers of 32 KB), never in internal memory. If the
  card can't keep up, lines are left out and the file says how many bytes; the panel never waits for the card
  to print a line. Without a card nothing is kept and nothing else changes.
- What a crash loses: up to the last five seconds, the lines not yet written. What the next start writes (why
  it started) is there.
- The file names your area, your Wi-Fi network and addresses on your network, like the USB log. The settings
  page says so next to the links. It holds no message text, no PINs and no passwords.
- Sending a file takes the network task a second or two, during which the live feed is not read (it catches
  up). That is why the files are 1 MB and not larger.
- Tested here: the buffer (line stamps, a card that can't keep up, switched off, no card) on a computer with
  stand-ins for the panel's libraries (`sim/logtest`). **Not tested here: the card, the download and a night
  of running. That needs a panel.**
- Code space left: about 4.8 KB of program and 4.6 KB of constants before another 64 KB page is needed.
- Everything in 3.1.48 is included.

## 3.1.48 (test build, CrowPanel 7" only; the P4 build stays 4.0.0-alpha11)
3.1.47 on NashMesh: the map as on 3.1.46 (19 to 25 frames a second, longest pause 0.11 to 0.17 seconds), the
traffic panel's time in the `[draw]` line now a real figure (about 1 second of every 30), internal memory no
lower than 6,923 bytes through start-up and the node list. No setting was changed in that log, so it does not
say whether the two-second wait of 3.1.47 is enough. New in it: with the Chatter tab showing, drawing took 18
to 20 seconds of every 30, with pauses up to 0.84 seconds; and channels were downloaded again and again.
- **The edge flash of an alert no longer draws the whole screen again.** It was one box the size of the
  screen with a border, faded as a whole, so for the 1.4 seconds of every flash the graphics library drew the
  whole screen for each step, on whichever tab was showing. It is now four bars, 10 pixels wide: the flash
  looks the same and is a fifteenth of the pixels.
- **The Chatter tab only draws what changed.** Every copy of a message that another observer heard (NashMesh
  has 28 observers) wrote all the channel rows and all 60 messages of the open channel again, changed or not,
  and the graphics library draws a thing again whenever it is written. The same fault the traffic panel had
  until 3.1.45.
- In the simulator, drawing in strips like the panel, half a minute of Chatter with ten messages heard by 28
  observers each: 45,400 thousand pixels drawn before, 5,100 now. How much of the 18 to 20 seconds on the panel
  each of the two changes takes away, the next log shows: the simulator's alerts come more often than a real
  server's.
- **The list of messages no longer jumps to the end for every copy of a message,** only when there is a new
  message or another channel is opened. It could be pulled back down while being read.
- **A channel's messages are downloaded once, not on every tap.** Tapping the channel that is already open,
  or coming back to the Chatter tab, fetched its last 60 messages again (15 to 18 KB, 3 to 4 seconds each on
  NashMesh). Now not again within half a minute; the live feed keeps the open channel current.
- New test: tapping the open channel and coming back to the tab ask once; half a minute later, again.
  `MESHTOP_CHATBENCH=1` in the simulator measures what the Chatter tab draws.
- Not changed: the Wi-Fi receive buffers (the other candidate for the memory lows at settings changes). That
  waits for a log with settings changes on 3.1.47 or this build.
- Everything in 3.1.47 is included.

## 3.1.47 (test build, CrowPanel 7" only; the P4 build stays 4.0.0-alpha11)
3.1.46 on NashMesh: the longest pause in half a minute is now mostly 0.1 to 0.15 seconds (0.3 to 0.5 on
3.1.45), with 15 to 27 frames a second (7 to 22) and hardly any redraw over 0.2 seconds. Two things from that
log:
- **Internal memory fell to 479 bytes** while the area was changed three times in a row on the settings page.
  Nothing failed, but that is the edge. After a change on the settings page the panel now waits two seconds
  before it looks the area up, reconnects the feed and reloads the node list, so that this does not start
  while the browser is still being answered and loading the page again. Whether that is enough, the next log
  shows; the other candidate (fewer Wi-Fi receive buffers) needs the framework rebuilt.
- **The `[draw]` line's traffic panel time was wrong in 3.1.46** (20 seconds and more of every 30). The panel
  is now drawn in small pieces, and for those the graphics library reports "done" without "begin"; each one
  was counted from a "begin" long before. Fixed; the number in 3.1.46 logs means nothing.
- Everything in 3.1.46 is included.

## 3.1.46 (test build, CrowPanel 7" only; the P4 build stays 4.0.0-alpha11)
3.1.45 on a panel, on three servers. NashMesh, the busy one: 7 to 22 frames a second (4 to 6 on 3.1.43), no
redraw longer than half a second (there were up to nine in half a minute), packets handled in 0.2 to 1.2
seconds of every 30 (4 to 16). Chicagoland and Michigan: no redraw over 0.2 seconds with traffic flowing.
Michigan's live feed works.
- **The traffic panel is only drawn again where something changed.** Every label, colour and row was set again
  four times a second with traffic and once a second without (for the "3s", "4s" ages), and each setting
  makes the graphics library draw the thing again: the whole panel at least once a second, 1.2 to 2.9 seconds
  of every 30, and a small hitch every second on a quiet map.
- Log wording: "so far 200 of 100" is gone (some servers give the size of the page as "total"), and the lines
  about the node list while the feed is already up no longer say "background refresh" during the first load.
- Still the largest costs on a busy map, for a later version: blending the route lines (2 to 7 seconds of every
  30 on NashMesh) and copying the map picture into each strip (1.2 to 3).
- Everything in 3.1.45 is included.

## 3.1.45 (test build, CrowPanel 7" only; the P4 build stays 4.0.0-alpha11)
The `[draw]` line of 3.1.44 on NashMesh: handling packets fell from 4 to 16 seconds of every 30 to under 1
second (the hop lookup). The screen got 8 to 19 frames a second, was 4 to 6. But the routes still took 3 to 12
seconds, although their lines were now cheap, and the traffic panel 2 to 2.5.
- **A route's place on the screen is worked out once, not for every strip of every frame.** Turning a
  latitude into a place on the map needs double-precision arithmetic, which this processor does in software,
  and it was done for every point of every route about 1,700 times in half a minute. Each point's place on
  the world map is now worked out when the route is made, and its place on the screen once for each view.
  (That this is where the time went is worked out from the numbers, not measured on its own: the next log
  will show.)
- **The dot at a route's head and the rings where it starts and ends are drawn by MESHtop too,** like the
  lines since 3.1.44. Nothing of a route is handed to the graphics library any more.
- **Routes are not drawn under the traffic panel.** The panel lets hardly anything through, and every route
  that passed under it made the whole panel be drawn again.
- **The live feed gets time to connect while a long node list loads.** In the 3.1.44 log it was still not
  connected when NashMesh's list was done, two minutes in, and "CoreScope unreachable" came up at start-up.
- The `[draw]` line now says which tab was showing. With another tab than the map showing, drawing took 16
  seconds of every 30 in that log, and the line could not say which tab that was.
- Seen in that log and not explained: internal memory down to 1,775 bytes at one point, with nothing failing,
  around the time the settings page was used.
- Everything in 3.1.44 is included.

## 3.1.44 (test build, CrowPanel 7" only; the P4 build stays 4.0.0-alpha11)
The `[draw]` line of 3.1.43 on NashMesh, with traffic flowing, for each half minute: 4 to 16 seconds went into
handling packets from the live feed, 4 to 9 seconds into drawing the routes (with never more than 9 on the map
at once), 2 to 2.7 seconds into the traffic panel, about 1 second into the map picture. The screen got four to
six frames a second.
- **Packets are handled much faster.** Each hop in a packet is the first one to three bytes of a repeater's
  key, and every hop of every copy of every packet (one copy per observer; NashMesh has 28) was looked up by
  going through all the nodes, 775 of them there. Nodes are now sorted by the first byte of their key, so a
  lookup looks at about three. A test checks 10,000 lookups against the old way: the same node every time.
- **Routes are drawn by MESHtop itself.** The log showed the graphics library needs about 0.6 ms for every
  line it is handed, however short, and it was handed 6,000 to 15,000 every half minute, because the panel
  makes its picture in strips of 12 lines and every line is handed over again for each strip it crosses.
  The lines are now blended straight into the strip. Square ends instead of round ones is the only
  difference, and at these widths it can't be seen. The simulator can now draw in strips like the panel
  (`MESHTOP_STRIPS=1`): the picture is the same, pixel for pixel, as when it draws the whole picture at once.
- **New servers in the list:** Michigan (corescope.timmins.net) and Mesh Rheinland (Germany). Checked: node
  list, observers and channels.
- On the Michigan server, the first time the live feed comes up after power-on, the panel asks a question
  that people from Michigan may recognise.
- Not done yet: the traffic panel (2 to 2.7 seconds of every 30). Next, once the log shows what the two changes
  above leave.
- Everything in 3.1.43 is included, with its `[draw]` log line.

## 3.1.43 (test build, CrowPanel 7" only; the P4 build stays 4.0.0-alpha11)
A log of 3.1.42 on NashMesh: the map is as slow as before (the longest redraw in each half minute is still 0.5
to 1.4 seconds). So the route lines were not what takes the time, or not most of it.
- **New log line `[draw]`, every 30 seconds:** how long the screen took to draw in all and how many redraws
  were slow, split into the map picture, the routes and the traffic panel, with how many routes were on the
  map at once and whether the reduced drawing was on; and the time spent on network events, the radio and
  map updates. Nothing else is changed: this build is for finding where the time goes.
- Also seen in that log: the screen task's spare stack went from 7.5 KB to 3.9 KB. Not a problem yet, to be
  watched.
- Everything in 3.1.42 is included.

## 3.1.42 (test build, CrowPanel 7" only; the P4 build stays 4.0.0-alpha11)
3.1.41 on the NashMesh server: everything loaded and the feed stayed up, but the map was laggy. The log shows
one redraw of the screen taking about a second, with about 30 routes on the map at once.
- **The map draws routes with far less work.** Every route's whole box was drawn again 30 times a second,
  although while a packet travels only the piece around its head changes. Now only that piece is drawn; the
  fading of the line happens in 8 steps and the whole line is drawn again only at a step. The boxes to draw
  are joined into at most six. Long slanted lines are handed to the renderer as short pieces, because it
  works through the whole box around a line: a 400-pixel diagonal was 80,000 pixels of work.
  In the simulator, with 36 routes at once, the renderer gets 480,000 pixels of line boxes a frame, was
  2,750,000. How much faster that is on the panel is not measured yet.
- **If frames still come slowly, the map draws less:** only the newest 10 routes keep their faint line and
  the wide glow behind each head is left out. Heads and their bright tails still show every packet. This is
  decided from the time between frames on the panel itself and ends when the map has been quiet for a while.
- Everything in 3.1.41 is included.

## 3.1.41 (test build, CrowPanel 7" only; the P4 build stays 4.0.0-alpha11)
Found with a user's report about the NashMesh server (issue 9) and a log from a panel pointed at it.
- **Fixed: only the first 100 nodes were loaded from some servers.** The panel read the node list page by page
  and stopped when the server's answer had no "has_more" field. NashMesh's answers have none (it gives the size
  of the whole list instead), so the panel took 100 of its 1,895 nodes and could place only a small part of the
  traffic on the map. It now reads on until it has the whole list. The log line shows it:
  `[nodes] page 0: 100 nodes (so far 100 of 1895, ...)`.
- **A pasted page address is cut down to the server.** `https://analyzer.nashme.sh/live#/live` (the Live page
  in a browser) becomes `https://analyzer.nashme.sh`, when saving and for an address saved earlier. Before,
  the panel added its own paths to the page address, so the node list failed. A user with such an address also
  reported the live feed dropping every 40 seconds; that fits a feed connected to a path the server ignores,
  but it was not confirmed. A server that really lives under a path
  (`https://example.org/corescope`) is kept.
- **New servers in the list:** NashMesh (Nashville, TN) and NodakMesh (North Dakota). Checked: node list,
  observers and channels. Their live feeds could not be checked from a desk.
- **New: the screen can turn off when untouched.** Settings page, "When untouched": dim at night, dim always,
  turn the screen off at night, turn the screen off always, or never. Also on the panel under STATUS > Dimming.
  With the screen off, the first touch only turns it back on. The time is the existing "Go back to the map when
  untouched for" setting.
- **Fixed: "CoreScope unreachable" came up the moment the live feed blinked.** It is meant to wait two minutes
  without the feed. A mistake in how the wait's start was stored made it look 49 days old half the time, so
  the wait was over as it began. Each "live again" then asked for every saved node's health again, which used
  up internal memory and made the feed blink again. A log on NashMesh shows the two messages alternating
  within seconds. The same mistake printed "tiles waited 3 min for memory" (and closed a CoreScope connection)
  at the first shortage.
- **"CoreScope unreachable" on a slow server:** the live feed now starts after the first page of the node list,
  not the last. On NashMesh a page took 5 to 17 seconds, the whole list takes minutes, and two minutes without
  the feed showed as unreachable while the panel was only loading.
- **Nodes a server doesn't know are not asked for again** for an hour, or until the server is changed. My Nodes
  asked for each saved node's health every time the feed came back: after a change of server that was seven
  secure connections in a row, all answered "not found", with internal memory down to 8 KB.
- **Internal memory: the reserve is 48 KB, was 32 KB. It gained about 1 KB, not 16.** The idea was that the
  reserve is the whole margin (34 KB free at rest on 3.1.40, used down to 507 bytes after a change of server).
  The first log of this build shows 35 KB free at rest: the permanent users of internal memory took up the
  extra reserve. It does no harm, and the low points still need another fix.
- **Map tiles and memory:** a tile download that finds internal memory short now waits up to 2.5 seconds for it
  to come back instead of giving up at once (in 3.1.40 CARTO's own tiles stopped arriving while the panel was
  busy). The "waited 3 min" step now also clears a tile connection the far end has closed.
- Not tested on a panel before this build was sent: all of the above was checked in the simulator and the unit
  tests only. The memory reserve in particular needs a day's log.

## 3.1.40 (CrowPanel 7" only; the P4 build stays 4.0.0-alpha11)
- **New: CARTO for the day map too.** With a CARTO key, tick "Use CARTO for the day map too" on the settings
  page and the day map is CARTO's light map instead of OpenStreetMap. It works like the night map: tiles are
  downloaded as you look, saved on the card (in their own folder) and the card's own tile is shown meanwhile.
  Off by default.
- **The log now says when a square shows a stand-in** and the panel asks for CARTO's own tile, and why if it
  could not be fetched. A log of 3.1.39 showed three stand-ins that were never replaced, with nothing in the
  log to say why. That is not solved yet: see the known problems in the release notes.
- Everything in 3.1.39 is included.

## 3.1.39 (test build, CrowPanel 7" only; the P4 build stays 4.0.0-alpha11)
A log of 3.1.38 starting up with a CARTO key: the night map did become CARTO's everywhere, but only after two
and a half minutes, with empty squares until then, because tile downloads waited for the whole start-up burst
(node list, health, channels). And a square filled from the card while Wi-Fi was still connecting, or while
memory was short, kept the other map's colours.
- **With a CARTO key, no square waits empty any more.** If the card has any tile for a square, it is shown at
  once as a stand-in, and CARTO's own tile is fetched in the background, saved on the card and swapped in.
  The map keeps asking (after 2 seconds, 30 seconds, then 1, 2, 4 and 8 minutes, then every 10) until it has
  it. So a square that had to make do (Wi-Fi not up yet, memory short, a failed download) is put right by
  itself.
- **Map tiles now download in between the start-up downloads:** two after each page of the node list and one
  after each saved node's health, instead of after all of them. This helps OpenStreetMap tiles from the
  internet just the same.
- **What you see:** the first time an area is shown with a key set, the map is complete at once in the panel's
  own colours and turns black and grey square by square, in about half a minute. After that CARTO's tiles come
  from the card straight away.
- For developers: the rules are in `src/core/tilemem.h` (`TileAsk`, stand-ins and upgrades), and
  `sim/test_model.cpp` plays all 64 combinations of key, Wi-Fi and what the card holds through them.
- Everything in 3.1.38 is included.

## 3.1.38 (test build, CrowPanel 7" only; the P4 build stays 4.0.0-alpha11)
- **With a CARTO key, the night map is now CARTO's everywhere.** Until now any tile on the memory card won
  over CARTO. The panel saves every tile it downloads, so wherever the map had been looked at before the key
  was entered, the panel's own darkened OpenStreetMap tiles showed instead: half the map black and grey, half
  in colour. Now CARTO's tile is used: from the card if the panel saved it earlier, otherwise downloaded and
  saved. The card's other maps (map packs, saved OpenStreetMap tiles) only fill in where CARTO's tile can't
  be had: no Wi-Fi, memory short, a wrong key, a failed download.
- **What to expect:** the first time an area is shown with a key set, its tiles come from CARTO over the
  internet, so squares stay empty for a moment where the card used to fill them at once. After that they come
  from the card.
- **A changed key takes effect at once.** Before, the map kept the tiles it had drawn from the old source until
  a restart, or until they dropped out of memory.
- The settings page now says what the key does: CARTO's night map is black with grey roads; without a key the
  night map is the panel's own, in colour.
- Without a key nothing changes: the memory card first, then the internet.
- For developers: the rules are in `src/core/tilemem.h` (`TileAsk`), and `sim/test_model.cpp` plays all 64
  combinations of key, Wi-Fi and what the card holds through them.
- Everything in 3.1.37 is included.

## 3.1.37 (test build, CrowPanel 7" only; the P4 build stays 4.0.0-alpha11)
A log from a real panel on 3.1.35: after the Radius setting was changed, internal memory fell to 868 bytes and
seven allocations failed. The node list failed to load three times in a row and was given up, and map tile
downloads were held back for three minutes. PSRAM had about 900 KB free the whole time.
- **32 KB of internal memory is now kept for the parts that can use nothing else.** Encryption for secure
  connections needs a 1,600-byte buffer of internal memory for every piece of data, and when one could not
  be had the connection was dropped (`esp-aes: Failed to allocate memory`, first seen in 3.1.14). Wi-Fi's
  receive buffers are the other such part. Everything else now goes to PSRAM once the rest of the internal
  memory is used up, which it could always do. This is ESP-IDF's own default; the Arduino framework switches
  it off.
- The log line for a failed allocation now says `internal, for DMA` instead of `any` for such a request.
- Everything in 3.1.36 is included. 3.1.36 was never run on a panel.
- Not changed: a settings change still reloads everything at once, like a start-up. With the change above
  that should no longer do harm. If a log shows otherwise, the reload will be spread out.
- Tried and not possible: doing the encryption in software, which needs no such buffer at all. The way this
  project is built replaces most of the framework's libraries but not its encryption library.

## 3.1.36, and 4.0.0-alpha11 for the ESP32-P4 panels (test builds)
The first log of 3.1.35 from a real panel: the tiles no longer loop, and free PSRAM with 15 map tiles is about
1,000 KB after start-up (3.1.34: 310 to 430 KB). That log also showed two things, dealt with here.
- **Fixed: a map tile could still go black for a moment now and then.** An old rule counted a map that had not
  been redrawn for a minute as hidden, and a map that is showing often has no reason to redraw. With under
  800 KB free, one of its tiles was then let go and was black at the next redraw until it had been loaded
  again (in the log: `tiles 15` became `tiles 14` with the map up). Now the map only counts as hidden when
  another tab has been up for a minute.
- **Less PSRAM used while the mesh is busy.** The lists that stop the same route from being drawn twice were
  only swept when 1,500 paths had piled up, which takes about a quarter of an hour on a busy mesh and holds
  roughly 250 KB by then. They are now swept every 20 seconds: a path is kept for a minute, and the count of
  paths per transmission for five. This is the likely cause of free PSRAM sliding by 250 KB in the first
  quarter of an hour of that log; the `[mem]` line now shows `paths kept N` so the next log can confirm it.
- For developers: `sim/test_model.cpp` now also plays a quiet map (redrawn every two minutes while memory
  shrinks) and a map hidden behind another tab, 4,956 cases in all, and checks that the route lists stay
  small over half an hour of heavy traffic while repeats are still left out.

## 3.1.35, and 4.0.0-alpha10 for the ESP32-P4 panels (test builds)
- **Fixed: map tiles going black in turn and coming back, for ever** (3.1.32 to 3.1.34 on the CrowPanel 7").
  It had two causes, and both are dealt with.
- **Cause 1, memory: the emoji pictures were taking 832 KB of PSRAM.** The 3.1.32 notes said they "take next to
  no memory". That was wrong for this panel. It runs with its program and constant data copied into PSRAM
  when it starts (the cure for the drifting picture), so the emoji tables came out of the same 8 MB the map
  uses, and a map view of 15 tiles was left with under 400 KB. Now one size is stored instead of two, and it
  is packed: 332 KB of tables instead of 820 KB, which gives PSRAMBACK of PSRAM back.
- **Cause 2, the rule that frees map tiles when memory is short.** A tile was loaded whenever 400 KB was free,
  and anything under 400 KB counted as an emergency in which tiles on the screen were let go. So with a little
  under 400 KB free once the screen's tiles were in, four of them were thrown out, loaded again, thrown out
  again, once a second. Now a tile on the screen is only let go when memory is really short (under 200 KB on
  two checks a second apart, or under 100 KB on one), and never as a result of loading tiles.
- **Moving the map with memory tight no longer leaves black tiles for a minute.** The tiles that left the
  screen are let go first and the new ones asked for after that. Before, the new ones were asked for first,
  refused for lack of room and not asked for again for a minute.
- **What looks different:** emoji in 12 and 14 pixel text (names in the lists, map labels, chips) are now
  scaled down from the larger pictures as they are drawn, and are a touch softer. Emoji in 16 pixel text and
  up (chat messages, the emoji keyboard) are the same pictures as before, pixel for pixel.
- The log line `[mem] PSRAM low (...): map tile cache cut from 15 to 11` is gone. If the panel ever has to let
  go of tiles it is showing, it says `[mem] PSRAM very low (...): the map let go of N tiles it was showing`.
- For developers: the tile rules are now in `src/core/tilemem.h`, and `sim/test_model.cpp` plays them through
  for 826 amounts of free memory (left alone, with the map moved, with a short and a long dip in memory). The
  test fails on both earlier versions of the rules. `tools/make_emoji.py` packs the pictures and writes two
  check sums; the simulator checks the panel's unpacking and scaling against them for all 1,414 pictures
  (93 checks in all, at 800 x 480 and at 1024 x 600).
- 4.0.0-alpha10 is the first P4 build since alpha9: it has the 14 KB screen stack and 12 KB network stack of
  3.1.34 as well as everything above. The P4 panels have 32 MB of PSRAM and never had the tile problem.

## 3.1.34 (test build, CrowPanel 7" only; no P4 build was made of it)
- **Fixed the crash in 3.1.32** (folding the traffic list on the map, about one time in ten). The screen task's
  stack was too small once emoji were being drawn: 3.1.33 measured 9.9 KB in use against the 8 KB it used to
  have, so it ran over and damaged the memory next to it. It now has 14 KB.
- **More free memory at start-up.** The network task had 20 KB of stack and never used more than 6.2 KB; it now
  has 12 KB. That more than pays for the screen task's increase, so the panel has about 2 KB more internal
  memory than 3.1.32. (3.1.33 had 4 KB less, and more of the health downloads failed at start-up.)
- The `[mem]` log line keeps its `stack left` readings.

## 3.1.33, and 4.0.0-alpha9 for the ESP32-P4 panels (test builds)
- **3.1.32 crashed once on a real panel** when the traffic list on the map was folded: the panel died while
  waiting to save that setting, inside FreeRTOS's own list code, which points at memory damaged earlier. One
  known cause of exactly that crash is a task's stack running over, and drawing emoji uses more of the screen
  task's stack than drawing letters. Not proven. This build gives the screen task 12 KB of stack instead of
  8 KB, and the `[mem]` log line now ends with how much stack each task has left at its worst, so the next
  log settles it either way.

## 3.1.32, and 4.0.0-alpha8 for the ESP32-P4 panels (test builds)
Emoji in colour, to read and to send.
- **Emoji in messages are shown.** Until now they were left out: "On my way" with a thumbs up read "On my
  way", and a reply that was only a thumbs up was an empty bubble. Now 1,414 emoji are drawn in colour on every
  screen: MESH chats, CHATTER, FEED, alerts, the map and the lists. Chats saved before this update show theirs too.
- **Emoji in names are shown** instead of being left out (3.1.29 dropped them to get rid of the boxes).
  **Show emoji in names** on the settings page, under DISPLAY, switches back to plain names.
- **Send emoji.** The message box has an **Emoji** button above the keyboard: four pages of thirty (faces and
  hands; hearts and signs; radio, gear and places; weather, food and animals). **abc** goes back to the letters.
- **The length limit counts what the radio counts.** It was 140 characters, but the mesh counts bytes and an
  emoji is 4 or more. The message box now shows how much room is left and doesn't add an emoji that no longer
  fits. A message that is too long is never cut through the middle of an emoji.
- One backspace removes a whole emoji, including the hidden mark some of them carry.
- **What looks different from a phone:** combined emoji show as their parts. A flag shows as its two letters,
  a skin tone as the plain yellow version, a family as separate faces. Characters that are neither Latin
  letters nor emoji are still left out.
- The pictures are Google's Noto Color Emoji (SIL Open Font License 1.1, see `licenses/NotoColorEmoji-OFL.txt`),
  scaled to two sizes and stored in 16 colours each by the new `tools/make_emoji.py`. They add 0.8 MB to the
  firmware and are read straight from flash, so they take next to no memory. (Wrong for the CrowPanel 7":
  there they took 832 KB of PSRAM. See 3.1.35.)
- **No more boxes on FEED's second line,** in alert text or on the watch chips of the Find screen (places the
  3.1.29 clean-up had missed).
- Fixed: after the day/night theme switched, an open chat jumped back to the oldest message shown.
- Fixed: the "Found in N s" line under Find a route lost its last character or two.
- For developers: 26 new simulator checks (88 in all), now also clean at the P4's 1024 x 600. Symo's Linux
  build will need `src/ui/emoji_font.cpp` and `src/ui/emoji_data.c` added to its file list.
- `CREDITS.md` now names the people who have contributed, not only the projects MESHtop builds on.

## 3.1.31, and 4.0.0-alpha7 for the ESP32-P4 panels (test builds)
- **Florida Mesh added to the CoreScope server list** on the settings page (`https://analyzer.mc.flmesh.us`).
  Checked: it answers the same way as the other servers, with 62 observers from Key West to Pensacola.

## 3.1.30, and 4.0.0-alpha6 for the ESP32-P4 panels (test builds)
Privacy for saved chats. Chats saved to the memory card are plain text, private channels and direct messages
included, and until now anyone on the same Wi-Fi could read them on the settings page.
- **The settings page's Messages view asks for a PIN.** The 6-digit PIN is made at first start and shown on
  the panel: MESH > My radio > Saved chats > Show PIN. A browser that has entered it stays unlocked until the
  panel restarts. Five wrong tries lock the page for five minutes.
- **Keep one chat off the card.** Open the chat and tap the card button at the top: "Don't save this chat".
  The button is amber while a chat isn't being saved. Works for channels and direct messages.
- **Delete saved history** from the panel: one chat ("Delete its history" in the same menu) or everything
  (MESH > My radio > Saved chats > Delete all saved chats). It is removed from the card and from the screen.
- The Messages page and the panel now say plainly that saved chats are not encrypted.

## 3.1.29, and 4.0.0-alpha5 for the ESP32-P4 panels (test builds)
- **Names with emoji no longer show empty boxes.** Node, contact, channel and chat names now go through the
  same clean-up as message text: characters the panel's font can't draw are dropped, and the spaces they leave
  are tidied. A name made only of emoji shows the start of the node's ID instead of nothing. This changes only
  what is shown: stored names, search and channel matching are untouched. Reported by Symo.

## 4.0.0-alpha4 for the ESP32-P4 panels (test build)
- From the first full log of a real panel: the ESP32-C6 came with firmware too old to report a version or
  to do Bluetooth, and the panel crashed when the link to the C6 ran out of internal memory.
- **STATUS has an "Update the Wi-Fi chip" button** when the C6's firmware is older than this build expects. It
  downloads Espressif's matching firmware (checked against the certificate list, unlike the stock updater),
  hands it to the C6 and restarts. The C6 keeps its old firmware unless the whole file arrives and passes its check.
- Bluetooth stays off while the C6 can't do it, instead of retrying for ever ("HCI wait for ack returned 19").
- The screen's drawing buffer moved to PSRAM, which gives the C6 link about 80 KB more internal memory.
- The card is tried three times at start-up.
- A long log line no longer holds up the screen (it took 344 ms).

## 4.0.0-alpha3 for the ESP32-P4 panels (test build)
- Confirmed on a real panel with alpha2: the screen, touch and Wi-Fi through the ESP32-C6 work.
- Includes the Welcome screen fix from 3.1.28.

## 3.1.28 (test build)
- **Fixed the Welcome screen staying up after joining Wi-Fi.** On a new panel, picking your network from the
  list on the screen connected fine but left the Welcome screen showing "Connected to ..." until a restart.
  The panel now moves on by itself. (Joining through the phone hotspot page was not affected.)
- No other change for the CrowPanel 7" (ESP32-S3). Under the hood, the screen size and the card's file system
  are now build settings, for the ESP32-P4 panels.

## 4.0.0-alpha2 for the ESP32-P4 panels (test build)
- First result from a real panel (V1.1, chip before revision 3): alpha1 starts and shows a picture, with lines
  and glitches across it.
- Fixed the likely cause: what was drawn stayed partly in the CPU's cache, and the screen hardware reads the
  frame buffer straight from memory. Each drawn strip is now pushed out of the cache.

## 4.0.0-alpha1 for the ESP32-P4 panels (first test build, untested on hardware)
- **New panel: Elecrow CrowPanel Advanced 7" with the ESP32-P4** (1024 x 600; the 9" and 10.1" share its wiring).
  Hardware V1.1 and V1.2. Two files, for the two generations of the P4 chip (before revision 3, and 3 or later).
- New for it: MIPI-DSI screen driver (EK79007), GT911 touch, backlight, the card on SDMMC, and Wi-Fi and Bluetooth
  through the panel's ESP32-C6 (ESP-Hosted). Every start-up step is logged.
- Screens are laid out for the bigger display: the screen size is now a build setting, and MAP, FEED, CHATTER,
  MY NODES, MESH, STATUS and the set-up screen use the extra room. The map keeps up to 40 tiles in memory.
- Known limits of this first build: cards must be FAT32 (no exFAT yet); no sound; nothing has run on a real
  panel yet.
- The ESP32-S3 panel's firmware is unchanged by this (3.1.27).

## Unreleased
- **MESHtop on Linux and Raspberry Pi** (new build target, in `linux/`; see `linux/README.md`), contributed by
  Symo: the panel's own code in a desktop window, or full screen at boot on a Raspberry Pi with an HDMI or DSI
  touch screen. Your companion radio connects by USB (companion USB firmware). Nothing changes for the panel.
  Updated to build with 3.1.40: colour emoji, the Messages page PIN and deleting saved chats work on Linux too.
- Linux: the radio can also connect by Bluetooth (BlueZ, companion BLE firmware); see `linux/README.md`.
- Linux: up to date with 3.1.48: CARTO for the day map and stand-in tiles, long node lists, pasted page addresses.
- Linux: up to date with 3.1.50. The log file (kept in the data folder, `logs/meshtop-log.txt`, and downloaded
  from the settings page as on the panel). A change of server, area or data source while a node list loads stops
  that list and loads the new one at once. The settings page is now answered between a node list's pages, as on
  the panel; before, it waited until the whole list had loaded.

## 3.1.27 (test build)
- **Fixed map tiles going black one at a time and coming back** (new in 3.1.26). When PSRAM was under 800 KB
  the cache let go of its least-used tile even if the map was showing it; the map read it from the card again,
  memory dipped again, and so on. Now only tiles the map isn't showing are let go. Tiles on screen are only
  taken when memory is really low (under 400 KB), where the panel would otherwise crash.

## 3.1.26 (test build, replaced by 3.1.27)
- **Fixed a crash when opening a long chat** (seen in 3.1.24: "LoadProhibited" after thousands of failed
  allocations). PSRAM was down to 160 KB, and drawing a 100-message chat needed more than that.
  - 3.1.18's tile decoder kept a second 263 KB work buffer for good, and up to two spare 128 KB tile buffers.
    The decoder now works in one buffer, and spares are only kept while PSRAM is comfortable. About 500 KB back.
  - The map's tile cache is now trimmed once a second when PSRAM is low. Before, it was only trimmed when a
    new tile arrived, and below 400 KB none does, so 16 tiles (2 MB) stayed put while memory ran out. Under
    400 KB free it now drops to 4 tiles and says so in the log.
- **Chats are much lighter.** MESH > Chats shows the latest 40 messages of a chat instead of 100, and only
  redraws rows that changed. Opening or updating a long chat froze the screen for about 0.6 s each time.
- Reading back through a chat no longer jumps to the bottom on every refresh, only when a message arrives or
  you send one.
- **New: join a channel from CHATTER.** With your radio connected, a channel in CHATTER that isn't on your radio
  shows "Join on radio" (Public and #names). Joining only talks to your radio; nothing is sent to CoreScope.

## 3.1.25 (test build)
- **New: search in MESH > People.** Tap Search and type part of a name, or the start of an ID. It searches
  within the filter you've picked (All, People, Repeaters, Rooms, Favorites). While a search is on, the button
  shows it; tap it again to clear.

## 3.1.24 (test build)
- Measurement only, no change in behaviour. The `[mem]` line now names the slowest part of the screen loop
  since the last line (network events, radio data, drawing the screen...) and counts failed memory allocations
  since boot with the size and place of the latest. One line pasted at any time tells the story; the log window
  needn't stay open all night.

## 3.1.23 (test build)
- **New: path hash size.** MESH > My radio has a "Path hash size" card: 1, 2 or 3 bytes per repeater in the
  path of what your radio sends. It shows the radio's current value and only appears when the radio's firmware
  has the setting (MeshCore 1.14+). Repeaters older than 1.14 silently drop 2 and 3 byte packets, so use what
  your local mesh uses. The setting is saved on the radio.

## 3.1.22 (test build, not released)
- The end of the 3.1.17-3.1.21 batch: everything from those builds, checked together. No new changes.
- Still to do: split `ui_radio.cpp` by screen. Spreading the map redraw over frames waits for 3.1.17's
  timings from your panel.

## 3.1.21 (test build)
- No change in behaviour: tidy-ups.
- The network code is split by job: `net.cpp` (Wi-Fi, CoreScope, live feed) and `net_card.cpp` (memory card,
  map tiles, card worker), with what they share in `net_int.h`.
- Old "ScopeThing" names in comments, the simulator and the web User-Agent link now say MESHtop. Storage names
  (`scopething` settings, the card's `/scopething` folder) are unchanged, so updates keep everything.
- The settings web page's rule is written down: its handlers run inside other network calls, so they must stay
  quick and hand work to the network task.
- New radio-side tests (`sim/test_radio.cpp`) run the radio code against a pretend MeshCore radio, and every build
  now also runs the map tile tests.

## 3.1.20 (test build)
- **No more duplicate channels.** Found while looking into the two #nwburbs entries:
  - Joining checked for the exact same name. Now it checks the channel's key, so a channel the phone app saved as
    "#NWBurbs" is recognised as #nwburbs. Opening the same private channel link twice is caught too.
  - If the radio's "OK" got lost over Bluetooth, the radio had saved the channel while the panel thought it
    failed, and trying again took a second slot. Now the panel reads the slot back after every channel change,
    whatever the reply, and won't start another change until that's done.
- A slot that turns out empty no longer leaves its chat behind.
- If a channel is already on your radio twice, the panel says so once, and Channels marks the extra copy
  "Duplicate of slot N: remove one". Until you remove it, repeats of what you send are counted in either copy.
- "Popular near you" no longer offers a channel you've joined under different capitals.

## 3.1.19 (test build)
- **Tiles can't be held back for good any more.** If tile downloads wait 3 minutes for internal memory, the panel
  closes its idle CoreScope connection to free some, and logs that it did. In 3.1.16 the tiles never came back.
- The settings page's chat view can't crash the panel by reading a big log file when memory is short.
- All memory and timing limits are in one file (`src/device/limits.h`), each with why it has its value.
- The two TLS memory lines in `platformio.ini` turned out to change nothing (the code already put TLS buffers in
  PSRAM). They stay, with a note, because removing them rebuilds the framework for no gain.

## 3.1.18 (test build)
- **Good map tiles are no longer deleted.** Decoding a PNG tile needed up to ~800 KB of PSRAM in big pieces.
  After a long run PSRAM is broken into smaller pieces, so decodes failed with over 1 MB free, and the panel took
  that as a damaged file and deleted tiles from `maps/osm`. A new tile decoder uses the chip's built-in inflate
  and work areas taken once and kept, so it needs no new memory per tile, and it says exactly why a decode
  failed. Only a file that is really cut short or garbled is ever deleted. Pixels match the old decoder exactly
  on every map pack tile tested.
- **Fixed internal memory draining, which made secure connections fail** (`esp-aes: Failed to allocate memory`).
  When PSRAM couldn't fit a request, the screen library quietly used internal RAM instead, the RAM Wi-Fi,
  Bluetooth and TLS need. Now only small requests (up to 1 KB) may do that.
- Map tile picture buffers (128 KB each) are reused instead of handed back and taken again, which kept breaking
  PSRAM into pieces.
- If the decoder is ever short of memory, the log says how big the largest free piece of PSRAM is.
- The screen loop runs above the background tasks, so the screen stays smooth while tiles decode and data
  downloads.
- A node list refresh redraws the map once when it finishes, not once per page.

## 3.1.17 (test build)
- Measurement only: the `[mem]` line adds the lowest PSRAM free, tiles held, chat messages, radio frames lost,
  and the longest map redraw and screen loop. Any failed memory allocation is logged with its size and where.
- Skipped-tile messages are summed up once a minute instead of one line per tile.

## 3.1.16 (test build)
- **Map tiles download again with your radio connected.** Tile downloads waited whenever internal memory was
  under 50 KB, but with Bluetooth up the panel normally has about 37 KB, so tiles not already on the card never
  came. Since 3.1.14 secure connections keep their buffers in PSRAM and need far less, so the limit is now 20 KB.

## 3.1.15 (test build)
- **Maps no longer stop loading after many hours.** 3.1.14 held tiles back whenever PSRAM dropped below 640 KB,
  but after a day the panel normally sits around 550-700 KB free, so the map stopped filling in. Tiles now wait
  only below 400 KB, which still leaves the decoder the room it needs.
- **The hourly node refresh works again after a long run.** It downloads 100 nodes a page (about 100 KB) instead of
  250: after many hours PSRAM is too fragmented to find the 256 KB block a big page needed, and every refresh failed.
- **CHATTER uses a fixed amount of memory.** It kept up to 80 messages for every channel CoreScope reports, which
  slowly filled PSRAM over a day. Now 40 per channel and about 800 in all, trimming the quietest channels first;
  the channel that's active right now always keeps its messages.
- The `[mem]` log line also shows the lowest PSRAM, tiles cached and chat messages kept.

## 3.1.14 (test build)
- **Fixed a crash when memory ran low** (seen in 3.1.12 after a while on the map with the radio connected): reading
  a map tile from the card into memory that wasn't there stopped the panel. Tile reads, downloads and decoding now
  check memory first and simply wait (the map asks again a minute later).
- **The map's tile cache gives memory back:** it holds up to 16 decoded tiles (2 MB); when PSRAM runs low it now
  lets the least-used ones go, keeping a screenful.
- **Decoding tiles uses one shared buffer, one at a time**, instead of the card worker and the network task each
  taking their own at once (up to ~1 MB together).
- **More internal memory for Wi-Fi and Bluetooth:** secure connections keep their buffers in PSRAM. They used to take tens of KB of internal RAM each; with Bluetooth up it fell to 736 bytes
  ("esp-aes: Failed to allocate memory").
- **Joining a channel can't overwrite another one.** Each time the radio (re)connects, the panel reads your radio's
  channel list again, slot by slot. Joining during that read (from "Popular near you", say) could put the new
  channel into a slot that only looked free, and the list looked like your other channels had gone. Adding
  channels now waits until the whole list is read, and "Popular near you" only shows after that, so it no
  longer offers channels you've already joined.
- Self-healing of damaged cached tiles (from 3.1.13) only deletes a file that really is damaged, never one that
  failed for lack of memory.

## 3.1.13 (test build, replaced by 3.1.14: don't use)
- Could delete good cached tiles when memory was low (a decode that failed for lack of memory looked like a
  damaged file). Fixed in 3.1.14.
- **Damaged map tiles fix themselves.** A tile in the panel's own download cache (`maps/osm`) that was left
  half-written by a crash or restart used to show as a blurry patch for good. Now, while online, the panel deletes
  the damaged copy and downloads it again. Map packs and WadaMesh's `tiles` folder are never deleted.
- **No more half-written tiles:** downloaded tiles are saved under a temporary name and renamed once complete.
- **Smoother packet lines:** each line gathers speed and settles into where it was heard (eased), instead of
  moving at one steady speed.

## 3.1.12
- **Fixed freezes when the map downloads tiles from the internet** (an area your card has no map pack for).
  The panel kept the tile download's secure connection open, so a CoreScope request (opening CHATTER, say) plus
  the live feed made three at once, and internal memory ran out (Wi-Fi and Bluetooth need it). Now the tile
  connection closes before each CoreScope request, and tile downloads wait while memory is low (the map shows
  a stretched tile there and tries again a minute later).

## 3.1.11
- **Map packs for anywhere, with two questions.** New `make-my-map-pack` scripts (Windows, Mac, Linux) in the map
  pack maker ask where (a city, zip code or "lat, lon") and how many miles, show the size, then make the pack,
  named after the place. No coordinates or command line needed. (Map pack maker 1.1.)
- **Faster with big regional CoreScope servers.** The panel keeps nodes within your radius plus 25 miles (was 100),
  so a server like CascadiaMesh's (4,000+ nodes) leaves far fewer on the panel: quicker map redraws and more free
  memory. My Nodes are still kept wherever they are.

## 3.1.10
- **Radio only, no Wi-Fi needed.** The welcome screen has a **Use without Wi-Fi (radio only)** button: it closes
  the Wi-Fi setup and takes you to MESH to pair your radio. A panel in radio only mode with no Wi-Fi set up starts
  straight into the map, with no setup hotspot and no restarts every 5 minutes. A saved network that isn't there
  is retried quietly in the background.
- **Wi-Fi button on STATUS**: join a network on the screen at any time (it used to be first start only).
- **The clock comes from your radio** when there's no internet time, so times and "gone silent" alerts are right
  off-grid. Internet time still takes over when Wi-Fi is up.
- **The map centres itself offline**: on an area typed as "lat, lon", or else on your radio's own position.
- **The settings page answers while a node list is loading**: the panel serves it between pieces of the download,
  instead of after the whole list (without the separate task that caused the flashing in 3.1.6).

## 3.1.9 (test build)
- Test for the screen flashing since 3.1.6: downloads no longer check how much PSRAM is free before growing their
  buffer. That check walks all of PSRAM and competes with the display. The buffer now simply tries to grow, and
  still skips a reply it has no room for instead of crashing. Otherwise as 3.1.8.

## 3.1.8 (test build)
- Test for the screen flashing in 3.1.6 and 3.1.7: the settings page is served by the network task again, as in
  3.1.5, instead of its own task. Everything else is as in 3.1.7. (The page can be slow again while a node list
  is loading.)

## 3.1.7
- **Fixed the screen flashing and shaking in 3.1.6.** The settings page's new task ran on the same processor core
  as Wi-Fi and Bluetooth, and building pages there competed with the display for memory. It now runs beside the
  rest of the panel's network work, as the screen needs.

## 3.1.6
- **Fixed a crash with big regional CoreScope servers.** Switching servers kept the old server's nodes and piled
  the new ones on top, and a large node list could run the panel out of memory and restart it. Now switching
  servers starts fresh, the panel keeps only nodes within your radius plus a margin (and your My Nodes, wherever
  they are), downloads the list in smaller pages, and skips a reply it has no memory for instead of crashing.
  Changing your area or radius fetches the list again for the new area.
- **The settings page answers quickly** even while the panel is downloading a node list or map tiles: it now
  runs on its own.
- **Pick your CoreScope server from a list** on the settings page: Chicagoland Mesh, CascadiaMesh (Pacific
  Northwest), MSP Mesh (Minneapolis-St. Paul), MeshCore CZ (Czech Republic) and EastMesh (East Coast Australia).
  Choose "Not listed: enter it here" to type any other CoreScope address. A server you already set is kept.
- **The map falls back to your radio when CoreScope can't be reached.** With "CoreScope and my radio" as the data
  source, if CoreScope hasn't been live for 2 minutes (no Wi-Fi, no CoreScope in your area, server down) and
  your radio is connected, the map shows your radio's contacts and the packets it hears, and My Nodes uses what
  your radio knows. The map's corner and the status say so, and it switches back by itself once CoreScope is
  live again. Nothing from your radio is sent to CoreScope.

## 3.1.5
- **No more long CONNECTING spells when CoreScope has a hiccup.** Once an hour the panel refreshes its node list;
  it used to show CONNECTING for the whole refresh even though the live feed was still up, and if the server
  answered with an error it retried non-stop, several times a minute. Now the hourly refresh happens quietly in the
  background (the top bar stays LIVE while the feed is up), keeps the node list it has if it fails, and backs off:
  5, 10, 20, then every 30 minutes. Failures at start back off too: 30 s, 1, 2, 4, then every 5 minutes.
- Plain status words: "CoreScope server not answering (502)" instead of "Server: server error 502", and the log no
  longer adds a misleading "tls: UNKNOWN ERROR CODE" when the server did answer.

## 3.1.4
- **Chats saved on the SD card** (setting: "Keep my chats on the SD card", on by default). Messages you send and
  receive through your radio are kept in `/scopething/chats/`, one file per radio, and put back after a restart
  or update.
- **Messages page** on the settings web page (`/messages`): read the panel's saved chats from your phone's browser.
- **"Leave messages for my phone"** (setting, off by default): the panel no longer collects messages from your
  radio's inbox, so the MeshCore phone app still gets them. MESHtop shows channel messages from what your radio
  hears instead. Direct messages only reach the phone app in this mode, and messages sent from MESHtop never appear
  in the phone app (MeshCore has no way to share that).

## 3.1.3
- **The map no longer goes blank (just a grid) while the panel says CONNECTING.** Map tiles shared one worker
  with the CoreScope downloads, so while the panel was stuck reaching CoreScope, even tiles already on the SD card
  had to wait. The card now has its own worker: tiles on the card always load straight away, and only tiles the
  card doesn't have wait for the internet.
- With a CARTO key set, night mode now still uses your SD card map packs (it used to skip them).

## 3.1.2
- **Your radio's battery on the top bar**: a battery icon and percentage while your companion radio is connected
  (red below 20%). It's worked out from the battery voltage the radio reports every 2 minutes, so treat it as a
  guide; it reads high while charging.
- **Bluetooth link to the companion radio no longer backs up.** When the radio sent data faster than the panel
  took it, the Bluetooth stack ran out of receive buffers ("Failed to allocate buffer, retrying" in the log) and
  stalled. The panel now waits at most 5 ms for room (was 50 ms), holds 256 pending frames (was 64), empties the
  queue in ~10 ms slices instead of 16 frames at a time, and has more Bluetooth buffers (40 for incoming data, was 24; 32 general, was 12).
- Log: `[mem]` lines end with `radio frames lost` (should stay 0); the map tile log starts again after a
  day/night switch.
- README: install steps list more than one web flasher.

## 3.1.1
- Fixed a restart loop on a panel with no saved Wi-Fi (every full install): the setup hotspot was stopped for a
  radio check and only started again if a network had been saved.

## 3.1.0
- **Repeater neighbours**: the repeaters a repeater hears directly, with signal, as a list and on the map.
- **Remote admin**: send owner commands to your repeater and see the answers (after logging in).
- **Find a route**: a fresh route to anyone, there and back, shown on the map.
- **Stretched tiles**: where a map tile isn't available (offline, or past a map pack's top zoom), the next lower
  zoom is enlarged instead of a blank square.
- STATUS › Dimming: dim at night, always, or never.

## 3.0.7
- Map tiles drawn correctly again (3.0.6 showed static and coloured lines: PNG rows read at the wrong width, JPEG
  colours swapped). Tiles appear before they're saved to the card. The tile tests compare every pixel.

## 3.0.6
- **Offline maps on a microSD card** (FAT32 or exFAT), in the same places WadaMesh reads: map packs
  (`/maps/<name>/<name>.pmtiles`, PNG or JPEG), `/maps/osm`, and WadaMesh's `/tiles`. Downloaded tiles are saved
  in `/maps/osm`. STATUS › Map card shows free space, packs and tiles saved.
- New **map pack maker** for your computer (`tools/mappack`).
- Tap your own message that wasn't delivered: Send again, or Copy.

## 3.0.5
- **Data source choice**: CoreScope and your radio, CoreScope only, or your radio only. Radio only never contacts
  CoreScope (enforced at build time by `tools/privacy_check.py`).

## 3.0.4
- No screensaver: when left alone the panel goes back to the map and dims at night. The map's live traffic panel
  folds down to one line.

## 3.0.1 – 3.0.3
- Wi-Fi reconnects paced after a drop, with reasons in plain words.
- Trace route names the right repeater when two share a code, shows progress, and stays live while open.

## 3.0
- Renamed **MESHtop** (from the ScopeThing panel). Routes and traces drawn on the map, "Who can hear me?", radio
  health.

## 2.1.x (ScopeThing panel)
- 2.1.0 added the MESH tab (a MeshCore companion on the panel: chats, people, channels, my radio, setup guide).
- Later 2.1 releases: "heard by N repeaters", trace route, message routes, channel mute, Bluetooth PIN change,
  correct hop counts, and many display, memory and Wi-Fi stability fixes for the CrowPanel.
