#include "boot_button.h"

#include <Arduino.h>

#include "bridge_config.h"

namespace bridge {

void BootButton::begin(uint8_t pin) {
  pin_ = pin;
  pinMode(pin_, INPUT_PULLUP);  // GPIO0은 부팅 strapping 핀. 실행 중 입력으로 읽는 건 괜찮음
  DebounceConfig c;
  c.debounceMs = cfg::kDebounceMs;
  c.shortMaxMs = cfg::kShortPressMaxMs;
  c.longHoldMs = cfg::kBondClearHoldMs;
  deb_ = ButtonDebouncer(c);
}

ButtonEvent BootButton::poll(uint32_t now) { return deb_.update(digitalRead(pin_) == LOW, now); }

}  // namespace bridge
