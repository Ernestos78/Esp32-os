#pragma once
#include <stdarg.h>
#include <stdio.h>
static inline void host_log(const char *lvl, const char *tag, const char *fmt, ...) {
  va_list ap;
  fprintf(stdout, "[%s] %s: ", lvl, tag ? tag : "?");
  va_start(ap, fmt); vfprintf(stdout, fmt, ap); va_end(ap);
  fputc('\n', stdout);
}
#define ESP_LOGI(t, ...) host_log("I", t, __VA_ARGS__)
#define ESP_LOGW(t, ...) host_log("W", t, __VA_ARGS__)
#define ESP_LOGE(t, ...) host_log("E", t, __VA_ARGS__)
#define ESP_LOGD(t, ...) ((void)0)
