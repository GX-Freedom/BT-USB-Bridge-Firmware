// Session(ControlTask)과 Player(PlayerTask)가 함께 쓰는 상태.
// 일반 필드는 ILock으로 보호. abortReq/liveJob만 잠금 없이 원자적으로 읽고 쓴다(R9).
#pragma once

#include <atomic>
#include <stddef.h>
#include <stdint.h>

#include "proto.h"
#include "ring_buffer.h"

namespace bridge {

enum AbortReason : uint8_t {
  ABORT_NONE = 0,
  ABORT_CANCEL = 1,
  ABORT_DISCONNECT = 2,
  ABORT_USB = 3,
  ABORT_ERROR = 4,
};

struct JobParams {
  uint16_t id = 0;
  uint32_t totalBytes = 0;
  uint32_t totalStrokes = 0;
  uint8_t toggleMod = 0;
  uint8_t toggleUsage = 0;
  uint8_t holdMs = 0;
  uint8_t gapMs = 0;
  uint8_t leadMs = 0;
  uint8_t flags = 0;
};

struct Engine {
  Engine(uint8_t* ringStorage, size_t ringCapacity) : ring(ringStorage, ringCapacity) {}

  // ---- 잠금 보호 ----
  uint8_t state = proto::STATE_IDLE;
  uint32_t jobSeq = 0;           // JOB_BEGIN마다 1 증가. Player가 새 작업을 알아챔
  JobParams job;
  bool endReceived = false;
  uint32_t receivedTotal = 0;    // 링에 넣은 누계(= Mac이 보낸 누계)
  uint32_t consumedTotal = 0;    // Player가 링에서 꺼낸 누계
  uint32_t playedStrokes = 0;
  uint8_t abortErr = 0;          // ABORT_ERROR일 때 E_* 코드

  bool oneshotPending = false;   // TOGGLE_ONCE 처리 중
  uint8_t oneshotMod = 0;
  uint8_t oneshotUsage = 0;
  uint8_t oneshotHold = 0;

  uint16_t lastJobId = 0;
  uint8_t lastJobStatus = proto::DONE_NONE;
  uint32_t lastJobPlayed = 0;

  bool authenticated = false;
  RingBuffer ring;

  // ---- 잠금 없이 ----
  std::atomic<uint8_t> abortReq{ABORT_NONE};
  std::atomic<uint16_t> liveJob{proto::JOB_ANY};  // 실행 중 작업 id, 없으면 JOB_ANY

  uint32_t windowEnd() const { return consumedTotal + proto::RING_BYTES; }

  // 처음 들어온 이유만 남긴다. 이미 다른 이유가 있으면 false.
  bool requestAbort(AbortReason r) {
    uint8_t expected = ABORT_NONE;
    return abortReq.compare_exchange_strong(expected, static_cast<uint8_t>(r));
  }
};

}  // namespace bridge
