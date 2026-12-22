#pragma once
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"
typedef struct { int type; int subtype; uint32_t address; uint32_t size; char label[17]; int encrypted; int readonly; } esp_partition_t;
