// ard = arduino-esp32 3.3.12 cores/esp32/USB.h
#pragma once
#include "esp_event_base.h"
ESP_EVENT_DECLARE_BASE(ARDUINO_USB_EVENTS);  // ard: USB.h:28
typedef enum {
  ARDUINO_USB_ANY_EVENT = ESP_EVENT_ANY_ID,
  ARDUINO_USB_STARTED_EVENT = 0,  // ard: USB.h:32
  ARDUINO_USB_STOPPED_EVENT,
  ARDUINO_USB_SUSPEND_EVENT,
  ARDUINO_USB_RESUME_EVENT,
  ARDUINO_USB_MAX_EVENT,
} arduino_usb_event_t;            // ard: USB.h:30-37
class ESPUSB {
 public:
  void onEvent(esp_event_handler_t callback);                              // ard: USB.h:50
  void onEvent(arduino_usb_event_t event, esp_event_handler_t callback);  // ard: USB.h:51
  bool productName(const char* name);                                      // ard: USB.h:83
  bool manufacturerName(const char* name);                                 // ard: USB.h:86
  bool begin();                                                            // ard: USB.h:96
  operator bool() const;                                                   // ard: USB.h:97 (_started && mounted, USB.cpp:199-201)
};
extern ESPUSB USB;  // ard: USB.h:120
