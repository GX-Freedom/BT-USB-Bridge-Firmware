// onWrite 입구 검사. 통과면 0, 아니면 거부 코드(E_*). 거부된 쓰기는 EVT 없이 버린다.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "proto.h"

namespace bridge {

inline uint8_t checkWrite(size_t len, bool authenticated) {
  if (!authenticated) return proto::E_NOT_AUTHENTICATED;
  if (len == 0 || len > proto::MAX_FRAME) return proto::E_BAD_FRAME;  // R2: 244 초과 거부
  return 0;
}

}  // namespace bridge
