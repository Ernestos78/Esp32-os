#pragma once
#include "esp_wn_iface.h"
#ifdef __cplusplus
extern "C" {
#endif
const esp_wn_iface_t *esp_wn_model_handle_from_name(const char *name);
#ifdef __cplusplus
}
#endif
