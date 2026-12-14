#pragma once

#include "frame_msg.h"
#include "ports.h"

// Rust를 선택하면 최종 링크에 같은 CPU용 libbt_bridge_board_ffi.a가 필요하다.
#ifndef BT_BRIDGE_RUST_BOARD
#define BT_BRIDGE_RUST_BOARD 0
#endif

#if BT_BRIDGE_RUST_BOARD == 1
#include <atomic>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "../../rust/board-ffi/include/bt_bridge_board.h"
#else
#include "player.h"
#include "session.h"
#endif

namespace bridge {

struct BoardDeadline {
  bool hasDeadline;
  uint32_t at;
};

struct BoardLed {
  bool typing;
  uint8_t lastStatus;
};

class BoardBackend {
 public:
  BoardBackend(ILock& lock, IClock& clock, IEventSink& events, IHid& hid, ISignal& wake);
#if BT_BRIDGE_RUST_BOARD == 1
  uint8_t begin();
#endif
  uint8_t fastWrite(bool authenticated, const uint8_t* bytes, uint16_t len);
  void fastDisconnect();
  void control(const FrameMsg& msg);
  void onQueueOverflow();
  BoardDeadline poll();
  bool bootBusy();
  bool cancelLocal();
  BoardLed led(bool wasTyping);

 private:
  ILock& lock_;
  ISignal& wake_;
#if BT_BRIDGE_RUST_BOARD == 1
  static BoardBackend& from(void* p) { return *static_cast<BoardBackend*>(p); }
  void controlEvent(uint8_t kind);
  IClock& clock_;
  IEventSink& events_;
  IHid& hid_;
  std::atomic<TaskHandle_t> owner_{nullptr};
  const bt_board* board_ = nullptr;
#else
  uint8_t ring_[proto::RING_BYTES];
  Engine engine_;
  Session session_;
  Player player_;
#endif
};

}  // namespace bridge
