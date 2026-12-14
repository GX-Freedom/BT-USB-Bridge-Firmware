#include "board_backend.h"

#if BT_BRIDGE_RUST_BOARD == 1
#include <Arduino.h>
#include <stdlib.h>
#include <string.h>
#else
#include "write_gate.h"
#endif

namespace bridge {

#if BT_BRIDGE_RUST_BOARD == 1
static_assert(BT_BOARD_MAX_FRAME == proto::MAX_FRAME, "FrameMsg capacity");
static_assert(BT_BOARD_REPORT_BYTES == 2 + sizeof(KeyReport::keys), "USB keyboard report size");

namespace {
void checkStatus(uint8_t status) {
  if (status == BT_BOARD_OK) return;
  Serial.printf("Rust board call failed (0x%02x)\n", status);
  abort();
}

template <typename Call>
void finishControl(Call call) {
  uint8_t status;
  while ((status = call()) == BT_BOARD_BUSY) vTaskDelay(1);
  checkStatus(status);
}
}  // namespace

BoardBackend::BoardBackend(ILock& lock, IClock& clock, IEventSink& events, IHid& hid, ISignal& wake)
    : lock_(lock), wake_(wake), clock_(clock), events_(events), hid_(hid) {}

uint8_t BoardBackend::begin() {
  const bt_board_ports ports{
      this,
      [](void* p) noexcept {
        auto& self = from(p);
        self.lock_.lock();
        self.owner_.store(xTaskGetCurrentTaskHandle());
      },
      [](void* p) noexcept {
        auto& self = from(p);
        self.owner_.store(nullptr);
        self.lock_.unlock();
      },
      [](void* p) noexcept -> uint8_t { return from(p).owner_.load() == xTaskGetCurrentTaskHandle(); },
      [](void* p) noexcept { return from(p).clock_.nowMs(); },
      [](void* p, uint32_t ms) noexcept { from(p).clock_.sleepMs(ms); },
      [](void* p) noexcept -> uint8_t { return from(p).hid_.ready(); },
      [](void* p) noexcept { return from(p).hid_.usbFlags(); },
      [](void* p) noexcept { return from(p).hid_.leds(); },
      [](void* p, const uint8_t* bytes) noexcept -> uint8_t {
        KeyReport report;
        report.mod = bytes[0];
        memcpy(report.keys, bytes + 2, sizeof(report.keys));
        return from(p).hid_.send(report);
      },
      [](void* p, const uint8_t* bytes, uint16_t len) noexcept { from(p).events_.emit(bytes, len); },
      [](void* p) noexcept { from(p).wake_.notify(); },
  };
  const auto result = bt_board_init(&ports);
  if (result.status == BT_BOARD_OK) board_ = result.handle;
  return result.status;
}

uint8_t BoardBackend::fastWrite(bool authenticated, const uint8_t* bytes, uint16_t len) {
  return bt_board_fast_write(board_, authenticated, bytes, len);
}

void BoardBackend::fastDisconnect() { checkStatus(bt_board_fast_disconnect(board_)); }

void BoardBackend::controlEvent(uint8_t kind) {
  finishControl([&] { return bt_board_control_event(board_, kind); });
}

void BoardBackend::control(const FrameMsg& msg) {
  switch (msg.kind) {
    case MSG_FRAME:
      finishControl([&] { return bt_board_control_frame(board_, msg.data, msg.len); });
      break;
    case MSG_AUTHENTICATED: controlEvent(BT_BOARD_AUTHENTICATED); break;
    case MSG_DISCONNECT: controlEvent(BT_BOARD_DISCONNECTED); break;
    case MSG_USB_STATE: controlEvent(BT_BOARD_USB_CHANGED); break;
  }
}

void BoardBackend::onQueueOverflow() { controlEvent(BT_BOARD_QUEUE_OVERFLOW); }

BoardDeadline BoardBackend::poll() {
  const auto result = bt_board_poll(board_);
  checkStatus(result.status);
  return {result.has_deadline != 0, result.at_ms};
}

bool BoardBackend::bootBusy() {
  const auto result = bt_board_boot_busy(board_);
  checkStatus(result.status);
  return result.value != 0;
}

bool BoardBackend::cancelLocal() {
  const auto result = bt_board_boot_cancel(board_);
  checkStatus(result.status);
  return result.value != 0;
}

BoardLed BoardBackend::led(bool) {
  const auto result = bt_board_led(board_);
  checkStatus(result.status);
  return {result.typing != 0, result.last_status};
}

#else

BoardBackend::BoardBackend(ILock& lock, IClock& clock, IEventSink& events, IHid& hid, ISignal& wake)
    : lock_(lock), wake_(wake), engine_(ring_, sizeof(ring_)), session_(engine_, lock, events, hid, wake),
      player_(engine_, lock, events, hid, clock) {}

uint8_t BoardBackend::fastWrite(bool authenticated, const uint8_t* bytes, uint16_t len) {
  const uint8_t code = checkWrite(len, authenticated);
  if (code == 0) Session::fastPathWrite(engine_, wake_, bytes, len);
  return code;
}

void BoardBackend::fastDisconnect() { Session::fastPathDisconnect(engine_, wake_); }

void BoardBackend::control(const FrameMsg& msg) {
  switch (msg.kind) {
    case MSG_FRAME: session_.onFrame(msg.data, msg.len); break;
    case MSG_AUTHENTICATED: session_.setAuthenticated(true); break;
    case MSG_DISCONNECT: session_.onDisconnect(); break;
    case MSG_USB_STATE: session_.onUsbChanged(); break;
  }
}

void BoardBackend::onQueueOverflow() { session_.onQueueOverflow(); }

BoardDeadline BoardBackend::poll() {
  const PollResult result = player_.poll();
  return {result.hasDeadline, result.at};
}

bool BoardBackend::bootBusy() { return session_.jobActive(); }
bool BoardBackend::cancelLocal() { return session_.cancelLocal(); }

BoardLed BoardBackend::led(bool wasTyping) {
  const bool typing = engine_.liveJob.load() != proto::JOB_ANY;
  if (wasTyping && !typing) {
    LockGuard guard(lock_);
    return {false, engine_.lastJobStatus};
  }
  return {typing, proto::DONE_NONE};
}
#endif

}  // namespace bridge
