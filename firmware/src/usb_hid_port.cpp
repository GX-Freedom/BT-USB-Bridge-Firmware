#include "usb_hid_port.h"

#include <Arduino.h>

#include "USB.h"
#include "proto.h"

namespace bridge {

namespace {
UsbHidPort* gPort = nullptr;
}

void UsbHidPort::begin(ChangeFn onChange) {
  onChange_ = onChange;
  gPort = this;
  kb_.begin();
  USB.onEvent(&UsbHidPort::onUsbEvent);  // USB.h 50행: onEvent(esp_event_handler_t)
  USB.productName("BT-USB-Bridge Keyboard");
  USB.manufacturerName("BT-USB-Bridge");
  USB.begin();
}

// Arduino USB 이벤트 태스크에서 불림. 상태만 바꾸고 ControlTask에 알린다.
void UsbHidPort::onUsbEvent(void*, esp_event_base_t base, int32_t id, void*) {
  if (base != ARDUINO_USB_EVENTS || gPort == nullptr) return;
  switch (id) {
    case ARDUINO_USB_STARTED_EVENT:
      gPort->mounted_.store(true);
      gPort->suspended_.store(false);
      break;
    case ARDUINO_USB_STOPPED_EVENT:
      gPort->mounted_.store(false);
      gPort->kb_.forgetLeds();
      break;
    case ARDUINO_USB_SUSPEND_EVENT:
      gPort->suspended_.store(true);  // 절전 중인 PC는 깨우지 못함(R14)
      break;
    case ARDUINO_USB_RESUME_EVENT:
      gPort->suspended_.store(false);
      break;
    default:
      return;
  }
  if (gPort->onChange_) gPort->onChange_();
}

bool UsbHidPort::ready() {
  // ESPUSB::operator bool = 시작됨 && 장치 마운트됨(USB.cpp)
  return static_cast<bool>(USB) && !suspended_.load() && kb_.ready();
}

bool UsbHidPort::send(const KeyReport& r) { return kb_.sendKeys(r); }

uint8_t UsbHidPort::usbFlags() {
  uint8_t f = 0;
  bool m = static_cast<bool>(USB);
  if (m) f |= proto::F_USB_MOUNTED;
  if (m && !suspended_.load() && kb_.ready()) f |= proto::F_HID_READY;
  if (kb_.ledsKnown()) f |= proto::F_LEDS_KNOWN;
  if (suspended_.load()) f |= proto::F_USB_SUSPENDED;
  return f;
}

uint8_t UsbHidPort::leds() { return kb_.ledsKnown() ? kb_.leds() : proto::LEDS_UNKNOWN; }

}  // namespace bridge
