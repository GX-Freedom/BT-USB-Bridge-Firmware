#include "player.h"

#include "actions.h"
#include "events.h"
#include "le.h"
#include "proto.h"

namespace bridge {

using namespace proto;

namespace {
constexpr uint8_t kOneshotLeadMs = 2;
}

void Player::push(uint8_t kind, uint8_t mod, uint8_t usage, uint16_t ms, uint8_t post) {
  if (opCount_ < kMaxOps) ops_[opCount_++] = Op{kind, mod, usage, post, ms};
}

void Player::applyPost(uint8_t post) {
  if (post == POST_FLIP) {
    parity_ = !parity_;
  } else if (post == POST_CAPS_FIXED) {
    capsFixed_ = true;
  }
}

// 재생 순서(docs/protocol.md 4장): mod 먼저 → lead → 키 → hold → 키 뗌 → mod 뗌 → gap.
// pressPost는 "실제 누름" 리포트 하나에만 붙는다(usage가 있으면 usage 누름, 없으면 mod 누름).
// 전환키 누름 리포트가 성공한 같은 단계에서 홀짝을 뒤집는다(그 사이 취소 검사 없음).
// [실기 확인] IME가 누를 때 바뀌는지 뗄 때 바뀌는지
void Player::pushStroke(uint8_t mod, uint8_t usage, uint8_t hold, uint8_t gap, uint8_t lead, uint8_t pressPost,
                        bool count) {
  if (mod) {
    push(K_SEND, mod, 0, 0, usage ? static_cast<uint8_t>(POST_NONE) : pressPost);
    push(K_WAIT, 0, 0, lead);
  }
  if (usage) {
    push(K_SEND, mod, usage, 0, pressPost);
    push(K_WAIT, 0, 0, hold);
    push(K_SEND, mod, 0);
  } else {
    push(K_WAIT, 0, 0, hold);
  }
  if (mod) push(K_SEND, 0, 0);
  if (count) push(K_COUNT);
  push(K_WAIT, 0, 0, gap);
}

bool Player::sendWithRetry(const KeyReport& r) {
  for (int i = 0;; ++i) {
    if (hid_.send(r)) return true;
    if (i >= HID_RETRY) return false;
    clock_.sleepMs(HID_RETRY_GAP_MS);  // R13: 재시도 사이 5~10 ms
  }
}

void Player::onHidFailure() {
  hid_.send(makeReport(0, 0));  // 키가 눌린 채로 남지 않게 한 번 더
  clearOps();
  if (phase_ == PHASE_ONESHOT) {
    LockGuard g(lock_);
    e_.oneshotPending = false;
    uint8_t b[LEN_EVT_MAX];
    sink_.emit(b, encError(b, E_HID_SEND_FAIL, T_TOGGLE_ONCE, 0, 0));
    phase_ = PHASE_IDLE;
    return;
  }
  if (phase_ == PHASE_JOB) {
    LockGuard g(lock_);
    if (e_.state == STATE_RUNNING) e_.state = STATE_FINISHING;
    endStatus_ = hid_.ready() ? DONE_ABORTED_ERROR : DONE_ABORTED_USB;
    endErr_ = E_HID_SEND_FAIL;
  } else if (endErr_ == 0) {
    endErr_ = E_HID_SEND_FAIL;  // 정리 중 실패: 상태는 그대로, 오류 코드만
  }
  phase_ = PHASE_CLEANUP;  // 남은 단계 없이 바로 마무리
}

// 잠금을 잡은 채로 부름
void Player::startJob() {
  seenSeq_ = e_.jobSeq;
  job_ = e_.job;
  parity_ = false;
  capsFixed_ = false;
  endStatus_ = DONE_COMPLETED;
  endErr_ = 0;
  lastRepConsumed_ = 0;
  lastRepPlayed_ = 0;
  lastRepAt_ = clock_.nowMs();
  phase_ = PHASE_JOB;
  if (job_.flags & JOB_FLAG_FIX_CAPSLOCK) {
    uint8_t l = hid_.leds();
    if (l != LEDS_UNKNOWN && (l & LED_CAPSLOCK)) {
      // 끄는 획을 큐에 넣기만 한다. 누름 리포트가 실제로 나간 뒤 capsFixed_를 켠다(applyPost)
      pushStroke(0, USAGE_CAPS_LOCK, job_.holdMs, job_.gapMs, job_.leadMs, POST_CAPS_FIXED, false);
    }
  }
}

// 취소·끊김·오류 정리: 모든 키 놓기 → (홀수면) 전환 1회 → CapsLock 복원 → DONE
void Player::startCleanup(uint8_t reason) {
  clearOps();
  {
    LockGuard g(lock_);
    if (e_.state == STATE_RUNNING) e_.state = STATE_FINISHING;
    endErr_ = (reason == ABORT_ERROR) ? e_.abortErr : 0;
  }
  switch (reason) {
    case ABORT_CANCEL: endStatus_ = DONE_CANCELLED; break;
    case ABORT_DISCONNECT: endStatus_ = DONE_ABORTED_DISCONNECT; break;
    case ABORT_USB: endStatus_ = DONE_ABORTED_USB; break;
    default: endStatus_ = DONE_ABORTED_ERROR; break;
  }
  push(K_SEND, 0, 0);
  if (reason != ABORT_USB) {
    if ((job_.flags & JOB_FLAG_RESTORE_MODE_ON_ABORT) && parity_) {
      pushStroke(job_.toggleMod, job_.toggleUsage, job_.holdMs, job_.gapMs, job_.leadMs, POST_FLIP, false);
    }
    if (capsFixed_) pushStroke(0, USAGE_CAPS_LOCK, job_.holdMs, job_.gapMs, job_.leadMs, POST_NONE, false);
  }
  phase_ = PHASE_CLEANUP;
}

void Player::startCompletion() {
  if (capsFixed_) pushStroke(0, USAGE_CAPS_LOCK, job_.holdMs, job_.gapMs, job_.leadMs, POST_NONE, false);
  endStatus_ = DONE_COMPLETED;
  endErr_ = 0;
  phase_ = PHASE_CLEANUP;
}

bool Player::popAction() {
  LockGuard g(lock_);
  uint8_t op = 0;
  if (!e_.ring.peek(0, &op)) return false;
  uint8_t len = actionLength(op);
  bool partialAtEnd = len != 0 && e_.ring.size() < len && e_.endReceived;
  if (len == 0 || partialAtEnd) {  // Session이 이미 막으므로 생기면 안 됨
    if (e_.requestAbort(ABORT_ERROR)) e_.abortErr = E_BAD_ACTION;
    return true;  // 다음 반복에서 중단 처리
  }
  if (e_.ring.size() < len) return false;  // 나머지 바이트가 아직 안 옴
  uint8_t a[3] = {0, 0, 0};
  e_.ring.pop(a, len);
  e_.consumedTotal += len;
  switch (op) {
    case OP_STROKE:
      pushStroke(a[1], a[2], job_.holdMs, job_.gapMs, job_.leadMs, POST_NONE, true);
      break;
    case OP_DELAY:
      push(K_WAIT, 0, 0, rd16(a + 1));
      break;
    case OP_TOGGLE:
      pushStroke(job_.toggleMod, job_.toggleUsage, job_.holdMs, job_.gapMs, job_.leadMs, POST_FLIP, true);
      break;
    case OP_RELEASE_ALL:
      push(K_SEND, 0, 0);
      break;
    default:
      break;
  }
  maybeProgress(false);
  return true;
}

void Player::finalize() {
  LockGuard g(lock_);
  maybeProgress(true);
  e_.lastJobId = job_.id;
  e_.lastJobStatus = endStatus_;
  e_.lastJobPlayed = e_.playedStrokes;
  uint8_t b[LEN_EVT_MAX];
  sink_.emit(b, encDone(b, job_.id, endStatus_, e_.playedStrokes, endErr_));
  e_.state = STATE_IDLE;
  e_.liveJob.store(JOB_ANY);
  e_.abortReq.store(ABORT_NONE);
  e_.ring.clear();
  e_.endReceived = false;
  phase_ = PHASE_IDLE;
}

// 잠금을 잡은 채로 부름. 512바이트마다 또는 변화가 있고 250 ms가 지나면 PROGRESS.
void Player::maybeProgress(bool force) {
  uint32_t now = clock_.nowMs();
  uint32_t c = e_.consumedTotal;
  uint32_t p = e_.playedStrokes;
  bool changed = (c != lastRepConsumed_) || (p != lastRepPlayed_);
  bool due = changed && !timeBefore(now, lastRepAt_ + PROGRESS_MS);
  if (!(force || (c - lastRepConsumed_) >= PROGRESS_BYTES || due)) return;
  uint8_t b[LEN_EVT_MAX];
  sink_.emit(b, encProgress(b, job_.id, c, p, e_.windowEnd()));
  lastRepConsumed_ = c;
  lastRepPlayed_ = p;
  lastRepAt_ = now;
}

PollResult Player::waitResult(bool hasOp, uint32_t at) {
  if (phase_ != PHASE_JOB) return PollResult{hasOp, at};
  LockGuard g(lock_);
  maybeProgress(false);
  bool changed = (e_.consumedTotal != lastRepConsumed_) || (e_.playedStrokes != lastRepPlayed_);
  if (changed) {
    uint32_t pd = lastRepAt_ + PROGRESS_MS;
    if (!hasOp || timeBefore(pd, at)) at = pd;
    hasOp = true;
  }
  return PollResult{hasOp, at};
}

PollResult Player::poll() {
  for (int guard = 0; guard < 512; ++guard) {
    if (phase_ == PHASE_JOB) {
      uint8_t r = e_.abortReq.load();
      if (r != ABORT_NONE) {
        startCleanup(r);
        continue;
      }
    }

    if (opIdx_ < opCount_) {
      const Op& op = ops_[opIdx_];
      switch (op.kind) {
        case K_WAIT: {
          uint32_t now = clock_.nowMs();
          if (!waiting_) {
            waiting_ = true;
            wakeAt_ = now + op.ms;
          }
          if (timeBefore(now, wakeAt_)) return waitResult(true, wakeAt_);
          waiting_ = false;
          ++opIdx_;
          break;
        }
        case K_SEND: {
          const uint8_t post = op.post;
          if (!sendWithRetry(makeReport(op.mod, op.usage))) {
            onHidFailure();
            break;
          }
          applyPost(post);  // 같은 반복 안. abortReq 검사가 사이에 끼지 않음
          ++opIdx_;
          break;
        }
        case K_COUNT: {
          LockGuard g(lock_);
          e_.playedStrokes++;
          if (phase_ == PHASE_JOB) maybeProgress(false);
          ++opIdx_;
          break;
        }
        default:
          ++opIdx_;
          break;
      }
      continue;
    }

    clearOps();
    switch (phase_) {
      case PHASE_IDLE: {
        LockGuard g(lock_);
        if (e_.state != STATE_IDLE && e_.jobSeq != seenSeq_) {
          startJob();
        } else if (e_.oneshotPending) {
          pushStroke(e_.oneshotMod, e_.oneshotUsage, e_.oneshotHold, 0, kOneshotLeadMs, POST_NONE, false);
          phase_ = PHASE_ONESHOT;
        } else {
          return PollResult{false, 0};
        }
        break;
      }
      case PHASE_ONESHOT: {
        LockGuard g(lock_);
        e_.oneshotPending = false;
        uint8_t b[LEN_EVT_MAX];
        sink_.emit(b, encAck(b, T_TOGGLE_ONCE, 0, 0));  // TOGGLE_ONCE는 실행 뒤 ACK
        phase_ = PHASE_IDLE;
        break;
      }
      case PHASE_JOB: {
        if (popAction()) break;
        bool done = false;
        {
          LockGuard g(lock_);
          done = e_.endReceived && e_.ring.empty();
        }
        if (done) {
          startCompletion();
          break;
        }
        return waitResult(false, 0);  // 데이터 기다림
      }
      case PHASE_CLEANUP:
        finalize();
        break;
    }
  }
  return PollResult{true, clock_.nowMs()};  // 할 일이 많음: 바로 다시 부르기
}

}  // namespace bridge
