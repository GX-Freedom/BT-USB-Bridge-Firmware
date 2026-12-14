#include "events.h"

#include "le.h"
#include "proto.h"

namespace bridge {

using namespace proto;

size_t encHello(uint8_t* o, uint8_t state, uint8_t flags, uint8_t leds) {
  o[0] = EVT_HELLO;
  o[1] = PROTO_VERSION;
  o[2] = FW_MAJOR;
  o[3] = FW_MINOR;
  o[4] = FW_PATCH;
  wr16(o + 5, static_cast<uint16_t>(RING_BYTES));
  wr16(o + 7, static_cast<uint16_t>(MAX_FRAME));
  o[9] = state;
  o[10] = flags;
  o[11] = leds;
  return LEN_EVT_HELLO;
}

size_t encAck(uint8_t* o, uint8_t ackedType, uint16_t jobId, uint32_t windowEnd) {
  o[0] = EVT_ACK;
  o[1] = ackedType;
  wr16(o + 2, jobId);
  wr32(o + 4, windowEnd);
  return LEN_EVT_ACK;
}

size_t encProgress(uint8_t* o, uint16_t jobId, uint32_t consumed, uint32_t played, uint32_t windowEnd) {
  o[0] = EVT_PROGRESS;
  wr16(o + 1, jobId);
  wr32(o + 3, consumed);
  wr32(o + 7, played);
  wr32(o + 11, windowEnd);
  return LEN_EVT_PROGRESS;
}

size_t encDone(uint8_t* o, uint16_t jobId, uint8_t status, uint32_t played, uint8_t errCode) {
  o[0] = EVT_DONE;
  wr16(o + 1, jobId);
  o[3] = status;
  wr32(o + 4, played);
  o[8] = errCode;
  return LEN_EVT_DONE;
}

size_t encError(uint8_t* o, uint8_t code, uint8_t relatedType, uint16_t jobId, uint32_t detail) {
  o[0] = EVT_ERROR;
  o[1] = code;
  o[2] = relatedType;
  wr16(o + 3, jobId);
  wr32(o + 5, detail);
  return LEN_EVT_ERROR;
}

size_t encStatus(uint8_t* o, const StatusFields& s) {
  o[0] = EVT_STATUS;
  o[1] = s.state;
  o[2] = s.flags;
  o[3] = s.leds;
  wr16(o + 4, s.curJobId);
  wr32(o + 6, s.played);
  wr16(o + 10, s.freeBytes);
  wr16(o + 12, s.lastJobId);
  o[14] = s.lastJobStatus;
  wr32(o + 15, s.lastJobPlayed);
  return LEN_EVT_STATUS;
}

}  // namespace bridge
