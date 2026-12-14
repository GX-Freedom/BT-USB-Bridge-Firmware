// 키 동작 열의 길이 계산과 검사. 동작은 DATA 프레임 경계에 걸칠 수 있어서 상태를 들고 간다.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "proto.h"

namespace bridge {

// opcode의 전체 길이. 모르는 opcode면 0.
inline uint8_t actionLength(uint8_t op) {
  switch (op) {
    case proto::OP_STROKE: return 3;
    case proto::OP_DELAY: return 3;
    case proto::OP_TOGGLE: return 1;
    case proto::OP_RELEASE_ALL: return 1;
    default: return 0;
  }
}

class ActionValidator {
 public:
  // 바이트를 이어서 검사. 잘못되면 false, badIndex에 data 안의 위치.
  // 실패해도 상태가 바뀔 수 있으니 미리 복사해 두고 검사한다(Session이 그렇게 씀).
  bool feed(const uint8_t* data, size_t n, size_t* badIndex) {
    for (size_t i = 0; i < n; ++i) {
      uint8_t b = data[i];
      if (need_ == 0) {
        uint8_t len = actionLength(b);
        if (len == 0) {
          if (badIndex) *badIndex = i;
          return false;
        }
        op_ = b;
        pos_ = 1;
        need_ = static_cast<uint8_t>(len - 1);
        if (op_ == proto::OP_STROKE || op_ == proto::OP_TOGGLE) ++strokes_;
        continue;
      }
      // STROKE의 3번째 바이트(usage)는 수정키 영역이면 안 됨
      if (op_ == proto::OP_STROKE && pos_ == 2 && b >= proto::USAGE_FIRST_MODIFIER) {
        if (badIndex) *badIndex = i;
        return false;
      }
      ++pos_;
      --need_;
    }
    return true;
  }

  bool midAction() const { return need_ != 0; }
  uint32_t strokes() const { return strokes_; }
  void reset() { *this = ActionValidator(); }

 private:
  uint8_t op_ = 0;
  uint8_t pos_ = 0;
  uint8_t need_ = 0;
  uint32_t strokes_ = 0;
};

}  // namespace bridge
