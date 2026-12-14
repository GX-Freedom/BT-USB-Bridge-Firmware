// BOOT 버튼 판정(디바운스)과 "눌렀을 때 무엇을 할지" 결정. Arduino 의존 없음 → 호스트 시험 가능.
// 본드 전체 삭제(5초)는 페어링 창(짧게 눌러 연 60초) 안에서만 한다(v0.1.2).
#pragma once

#include <stdint.h>

namespace bridge {

enum class ButtonEvent : uint8_t { None, Short, LongHold };

struct DebounceConfig {
  uint32_t debounceMs = 40;    // 이 시간 동안 같은 값이어야 눌림/뗌으로 인정
  uint32_t shortMaxMs = 1000;  // 확정된 눌림부터 확정된 뗌까지 이보다 짧으면 Short
  uint32_t longHoldMs = 5000;  // 확정된 눌림부터 이 시간이 되면(누른 채로) LongHold 한 번
};

// 누름 한 번은 Short이거나 LongHold이거나 아무것도 아니다. 둘 다일 수는 없음.
class ButtonDebouncer {
 public:
  ButtonDebouncer() = default;
  explicit ButtonDebouncer(const DebounceConfig& c) : cfg_(c) {}
  ButtonEvent update(bool pressed, uint32_t now);  // 20 ms마다 부름. 시간은 부호 없는 뺄셈(넘침 안전)
  bool pressed() const { return stable_; }

 private:
  DebounceConfig cfg_;
  bool stable_ = false;  // 확정된 상태. 처음엔 안 눌림
  bool lastRaw_ = false;
  uint32_t rawSince_ = 0;
  uint32_t pressedAt_ = 0;
  bool longFired_ = false;
};

enum class BootAction : uint8_t {
  None,
  CancelJob,    // 작업 취소 시도(작업 중 Short)
  OpenPairing,  // 60초 페어링 창 열기(작업 없을 때 Short)
  ClearBonds,   // 본드 전체 삭제 후 창 닫기
  DenyClear,    // 5초 눌렀지만 지우지 않음(거부 LED)
};

enum class DenyReason : uint8_t { None, JobActive, LockedOut, WindowClosed, PairingInProgress, NoBonds };

struct BootDecision {
  BootAction action;
  DenyReason reason;
};

// jobActive: 작업 RUNNING/FINISHING 또는 TOGGLE_ONCE 대기(Session::jobActive)
BootDecision decideBootAction(ButtonEvent ev, bool jobActive, bool pairingOpen, bool pairingInProgress,
                              int bondCount, bool locked);

const char* denyReasonText(DenyReason r);

}  // namespace bridge
