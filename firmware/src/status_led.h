// 보드 RGB LED(WS2812)로 상태 표시. 색이 바뀔 때만 rgbLedWrite를 부른다.
#pragma once

#include <stdint.h>

namespace bridge {

enum class LedState : uint8_t {
  Advertising,      // 파랑 천천히 깜박
  PairingWindow,    // 보라 천천히 깜박 (BOOT로 연 60초 창)
  Pairing,          // 보라 고정 (PIN 입력 중)
  Connected,        // 파랑 고정 (인증 전)
  Ready,            // 초록 고정 (인증 + USB)
  NoUsb,            // 노랑 고정 (인증, USB 없음)
  Typing,           // 하양 빠르게 깜박
  LockedOut,        // 빨강 천천히 깜박 (실패 3회, 광고 중지)
};

class StatusLed {
 public:
  void begin(uint8_t pin);
  void set(LedState s) { state_ = s; }
  void flashError(uint32_t now) { errorAt_ = now; errorFlash_ = true; }         // 빨강 3초
  void flashBondClear(uint32_t now) { bondClearAt_ = now; bondFlash_ = true; }  // 빨강 5회
  void flashDenied(uint32_t now) { deniedAt_ = now; deniedFlash_ = true; }       // 청록 3회(BOOT 5초 거부)
  void update(uint32_t now);

 private:
  void write(uint8_t r, uint8_t g, uint8_t b);

  uint8_t pin_ = 48;
  LedState state_ = LedState::Advertising;
  uint32_t errorAt_ = 0;
  bool errorFlash_ = false;
  uint32_t bondClearAt_ = 0;
  bool bondFlash_ = false;
  uint32_t deniedAt_ = 0;
  bool deniedFlash_ = false;
  uint32_t last_ = 0xFFFFFFFFu;
};

}  // namespace bridge
