#pragma once
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { const char *key; const char *value; } mdns_txt_item_t;
esp_err_t mdns_init(void);
void mdns_free(void);
esp_err_t mdns_hostname_set(const char *hostname);
esp_err_t mdns_instance_name_set(const char *name);
esp_err_t mdns_service_add(const char *instance, const char *service, const char *proto, uint16_t port, mdns_txt_item_t *txt, size_t num);
esp_err_t mdns_service_txt_set(const char *service, const char *proto, mdns_txt_item_t *txt, uint8_t num);
#ifdef __cplusplus
}
#endif
