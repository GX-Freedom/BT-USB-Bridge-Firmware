// StatusLed가 rgbLedWriteOrdered에 넘기는 색 순서 시험.
// Makefile이 기본 설정(GRB)과 -DBRIDGE_RGB_ORDER=LED_COLOR_ORDER_RGB로 두 번 빌드하고, EXPECT_RGB_ORDER로 기대값을 준다.
#include <Arduino.h>

#ifndef BRIDGE_RGB_ORDER
#define LED_TEST_DEFAULT_CONFIG 1  // 명령줄에서 순서를 안 줬으면 bridge_config.h 기본값을 검사
#endif

#include "bridge_config.h"
#include "mini_test.h"
#include "status_led.h"

#ifndef EXPECT_RGB_ORDER
#error "EXPECT_RGB_ORDER를 -D로 줘야 함(Makefile 참고)"
#endif

#ifdef LED_TEST_DEFAULT_CONFIG
static_assert(BRIDGE_RGB_ORDER == LED_COLOR_ORDER_GRB, "bridge_config.h의 BRIDGE_RGB_ORDER 기본값은 GRB여야 함");
#endif

namespace {

struct LedCall {
  int count = 0;
  int wrongOrder = 0;  // 기대와 다른 순서로 부른 횟수
  uint8_t pin = 0;
  rgb_led_color_order_t order = LED_COLOR_ORDER_RGB;
  uint8_t r = 0, g = 0, b = 0;
};
LedCall g_led;

}  // namespace

// 기록용 스텁. 선언은 stubs/Arduino.h(= 3.3.12 esp32-hal-rgb-led.h:27)
extern "C" void rgbLedWriteOrdered(uint8_t pin, rgb_led_color_order_t order, uint8_t red_val, uint8_t green_val,
                                   uint8_t blue_val) {
  ++g_led.count;
  if (order != EXPECT_RGB_ORDER) ++g_led.wrongOrder;
  g_led.pin = pin;
  g_led.order = order;
  g_led.r = red_val;
  g_led.g = green_val;
  g_led.b = blue_val;
}

using bridge::LedState;
using bridge::StatusLed;

TEST(led_order_begin_and_ready_green) {
  StatusLed led;
  led.begin(48);
  CHECK_EQ(g_led.count, 1);
  CHECK_EQ(g_led.pin, 48);
  CHECK_EQ(g_led.order, EXPECT_RGB_ORDER);
  // 대기(Ready)는 초록. 순서 변환은 코어가 하므로 r, g, b는 그대로 넘어가야 함
  led.set(LedState::Ready);
  led.update(0);
  CHECK_EQ(g_led.count, 2);
  CHECK_EQ(g_led.order, EXPECT_RGB_ORDER);
  CHECK_EQ(g_led.r, 0);
  CHECK_EQ(g_led.g, 40);
  CHECK_EQ(g_led.b, 0);
}

TEST(led_order_every_state_and_flash) {
  StatusLed led;
  led.begin(48);
  const LedState states[] = {LedState::Advertising, LedState::PairingWindow, LedState::Pairing,
                             LedState::Connected,   LedState::Ready,         LedState::NoUsb,
                             LedState::Typing,      LedState::LockedOut};
  uint32_t now = 10000;
  for (LedState s : states) {
    led.set(s);
    for (int i = 0; i < 40; ++i, now += 50) led.update(now);
  }
  led.flashError(now);
  led.update(now);
  led.flashDenied(now + 3000);
  for (int i = 0; i < 20; ++i) led.update(now + 3000 + i * 50);
  led.flashBondClear(now + 5000);
  for (int i = 0; i < 30; ++i) led.update(now + 5000 + i * 50);
  CHECK(g_led.count > 20);
  CHECK_EQ(g_led.wrongOrder, 0);
}

namespace {

// Ready(초록)에서 시작하므로 빨강이면 오류 표시 중, 초록이면 오류 표시가 끝난 것
void startReady(StatusLed& led) {
  led.begin(48);
  led.set(LedState::Ready);
}

bool isRed() { return g_led.r == 40 && g_led.g == 0 && g_led.b == 0; }
bool isGreen() { return g_led.r == 0 && g_led.g == 40 && g_led.b == 0; }

}  // namespace

TEST(led_no_error_stays_green_past_2_31_ms) {
  StatusLed led;
  startReady(led);
  led.update(0x7FFFFFFFu);
  CHECK(isGreen());
  led.update(0x80000000u + 5000);
  CHECK(isGreen());
  led.update(0xFFFFFFFFu);
  CHECK(isGreen());
}

TEST(led_error_red_for_3000_ms) {
  StatusLed led;
  startReady(led);
  led.update(10000);
  CHECK(isGreen());
  led.flashError(10000);
  led.update(10000);
  CHECK(isRed());
  led.update(12999);
  CHECK(isRed());
  led.update(13000);
  CHECK(isGreen());
}

TEST(led_error_again_restarts_3000_ms) {
  StatusLed led;
  startReady(led);
  led.flashError(10000);
  led.update(12000);
  CHECK(isRed());
  led.flashError(12000);
  led.update(13000);
  CHECK(isRed());
  led.update(14999);
  CHECK(isRed());
  led.update(15000);
  CHECK(isGreen());
}

TEST(led_error_over_stays_green_past_2_31_ms) {
  StatusLed led;
  startReady(led);
  led.flashError(10000);
  led.update(10000);
  CHECK(isRed());
  led.update(13000);
  CHECK(isGreen());
  // 경과 시간이 2^32 를 한 바퀴 돌아 다시 3초 안으로 보이는 시각까지 확인
  led.update(13000 + 0x80000000u + 5000);
  CHECK(isGreen());
  led.update(10001);
  CHECK(isGreen());
}

TEST(led_error_across_2_32_wrap) {
  StatusLed led;
  startReady(led);
  const uint32_t at = 0xFFFFFF00u;
  led.flashError(at);
  led.update(at);
  CHECK(isRed());
  led.update(at + 2999);
  CHECK(isRed());
  led.update(at + 3000);
  CHECK(isGreen());
}
