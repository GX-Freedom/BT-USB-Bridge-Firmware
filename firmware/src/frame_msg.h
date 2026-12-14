// onWrite(NimBLE 태스크) → ControlTask 큐 메시지
#pragma once

#include <stdint.h>

#include "proto.h"

namespace bridge {

enum MsgKind : uint8_t {
  MSG_FRAME = 0,       // CMD 쓰기 한 번
  MSG_AUTHENTICATED,   // 인증 끝(암호화 + MITM)
  MSG_DISCONNECT,
  MSG_USB_STATE,
};

struct FrameMsg {
  uint8_t kind;
  uint16_t len;
  uint8_t data[proto::MAX_FRAME];
};

}  // namespace bridge
