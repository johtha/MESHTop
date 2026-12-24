// Waveshare ESP32-S3-Touch-LCD-7 (800x480; not the "7B"). Built by [env:waveshare7].
// Display, touch and backlight. Pins, timings and the reset sequence follow Waveshare's own examples
// (github.com/waveshareteam/ESP32-S3-Touch-LCD-7). Not yet tried on a board.
#if MESHTOP_WAVESHARE7
#include "board.h"

#include <Arduino.h>
#include <Wire.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_rgb.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <lvgl.h>
#include "device/serial_log.h"  // last: Serial is the tee that also keeps the log for the SD card

namespace board {

static constexpr int W = 800, H = 480;
static constexpr int I2C_SDA = 8, I2C_SCL = 9;
static constexpr int PIN_TP_INT = 4;

// The CH422G IO expander has no registers: each of its functions is an I2C address of its own, and
// takes one byte.
static constexpr uint8_t CH422G_MODE = 0x24;  // bit 0: IO0-7 are outputs
static constexpr uint8_t CH422G_OUT = 0x38;   // the levels of IO0-7; EXIOn is bit n
static constexpr uint8_t EXIO_TP_RST = 1 << 1;
static constexpr uint8_t EXIO_BL = 1 << 2;
static constexpr uint8_t EXIO_LCD_RST = 1 << 3;
// EXIO4 is the memory card's chip select (active low) and EXIO5 picks USB (low) or CAN (high). Both stay
// low: the card is the only device on its SPI bus, so it can stay selected.

static esp_lcd_panel_handle_t panel = nullptr;
static lgfx::Touch_GT911 touch;
static bool i2cViaLgfx = false;
static uint8_t exio = 0;

// Each finished LVGL strip is copied into the PSRAM framebuffer the panel scans out (see board.cpp).
static void flush(lv_display_t *disp, const lv_area_t *a, uint8_t *px) {
  esp_lcd_panel_draw_bitmap(panel, a->x1, a->y1, a->x2 + 1, a->y2 + 1, px);
  lv_display_flush_ready(disp);
}

// Touch is read by a task of its own, every 10 ms (3.1.53, issue #32). LVGL only reads it while the screen loop
// runs, and a pass that draws the map or handles a burst of the live feed can take longer than a quick tap: the
// tap began and ended between two reads and was lost, or two quick key presses read as one finger sliding across
// the keyboard. The task keeps every press and release in order, and the read callback hands them to LVGL one by
// one (continue_reading), so each tap arrives, however long the loop was busy.
// The I2C bus is shared with the IO expander (backlight): i2cMtx keeps the two apart.
static SemaphoreHandle_t i2cMtx = nullptr;
struct TouchEv {
  bool pressed;
  int16_t x, y;
};
static TouchEv touchQ[16];
static uint8_t touchHead = 0, touchCount = 0;
static TouchEv touchNow = {false, 0, 0};  // the latest reading
static portMUX_TYPE touchMux = portMUX_INITIALIZER_UNLOCKED;

static bool touchRead(lgfx::touch_point_t &p) {
  if (i2cMtx) xSemaphoreTake(i2cMtx, portMAX_DELAY);
  bool down = touch.getTouchRaw(&p, 1) > 0;
  if (i2cMtx) xSemaphoreGive(i2cMtx);
  return down;
}

static void touchTask(void *) {
  for (;;) {
    lgfx::touch_point_t p;
    bool down = touchRead(p);
    portENTER_CRITICAL(&touchMux);
    if (down != touchNow.pressed) {  // a press or a release: keep it, in order (the oldest goes if 16 are waiting)
      TouchEv e = {down, down ? (int16_t)p.x : touchNow.x, down ? (int16_t)p.y : touchNow.y};
      if (touchCount == sizeof touchQ / sizeof touchQ[0]) {
        touchHead = (touchHead + 1) % (sizeof touchQ / sizeof touchQ[0]);
        touchCount--;
      }
      touchQ[(touchHead + touchCount++) % (sizeof touchQ / sizeof touchQ[0])] = e;
    }
    touchNow.pressed = down;
    if (down) touchNow.x = p.x, touchNow.y = p.y;
    portEXIT_CRITICAL(&touchMux);
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

static void readTouch(lv_indev_t *, lv_indev_data_t *data) {
  portENTER_CRITICAL(&touchMux);
  TouchEv e = touchNow;
  if (touchCount) {  // a press or release LVGL hasn't seen yet: that first, then the next
    e = touchQ[touchHead];
    touchHead = (touchHead + 1) % (sizeof touchQ / sizeof touchQ[0]);
    touchCount--;
    data->continue_reading = touchCount > 0;
  }
  portEXIT_CRITICAL(&touchMux);
  data->state = e.pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
  data->point.x = e.x;
  data->point.y = e.y;
}

static uint32_t tick() { return millis(); }

static bool probe(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

// As in board.cpp: once the touch driver owns the I2C port, the expander is reached through LovyanGFX's
// I2C helper so the two never fight over the bus. Everything runs on the UI thread.
static bool i2cByte(uint8_t addr, uint8_t v) {
  if (i2cViaLgfx) {
    if (i2cMtx) xSemaphoreTake(i2cMtx, portMAX_DELAY);
    const bool ok = lgfx::i2c::transactionWrite(I2C_NUM_0, addr, &v, 1, 400000).has_value();
    if (i2cMtx) xSemaphoreGive(i2cMtx);
    return ok;
  }
  Wire.beginTransmission(addr);
  Wire.write(v);
  return Wire.endTransmission() == 0;
}

static bool setExio(uint8_t mask, bool high) {
  exio = high ? (exio | mask) : (exio & ~mask);
  return i2cByte(CH422G_OUT, exio);
}

// Resets the touch chip and the screen. Returns the GT911's address.
static uint8_t resetPanelAndTouch() {
  if (!i2cByte(CH422G_MODE, 0x01)) Serial.println("[board] no answer from the CH422G IO expander");
  // INT held low while the GT911 comes out of reset selects address 0x5D.
  pinMode(PIN_TP_INT, OUTPUT);
  digitalWrite(PIN_TP_INT, LOW);
  setExio(EXIO_TP_RST | EXIO_LCD_RST | EXIO_BL, false);  // backlight off until there is a picture
  delay(100);
  setExio(EXIO_TP_RST | EXIO_LCD_RST, true);
  delay(200);
  pinMode(PIN_TP_INT, INPUT);

  for (int tries = 0; tries < 5; tries++) {
    if (probe(0x5D)) return 0x5D;
    if (probe(0x14)) return 0x14;
    delay(40);
  }
  Serial.println("[board] touch: no GT911 answered at 0x5D or 0x14");
  return 0x5D;
}

bool begin() {
  Wire.begin(I2C_SDA, I2C_SCL, 400000);
  delay(50);
  const uint8_t tpAddr = resetPanelAndTouch();

  {
    auto cfg = touch.config();
    cfg.x_min = 0;
    cfg.x_max = W;
    cfg.y_min = 0;
    cfg.y_max = H;
    cfg.pin_int = -1;
    cfg.pin_rst = -1;
    cfg.bus_shared = false;
    cfg.offset_rotation = 0;
    cfg.i2c_port = I2C_NUM_0;
    cfg.pin_sda = I2C_SDA;
    cfg.pin_scl = I2C_SCL;
    cfg.freq = 400000;
    cfg.i2c_addr = tpAddr;
    touch.config(cfg);
  }
  Wire.end();
  if (!touch.init()) Serial.println("[board] GT911 touch init failed");
  i2cViaLgfx = true;

  esp_lcd_rgb_panel_config_t pc = {};
  pc.clk_src = LCD_CLK_SRC_DEFAULT;
  pc.timings.pclk_hz = 16000000;
  pc.timings.h_res = W;
  pc.timings.v_res = H;
  pc.timings.hsync_pulse_width = 4;
  pc.timings.hsync_back_porch = 8;
  pc.timings.hsync_front_porch = 8;
  pc.timings.vsync_pulse_width = 4;
  pc.timings.vsync_back_porch = 8;
  pc.timings.vsync_front_porch = 8;
  pc.timings.flags.pclk_active_neg = 1;
  pc.data_width = 16;
  pc.bits_per_pixel = 16;
  pc.num_fbs = 1;
  pc.bounce_buffer_size_px = W * 20;  // why: see board.cpp
  pc.dma_burst_size = 64;
  pc.hsync_gpio_num = GPIO_NUM_46;
  pc.vsync_gpio_num = GPIO_NUM_3;
  pc.de_gpio_num = GPIO_NUM_5;
  pc.pclk_gpio_num = GPIO_NUM_7;
  pc.disp_gpio_num = -1;
  //                  B3  B4  B5  B6  B7  G2 G3  G4  G5  G6  G7 R3 R4  R5  R6  R7
  const int pins[16] = {14, 38, 18, 17, 10, 39, 0, 45, 48, 47, 21, 1, 2, 42, 41, 40};
  for (int i = 0; i < 16; i++) pc.data_gpio_nums[i] = pins[i];
  pc.flags.fb_in_psram = 1;
  if (esp_lcd_new_rgb_panel(&pc, &panel) != ESP_OK) {
    Serial.println("[board] 20-line bounce buffers failed, retrying with 10");
    pc.bounce_buffer_size_px = W * 10;
    if (esp_lcd_new_rgb_panel(&pc, &panel) != ESP_OK) return false;
  }
  Serial.printf("[board] panel on core %d, pclk %u, bounce %u lines, internal free %u\n", xPortGetCoreID(),
                (unsigned)pc.timings.pclk_hz, (unsigned)(pc.bounce_buffer_size_px / W), (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
  esp_lcd_panel_reset(panel);
  esp_lcd_panel_init(panel);

  lv_init();
  lv_tick_set_cb(tick);
  void *fb = nullptr;
  esp_lcd_rgb_panel_get_frame_buffer(panel, 1, &fb);
  if (fb) memset(fb, 0, W * H * 2);
  static constexpr int LINES = 12;  // one strip buffer in internal RAM (see board.cpp)
  const size_t bufSize = W * LINES * 2;
  void *b1 = heap_caps_aligned_alloc(4, bufSize, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!b1) {
    Serial.println("[board] low internal RAM: draw buffer in PSRAM");
    b1 = heap_caps_aligned_alloc(4, bufSize, MALLOC_CAP_SPIRAM);
  }
  lv_display_t *d = lv_display_create(W, H);
  lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
  lv_display_set_flush_cb(d, flush);
  lv_display_set_buffers(d, b1, nullptr, bufSize, LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_indev_t *in = lv_indev_create();
  lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(in, readTouch);
  i2cMtx = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(touchTask, "touch", 3072, nullptr, 2, nullptr, 1);  // see board.cpp
  setExio(EXIO_BL, true);
  return true;
}

// The backlight is a switch behind the expander: on or off, no dimming.
void backlight(int pct) {
  const bool on = pct > 0;
  if (on != ((exio & EXIO_BL) != 0)) setExio(EXIO_BL, on);
}

void beep(int) {}  // no buzzer on this board
void loop() {}

bool touchHeld() {
  lgfx::touch_point_t p;
  return touchRead(p);
}

}  // namespace board

#endif  // MESHTOP_WAVESHARE7
