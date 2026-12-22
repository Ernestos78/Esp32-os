#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#define ESP_WN_PREFIX "wn"
typedef void *model_iface_data_t;
typedef enum { WAKENET_NO_DETECT = 0, WAKENET_DETECTED } wakenet_state_t;
typedef enum { DET_MODE_90 = 0, DET_MODE_95, DET_MODE_2CH_90 } det_mode_t;
typedef struct {
  const char *name;
  model_iface_data_t (*create)(const char *model_name, det_mode_t det_mode);
  int (*destroy)(model_iface_data_t);
  int (*get_samp_rate)(model_iface_data_t);
  int (*get_samp_chunksize)(model_iface_data_t);
  int (*set_det_threshold)(model_iface_data_t, float);
  wakenet_state_t (*detect)(model_iface_data_t, int16_t *buf);
  int (*get_word_num)(model_iface_data_t);
} esp_wn_iface_t;
const esp_wn_iface_t *esp_wn_handle_from_name(const char *name);
#ifdef __cplusplus
}
#endif
