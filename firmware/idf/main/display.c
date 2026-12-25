#include "display.h"
#include "config.h"
#include "sdkconfig.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <string.h>

static const char *TAG = "oled";
static bool ok = false;
static bool isSh1106 = false;
static uint8_t shadow[1024];
static bool shadowOk = false;
static SemaphoreHandle_t busMux = NULL;     /* UI task + boot animation share the bus */
static uint8_t contrastNow = 0xCF;          /* value from the init sequence         */
static bool panelOn = true;
static uint32_t statFrames = 0, statPages = 0;

#ifdef CONFIG_SCCB_HARDWARE_I2C_DRIVER_NEW
#include "driver/i2c_master.h"
static i2c_master_bus_handle_t bus = NULL;
static i2c_master_dev_handle_t dev = NULL;

static bool bus_start(int sda, int scl, uint8_t *found_addr) {
  dev = NULL;                    /* never keep a handle from a deleted bus */
  i2c_master_bus_config_t bcfg;
  memset(&bcfg, 0, sizeof(bcfg));
  bcfg.i2c_port = I2C_NUM_0;
  bcfg.sda_io_num = (gpio_num_t)sda;
  bcfg.scl_io_num = (gpio_num_t)scl;
  bcfg.clk_source = I2C_CLK_SRC_DEFAULT;
  bcfg.glitch_ignore_cnt = 7;
  bcfg.flags.enable_internal_pullup = true;
  if (i2c_new_master_bus(&bcfg, &bus) != ESP_OK) return false;
  uint8_t addr = 0;
  if (i2c_master_probe(bus, 0x3C, 50) == ESP_OK) addr = 0x3C;
  else if (i2c_master_probe(bus, 0x3D, 50) == ESP_OK) addr = 0x3D;
  if (!addr) {
    i2c_del_master_bus(bus);      /* no panel: release the bus instead of leaking it */
    bus = NULL;
    return false;
  }
  i2c_device_config_t dcfg;
  memset(&dcfg, 0, sizeof(dcfg));
  dcfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  dcfg.device_address = addr;
  dcfg.scl_speed_hz = OLED_I2C_HZ;
  if (i2c_master_bus_add_device(bus, &dcfg, &dev) != ESP_OK) {
    dev = NULL;
    i2c_del_master_bus(bus);
    bus = NULL;
    return false;
  }
  *found_addr = addr;
  return true;
}

static bool i2c_write_bytes(const uint8_t *pkt, size_t len) {
  return dev && i2c_master_transmit(dev, pkt, len, 50) == ESP_OK;
}
#else
#include "driver/i2c.h"
static uint8_t oledAddr = 0;

static bool probe_addr(uint8_t addr) {
  i2c_cmd_handle_t c = i2c_cmd_link_create();
  i2c_master_start(c);
  i2c_master_write_byte(c, (uint8_t)((addr << 1) | I2C_MASTER_WRITE), true);
  i2c_master_stop(c);
  esp_err_t e = i2c_master_cmd_begin(I2C_NUM_0, c, pdMS_TO_TICKS(50));
  i2c_cmd_link_delete(c);
  return e == ESP_OK;
}

static bool bus_start(int sda, int scl, uint8_t *found_addr) {
  oledAddr = 0;
  i2c_config_t conf;
  memset(&conf, 0, sizeof(conf));
  conf.mode = I2C_MODE_MASTER;
  conf.sda_io_num = sda;
  conf.scl_io_num = scl;
  conf.sda_pullup_en = GPIO_PULLUP_ENABLE;
  conf.scl_pullup_en = GPIO_PULLUP_ENABLE;
  conf.master.clk_speed = OLED_I2C_HZ;
  if (i2c_param_config(I2C_NUM_0, &conf) != ESP_OK) return false;
  if (i2c_driver_install(I2C_NUM_0, conf.mode, 0, 0, 0) != ESP_OK) return false;
  uint8_t addr = 0;
  if (probe_addr(0x3C)) addr = 0x3C;
  else if (probe_addr(0x3D)) addr = 0x3D;
  if (!addr) { i2c_driver_delete(I2C_NUM_0); return false; }
  oledAddr = addr;
  *found_addr = addr;
  return true;
}

static bool i2c_write_bytes(const uint8_t *pkt, size_t len) {
  return oledAddr && i2c_master_write_to_device(I2C_NUM_0, oledAddr, pkt, len, pdMS_TO_TICKS(50)) == ESP_OK;
}
#endif

static bool cmd(uint8_t c) {
  uint8_t pkt[2] = {0x00, c};
  return i2c_write_bytes(pkt, sizeof(pkt));
}

/* One control transaction instead of three: page address + column address.
   Halves the I2C overhead per dirty page and removes the visible page tearing
   that happened when a data burst slipped between two separate commands. */
static bool page_window(int page) {
  uint8_t pkt[4];
  pkt[0] = 0x00;
  pkt[1] = (uint8_t)(0xB0 | (page & 0x07));
  pkt[2] = isSh1106 ? 0x02 : 0x00;
  pkt[3] = 0x10;
  return i2c_write_bytes(pkt, sizeof(pkt));
}

bool display_init(int sda, int scl, bool sh1106) {
  isSh1106 = sh1106;
  ok = false;   /* a failed re-init must not leave the old "ready" state behind */
  if (sda < 0 || scl < 0 || !config_pin_valid(sda) || !config_pin_valid(scl) || sda == scl) {
    ESP_LOGW(TAG, "invalid OLED pins (SDA=%d SCL=%d)", sda, scl);
    return false;
  }
  if (!busMux) busMux = xSemaphoreCreateMutex();
  if (!busMux) { ESP_LOGE(TAG, "fara mutex I2C: OLED dezactivat"); return false; }
  uint8_t addr = 0;
  if (!bus_start(sda, scl, &addr)) {
    ESP_LOGW(TAG, "OLED nu raspunde la 0x3C/0x3D (SDA=%d SCL=%d)", sda, scl);
    return false;
  }
  const uint8_t initSeq[] = {
    0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40,
    0x8D, 0x14, 0x20, 0x02, 0xA1, 0xC8, 0xDA, 0x12,
    0x81, 0xCF, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0xAF
  };
  if (busMux) xSemaphoreTake(busMux, portMAX_DELAY);
  bool seqOk = true;
  for (size_t i = 0; i < sizeof(initSeq); i++) {
    if (!cmd(initSeq[i])) { seqOk = false; break; }
  }
  if (busMux) xSemaphoreGive(busMux);
  if (!seqOk) {
    /* A dead I2C bus during the init sequence must not leave ok = true or leak
       the bus handles, so the next init attempt can start cleanly. */
#ifdef CONFIG_SCCB_HARDWARE_I2C_DRIVER_NEW
    if (dev) { i2c_master_bus_rm_device(dev); dev = NULL; }
    if (bus) { i2c_del_master_bus(bus); bus = NULL; }
#else
    if (oledAddr) { i2c_driver_delete(I2C_NUM_0); oledAddr = 0; }
#endif
    ESP_LOGW(TAG, "secventa de init OLED a esuat (I2C)");
    return false;
  }
  ok = true;
  shadowOk = false;
  contrastNow = 0xCF;
  panelOn = true;
  ESP_LOGI(TAG, "OLED gasit la 0x%02X (%s)", addr, sh1106 ? "SH1106" : "SSD1306");
  return true;
}

bool display_ok(void) { return ok; }

void display_flush(const uint8_t *fb, bool force) {
  if (!ok || !fb) return;
  if (busMux && xSemaphoreTake(busMux, pdMS_TO_TICKS(200)) != pdTRUE) return;

  uint8_t pkt[129];
  pkt[0] = 0x40;
  int sent = 0;
  bool allOk = true;
  for (int p = 0; p < 8; p++) {
    const uint8_t *row = fb + p * 128;
    if (!force && shadowOk && memcmp(row, shadow + p * 128, 128) == 0) continue;
    memcpy(pkt + 1, row, 128);
    if (page_window(p) && i2c_write_bytes(pkt, sizeof(pkt))) {
      memcpy(shadow + p * 128, row, 128);
      sent++;
    } else {
      allOk = false;   /* keep the page dirty so the next flush retries it */
    }
  }
  shadowOk = allOk;
  statFrames++;
  statPages += (uint32_t)sent;
  if (busMux) xSemaphoreGive(busMux);
}

void display_set_contrast(uint8_t value) {
  if (!ok || value == contrastNow) return;
  if (busMux && xSemaphoreTake(busMux, pdMS_TO_TICKS(50)) != pdTRUE) return;
  uint8_t pkt[3] = {0x00, 0x81, value};
  if (i2c_write_bytes(pkt, sizeof(pkt))) contrastNow = value;
  if (busMux) xSemaphoreGive(busMux);
}

uint8_t display_contrast(void) { return contrastNow; }

void display_power(bool on) {
  if (!ok || on == panelOn) return;
  if (busMux && xSemaphoreTake(busMux, pdMS_TO_TICKS(50)) != pdTRUE) return;
  if (!cmd(on ? 0xAF : 0xAE)) { if (busMux) xSemaphoreGive(busMux); return; }
  panelOn = on;
  if (!on) shadowOk = false;      /* the panel lost its RAM: force a full redraw */
  if (busMux) xSemaphoreGive(busMux);
}

void display_stats(uint32_t *frames, uint32_t *pages) {
  if (frames) *frames = statFrames;
  if (pages)  *pages  = statPages;
}
