// 보드·태스크·보안 설정값. 프로토콜 상수는 proto.h.
#pragma once

#include <stdint.h>

// RGB LED 핀. DevKitC-1 v1.0 = 48(variant PIN_RGB_LED), v1.1 = 38이라는 설명이 있음 [실기 확인]
#ifndef BRIDGE_RGB_PIN
#define BRIDGE_RGB_PIN 48
#endif

// RGB LED 색 순서(esp32-hal-rgb-led.h rgb_led_color_order_t). WS2812 기본은 GRB.
// Super Mini 일부(HW747 V0.0.2)는 RGB → env:esp32s3-supermini-rgb. 이 값은 Arduino.h 뒤에서만 쓰임
#ifndef BRIDGE_RGB_ORDER
#define BRIDGE_RGB_ORDER LED_COLOR_ORDER_GRB
#endif

// 부팅 로그에 찍는 보드 이름(platformio.ini env가 정함)
#if defined(BRIDGE_BOARD_SUPERMINI) && BRIDGE_BOARD_SUPERMINI
#define BRIDGE_BOARD_NAME "supermini"
#else
#define BRIDGE_BOARD_NAME "devkitc1"
#endif

// BOOT 버튼(GPIO0, 누르면 LOW)
#ifndef BRIDGE_BOOT_PIN
#define BRIDGE_BOOT_PIN 0
#endif

namespace bridge {
namespace cfg {

// FreeRTOS 태스크. ESP-IDF의 스택 크기 단위는 바이트(R10: 6~8 KB)
constexpr uint32_t kControlStack = 6144;
constexpr uint32_t kPlayerStack = 8192;
constexpr uint32_t kControlPrio = 4;
constexpr uint32_t kPlayerPrio = 5;
constexpr int kControlCore = 0;   // NimBLE host도 core 0 (sdkconfig CONFIG_BT_NIMBLE_PINNED_TO_CORE=0)
constexpr int kPlayerCore = 1;
constexpr uint32_t kFrameQueueLen = 8;
constexpr uint32_t kPlayerIdleWaitMs = 50;

// 보안(R1, R9)
constexpr uint32_t kPairingWindowMs = 60000;     // BOOT 짧게 누름 → 이 시간 동안만 새 페어링
constexpr uint32_t kUnauthTimeoutMs = 30000;     // 연결 뒤 이 시간 안에 인증 안 되면 끊음
constexpr uint8_t kMaxPairFailures = 3;          // 실패 3회 → 페어링 모드 끝 + 광고 중지
constexpr uint32_t kAdvLockoutMs = 60000;
constexpr uint16_t kPreferredMtu = 247;          // 쓰기 페이로드 최대 244

// BOOT 버튼
constexpr uint32_t kButtonPollMs = 20;
constexpr uint32_t kShortPressMaxMs = 1000;
constexpr uint32_t kBondClearHoldMs = 5000;
constexpr uint32_t kDebounceMs = 40;

// 진단 로그
constexpr uint32_t kStackLogFirstMs = 3000;
constexpr uint32_t kStackLogEveryMs = 60000;

}  // namespace cfg
}  // namespace bridge
