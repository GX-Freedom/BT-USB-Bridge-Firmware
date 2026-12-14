// 호스트 시험용 가짜 구현과 묶음(Rig). harness도 같은 Rig를 쓴다.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "engine.h"
#include "le.h"
#include "player.h"
#include "ports.h"
#include "proto.h"
#include "session.h"
#include "write_gate.h"

namespace bridge {
namespace test {

struct FakeClock : IClock {
  uint32_t now = 1000;
  uint32_t slept = 0;
  uint32_t nowMs() override { return now; }
  void sleepMs(uint32_t ms) override {
    now += ms;
    slept += ms;
  }
};

struct FakeHid : IHid {
  bool mounted = true;
  bool suspended = false;
  uint8_t ledByte = proto::LEDS_UNKNOWN;
  int failNext = 0;          // 다음 n번 send 실패
  bool failAlways = false;
  int attempts = 0;
  std::vector<KeyReport> sent;
  std::vector<uint32_t> sentAt;
  IClock* clock = nullptr;
  std::function<void(const KeyReport&)> onSent;

  bool ready() override { return mounted && !suspended; }
  bool send(const KeyReport& r) override {
    ++attempts;
    if (!ready() || failAlways) return false;
    if (failNext > 0) {
      --failNext;
      return false;
    }
    sent.push_back(r);
    sentAt.push_back(clock ? clock->nowMs() : 0);
    if (onSent) onSent(r);
    return true;
  }
  uint8_t usbFlags() override {
    uint8_t f = 0;
    if (mounted) f |= proto::F_USB_MOUNTED;
    if (ready()) f |= proto::F_HID_READY;
    if (ledByte != proto::LEDS_UNKNOWN) f |= proto::F_LEDS_KNOWN;
    if (suspended) f |= proto::F_USB_SUSPENDED;
    return f;
  }
  uint8_t leds() override { return ledByte; }
};

struct FakeSink : IEventSink {
  bool connected = true;     // 끊기면 notify를 못 보냄
  std::vector<std::vector<uint8_t>> events;
  std::function<void(const uint8_t*, size_t)> onEmit;
  void emit(const uint8_t* d, size_t n) override {
    if (!connected) return;
    events.emplace_back(d, d + n);
    if (onEmit) onEmit(d, n);
  }
};

struct CountingSignal : ISignal {
  int count = 0;
  void notify() override { ++count; }
};

inline std::vector<uint8_t> fromHex(const std::string& s) {
  std::vector<uint8_t> out;
  int hi = -1;
  for (char c : s) {
    int v;
    if (c >= '0' && c <= '9') v = c - '0';
    else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
    else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
    else continue;  // 공백 허용
    if (hi < 0) {
      hi = v;
    } else {
      out.push_back(static_cast<uint8_t>(hi * 16 + v));
      hi = -1;
    }
  }
  return out;
}

inline std::string toHex(const uint8_t* d, size_t n) {
  static const char* k = "0123456789abcdef";
  std::string s;
  for (size_t i = 0; i < n; ++i) {
    s += k[d[i] >> 4];
    s += k[d[i] & 15];
  }
  return s;
}

inline std::string reportHex(const KeyReport& r) {
  uint8_t b[8] = {r.mod, 0, r.keys[0], r.keys[1], r.keys[2], r.keys[3], r.keys[4], r.keys[5]};
  return toHex(b, 8);
}

// 펌웨어와 같은 배선: onWrite(검사 + 빠른 취소) → Session, 시간은 FakeClock으로 Player 진행
struct Rig {
  uint8_t storage[proto::RING_BYTES];
  Engine engine{storage, sizeof(storage)};
  NullLock lock;
  FakeClock clock;
  FakeHid hid;
  FakeSink sink;
  CountingSignal signal;
  Session session{engine, lock, sink, hid, signal};
  Player player{engine, lock, sink, hid, clock};

  Rig() {
    hid.clock = &clock;
    session.setAuthenticated(true);
  }

  // BLE 쓰기 한 번. 거부면 E_* 코드, 통과면 0
  uint8_t write(const std::vector<uint8_t>& f, bool authenticated = true) {
    uint8_t code = checkWrite(f.size(), authenticated);
    if (code) return code;
    Session::fastPathWrite(engine, signal, f.data(), f.size());
    session.onFrame(f.data(), f.size());
    return 0;
  }
  uint8_t writeHex(const std::string& h) { return write(fromHex(h)); }

  void disconnect() {
    Session::fastPathDisconnect(engine, signal);
    sink.connected = false;
    session.onDisconnect();
  }
  void reconnect() {
    sink.connected = true;
    session.setAuthenticated(true);
  }

  // 가상 시계를 ms만큼 진행하며 Player 재생
  void advance(uint32_t ms) {
    uint32_t target = clock.now + ms;
    for (int guard = 0; guard < 10000000; ++guard) {
      PollResult r = player.poll();
      if (!r.hasDeadline || timeBefore(target, r.at)) break;
      if (timeBefore(clock.now, r.at)) clock.now = r.at;
    }
    if (timeBefore(clock.now, target)) clock.now = target;
    player.poll();
  }

  // 일이 끝날 때까지(최대 limit ms) 진행
  void runToIdle(uint32_t limitMs = 600000) {
    uint32_t end = clock.now + limitMs;
    while (timeBefore(clock.now, end)) {
      advance(50);
      if (!player.busy() && engine.state == proto::STATE_IDLE && !engine.oneshotPending) break;
    }
  }

  std::vector<uint8_t> lastEvent() const { return sink.events.empty() ? std::vector<uint8_t>() : sink.events.back(); }
  int countEvents(uint8_t type) const {
    int n = 0;
    for (auto& e : sink.events)
      if (!e.empty() && e[0] == type) ++n;
    return n;
  }
  const std::vector<uint8_t>* findEvent(uint8_t type) const {
    for (auto& e : sink.events)
      if (!e.empty() && e[0] == type) return &e;
    return nullptr;
  }
};

// ---- 프레임 만들기 ----
inline std::vector<uint8_t> fBegin(uint16_t id, uint32_t total, uint32_t strokes = 0, uint8_t mod = 0x40,
                                   uint8_t usage = 0, uint8_t hold = 10, uint8_t gap = 10, uint8_t lead = 2,
                                   uint8_t flags = proto::JOB_FLAG_RESTORE_MODE_ON_ABORT) {
  std::vector<uint8_t> f(17);
  f[0] = proto::T_JOB_BEGIN;
  wr16(&f[1], id);
  wr32(&f[3], total);
  wr32(&f[7], strokes);
  f[11] = mod;
  f[12] = usage;
  f[13] = hold;
  f[14] = gap;
  f[15] = lead;
  f[16] = flags;
  return f;
}

inline std::vector<uint8_t> fData(uint16_t id, uint32_t off, const std::vector<uint8_t>& payload) {
  std::vector<uint8_t> f(7);
  f[0] = proto::T_JOB_DATA;
  wr16(&f[1], id);
  wr32(&f[3], off);
  f.insert(f.end(), payload.begin(), payload.end());
  return f;
}

inline std::vector<uint8_t> fEnd(uint16_t id, uint32_t total) {
  std::vector<uint8_t> f(7);
  f[0] = proto::T_JOB_END;
  wr16(&f[1], id);
  wr32(&f[3], total);
  return f;
}

inline std::vector<uint8_t> fCancel(uint16_t id) {
  std::vector<uint8_t> f(3);
  f[0] = proto::T_JOB_CANCEL;
  wr16(&f[1], id);
  return f;
}

// 동작 열을 한 번에 보내는 작업(BEGIN + DATA 조각들 + END)
inline void sendJob(Rig& rig, uint16_t id, const std::vector<uint8_t>& actions,
                    uint8_t flags = proto::JOB_FLAG_RESTORE_MODE_ON_ABORT, uint8_t mod = 0x40, uint8_t usage = 0,
                    uint8_t hold = 10, uint8_t gap = 10, uint8_t lead = 2, bool withEnd = true) {
  rig.write(fBegin(id, static_cast<uint32_t>(actions.size()), 0, mod, usage, hold, gap, lead, flags));
  size_t room = proto::MAX_FRAME - proto::DATA_HEADER;
  for (size_t off = 0; off < actions.size(); off += room) {
    size_t n = actions.size() - off < room ? actions.size() - off : room;
    rig.write(fData(id, static_cast<uint32_t>(off),
                    std::vector<uint8_t>(actions.begin() + static_cast<long>(off),
                                         actions.begin() + static_cast<long>(off + n))));
  }
  if (withEnd) rig.write(fEnd(id, static_cast<uint32_t>(actions.size())));
}

inline std::vector<std::string> reportList(const FakeHid& hid) {
  std::vector<std::string> v;
  for (auto& r : hid.sent) v.push_back(reportHex(r));
  return v;
}

}  // namespace test
}  // namespace bridge
