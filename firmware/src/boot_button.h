// BOOT 버튼(GPIO0) 읽기. 판정은 코어의 ButtonDebouncer(boot_logic.h)가 한다.
// 짧게(1초 미만) 눌렀다 떼면 Short, 5초 누르고 있으면 그 순간 LongHold. 무엇을 할지는 decideBootAction.
#pragma once

#include <stdint.h>

#include "boot_logic.h"

namespace bridge {

class BootButton {
 public:
  void begin(uint8_t pin);
  ButtonEvent poll(uint32_t now);  // 20 ms마다

 private:
  uint8_t pin_ = 0;
  ButtonDebouncer deb_;
};

}  // namespace bridge
