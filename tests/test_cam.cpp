// Host tests for cam.c capture path: the sensor wake-up must not be undone by
// the presence task (the "Poza a esuat" bug) and frames must be validated.
#include "cam.h"
#include "esp_camera.h"
#include "img_converters.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

// ---- fake camera sensor / driver ----
static sensor_t g_sensor;
static int g_framesize = -1, g_quality = -1, g_vflip = -1, g_hmirror = -1;
static int g_powerdown = -1;                 // last value written to 0x3008
static int g_wakes = 0;                      // times the sensor was powered back on
static int g_fb_get_calls = 0, g_fail_next_fb = 0, g_fb_returns = 0;
static uint8_t g_jpeg[] = {0xff, 0xd8, 0x11, 0x22, 0xff, 0xd9};
static camera_fb_t g_fb;
static pixformat_t g_fmt = PIXFORMAT_JPEG;

static int s_set_reg(sensor_t *, int reg, int, int val) {
  if (reg == 0x3008) {
    g_powerdown = (val & 0x40) ? 1 : 0;
    if (!g_powerdown) g_wakes++;
  }
  return 0;
}
static int s_set_framesize(sensor_t *, framesize_t f) { g_framesize = (int)f; return 0; }
static int s_set_quality(sensor_t *, int q) { g_quality = q; return 0; }
static int s_set_vflip(sensor_t *, int v) { g_vflip = v; return 0; }
static int s_set_hmirror(sensor_t *, int v) { g_hmirror = v; return 0; }
static int s_set_int(sensor_t *, int) { return 0; }
static int s_set_gainceiling(sensor_t *, gainceiling_t) { return 0; }

esp_err_t esp_camera_init(const camera_config_t *cfg) {
  return (cfg && cfg->pixel_format == PIXFORMAT_JPEG) ? ESP_OK : ESP_FAIL;
}
esp_err_t esp_camera_deinit(void) { return ESP_OK; }
sensor_t *esp_camera_sensor_get(void) { return &g_sensor; }
camera_fb_t *esp_camera_fb_get(void) {
  g_fb_get_calls++;
  if (g_fail_next_fb > 0) { g_fail_next_fb--; return nullptr; }
  g_fb.buf = g_jpeg; g_fb.len = sizeof(g_jpeg); g_fb.format = g_fmt;
  return &g_fb;
}
void esp_camera_fb_return(camera_fb_t *) { g_fb_returns++; }
bool fmt2rgb888(const uint8_t *, size_t, pixformat_t, uint8_t *) { return true; }

// ---- thermal/behavior/overlay stubs (neutral: always cool and allowed) ----
extern "C" {
bool  g_hot = false;
bool thermal_cam_allowed(const char **reason) { if (reason) *reason = "ok"; return !g_hot; }
bool thermal_cam_mark_active(void) { return !g_hot; }
void thermal_cam_mark_standby(void) {}
void thermal_cam_set_continuous(bool) {}
void thermal_cam_set_user_stream(bool) {}
float thermal_soc_celsius(void) { return 40.0f; }
int  thermal_state(void) { return 0; }
void overlay_push(int, unsigned, const char *, unsigned char) {}
int  behavior_trigger_attention(float, float) { return 0; }
}

static void init_sensor(uint16_t pid) {
  memset(&g_sensor, 0, sizeof(g_sensor));
  g_sensor.id.PID = pid;
  g_sensor.set_reg = s_set_reg;
  g_sensor.set_framesize = s_set_framesize;
  g_sensor.set_quality = s_set_quality;
  g_sensor.set_vflip = s_set_vflip;
  g_sensor.set_hmirror = s_set_hmirror;
  g_sensor.set_whitebal = s_set_int;
  g_sensor.set_awb_gain = s_set_int;
  g_sensor.set_wb_mode = s_set_int;
  g_sensor.set_exposure_ctrl = s_set_int;
  g_sensor.set_aec2 = s_set_int;
  g_sensor.set_ae_level = s_set_int;
  g_sensor.set_gain_ctrl = s_set_int;
  g_sensor.set_gainceiling = s_set_gainceiling;
  g_sensor.set_bpc = s_set_int;
  g_sensor.set_wpc = s_set_int;
  g_sensor.set_raw_gma = s_set_int;
  g_sensor.set_lenc = s_set_int;
  g_sensor.set_dcw = s_set_int;
  g_sensor.set_special_effect = s_set_int;
  g_sensor.set_brightness = s_set_int;
  g_sensor.set_contrast = s_set_int;
  g_sensor.set_saturation = s_set_int;
}

int main() {
  // ---- pin list validation (a bad NVS value must not configure the camera) ----
  CHECK(!deskbot_cam_init("1,2,3"));
  CHECK(!deskbot_cam_init("1,2,3,4,5,6,7,8,9,10,11,12,13,99"));
  CHECK(!deskbot_cam_init("1,2,3,4,5,6,7,8,9,10,11,12,13,13"));
  CHECK(!deskbot_cam_init("0,2,3,4,5,6,7,8,9,10,11,12,13,14"));   /* BOOT strap */
  CHECK(!deskbot_cam_init("1,2,3,4,5,6,7,8,9,10,11,12,13,27"));   /* flash/PSRAM */
  CHECK(!deskbot_cam_init("1,2,3,4,5,6,7,8,9,10,11,12,13,43"));   /* UART0 */
  CHECK(!cam_ok());

  // ---- OV2640 (no 0x3008 power-down register) ----
  init_sensor(0x2642);
  const char *pins = "4,-1,-1,5,6,7,8,9,10,11,12,13,16,15";
  CHECK(!deskbot_cam_init("4,-1,-1,5,6,7,8,9,10,11,12,13,16,15,14"));  /* 15th pin */
  CHECK(!deskbot_cam_init("4,-1,-1,5,6,7,8,9,10,11,12,13,16,15x"));
  CHECK(!deskbot_cam_init("4,-1,-1,5,6,7,8,9,10,11,12,13,16,4294967297"));
  CHECK(!deskbot_cam_init("4,-1,-1,5,6,7,8,9,10,11,12,13,16,15,"));
  CHECK(deskbot_cam_init(pins));
  CHECK(cam_ok());

  // standby must NOT claim the sensor is asleep: it cannot be woken via 0x3008
  cam_sensor_standby();
  CHECK(!cam_presence().sleeping);
  CHECK(g_powerdown != 1);

  // capture works right away (this is the regression: it used to fail here)
  uint8_t *jpg = nullptr;
  size_t len = 0;
  g_fail_next_fb = 2;                    // first two grabs fail: retry logic
  CHECK(cam_photo(&jpg, &len));
  CHECK(jpg && len == sizeof(g_jpeg));
  CHECK(jpg && memcmp(jpg, g_jpeg, len) == 0);
  free(jpg);
  CHECK(g_framesize == (int)FRAMESIZE_QQVGA);    // left in preview mode

  // ---- argument and error paths ----
  CHECK(!cam_photo(nullptr, &len));
  CHECK(!cam_photo(&jpg, nullptr));
  g_fail_next_fb = 100;
  jpg = (uint8_t *)0x1;
  len = 42;
  CHECK(!cam_photo(&jpg, &len));
  CHECK(jpg == nullptr && len == 0);
  g_fail_next_fb = 0;

  // a non-JPEG frame must be rejected instead of shipped as a photo
  g_fmt = PIXFORMAT_RGB565;
  CHECK(!cam_photo(&jpg, &len));
  g_fmt = PIXFORMAT_JPEG;

  // overheating blocks the capture
  g_hot = true;
  CHECK(!cam_photo(&jpg, &len));
  g_hot = false;

  // ---- OV5640 (has 0x3008 bit 6): standby sets it, capture wakes the sensor ----
  init_sensor(0x5640);
  cam_sensor_standby();
  CHECK(cam_presence().sleeping);
  CHECK(g_powerdown == 1);
  int wakes_before = g_wakes;
  CHECK(cam_photo(&jpg, &len));
  CHECK(jpg && len == sizeof(g_jpeg));
  free(jpg);
  CHECK(g_wakes > wakes_before);            // woken up by the capture path
  CHECK(cam_presence().sleeping);           // and parked again afterwards

  // ---- warm-up schedule: only the frames that are really stale get dropped ----
  // An already-streaming sensor costs one stale frame; a freshly woken one needs
  // three (the 650 ms blind sleep is gone, so the cost is proportional).
  {
    init_sensor(0x2640);                   // no power-down register: never "asleep"
    cam_presence();                        // refresh the cached flags
    g_fb_get_calls = g_fb_returns = 0;
    CHECK(cam_photo(&jpg, &len));
    free(jpg);
    CHECK(g_fb_get_calls == 2);            // 1 stale + 1 delivered
    CHECK(g_fb_returns == g_fb_get_calls); // every frame handed back (no leak)

    init_sensor(0x5640);                   // OV5640: parked after standby
    cam_sensor_standby();
    g_fb_get_calls = g_fb_returns = 0;
    CHECK(cam_photo(&jpg, &len));
    free(jpg);
    CHECK(g_fb_get_calls == 4);            // 3 stale + 1 delivered
    CHECK(g_fb_returns == g_fb_get_calls);
  }

  // cam_set_mode always publishes the logical mode immediately
  cam_set_mode(2);
  CHECK(cam_get_mode() == 2);
  cam_set_mode(1);
  CHECK(cam_get_mode() == 1 && cam_presence().mode == 1);
  cam_set_mode(0);
  CHECK(cam_get_mode() == 0 && cam_presence().mode == 0);

  printf(fails ? "test_cam: %d FAILURES\n" : "test_cam: ALL OK\n", fails);
  return fails ? 1 : 0;
}
