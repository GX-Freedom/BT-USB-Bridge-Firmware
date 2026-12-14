#include "boot_logic.h"

namespace bridge {

// v0.1.1 BootButton::poll과 같은 판정(digitalRead만 밖으로 뺌)
ButtonEvent ButtonDebouncer::update(bool raw, uint32_t now) {
  if (raw != lastRaw_) {
    lastRaw_ = raw;
    rawSince_ = now;
  }
  if (raw != stable_ && now - rawSince_ >= cfg_.debounceMs) {
    stable_ = raw;
    if (stable_) {
      pressedAt_ = now;
      longFired_ = false;
    } else {
      uint32_t held = now - pressedAt_;
      if (!longFired_ && held < cfg_.shortMaxMs) return ButtonEvent::Short;
    }
  }
  if (stable_ && !longFired_ && now - pressedAt_ >= cfg_.longHoldMs) {
    longFired_ = true;
    return ButtonEvent::LongHold;
  }
  return ButtonEvent::None;
}

BootDecision decideBootAction(ButtonEvent ev, bool jobActive, bool pairingOpen, bool pairingInProgress,
                              int bondCount, bool locked) {
  switch (ev) {
    case ButtonEvent::Short:
      // 작업 중에는 취소만. 창은 열지 않는다(잠금 중 열기 거부는 BleLink가 함)
      if (jobActive) return {BootAction::CancelJob, DenyReason::None};
      return {BootAction::OpenPairing, DenyReason::None};
    case ButtonEvent::LongHold:
      if (jobActive) return {BootAction::DenyClear, DenyReason::JobActive};
      if (locked) return {BootAction::DenyClear, DenyReason::LockedOut};
      if (!pairingOpen) return {BootAction::DenyClear, DenyReason::WindowClosed};
      if (pairingInProgress) return {BootAction::DenyClear, DenyReason::PairingInProgress};
      if (bondCount <= 0) return {BootAction::DenyClear, DenyReason::NoBonds};
      return {BootAction::ClearBonds, DenyReason::None};
    case ButtonEvent::None:
    default:
      return {BootAction::None, DenyReason::None};
  }
}

const char* denyReasonText(DenyReason r) {
  switch (r) {
    case DenyReason::JobActive: return "작업 중";
    case DenyReason::LockedOut: return "실패가 많아 광고 중지 중";
    case DenyReason::WindowClosed: return "페어링 모드가 아님(BOOT 짧게 → 다시 5초)";
    case DenyReason::PairingInProgress: return "페어링 진행 중";
    case DenyReason::NoBonds: return "본드 없음";
    case DenyReason::None:
    default: return "";
  }
}

}  // namespace bridge
