// 고정 용량 바이트 링. 저장소는 밖에서 준다. 스레드 안전하지 않음(호출자가 잠금).
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace bridge {

class RingBuffer {
 public:
  RingBuffer(uint8_t* storage, size_t capacity) : buf_(storage), cap_(capacity) {}

  size_t capacity() const { return cap_; }
  size_t size() const { return size_; }
  size_t freeBytes() const { return cap_ - size_; }
  bool empty() const { return size_ == 0; }

  bool push(const uint8_t* data, size_t n);           // 공간이 모자라면 아무것도 안 넣고 false
  bool peek(size_t index, uint8_t* out) const;        // index번째 바이트
  size_t pop(uint8_t* out, size_t n);                 // out이 nullptr이면 버림
  void clear() { head_ = tail_ = size_ = 0; }

 private:
  uint8_t* buf_;
  size_t cap_;
  size_t head_ = 0;  // 다음 읽을 위치
  size_t tail_ = 0;  // 다음 쓸 위치
  size_t size_ = 0;
};

}  // namespace bridge
