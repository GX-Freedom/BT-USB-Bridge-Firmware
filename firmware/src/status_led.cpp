#include "status_led.h"

#include <Arduino.h>

#include "bridge_config.h"

namespace bridge {

namespace {
constexpr uint8_t kOn = 40;  // 밝기(0~255). 눈부시지 않게 낮춤

bool blink(uint32_t now, uint32_t periodMs) { return (now % periodMs) < (periodMs / 2); }
}  // namespace

void StatusLed::begin(uint8_t pin) {
  pin_ = pin;
  write(0, 0, 0);
}

void StatusLed::write(uint8_t r, uint8_t g, uint8_t b) {
  uint32_t c = (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | b;
  if (c == last_) return;
  last_ = c;
  // 색 순서는 BRIDGE_RGB_ORDER(기본 GRB). esp32-hal-rgb-led.h 27행, 밝기 보정 없음(kOn이 그대로 실제 값)
  rgbLedWriteOrdered(pin_, BRIDGE_RGB_ORDER, r, g, b);
}

void StatusLed::update(uint32_t now) {
  if (bondFlash_) {
    uint32_t t = now - bondClearAt_;
    if (t < 1000) {
      bool on = (t % 200) < 100;
      write(on ? kOn : 0, 0, 0);
      return;
    }
    bondFlash_ = false;
  }
  if (deniedFlash_) {  // 청록(초록+파랑)은 다른 상태에서 안 쓰는 색
    uint32_t t = now - deniedAt_;
    if (t < 600) {
      bool on = (t % 200) < 100;
      write(0, on ? kOn : 0, on ? kOn : 0);
      return;
    }
    deniedFlash_ = false;
  }
  if (errorFlash_) {
    uint32_t t = now - errorAt_;
    if (t < 3000) {
      write(kOn, 0, 0);
      return;
    }
    errorFlash_ = false;
  }
  switch (state_) {
    case LedState::Advertising: write(0, 0, blink(now, 2000) ? kOn : 0); break;
    case LedState::PairingWindow: write(blink(now, 1000) ? kOn : 0, 0, blink(now, 1000) ? kOn : 0); break;
    case LedState::Pairing: write(kOn, 0, kOn); break;
    case LedState::Connected: write(0, 0, kOn); break;
    case LedState::Ready: write(0, kOn, 0); break;
    case LedState::NoUsb: write(kOn, kOn, 0); break;
    case LedState::Typing: {
      bool on = blink(now, 200);
      write(on ? kOn : 0, on ? kOn : 0, on ? kOn : 0);
      break;
    }
    case LedState::LockedOut: write(blink(now, 2000) ? kOn : 0, 0, 0); break;
  }
}

}  // namespace bridge
