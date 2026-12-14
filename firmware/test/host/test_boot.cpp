// BOOT 버튼: 디바운서 경계와 decideBootAction 전체 조합(v0.1.2: 본드 삭제는 페어링 창 안에서만)
#include <vector>

#include "boot_logic.h"
#include "mini_test.h"

using namespace bridge;

namespace {

struct Ev {
  uint32_t t;
  ButtonEvent e;
};

// 20 ms마다 폴링. raw는 [pressAt, pressAt+holdMs) 동안 눌림. 0이 아닌 사건만 모음
std::vector<Ev> simulate(ButtonDebouncer& d, uint32_t start, uint32_t pressAt, uint32_t holdMs, uint32_t endAt,
                         uint32_t poll = 20) {
  std::vector<Ev> out;
  for (uint32_t dt = 0; dt <= endAt; dt += poll) {
    bool raw = dt >= pressAt && dt < pressAt + holdMs;
    ButtonEvent e = d.update(raw, start + dt);
    if (e != ButtonEvent::None) out.push_back({dt, e});
  }
  return out;
}

int count(const std::vector<Ev>& v, ButtonEvent e) {
  int n = 0;
  for (auto& x : v)
    if (x.e == e) ++n;
  return n;
}

}  // namespace

TEST(debounce_initial_released_no_event) {
  ButtonDebouncer d;
  CHECK(!d.pressed());
  for (uint32_t t = 0; t < 10000; t += 20) CHECK(d.update(false, t) == ButtonEvent::None);
}

TEST(debounce_short_press_20ms_polling) {
  ButtonDebouncer d;
  auto v = simulate(d, 1000, 100, 500, 3000);
  CHECK_EQ(v.size(), 1u);
  CHECK(v[0].e == ButtonEvent::Short);
  CHECK_EQ(v[0].t, 100u + 500u + 40u);  // 뗌을 40 ms 확인한 뒤
}

TEST(debounce_single_poll_bounce_ignored) {
  ButtonDebouncer d;
  auto v = simulate(d, 0, 100, 20, 2000);  // 한 폴링(20 ms)만 눌림 → 40 ms 미만
  CHECK_EQ(v.size(), 0u);
  CHECK(!d.pressed());
}

TEST(debounce_bounce_at_press_start_gives_one_short) {
  ButtonDebouncer d;
  std::vector<Ev> out;
  // 눌림 시작에 튐: 1,0,1 그 뒤 300 ms 계속 눌림, 그다음 뗌
  bool seq[] = {true, false, true};
  uint32_t t = 0;
  for (bool b : seq) {
    if (d.update(b, t) != ButtonEvent::None) out.push_back({t, ButtonEvent::Short});
    t += 20;
  }
  for (; t < 360; t += 20)
    if (d.update(true, t) != ButtonEvent::None) out.push_back({t, ButtonEvent::Short});
  for (; t < 1000; t += 20) {
    ButtonEvent e = d.update(false, t);
    if (e != ButtonEvent::None) out.push_back({t, e});
  }
  CHECK_EQ(out.size(), 1u);
  CHECK(out[0].e == ButtonEvent::Short);
}

TEST(debounce_short_boundary_999_vs_1000_exact_times) {
  // 눌림·뗌을 확인 시점에 정확히 폴링하면 판정 시간 = 원신호 기준 누른 시간
  ButtonDebouncer a;
  a.update(true, 0);
  CHECK(a.update(true, 40) == ButtonEvent::None);
  CHECK(a.pressed());
  a.update(false, 999);
  CHECK(a.update(false, 1039) == ButtonEvent::Short);  // 999 ms
  ButtonDebouncer b;
  b.update(true, 0);
  b.update(true, 40);
  b.update(false, 1000);
  CHECK(b.update(false, 1040) == ButtonEvent::None);  // 1000 ms
}

TEST(debounce_short_boundary_20ms_polling) {
  ButtonDebouncer a;
  CHECK_EQ(count(simulate(a, 0, 100, 980, 3000), ButtonEvent::Short), 1);
  ButtonDebouncer b;
  CHECK_EQ(simulate(b, 0, 100, 1000, 3000).size(), 0u);
}

TEST(debounce_release_between_1_and_5_seconds_nothing) {
  uint32_t holds[] = {1000, 1500, 3000, 4980, 5000};
  for (uint32_t h : holds) {
    ButtonDebouncer d;
    auto v = simulate(d, 0, 100, h, 8000);
    CHECK_EQ(v.size(), 0u);
  }
}

TEST(debounce_long_hold_fires_once_at_about_5040ms) {
  ButtonDebouncer d;
  auto v = simulate(d, 0, 100, 9000, 12000);
  CHECK_EQ(v.size(), 1u);  // 뗄 때 Short 없음
  CHECK(v[0].e == ButtonEvent::LongHold);
  CHECK_EQ(v[0].t - 100u, 5040u);  // 디바운스 40 ms + 5000 ms
  ButtonDebouncer e;  // 5020 ms 누르면 마지막 순간에 발생
  auto w = simulate(e, 0, 100, 5020, 8000);
  CHECK_EQ(count(w, ButtonEvent::LongHold), 1);
}

TEST(debounce_wraparound_near_uint32_max) {
  ButtonDebouncer a;
  auto v = simulate(a, 0xFFFFFFFFu - 300u, 100, 500, 2000);
  CHECK_EQ(v.size(), 1u);
  CHECK(v[0].e == ButtonEvent::Short);
  ButtonDebouncer b;
  auto w = simulate(b, 0xFFFFFFFFu - 2000u, 100, 7000, 9000);
  CHECK_EQ(w.size(), 1u);
  CHECK(w[0].e == ButtonEvent::LongHold);
  CHECK_EQ(w[0].t - 100u, 5040u);
}

TEST(debounce_pressed_from_first_poll) {
  // 첫 폴링부터 눌려 있으면(초기 상태 false 유지) 40 ms 뒤 눌림 확정 → 5초 뒤 LongHold
  ButtonDebouncer d;
  auto v = simulate(d, 3000, 0, 7000, 8000);
  CHECK_EQ(v.size(), 1u);
  CHECK(v[0].e == ButtonEvent::LongHold);
  CHECK_EQ(v[0].t, 5040u);
}

TEST(debounce_short_then_second_long_press) {
  // 누름 하나는 Short와 LongHold를 동시에 낼 수 없음 → 창 열기와 삭제는 누름 두 번
  ButtonDebouncer d;
  std::vector<Ev> out;
  for (uint32_t t = 0; t <= 9000; t += 20) {
    bool raw = (t >= 100 && t < 400) || (t >= 1000 && t < 7000);
    ButtonEvent e = d.update(raw, t);
    if (e != ButtonEvent::None) out.push_back({t, e});
  }
  CHECK_EQ(out.size(), 2u);
  CHECK(out[0].e == ButtonEvent::Short);
  CHECK(out[1].e == ButtonEvent::LongHold);
  CHECK_EQ(out[1].t, 6040u);
}

// ---- decideBootAction ----

namespace {
// 규칙을 따로 적은 기대값(우선순위: 작업 중 > 잠금 > 창 닫힘 > 페어링 진행 > 본드 없음)
BootDecision expected(ButtonEvent ev, bool job, bool open, bool prog, int bonds, bool locked) {
  if (ev == ButtonEvent::None) return {BootAction::None, DenyReason::None};
  if (ev == ButtonEvent::Short) return {job ? BootAction::CancelJob : BootAction::OpenPairing, DenyReason::None};
  if (job) return {BootAction::DenyClear, DenyReason::JobActive};
  if (locked) return {BootAction::DenyClear, DenyReason::LockedOut};
  if (!open) return {BootAction::DenyClear, DenyReason::WindowClosed};
  if (prog) return {BootAction::DenyClear, DenyReason::PairingInProgress};
  if (bonds <= 0) return {BootAction::DenyClear, DenyReason::NoBonds};
  return {BootAction::ClearBonds, DenyReason::None};
}
}  // namespace

TEST(decide_all_combinations) {
  ButtonEvent evs[] = {ButtonEvent::None, ButtonEvent::Short, ButtonEvent::LongHold};
  int bondCounts[] = {0, 1, 3};
  int n = 0;
  for (ButtonEvent ev : evs)
    for (int job = 0; job < 2; ++job)
      for (int open = 0; open < 2; ++open)
        for (int prog = 0; prog < 2; ++prog)
          for (int bonds : bondCounts)
            for (int locked = 0; locked < 2; ++locked) {
              BootDecision got = decideBootAction(ev, job, open, prog, bonds, locked);
              BootDecision want = expected(ev, job, open, prog, bonds, locked);
              CHECK(got.action == want.action);
              CHECK(got.reason == want.reason);
              ++n;
            }
  CHECK_EQ(n, 3 * 2 * 2 * 2 * 3 * 2);
}

TEST(decide_named_cases) {
  // 창 밖 5초: 지우지 않음
  CHECK(decideBootAction(ButtonEvent::LongHold, false, false, false, 1, false).action == BootAction::DenyClear);
  // 창 안 5초 + 본드 있음: 삭제
  CHECK(decideBootAction(ButtonEvent::LongHold, false, true, false, 1, false).action == BootAction::ClearBonds);
  // 창 안 5초 + 본드 0개: 삭제 생략(거부 LED, 창 유지는 호출부)
  BootDecision nb = decideBootAction(ButtonEvent::LongHold, false, true, false, 0, false);
  CHECK(nb.action == BootAction::DenyClear && nb.reason == DenyReason::NoBonds);
  // 작업 중(TOGGLE_ONCE 대기 포함) 5초: 창이 열려 있어도 거부
  CHECK(decideBootAction(ButtonEvent::LongHold, true, true, false, 2, false).reason == DenyReason::JobActive);
  // 페어링 진행 중 5초: 거부
  CHECK(decideBootAction(ButtonEvent::LongHold, false, true, true, 2, false).reason ==
        DenyReason::PairingInProgress);
  // 작업 중 Short: 취소만(창 열기 아님)
  CHECK(decideBootAction(ButtonEvent::Short, true, false, false, 0, false).action == BootAction::CancelJob);
  CHECK(decideBootAction(ButtonEvent::Short, true, true, false, 0, false).action == BootAction::CancelJob);
  // 작업 없을 때 Short: 창 열기(잠금 중 거부는 BleLink 몫)
  CHECK(decideBootAction(ButtonEvent::Short, false, false, false, 0, true).action == BootAction::OpenPairing);
  CHECK(denyReasonText(DenyReason::NoBonds) == std::string("본드 없음"));
}
