# MESHtop på Waveshare ESP32-S3-Touch-LCD-7

Överlämning till Claude Code. Svara användaren på svenska.

## Nuläge (2026-12-30)

- Koden är klar, incheckad och pushad till grenen `waveshare7` på https://github.com/johtha/MESHTop (commit 919c45c).
- `waveshare7` och `crowpanel7` byggde utan fel med version 3.1.54 (2026-12-24).
- **Inget är testat på hårdvara.** Kortet var beställt men inte framme när koden skrevs.
- Ingen pull request är skapad mot HamRadioDude och ingen release är gjord.

## Ändringar mot main

| Fil | Ändring |
|---|---|
| `platformio.ini` | Miljön `waveshare7`: bygger på `crowpanel7` med `-DMESHTOP_WAVESHARE7=1` |
| `src/device/board_waveshare7.cpp` | Ny: skärm, GT911-touch (egen task), CH422G, bakgrundsljus |
| `src/device/board.cpp` | Stängs av när `MESHTOP_WAVESHARE7` är satt |
| `src/device/net_card.cpp` | SD-stift: SCK 12, MISO 13, MOSI 11. GPIO 6 som låtsas-CS |
| `src/app/board_name.h` | Kortets namn |
| `src/device/net.cpp` | mDNS slås på efter `ESPmDNS.h` i stället för `mdns.h` |

När `board.cpp` ändras i originalprojektet kan samma ändring behöva föras över till `board_waveshare7.cpp`.

## Kortet

- Exakt modell: ESP32-S3-Touch-LCD-7 (800x480). Inte "7B" (1024x600).
- Bakgrundsljuset går bara att slå av och på. Ingen summer.
- Koppla inget till GPIO 6 på sensorkontakten.
- CH422G: EXIO1 touch-reset, EXIO2 bakgrundsljus, EXIO3 LCD-reset, EXIO4 SD CS (hålls låg), EXIO5 USB/CAN (hålls låg).

## Bygga

    pio run -e waveshare7
    pio run -e crowpanel7

Bin-filerna ligger i `dist/` (inte i git):

- `meshtop-waveshare7-v3.1.54-FULL-at-0x0.bin`: första gången. Raderar sparade inställningar.
- `meshtop-waveshare7-v3.1.54-UPDATE-at-0x10000.bin`: senare uppdateringar.

### Problem vid första bygget (kan återkomma på en ny dator)

- ESP32-biblioteken blev halvt uppackade. Lösning: ladda ner biblioteksmappen på nytt.
- SCons hittade inte en av sina egna filer. Lösning: SCons-versionen byttes till 4.11.1 i
  `%USERPROFILE%\.platformio\platforms\espressif32\platform.json` (originalet sparat som `platform.json.orig`).
  Ändringen ligger utanför repot och försvinner om plattformen installeras om.

## Test när kortet kommer

1. Anslut till porten märkt **UART**.
2. Kör `esptool flash_id`: ska visa 16 MB flash. Modulen ska vara märkt N16R8 (8 MB PSRAM).
3. Flasha FULL-filen vid 0x0 och läs loggen på 115200 baud. Ingen omstartsloop.
4. Bild: rätt färger, stilla bild.
5. Touch: alla hörn, och snabba tryck.
6. Wifi och CoreScope-servern.
7. Bluetooth till en MeshCore-radio med "Companion Radio (BLE)".
8. SD-kort (FAT32 eller exFAT).

LoRa ingår inte i panelen. Radion är en separat enhet för 868 MHz, och bara en klient åt gången kan ansluta.

## Synka med originalet

    git fetch upstream
    git switch main
    git merge --ff-only upstream/main
    git push origin main
    git switch waveshare7
    git merge main
    git push

Saknas `upstream`: `git remote add upstream https://github.com/HamRadioDude/MESHTop.git`

Vill användaren hålla sin e-postadress privat, sätt GitHubs noreply-adress med `git config user.email`
i den nya klonen.

## Källor

- https://github.com/HamRadioDude/MESHTop
- https://github.com/waveshareteam/ESP32-S3-Touch-LCD-7
- https://docs.waveshare.com/ESP32-S3-Touch-LCD-7
