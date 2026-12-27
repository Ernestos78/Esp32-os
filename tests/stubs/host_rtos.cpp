// Host implementations of the small FreeRTOS/timer/heap surface used by the
// firmware modules under test. Not a mock of the logic: only the RTOS API.
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include "esp_err.h"
#include "esp_heap_caps.h"
#include <chrono>
#include <cstdlib>
#include <mutex>
#include <thread>

namespace {
struct HostMutex { std::timed_mutex m; };
constexpr int kMaxDelayMs = 2;   // keep host tests fast; the firmware time source is esp_timer
}

SemaphoreHandle_t xSemaphoreCreateMutex() { return (SemaphoreHandle_t) new HostMutex(); }
SemaphoreHandle_t xSemaphoreCreateBinary() { return (SemaphoreHandle_t) new HostMutex(); }
BaseType_t xSemaphoreTake(SemaphoreHandle_t h, TickType_t) {
  if (!h) return pdFALSE;
  ((HostMutex *)h)->m.lock();
  return pdTRUE;
}
BaseType_t xSemaphoreGive(SemaphoreHandle_t h) {
  if (!h) return pdFALSE;
  ((HostMutex *)h)->m.unlock();
  return pdTRUE;
}

int64_t esp_timer_get_time() {
  using namespace std::chrono;
  return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}

void vTaskDelay(TickType_t ms) {
  int d = (int)ms;
  if (d > kMaxDelayMs) d = kMaxDelayMs;
  if (d > 0) std::this_thread::sleep_for(std::chrono::milliseconds(d));
  else std::this_thread::yield();
}
void vTaskDelete(TaskHandle_t) {}
void host_task_enter_critical(portMUX_TYPE *) {}
void host_task_exit_critical(portMUX_TYPE *) {}
BaseType_t xTaskCreate(TaskFunction_t fn, const char *, uint32_t, void *arg, UBaseType_t, TaskHandle_t *) {
  std::thread([fn, arg] { fn(arg); }).detach();
  return pdPASS;
}
BaseType_t xTaskCreatePinnedToCore(TaskFunction_t fn, const char *, uint32_t, void *arg, UBaseType_t,
                                   TaskHandle_t *, int) {
  return xTaskCreate(fn, "", 0, arg, 0, nullptr);
}

const char *esp_err_to_name(esp_err_t e) {
  switch (e) {
    case ESP_OK: return "ESP_OK";
    case ESP_FAIL: return "ESP_FAIL";
    case ESP_ERR_INVALID_ARG: return "ESP_ERR_INVALID_ARG";
    case ESP_ERR_INVALID_STATE: return "ESP_ERR_INVALID_STATE";
    case ESP_ERR_NVS_NOT_FOUND: return "ESP_ERR_NVS_NOT_FOUND";
    case ESP_ERR_NVS_INVALID_LENGTH: return "ESP_ERR_NVS_INVALID_LENGTH";
    default: return "ESP_ERR";
  }
}

/* Test hook: pretend PSRAM is exhausted so the DRAM fallback path is covered. */
int host_fail_spiram = 0;
int host_fail_dram = 0;
void *heap_caps_malloc(size_t size, uint32_t caps) {
  if (host_fail_dram) return nullptr;
  if (host_fail_spiram && (caps & MALLOC_CAP_SPIRAM)) return nullptr;
  return malloc(size);
}
void *heap_caps_aligned_alloc(size_t align, size_t size, uint32_t) {
  void *p = nullptr;
  if (posix_memalign(&p, align, size) != 0) return nullptr;
  return p;
}
void heap_caps_free(void *p) { free(p); }
void *heap_caps_realloc(void *p, size_t size, uint32_t) { return realloc(p, size); }
void *heap_caps_calloc(size_t n, size_t size, uint32_t) { return calloc(n, size); }
size_t heap_caps_get_free_size(uint32_t) { return 300000; }
size_t heap_caps_get_total_size(uint32_t) { return 512000; }
size_t heap_caps_get_largest_free_block(uint32_t) { return 200000; }
size_t heap_caps_get_minimum_free_size(uint32_t) { return 100000; }

#include "esp_random.h"
uint32_t esp_random(void) { return (uint32_t)rand(); }
