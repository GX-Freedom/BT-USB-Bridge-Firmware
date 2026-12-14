// 프레임 해석과 작업 상태 관리. ControlTask에서 부른다(fastPath* 제외).
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "actions.h"
#include "engine.h"
#include "ports.h"

namespace bridge {

class Session {
 public:
  Session(Engine& e, ILock& lock, IEventSink& sink, IHid& hid, ISignal& wake)
      : e_(e), lock_(lock), sink_(sink), hid_(hid), wake_(wake) {}

  void onFrame(const uint8_t* data, size_t len);
  void setAuthenticated(bool on);
  void onDisconnect();
  void onUsbChanged();            // USB 연결·절전 상태가 바뀜
  void onQueueOverflow();         // onWrite가 큐에 못 넣은 프레임이 있었음
  bool cancelLocal();             // BOOT 짧게 누름. 작업이 있었으면 true
  bool jobActive();               // 작업 중(FINISHING 포함) 또는 TOGGLE_ONCE 대기

  // NimBLE 태스크에서 잠금 없이 부름(R9). 큐 처리 전에 Player가 바로 멈추게 한다.
  static void fastPathWrite(Engine& e, ISignal& wake, const uint8_t* data, size_t len);
  static void fastPathDisconnect(Engine& e, ISignal& wake);

 private:
  void emit(const uint8_t* d, size_t n) { sink_.emit(d, n); }
  void sendError(uint8_t code, uint8_t type, uint16_t job, uint32_t detail);
  void abortLocked(AbortReason r, uint8_t err);
  uint8_t flagsLocked();

  void onHello(const uint8_t* d, size_t n);
  void onBegin(const uint8_t* d, size_t n);
  void onData(const uint8_t* d, size_t n);
  void onEnd(const uint8_t* d, size_t n);
  void onCancel(const uint8_t* d, size_t n);
  void onToggleOnce(const uint8_t* d, size_t n);
  void onStatus();

  Engine& e_;
  ILock& lock_;
  IEventSink& sink_;
  IHid& hid_;
  ISignal& wake_;
  ActionValidator validator_;
};

}  // namespace bridge
