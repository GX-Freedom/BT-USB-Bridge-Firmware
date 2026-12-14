#include "session.h"

#include "events.h"
#include "le.h"
#include "proto.h"

namespace bridge {

using namespace proto;

namespace {

uint16_t jobIdOf(const uint8_t* d, size_t n) {
  if (n >= 3 && (d[0] == T_JOB_BEGIN || d[0] == T_JOB_DATA || d[0] == T_JOB_END || d[0] == T_JOB_CANCEL)) {
    return rd16(d + 1);
  }
  return 0;
}

}  // namespace

void Session::sendError(uint8_t code, uint8_t type, uint16_t job, uint32_t detail) {
  uint8_t b[LEN_EVT_MAX];
  emit(b, encError(b, code, type, job, detail));
}

uint8_t Session::flagsLocked() {
  return static_cast<uint8_t>(hid_.usbFlags() | (e_.authenticated ? F_AUTHENTICATED : 0));
}

// 작업 중단 요청. 정리(키 놓기, 영문 복귀, DONE)는 Player가 한다.
void Session::abortLocked(AbortReason r, uint8_t err) {
  if (e_.state != STATE_RUNNING) return;
  if (e_.requestAbort(r) && r == ABORT_ERROR) e_.abortErr = err;
  e_.state = STATE_FINISHING;
  wake_.notify();
}

void Session::onFrame(const uint8_t* d, size_t n) {
  LockGuard g(lock_);
  if (n == 0 || n > MAX_FRAME) {
    sendError(E_BAD_FRAME, n ? d[0] : 0, 0, static_cast<uint32_t>(n));
    return;
  }
  size_t want = 0;
  switch (d[0]) {
    case T_HELLO: want = LEN_HELLO; break;
    case T_JOB_BEGIN: want = LEN_JOB_BEGIN; break;
    case T_JOB_DATA: want = 0; break;  // 가변 길이
    case T_JOB_END: want = LEN_JOB_END; break;
    case T_JOB_CANCEL: want = LEN_JOB_CANCEL; break;
    case T_TOGGLE_ONCE: want = LEN_TOGGLE_ONCE; break;
    case T_STATUS_QUERY: want = LEN_STATUS_QUERY; break;
    default:
      sendError(E_BAD_FRAME, d[0], 0, static_cast<uint32_t>(n));
      return;
  }
  bool badLen = want ? (n != want) : (n < DATA_HEADER + 1);
  if (badLen) {
    sendError(E_BAD_FRAME, d[0], jobIdOf(d, n), static_cast<uint32_t>(n));
    return;
  }
  switch (d[0]) {
    case T_HELLO: onHello(d, n); break;
    case T_JOB_BEGIN: onBegin(d, n); break;
    case T_JOB_DATA: onData(d, n); break;
    case T_JOB_END: onEnd(d, n); break;
    case T_JOB_CANCEL: onCancel(d, n); break;
    case T_TOGGLE_ONCE: onToggleOnce(d, n); break;
    case T_STATUS_QUERY: onStatus(); break;
    default: break;
  }
}

void Session::onHello(const uint8_t* d, size_t) {
  if (d[1] != PROTO_VERSION) sendError(E_PROTO_VERSION, T_HELLO, 0, d[1]);
  uint8_t b[LEN_EVT_MAX];
  emit(b, encHello(b, e_.state, flagsLocked(), hid_.leds()));
}

void Session::onBegin(const uint8_t* d, size_t) {
  uint16_t id = rd16(d + 1);
  if (e_.state != STATE_IDLE || e_.oneshotPending) {
    sendError(E_BUSY, T_JOB_BEGIN, id, e_.state != STATE_IDLE ? e_.job.id : JOB_ANY);
    return;
  }
  if (id == JOB_ANY) {
    sendError(E_JOB_ID, T_JOB_BEGIN, id, 0);
    return;
  }
  if (d[12] >= USAGE_FIRST_MODIFIER) {  // 전환키 usage도 수정키 영역 금지
    sendError(E_BAD_ACTION, T_JOB_BEGIN, id, d[12]);
    return;
  }
  if (!hid_.ready()) {
    sendError(E_USB_NOT_READY, T_JOB_BEGIN, id, hid_.usbFlags());
    return;
  }
  JobParams j;
  j.id = id;
  j.totalBytes = rd32(d + 3);
  j.totalStrokes = rd32(d + 7);
  j.toggleMod = d[11];
  j.toggleUsage = d[12];
  j.holdMs = d[13];
  j.gapMs = d[14];
  j.leadMs = d[15];
  j.flags = d[16];

  e_.job = j;
  e_.jobSeq++;
  e_.endReceived = false;
  e_.receivedTotal = 0;
  e_.consumedTotal = 0;
  e_.playedStrokes = 0;
  e_.abortErr = 0;
  e_.ring.clear();
  validator_.reset();
  e_.abortReq.store(ABORT_NONE);  // 지난 작업에 늦게 온 취소 흔적 지우기
  e_.liveJob.store(id);
  e_.state = STATE_RUNNING;

  uint8_t b[LEN_EVT_MAX];
  emit(b, encAck(b, T_JOB_BEGIN, id, e_.windowEnd()));
  wake_.notify();
}

void Session::onData(const uint8_t* d, size_t n) {
  uint16_t id = rd16(d + 1);
  uint32_t offset = rd32(d + 3);
  const uint8_t* payload = d + DATA_HEADER;
  size_t plen = n - DATA_HEADER;

  if (e_.state != STATE_RUNNING || id != e_.job.id) {
    sendError(E_JOB_ID, T_JOB_DATA, id, e_.state == STATE_IDLE ? JOB_ANY : e_.job.id);
    return;
  }
  if (e_.endReceived) {
    sendError(E_BAD_FRAME, T_JOB_DATA, id, offset);
    return;
  }
  if (offset != e_.receivedTotal) {
    sendError(E_OFFSET, T_JOB_DATA, id, e_.receivedTotal);
    abortLocked(ABORT_ERROR, E_OFFSET);
    return;
  }
  uint64_t end = static_cast<uint64_t>(offset) + plen;
  if (end > e_.windowEnd()) {
    sendError(E_OVERFLOW, T_JOB_DATA, id, e_.windowEnd());
    abortLocked(ABORT_ERROR, E_OVERFLOW);
    return;
  }
  if (end > e_.job.totalBytes) {
    sendError(E_LENGTH_MISMATCH, T_JOB_DATA, id, e_.job.totalBytes);
    abortLocked(ABORT_ERROR, E_LENGTH_MISMATCH);
    return;
  }
  // 모르는 opcode·수정키 usage는 링에 넣기 전에 거부(R8)
  ActionValidator v = validator_;
  size_t bad = 0;
  if (!v.feed(payload, plen, &bad)) {
    sendError(E_BAD_ACTION, T_JOB_DATA, id, offset + static_cast<uint32_t>(bad));
    abortLocked(ABORT_ERROR, E_BAD_ACTION);
    return;
  }
  if (!e_.ring.push(payload, plen)) {  // 창 검사를 통과했으면 생기지 않음
    sendError(E_OVERFLOW, T_JOB_DATA, id, e_.windowEnd());
    abortLocked(ABORT_ERROR, E_OVERFLOW);
    return;
  }
  validator_ = v;
  e_.receivedTotal += static_cast<uint32_t>(plen);
  wake_.notify();
}

void Session::onEnd(const uint8_t* d, size_t) {
  uint16_t id = rd16(d + 1);
  uint32_t total = rd32(d + 3);
  if (e_.state != STATE_RUNNING || id != e_.job.id) {
    sendError(E_JOB_ID, T_JOB_END, id, e_.state == STATE_IDLE ? JOB_ANY : e_.job.id);
    return;
  }
  if (e_.endReceived) return;  // 같은 END 두 번은 무시
  if (total != e_.job.totalBytes || total != e_.receivedTotal) {
    sendError(E_LENGTH_MISMATCH, T_JOB_END, id, e_.receivedTotal);
    abortLocked(ABORT_ERROR, E_LENGTH_MISMATCH);
    return;
  }
  if (validator_.midAction()) {  // 링 끝에 반쪽 동작이 남음(R8)
    sendError(E_BAD_ACTION, T_JOB_END, id, e_.receivedTotal);
    abortLocked(ABORT_ERROR, E_BAD_ACTION);
    return;
  }
  e_.endReceived = true;
  wake_.notify();
}

void Session::onCancel(const uint8_t* d, size_t) {
  uint16_t id = rd16(d + 1);
  bool match = (id == JOB_ANY || id == e_.job.id);
  if (e_.state == STATE_RUNNING && match) {
    abortLocked(ABORT_CANCEL, 0);
    return;
  }
  if (e_.state == STATE_FINISHING && match) return;  // 이미 정리 중, DONE이 곧 감
  sendError(E_JOB_ID, T_JOB_CANCEL, id, e_.state == STATE_IDLE ? JOB_ANY : e_.job.id);
}

void Session::onToggleOnce(const uint8_t* d, size_t) {
  if (e_.state != STATE_IDLE || e_.oneshotPending) {
    sendError(E_BUSY, T_TOGGLE_ONCE, 0, e_.state != STATE_IDLE ? e_.job.id : JOB_ANY);
    return;
  }
  if (d[2] >= USAGE_FIRST_MODIFIER) {
    sendError(E_BAD_ACTION, T_TOGGLE_ONCE, 0, d[2]);
    return;
  }
  if (!hid_.ready()) {
    sendError(E_USB_NOT_READY, T_TOGGLE_ONCE, 0, hid_.usbFlags());
    return;
  }
  e_.oneshotPending = true;
  e_.oneshotMod = d[1];
  e_.oneshotUsage = d[2];
  e_.oneshotHold = d[3];
  wake_.notify();  // ACK는 Player가 실행을 마친 뒤 보냄
}

void Session::onStatus() {
  bool idle = (e_.state == STATE_IDLE);
  StatusFields s;
  s.state = e_.state;
  s.flags = flagsLocked();
  s.leds = hid_.leds();
  s.curJobId = idle ? JOB_ANY : e_.job.id;
  s.played = idle ? 0 : e_.playedStrokes;
  // R6: Mac은 window_end = 질의를 보낸 시점의 송신 누계 + free_bytes 로 창을 되살린다
  s.freeBytes = static_cast<uint16_t>(idle ? RING_BYTES : RING_BYTES - (e_.receivedTotal - e_.consumedTotal));
  s.lastJobId = e_.lastJobId;
  s.lastJobStatus = e_.lastJobStatus;
  s.lastJobPlayed = e_.lastJobPlayed;
  uint8_t b[LEN_EVT_MAX];
  emit(b, encStatus(b, s));
}

void Session::setAuthenticated(bool on) {
  LockGuard g(lock_);
  e_.authenticated = on;
}

void Session::onDisconnect() {
  LockGuard g(lock_);
  e_.authenticated = false;
  abortLocked(ABORT_DISCONNECT, 0);
}

void Session::onUsbChanged() {
  LockGuard g(lock_);
  uint8_t f = hid_.usbFlags();
  bool up = (f & F_USB_MOUNTED) && !(f & F_USB_SUSPENDED);
  if (!up) abortLocked(ABORT_USB, 0);
}

void Session::onQueueOverflow() {
  LockGuard g(lock_);
  sendError(E_QUEUE_FULL, 0, e_.state == STATE_IDLE ? JOB_ANY : e_.job.id, 0);
  abortLocked(ABORT_ERROR, E_QUEUE_FULL);
}

bool Session::cancelLocal() {
  LockGuard g(lock_);
  if (e_.state != STATE_RUNNING) return false;
  abortLocked(ABORT_CANCEL, 0);
  return true;
}

// 작업 RUNNING/FINISHING 또는 TOGGLE_ONCE 대기 중이면 true(BOOT 판정에 씀)
bool Session::jobActive() {
  LockGuard g(lock_);
  return e_.state != STATE_IDLE || e_.oneshotPending;
}

void Session::fastPathWrite(Engine& e, ISignal& wake, const uint8_t* d, size_t n) {
  if (n != LEN_JOB_CANCEL || d[0] != T_JOB_CANCEL) return;
  uint16_t id = rd16(d + 1);
  uint16_t live = e.liveJob.load();
  if (live == JOB_ANY) return;
  if (id == JOB_ANY || id == live) {
    e.requestAbort(ABORT_CANCEL);
    wake.notify();
  }
}

void Session::fastPathDisconnect(Engine& e, ISignal& wake) {
  if (e.liveJob.load() == JOB_ANY) return;
  e.requestAbort(ABORT_DISCONNECT);
  wake.notify();
}

}  // namespace bridge
