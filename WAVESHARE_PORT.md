# MESHtop on the Waveshare ESP32-S3-Touch-LCD-7

The `waveshare7` branch runs MESHtop on the Waveshare ESP32-S3-Touch-LCD-7 (800x480, 16 MB flash, 8 MB PSRAM).
It is **not** for the 7B model, which has a 1024x600 screen.

## Status

Tested on one board with version 3.1.54:

| Feature | Status |
|---|---|
| Display and touch | Works |
| Wi-Fi, settings page and CoreScope server | Works |
| microSD card (FAT32) and offline map pack | Works |
| Bluetooth to a MeshCore companion radio | Not tested yet |

## Differences from the CrowPanel

- The backlight can only be switched on or off, not dimmed.
- There is no buzzer.
- The microSD card needs no switch settings.
- Do not connect anything to GPIO 6 on the sensor connector. The SD card driver uses it.
- There is no LoRa radio on the board. As with the CrowPanel, the radio is a separate MeshCore companion.

## Extras on this branch

- **24-hour clock** outside the North American time zones.
- **Wake the screen over the network**: a request to `http://<panel address>/wake` lights the screen like a touch.
  It can be called from a home automation system when a motion sensor triggers. Anyone on the same network can
  call it. It changes nothing else.

  Home Assistant example:

      rest_command:
        meshtop_wake:
          url: "http://<panel address>/wake"
          method: POST

## Build

    pio run -e waveshare7

The files are written to `.pio/build/waveshare7/`:

| File | Address | Use |
|---|---|---|
| `firmware.factory.bin` | `0x0` | First installation. Erase the flash first. Saved settings are lost. |
| `firmware.bin` | `0x10000` | Updates. Do not erase. Settings are kept. |

## Flash

1. Connect the board to the computer with the port marked **USB**.
2. If the flasher cannot connect, hold **BOOT**, press **RESET**, then release **BOOT**.
3. Flash the file at the address shown above, for example:

       esptool --chip esp32s3 --port COM5 write-flash --erase-all 0x0 firmware.factory.bin

4. Press **RESET**.

On the tested board, flashing through the port marked **UART** did not work. The serial log is sent to that
port, so it cannot be read over **USB**. The log can instead be read on the settings page, or on the SD card in
`scopething/logs`.

## Build problems on Windows

- **`MSys/Mingw is not supported`**: build from PowerShell or Command Prompt, not from Git Bash.
- **`No module named 'SCons.Tool.FortranCommon'`**: in
  `%USERPROFILE%\.platformio\platforms\espressif32\platform.json`, change the `tool-scons` entry to
  `"package-version": "4.41101.0"` and
  `"version": "https://github.com/pioarduino/scons/releases/download/4.11.1/scons-local-4.11.1.tar.gz"`.
- **esptool stops with `UnicodeEncodeError`**: set the environment variable `PYTHONIOENCODING=utf-8`.

## Changes from the main branch

| File | Change |
|---|---|
| `platformio.ini` | New environment `waveshare7`, based on `crowpanel7` with `-DMESHTOP_WAVESHARE7=1` |
| `src/device/board_waveshare7.cpp` | New: display, GT911 touch, CH422G I/O expander, backlight |
| `src/device/board.cpp` | Left out of the Waveshare build |
| `src/device/net_card.cpp` | SD card pins: SCK 12, MISO 13, MOSI 11 |
| `src/app/board_name.h` | Board name |
| `src/device/net.cpp` | mDNS is enabled only when `ESPmDNS.h` is available |

CH422G outputs: EXIO1 touch reset, EXIO2 backlight, EXIO3 LCD reset, EXIO4 SD chip select (held low),
EXIO5 USB/CAN select (held low).

A change to `board.cpp` on the main branch may also be needed in `board_waveshare7.cpp`.

## References

- [MESHtop](https://github.com/HamRadioDude/MESHTop), the original project
- [Waveshare documentation](https://docs.waveshare.com/ESP32-S3-Touch-LCD-7)
- [Waveshare examples](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-7)
