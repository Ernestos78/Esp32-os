#include "audio.h"
#include "audiodsp.h"
#include "config.h"
#include "driver/i2s_std.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdlib.h>
#include <string.h>

#if DESKBOT_WAKEWORD
#include "esp_wn_iface.h"
#include "esp_wn_models.h"
#include "model_path.h"
#endif

static const char *TAG = "audio";
static i2s_chan_handle_t rx = NULL;
static int32_t rawBuf[512];
static volatile float gLastLvl = 0;
static int32_t dcState = 0;          /* one-pole DC blocker state (audiodsp.h)  */
static float agcGain = 1.0f;         /* 1x..4x, fast attack / slow release      */
static float peakEnv = 1.0f;

#if DESKBOT_WAKEWORD
static srmodel_list_t *srModels = NULL;
static const esp_wn_iface_t *wn = NULL;
static model_iface_data_t *wnData = NULL;
static int wnChunk = 0;
#endif

bool audio_init(int sck, int ws, int sd) {
  if (rx) return true;                       /* idempotent: keep the working channel */
  if (sck < 0 || ws < 0 || sd < 0 || !config_pin_valid(sck) ||
      !config_pin_valid(ws) || !config_pin_valid(sd) ||
      sck == ws || sck == sd || ws == sd) {
    ESP_LOGW(TAG, "invalid I2S pins (SCK=%d WS=%d SD=%d)", sck, ws, sd);
    return false;
  }
  i2s_chan_config_t ccfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  ccfg.dma_desc_num = 8;
  ccfg.dma_frame_num = 512;
  if (i2s_new_channel(&ccfg, NULL, &rx) != ESP_OK) { rx = NULL; return false; }

  i2s_std_config_t scfg;
  memset(&scfg, 0, sizeof(scfg));
  i2s_std_clk_config_t clk_def = I2S_STD_CLK_DEFAULT_CONFIG(RATE);
  i2s_std_slot_config_t slot_def = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO);
  slot_def.slot_mask = I2S_STD_SLOT_LEFT;
  scfg.clk_cfg = clk_def;
  scfg.slot_cfg = slot_def;
  scfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  scfg.gpio_cfg.bclk = (gpio_num_t)sck;
  scfg.gpio_cfg.ws = (gpio_num_t)ws;
  scfg.gpio_cfg.dout = I2S_GPIO_UNUSED;
  scfg.gpio_cfg.din = (gpio_num_t)sd;
  if (i2s_channel_init_std_mode(rx, &scfg) != ESP_OK) {
    i2s_del_channel(rx); rx = NULL; return false;
  }
  if (i2s_channel_enable(rx) != ESP_OK) {
    i2s_del_channel(rx); rx = NULL; return false;
  }
  ESP_LOGI(TAG, "I2S mic OK (SCK=%d WS=%d SD=%d)", sck, ws, sd);
  return true;
}

float audio_read(int16_t *out, int n) {
  if (!rx || !out || n <= 0) { vTaskDelay(pdMS_TO_TICKS(10)); return -1.0f; }
  int done = 0;
  int idleTries = 0;
  int64_t sum = 0;
  while (done < n) {
    int want = n - done;
    if (want > 512) want = 512;
    size_t got = 0;
    esp_err_t e = i2s_channel_read(rx, rawBuf, (size_t)want * 4, &got, pdMS_TO_TICKS(100));
    if (e != ESP_OK || got == 0) {
      /* One empty window under Wi-Fi/TLS load must not cut off the utterance. */
      if (++idleTries < 5) { vTaskDelay(pdMS_TO_TICKS(5)); continue; }
      return -1.0f;
    }
    idleTries = 0;
    int cnt = (int)(got / 4);
    if (cnt > want) cnt = want;           /* never run past the caller's buffer */
    if (cnt <= 0) return -1.0f;           /* partial sample: never spin forever */

    /* Block DC first so mic offset never pins peakEnv/agcGain at 1.0x. */
    int32_t peak = 0;
    for (int i = 0; i < cnt; i++) {
      int32_t v = ads_dc_block(rawBuf[i] >> 14, &dcState);
      rawBuf[i] = v;
      int32_t p = v < 0 ? -v : v;
      if (p > peak) peak = p;
    }
    peakEnv = ads_ema(peakEnv, (float)peak, peak > peakEnv ? 0.55f : 0.03f);
    agcGain = ads_agc_gain(agcGain, peakEnv, 9000.0f, 0.25f, 0.02f, 4.0f);

    for (int i = 0; i < cnt; i++) {
      int32_t v = (int32_t)((float)rawBuf[i] * agcGain);
      v = ads_soft_clip(v, 30000);        /* smooth knee instead of a hard clamp */
      out[done + i] = (int16_t)v;
      sum += abs((int)v);
    }
    done += cnt;
  }
  float lvl = (float)sum / n;
  gLastLvl = lvl;
  return lvl;
}

void audio_reset(void) {
  dcState = 0;
  agcGain = 1.0f;
  peakEnv = 1.0f;
  gLastLvl = 0.0f;
  if (!rx) return;
  size_t got = 0;
  /* drain the DMA ring: read with a zero timeout until it reports empty */
  for (int i = 0; i < 16; i++) {
    if (i2s_channel_read(rx, rawBuf, sizeof(rawBuf), &got, 0) != ESP_OK || got == 0) break;
  }
}

float audio_gain(void) { return agcGain; }

bool wake_init(void) {
#if !DESKBOT_WAKEWORD
  return false;
#else
  srModels = esp_srmodel_init("model");
  if (!srModels) {
    ESP_LOGW(TAG, "Partitia 'model' lipseste -> wake word dezactivat");
    return false;
  }
  /* Every failure past this point must free srModels, or the model partition
     handle leaks on each failed re-init. */
  char *name = esp_srmodel_filter(srModels, ESP_WN_PREFIX, "hiesp");
  if (!name) name = esp_srmodel_filter(srModels, ESP_WN_PREFIX, NULL);
  if (!name) {
    ESP_LOGW(TAG, "Niciun model WakeNet in partitie");
    esp_srmodel_deinit(srModels); srModels = NULL;
    return false;
  }
  wn = esp_wn_handle_from_name(name);
  if (!wn) { esp_srmodel_deinit(srModels); srModels = NULL; return false; }
  wnData = wn->create(name, DET_MODE_95);
  if (!wnData) {
    ESP_LOGW(TAG, "WakeNet create(%s) a esuat", name);
    esp_srmodel_deinit(srModels); srModels = NULL;
    return false;
  }
  wnChunk = wn->get_samp_chunksize(wnData);
  if (wnChunk <= 0 || wnChunk > 4096) {
    ESP_LOGW(TAG, "WakeNet chunk invalid (%d)", wnChunk);
    if (wn->destroy) wn->destroy(wnData);
    wnData = NULL;
    wn = NULL;
    wnChunk = 0;
    esp_srmodel_deinit(srModels); srModels = NULL;
    return false;
  }
  ESP_LOGI(TAG, "WakeNet gata: %s (chunk=%d samples)", name, wnChunk);
  return true;
#endif
}

int wake_chunk(void) {
#if DESKBOT_WAKEWORD
  return wnChunk > 0 ? wnChunk : 512;
#else
  return 512;
#endif
}

bool wake_detect(int16_t *chunk) {
  if (!chunk) return false;
#if DESKBOT_WAKEWORD
  if (!wn || !wnData) return false;
  wakenet_state_t st = wn->detect(wnData, chunk);
  if (st == WAKENET_DETECTED) {
    return true;
  }
#else
  (void)chunk;
#endif
  return false;
}

float audio_last_level(void) { return gLastLvl; }

int audio_record(int16_t *pcm, int maxSamples, int waitMs, float *noise) {
  const int BLK = 320;
  if (!pcm || !noise || maxSamples < BLK * 2) return 0;
  /* Stack, not static: the recording loop must stay re-entrant if it is ever
     driven from more than one task. micTask's stack (12 KB) has room. */
  int16_t prev[320], cur[320];
  memset(prev, 0, sizeof(prev));
  int64_t t0 = esp_timer_get_time() / 1000;
  bool triggered = (waitMs <= 0);
  int n = 0;

  if (!triggered) {
    while ((esp_timer_get_time() / 1000) - t0 < waitMs) {
      float lvl = audio_read(cur, BLK);
      if (lvl < 0) return 0;
      gLastLvl = lvl;
      if (ads_is_speech(lvl, *noise, 2.8f, 220.0f)) {
        triggered = true;
        memcpy(pcm, prev, sizeof(prev));
        memcpy(pcm + BLK, cur, sizeof(cur));
        n = 2 * BLK;
        break;
      }
      *noise += (lvl - *noise) * 0.02f;
      memcpy(prev, cur, sizeof(cur));
      vTaskDelay(1);
    }
  }
  if (!triggered) return 0;

  int64_t silentSince = esp_timer_get_time() / 1000;
  while (n + BLK <= maxSamples) {
    float lvl = audio_read(pcm + n, BLK);
    if (lvl < 0) break;
    gLastLvl = lvl;
    n += BLK;
    int64_t now = esp_timer_get_time() / 1000;
    if (ads_is_speech(lvl, *noise, 2.3f, 200.0f)) silentSince = now;
    if (now - silentSince > 1500 && n > RATE / 2) break;   // stops after 1.5 s of silence (was 0.7 s)
    if (((n / BLK) & 3) == 0) vTaskDelay(1);
  }

  /* click-free edges: a 25 ms fade at both ends removes the DC step that the
     encoder/STT would otherwise hear as a pop at the start of every utterance */
  const int fi = RATE / 40;
  if (n > fi * 2) {
    for (int i = 0; i < fi; i++) {
      float g = (float)i / (float)fi;
      pcm[i]             = (int16_t)((float)pcm[i] * g);
      pcm[n - 1 - i]     = (int16_t)((float)pcm[n - 1 - i] * g);
    }
  }
  return n;
}
