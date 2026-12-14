// ard = arduino-esp32 3.3.12 libraries/USB/src/USBHID.h, tusb = TinyUSB(arduino_tinyusb) src/class/hid
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "esp_event_base.h"

typedef enum {
  HID_ITF_PROTOCOL_NONE = 0,
  HID_ITF_PROTOCOL_KEYBOARD = 1,  // tusb: hid.h:52
  HID_ITF_PROTOCOL_MOUSE = 2
} hid_interface_protocol_enum_t;

typedef struct __attribute__((packed)) {
  uint8_t modifier;
  uint8_t reserved;
  uint8_t keycode[6];
} hid_keyboard_report_t;  // tusb: hid.h:335-344

// tusb: hid.h:711, hid_device.h:158-198. 실제 값은 63바이트 디스크립터. 여기서는 모양만
#define HID_REPORT_ID(x) 0x85, x,
#define TUD_HID_REPORT_DESC_KEYBOARD(...) 0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, __VA_ARGS__ 0xc0

enum {
  HID_REPORT_ID_NONE,
  HID_REPORT_ID_KEYBOARD,  // ard: USBHID.h:32
  HID_REPORT_ID_MOUSE,
  HID_REPORT_ID_GAMEPAD,
  HID_REPORT_ID_CONSUMER_CONTROL,
  HID_REPORT_ID_SYSTEM_CONTROL,
  HID_REPORT_ID_VENDOR
};

class USBHIDDevice {  // ard: USBHID.h:61-71
 public:
  virtual uint16_t _onGetDescriptor(uint8_t* buffer) { return 0; }                              // :63
  virtual uint16_t _onGetFeature(uint8_t report_id, uint8_t* buffer, uint16_t len) { return 0; }  // :66
  virtual void _onSetFeature(uint8_t report_id, const uint8_t* buffer, uint16_t len) {}         // :69
  virtual void _onOutput(uint8_t report_id, const uint8_t* buffer, uint16_t len) {}             // :70
};

class USBHID {  // ard: USBHID.h:73-83
 public:
  USBHID(hid_interface_protocol_enum_t itf_protocol = HID_ITF_PROTOCOL_NONE);              // :75
  void begin(void);                                                                        // :76
  void end(void);                                                                          // :77
  bool ready(void);                                                                        // :78
  bool SendReport(uint8_t report_id, const void* data, size_t len, uint32_t timeout_ms = 100);  // :79
  void onEvent(esp_event_handler_t callback);                                              // :80
  static bool addDevice(USBHIDDevice* device, uint16_t descriptor_len);                    // :82
};
