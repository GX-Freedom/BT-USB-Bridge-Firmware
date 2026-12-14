// USB HID 부트 키보드. USBHIDDevice를 직접 상속해서 LED 출력 리포트를 받는다(R4).
// 근거: arduino-esp32 3.3.12 libraries/USB/src/USBHID.h 61-83행, USBHIDKeyboard.cpp 33-79행
#pragma once

#include <atomic>

#include "USBHID.h"
#include "ports.h"

namespace bridge {

class BridgeKeyboard : public USBHIDDevice {
 public:
  BridgeKeyboard();
  void begin();                         // USB.begin() 전에 부름
  bool ready();                         // tud_hid_n_ready(0)
  bool sendKeys(const KeyReport& r);    // USBHID::SendReport 결과 그대로
  bool ledsKnown() const { return ledsKnown_.load(); }
  uint8_t leds() const { return leds_.load(); }
  void forgetLeds() { ledsKnown_.store(false); }

  // USBHIDDevice 가상 함수(TinyUSB 태스크에서 불림)
  uint16_t _onGetDescriptor(uint8_t* buffer) override;
  void _onOutput(uint8_t report_id, const uint8_t* buffer, uint16_t len) override;
  void _onSetFeature(uint8_t report_id, const uint8_t* buffer, uint16_t len) override;

 private:
  void storeLeds(uint8_t report_id, const uint8_t* buffer, uint16_t len);

  USBHID hid_;
  std::atomic<uint8_t> leds_{0};
  std::atomic<bool> ledsKnown_{false};
};

}  // namespace bridge
