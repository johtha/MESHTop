# MESHtop for Linux (Raspberry Pi 3/4/5, or any Linux computer with a screen).
# From the project root:   make -C linux -j4      then   ./linux/build/meshtop
# Needs: g++ (C++20), libsdl2-dev, libcurl4-openssl-dev, and LVGL + ArduinoJson as PlatformIO fetches
# them for the panel build (.pio/libdeps/crowpanel7). Reuses src/core, src/ui, src/app, src/main.cpp,
# src/device/store.cpp and src/device/web.cpp unchanged; only the files in this folder are Linux's own.
ROOT := ..
LIBS := $(ROOT)/.pio/libdeps/crowpanel7
LVGL := $(LIBS)/lvgl
AJSON := $(LIBS)/ArduinoJson/src
BUILD := build
# The first SCOPETHING_VERSION is the CrowPanel 7"'s; the ESP32-P4 builds further down have their own.
VERSION := $(shell sed -n 's/.*-DSCOPETHING_VERSION=\\"\([^\\]*\)\\".*/\1/p' $(ROOT)/platformio.ini | head -n 1)

CFLAGS := -O2 -g -DLV_CONF_INCLUDE_SIMPLE -I$(ROOT)/include -I$(LVGL)
# _FILE_OFFSET_BITS=64: map packs can be bigger than 2 GB, which 32-bit Pi OS can't seek past without
# it (64-bit systems already can; there it changes nothing).
CXXFLAGS := $(CFLAGS) -std=c++20 -D_FILE_OFFSET_BITS=64 -DMESHTOP_LINUX -DSCOPETHING_VERSION=\"$(VERSION)\" -Icompat -I. -I$(ROOT)/src -I$(AJSON) \
            $(shell pkg-config --cflags sdl2 libcurl)
LDLIBS := $(shell pkg-config --libs sdl2 libcurl) -lpthread -lm

# Bluetooth to the radio goes through BlueZ with sd-bus, which is part of libsystemd (libsystemd-dev).
# Without it MESHtop still builds, for USB radios only. SDBUS=0 builds without it even when it's there.
SDBUS ?= $(shell pkg-config --exists libsystemd && echo 1)
ifeq ($(SDBUS),1)
CXXFLAGS += -DMESHTOP_HAVE_SDBUS=1 $(shell pkg-config --cflags libsystemd)
SDBUS_LIBS := $(shell pkg-config --libs libsystemd)
LDLIBS += $(SDBUS_LIBS)
else
$(info building without Bluetooth (no libsystemd-dev, or SDBUS=0): USB radios only)
endif

# LVGL is built once into a library (it only rebuilds when lv_conf.h changes); the app objects rebuild
# when any header changes, which is crude but keeps this Makefile short.
LV_SRC := $(shell find $(LVGL)/src -name '*.c')
LV_OBJ := $(patsubst $(LVGL)/%.c,$(BUILD)/lvgl/%.o,$(LV_SRC))

SHARED := $(ROOT)/src/main.cpp $(ROOT)/src/device/store.cpp $(ROOT)/src/device/web.cpp \
          $(ROOT)/src/core/model.cpp $(ROOT)/src/core/companion.cpp $(ROOT)/src/core/tiles.cpp \
          $(ROOT)/src/ui/ui.cpp $(ROOT)/src/ui/ui_map.cpp $(ROOT)/src/ui/ui_radio.cpp $(ROOT)/src/ui/emoji_font.cpp \
          $(ROOT)/src/app/demo.cpp $(ROOT)/src/app/radio_bridge.cpp $(ROOT)/sim/extmem_host.cpp \
          $(ROOT)/src/device/logfile.cpp
# C files from src/ (the colour emoji pictures, 3.1.32)
SHARED_C := $(ROOT)/src/ui/emoji_data.c $(wildcard $(ROOT)/src/ui/font_latin_*.c)
OWN := main_linux.cpp board_linux.cpp board_name.cpp net_linux.cpp ble_linux.cpp radio_serial.cpp radio_ble.cpp compat/preferences.cpp compat/webserver.cpp
APP_OBJ := $(patsubst %.cpp,$(BUILD)/shared/%.o,$(notdir $(SHARED))) $(patsubst %.c,$(BUILD)/shared/%.o,$(notdir $(SHARED_C))) $(patsubst %.cpp,$(BUILD)/own/%.o,$(OWN))
HDRS := $(wildcard $(ROOT)/src/*/*.h) $(wildcard *.h) $(wildcard compat/*.h) $(wildcard compat/*/*.h)

all: $(BUILD)/meshtop

ifeq ($(VERSION),)
$(error couldn't read SCOPETHING_VERSION from platformio.ini)
endif
ifeq ($(wildcard $(LVGL)/lvgl.h),)
$(error LVGL not found in $(LVGL): run "pio pkg install -e crowpanel7" (or a panel build) once first)
endif

$(BUILD)/lvgl/%.o: $(LVGL)/%.c $(ROOT)/include/lv_conf.h
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/liblvgl.a: $(LV_OBJ)
	@ar rcs $@ $^

vpath %.cpp $(ROOT)/src $(ROOT)/src/device $(ROOT)/src/core $(ROOT)/src/ui $(ROOT)/src/app $(ROOT)/sim
$(BUILD)/shared/%.o: %.cpp $(HDRS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

vpath %.c $(ROOT)/src/ui
$(BUILD)/shared/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# Linux's own files get full warnings; the shared files build with the panel's flags, as upstream has them.
$(BUILD)/own/%.o: %.cpp $(HDRS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -Wall -Wextra -c $< -o $@

# radio_ble.o is a different file with and without sd-bus: rebuild it when SDBUS changes
$(BUILD)/own/radio_ble.o: $(BUILD)/sdbus-$(if $(filter 1,$(SDBUS)),on,off)
$(BUILD)/sdbus-%:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/sdbus-*
	@touch $@

$(BUILD)/meshtop: $(APP_OBJ) $(BUILD)/liblvgl.a
	$(CXX) -o $@ $(APP_OBJ) $(BUILD)/liblvgl.a $(LDLIBS)

# The Bluetooth link's tests: the real link code (not the UI) against a stand-in BlueZ on a private
# D-Bus, so no Bluetooth adapter is needed. See test/run_ble_tests.py.
HARNESS_OBJ := $(BUILD)/test/ble_harness.o $(patsubst %.cpp,$(BUILD)/own/%.o,ble_linux.cpp radio_serial.cpp radio_ble.cpp compat/preferences.cpp)
$(BUILD)/test/%.o: test/%.cpp $(HDRS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -Wall -Wextra -c $< -o $@
$(BUILD)/ble_harness: $(HARNESS_OBJ)
	$(CXX) -o $@ $(HARNESS_OBJ) $(SDBUS_LIBS) -lpthread
ble-test: $(BUILD)/ble_harness
	@[ "$(SDBUS)" = 1 ] || { echo "ble-test needs libsystemd-dev (sd-bus)"; exit 1; }
	python3 test/run_ble_tests.py $(BUILD)/ble_harness

# boardName(): the name made of a device tree model (test/board_name_test.cpp)
$(BUILD)/board_name_test: $(BUILD)/test/board_name_test.o $(BUILD)/own/board_name.o
	$(CXX) -o $@ $^
board-test: $(BUILD)/board_name_test
	$(BUILD)/board_name_test

clean:
	rm -rf $(BUILD)

.PHONY: all clean ble-test board-test
