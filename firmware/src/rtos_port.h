// FreeRTOS로 구현한 코어 인터페이스
#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include "ports.h"

namespace bridge {

class RtosClock : public IClock {
 public:
  uint32_t nowMs() override { return millis(); }
  void sleepMs(uint32_t ms) override { vTaskDelay(pdMS_TO_TICKS(ms ? ms : 1)); }
};

class RtosLock : public ILock {
 public:
  bool begin() {
    m_ = xSemaphoreCreateMutex();
    return m_ != nullptr;
  }
  void lock() override { xSemaphoreTake(m_, portMAX_DELAY); }
  void unlock() override { xSemaphoreGive(m_); }

 private:
  SemaphoreHandle_t m_ = nullptr;
};

// PlayerTask 깨우기. 어느 태스크에서 notify해도 됨(ISR 제외)
class TaskSignal : public ISignal {
 public:
  void bind(TaskHandle_t t) { task_ = t; }
  void notify() override {
    TaskHandle_t t = task_;
    if (t) xTaskNotifyGive(t);
  }
  void wait(uint32_t ms) { ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(ms)); }

 private:
  volatile TaskHandle_t task_ = nullptr;
};

}  // namespace bridge
