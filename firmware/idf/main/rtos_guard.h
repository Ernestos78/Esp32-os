// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

class MutexGuard {
 public:
  explicit MutexGuard(SemaphoreHandle_t mux, TickType_t wait = portMAX_DELAY) : mux_(mux) {
    if (mux_) locked_ = xSemaphoreTake(mux_, wait) == pdTRUE;
  }
  ~MutexGuard() {
    if (locked_) xSemaphoreGive(mux_);
  }
  bool locked() const { return locked_; }
  MutexGuard(const MutexGuard &) = delete;
  MutexGuard &operator=(const MutexGuard &) = delete;

 private:
  SemaphoreHandle_t mux_;
  bool locked_ = false;
};
