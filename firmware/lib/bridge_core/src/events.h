// ESP -> Mac 이벤트 인코더. 반환값은 쓴 길이. out은 LEN_EVT_MAX 이상.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace bridge {

size_t encHello(uint8_t* out, uint8_t state, uint8_t flags, uint8_t leds);
size_t encAck(uint8_t* out, uint8_t ackedType, uint16_t jobId, uint32_t windowEnd);
size_t encProgress(uint8_t* out, uint16_t jobId, uint32_t consumed, uint32_t played, uint32_t windowEnd);
size_t encDone(uint8_t* out, uint16_t jobId, uint8_t status, uint32_t played, uint8_t errCode);
size_t encError(uint8_t* out, uint8_t code, uint8_t relatedType, uint16_t jobId, uint32_t detail);

struct StatusFields {
  uint8_t state;
  uint8_t flags;
  uint8_t leds;
  uint16_t curJobId;
  uint32_t played;
  uint16_t freeBytes;
  uint16_t lastJobId;
  uint8_t lastJobStatus;
  uint32_t lastJobPlayed;
};
size_t encStatus(uint8_t* out, const StatusFields& s);

}  // namespace bridge
