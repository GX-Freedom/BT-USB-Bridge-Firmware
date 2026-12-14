// 코어가 바깥 세상과 닿는 인터페이스. 펌웨어는 Arduino/FreeRTOS로, 시험은 가짜로 구현한다.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace bridge {

// 부트 키보드 리포트에서 reserved를 뺀 값. 실제 전송은 8바이트(mod, 0, keys[6]).
struct KeyReport {
  uint8_t mod;
  uint8_t keys[6];
};

inline KeyReport makeReport(uint8_t mod, uint8_t usage) {
  KeyReport r{mod, {usage, 0, 0, 0, 0, 0}};
  return r;
}

inline bool sameReport(const KeyReport& a, const KeyReport& b) {
  if (a.mod != b.mod) return false;
  for (int i = 0; i < 6; ++i) {
    if (a.keys[i] != b.keys[i]) return false;
  }
  return true;
}

struct IHid {
  virtual ~IHid() = default;
  virtual bool ready() = 0;                    // 지금 리포트를 보낼 수 있나
  virtual bool send(const KeyReport& r) = 0;   // 전송 완료까지 기다림. 실패면 false
  virtual uint8_t usbFlags() = 0;              // F_USB_MOUNTED | F_HID_READY | F_LEDS_KNOWN | F_USB_SUSPENDED
  virtual uint8_t leds() = 0;                  // 모르면 LEDS_UNKNOWN
};

struct IClock {
  virtual ~IClock() = default;
  virtual uint32_t nowMs() = 0;
  virtual void sleepMs(uint32_t ms) = 0;       // HID 재시도 사이 대기에만 씀
};

struct IEventSink {
  virtual ~IEventSink() = default;
  virtual void emit(const uint8_t* data, size_t len) = 0;  // 구현은 직렬화해야 함(R10)
};

struct ILock {
  virtual ~ILock() = default;
  virtual void lock() = 0;
  virtual void unlock() = 0;
};

struct ISignal {
  virtual ~ISignal() = default;
  virtual void notify() = 0;                   // PlayerTask 깨우기
};

class LockGuard {
 public:
  explicit LockGuard(ILock& l) : l_(l) { l_.lock(); }
  ~LockGuard() { l_.unlock(); }
  LockGuard(const LockGuard&) = delete;
  LockGuard& operator=(const LockGuard&) = delete;

 private:
  ILock& l_;
};

struct NullLock : ILock {
  void lock() override {}
  void unlock() override {}
};

struct NullSignal : ISignal {
  void notify() override {}
};

}  // namespace bridge
