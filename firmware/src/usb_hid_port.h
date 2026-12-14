// USB 상태 + BridgeKeyboard를 코어의 IHid로 묶음
#pragma once

#include <atomic>

#include "bridge_keyboard.h"
#include "ports.h"

namespace bridge {

class UsbHidPort : public IHid {
 public:
  using ChangeFn = void (*)();

  explicit UsbHidPort(BridgeKeyboard& kb) : kb_(kb) {}
  void begin(ChangeFn onChange);  // 키보드 → USB 이벤트 → USB.begin()

  bool ready() override;
  bool send(const KeyReport& r) override;
  uint8_t usbFlags() override;
  uint8_t leds() override;

  bool mounted() const { return mounted_.load(); }
  bool suspended() const { return suspended_.load(); }

 private:
  static void onUsbEvent(void* arg, esp_event_base_t base, int32_t id, void* data);

  BridgeKeyboard& kb_;
  ChangeFn onChange_ = nullptr;
  std::atomic<bool> mounted_{false};
  std::atomic<bool> suspended_{false};
};

}  // namespace bridge
