// 키 동작 재생기. 동작 하나를 작은 단계(리포트 전송·대기)로 펼쳐서 시간에 맞춰 실행한다.
// poll()은 막히지 않는다(HID 재시도 대기만 예외). 다음에 불러야 할 시각을 돌려준다.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "engine.h"
#include "ports.h"

namespace bridge {

struct PollResult {
  bool hasDeadline;   // false면 일이 생길 때까지(ISignal) 기다리면 됨
  uint32_t at;        // hasDeadline일 때 다시 부를 시각(ms)
};

class Player {
 public:
  Player(Engine& e, ILock& lock, IEventSink& sink, IHid& hid, IClock& clock)
      : e_(e), lock_(lock), sink_(sink), hid_(hid), clock_(clock) {}

  PollResult poll();

  // 시험용 들여다보기
  bool toggleParityOdd() const { return parity_; }
  bool busy() const { return phase_ != PHASE_IDLE; }

 private:
  enum Phase : uint8_t { PHASE_IDLE, PHASE_ONESHOT, PHASE_JOB, PHASE_CLEANUP };
  enum OpKind : uint8_t { K_SEND, K_WAIT, K_COUNT };
  // K_SEND 리포트가 실제로 나간 같은 단계에서 적용할 기록(그 사이에 취소 검사가 끼지 않음)
  enum PostEffect : uint8_t { POST_NONE, POST_FLIP, POST_CAPS_FIXED };
  struct Op {
    uint8_t kind;
    uint8_t mod;
    uint8_t usage;
    uint8_t post;   // PostEffect. K_SEND에서만 씀
    uint16_t ms;
  };
  static constexpr int kMaxOps = 32;

  void clearOps() { opCount_ = opIdx_ = 0; waiting_ = false; }
  void push(uint8_t kind, uint8_t mod = 0, uint8_t usage = 0, uint16_t ms = 0, uint8_t post = POST_NONE);
  void pushStroke(uint8_t mod, uint8_t usage, uint8_t hold, uint8_t gap, uint8_t lead, uint8_t pressPost, bool count);
  void applyPost(uint8_t post);
  bool sendWithRetry(const KeyReport& r);
  void onHidFailure();
  void startJob();
  void startCleanup(uint8_t reason);
  void startCompletion();
  bool popAction();           // 링에서 동작 하나를 꺼내 단계로 펼침. 없으면 false
  void finalize();
  void maybeProgress(bool force);
  PollResult waitResult(bool hasOp, uint32_t at);

  Engine& e_;
  ILock& lock_;
  IEventSink& sink_;
  IHid& hid_;
  IClock& clock_;

  Phase phase_ = PHASE_IDLE;
  Op ops_[kMaxOps];
  int opCount_ = 0;
  int opIdx_ = 0;
  bool waiting_ = false;
  uint32_t wakeAt_ = 0;

  uint32_t seenSeq_ = 0;
  JobParams job_;
  bool parity_ = false;        // 이번 작업에서 전환키를 홀수 번 눌렀나
  bool capsFixed_ = false;     // 시작할 때 CapsLock을 끄는 누름 리포트가 나갔나
  uint8_t endStatus_ = 0;
  uint8_t endErr_ = 0;

  uint32_t lastRepConsumed_ = 0;
  uint32_t lastRepPlayed_ = 0;
  uint32_t lastRepAt_ = 0;
};

}  // namespace bridge
