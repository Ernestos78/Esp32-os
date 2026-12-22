#pragma once
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"
#include "esp_netif.h"
#define ESP_EVENT_ANY_ID (-1)
#define ESP_EVENT_ANY_BASE NULL
#ifdef __cplusplus
extern "C" {
#endif
typedef const char *esp_event_base_t;
typedef void (*esp_event_handler_t)(void *arg, esp_event_base_t base, int32_t id, void *data);
typedef void *esp_event_handler_instance_t;
extern const char *WIFI_EVENT;
extern const char *IP_EVENT;
#define WIFI_EVENT_STA_START 0
#define WIFI_EVENT_STA_CONNECTED 1
#define WIFI_EVENT_STA_DISCONNECTED 2
#define WIFI_EVENT_SCAN_DONE 3
#define IP_EVENT_STA_GOT_IP 0
typedef struct { uint32_t ip; } esp_ip4_addr_stub_t;
typedef struct { esp_netif_ip_info_t ip_info; } ip_event_got_ip_t;
typedef struct { uint8_t if_index; } ip_event_dummy_t;
esp_err_t esp_event_loop_create_default(void);
esp_err_t esp_event_loop_delete_default(void);
esp_err_t esp_event_handler_register(esp_event_base_t, int32_t, esp_event_handler_t, void *);
esp_err_t esp_event_handler_unregister(esp_event_base_t, int32_t, esp_event_handler_t);
#ifdef __cplusplus
}
#endif
