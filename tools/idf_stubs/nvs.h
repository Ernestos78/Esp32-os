#pragma once
#include "nvs_flash.h"
#include <stddef.h>
esp_err_t nvs_get_str(nvs_handle_t, const char*, char*, size_t*);
