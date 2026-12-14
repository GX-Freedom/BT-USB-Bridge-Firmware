// ard = arduino-esp32 3.3.12 cores/esp32/...
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"  // ard: esp32-hal.h:34-37 (FreeRTOS, task, queue, semphr)
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "esp_event_base.h"

unsigned long millis();          // ard: esp32-hal.h:168
void delay(uint32_t);            // ard: esp32-hal.h:169
#define LOW 0x0                  // ard: esp32-hal-gpio.h:42
#define INPUT_PULLUP 0x05        // ard: esp32-hal-gpio.h:51
extern "C" void pinMode(uint8_t pin, uint8_t mode);  // ard: esp32-hal-gpio.h (pinMode)
extern "C" int digitalRead(uint8_t pin);             // ard: esp32-hal-gpio.h (digitalRead)
typedef enum {  // ard: esp32-hal-rgb-led.h:18-25
  LED_COLOR_ORDER_RGB,
  LED_COLOR_ORDER_BGR,
  LED_COLOR_ORDER_BRG,
  LED_COLOR_ORDER_RBG,
  LED_COLOR_ORDER_GBR,
  LED_COLOR_ORDER_GRB
} rgb_led_color_order_t;
extern "C" void rgbLedWriteOrdered(uint8_t pin, rgb_led_color_order_t order, uint8_t red_val, uint8_t green_val,
                                   uint8_t blue_val);  // ard: esp32-hal-rgb-led.h:27
extern "C" void rgbLedWrite(uint8_t pin, uint8_t red_val, uint8_t green_val, uint8_t blue_val);  // ard: esp32-hal-rgb-led.h:30

// ard: esp32-hal-log.h:175, 211 (실제는 log_printf + 형식 매크로). 형식 검사만 남김
int log_printf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
#define log_i(format, ...) log_printf(format, ##__VA_ARGS__)
#define log_w(format, ...) log_printf(format, ##__VA_ARGS__)

class HardwareSerial {  // ard: HardwareSerial.h
 public:
  void begin(unsigned long baud);                                              // ard: HardwareSerial.h:319 (뒤 인자 기본값 생략)
  size_t printf(const char* format, ...) __attribute__((format(printf, 2, 3)));  // ard: Print.h:71
  size_t println(const char[]);                                                // ard: Print.h:101
};
extern HardwareSerial Serial0;  // ard: HardwareSerial.h:454
#define Serial Serial0          // ard: HardwareSerial.h:451 (ARDUINO_USB_CDC_ON_BOOT=0)

class EspClass {
 public:
  uint64_t getEfuseMac();  // ard: Esp.h:116
};
extern EspClass ESP;       // ard: Esp.h:123
