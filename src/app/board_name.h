// The board MESHtop runs on, by name: the start-up line and the Status page's Version line say
// "MESHtop v... for <boardName()>", and the settings page's header starts with it.
#pragma once

#ifdef MESHTOP_LINUX
const char *boardName();  // linux/board_name.cpp: the computer's own name for its board, else "Linux"
#else
// MESHTOP_W, as the Status page chose before: only the ESP32-P4 builds set the bigger screen
// (platformio.ini), and a build flag is seen by every file without an include, the desktop simulator's
// 1024 x 600 build too, which has no sdkconfig.h for CONFIG_IDF_TARGET_ESP32P4.
// On the panels the name is also a string the compiler can join to its neighbours (MESHTOP_BOARD_NAME):
// the ESP32-S3 build has only a few KB of program space left, and putting the name together while running
// cost it 632 bytes (3.1.51).
#if defined(MESHTOP_W) && MESHTOP_W > 800
#define MESHTOP_BOARD_NAME "CrowPanel Advanced ESP32-P4"
#elif MESHTOP_WAVESHARE7
#define MESHTOP_BOARD_NAME "Waveshare 7\""
#else
#define MESHTOP_BOARD_NAME "CrowPanel 7\""
#endif
inline const char *boardName() { return MESHTOP_BOARD_NAME; }
#endif
