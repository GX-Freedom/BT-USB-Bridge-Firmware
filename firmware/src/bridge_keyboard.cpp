#include "bridge_keyboard.h"

#include <string.h>

#include "proto.h"

namespace bridge {

namespace {
// USBHIDKeyboard와 같은 디스크립터(3.3.12 USBHIDKeyboard.cpp 33행). 입력 8바이트 + LED 출력 1바이트
const uint8_t kReportDescriptor[] = {TUD_HID_REPORT_DESC_KEYBOARD(HID_REPORT_ID(HID_REPORT_ID_KEYBOARD))};
}  // namespace

// hid_를 키보드 프로토콜로 만들면 USBHID 생성자가 부트 키보드 인터페이스를 등록한다(USBHID.cpp 277-287행).
// 이 객체는 전역 하나만 두고 USB.begin() 전에 생성돼야 한다.
BridgeKeyboard::BridgeKeyboard() : hid_(HID_ITF_PROTOCOL_KEYBOARD) {
  static bool added = false;
  if (!added) {
    added = true;
    USBHID::addDevice(this, sizeof(kReportDescriptor));  // USBHID.cpp 372-380행
  }
}

void BridgeKeyboard::begin() { hid_.begin(); }  // 전송 세마포어 생성(USBHID.cpp 289-296행)

bool BridgeKeyboard::ready() { return hid_.ready(); }

uint16_t BridgeKeyboard::_onGetDescriptor(uint8_t* buffer) {
  memcpy(buffer, kReportDescriptor, sizeof(kReportDescriptor));
  return sizeof(kReportDescriptor);
}

bool BridgeKeyboard::sendKeys(const KeyReport& r) {
  hid_keyboard_report_t rep;  // TinyUSB class/hid/hid.h: modifier, reserved, keycode[6]
  rep.modifier = r.mod;
  rep.reserved = 0;
  memcpy(rep.keycode, r.keys, 6);
  // 완료 콜백까지 최대 100 ms 기다리고 bool을 돌려줌(USBHID.cpp 332-370행)
  return hid_.SendReport(HID_REPORT_ID_KEYBOARD, &rep, sizeof(rep), proto::HID_TIMEOUT_MS);
}

// OUT 엔드포인트로 온 LED 리포트. USBHID.cpp 263-269행에서 report id 바이트를 떼고 불러 준다.
void BridgeKeyboard::_onOutput(uint8_t report_id, const uint8_t* buffer, uint16_t len) {
  storeLeds(report_id, buffer, len);
}

// 제어 전송 SET_REPORT(id=1)로 온 LED는 report_type과 상관없이 이쪽으로 온다(USBHID.cpp 270-273행).
// 이슈 #10296(LED 미수신)의 원인으로 보이는 경로라 둘 다 받는다. [실기 확인]
void BridgeKeyboard::_onSetFeature(uint8_t report_id, const uint8_t* buffer, uint16_t len) {
  storeLeds(report_id, buffer, len);
}

void BridgeKeyboard::storeLeds(uint8_t report_id, const uint8_t* buffer, uint16_t len) {
  if (len == 0 || (report_id != HID_REPORT_ID_KEYBOARD && report_id != 0)) return;
  // TinyUSB는 wValue의 id와 첫 바이트가 같으면 떼고 넘긴다(hid_device.c SET_REPORT). 안 뗀 경우도 대비
  uint8_t v = (len >= 2 && buffer[0] == HID_REPORT_ID_KEYBOARD) ? buffer[1] : buffer[0];
  leds_.store(v);
  ledsKnown_.store(true);
}

}  // namespace bridge
