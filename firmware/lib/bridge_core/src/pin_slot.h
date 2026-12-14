// 플래시의 PIN 자리 해석. Arduino 의존 없음 → 호스트 시험 가능.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace bridge {

constexpr size_t kPinSlotSize = 16;

// PIN을 써넣는 Mac 앱과 맞춘 형식: "BTUB", 판, passkey, passkey의 비트 반전(u32는 리틀 엔디언).
// 하나라도 어긋나면 0(PIN 없음)
uint32_t pinFromSlot(const uint8_t (&slot)[kPinSlotSize]);

}  // namespace bridge
