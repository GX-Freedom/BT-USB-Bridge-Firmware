#include "ring_buffer.h"

#include <string.h>

namespace bridge {

bool RingBuffer::push(const uint8_t* data, size_t n) {
  if (n > freeBytes()) return false;
  size_t first = cap_ - tail_;
  if (first > n) first = n;
  memcpy(buf_ + tail_, data, first);
  memcpy(buf_, data + first, n - first);
  tail_ = (tail_ + n) % cap_;
  size_ += n;
  return true;
}

bool RingBuffer::peek(size_t index, uint8_t* out) const {
  if (index >= size_) return false;
  *out = buf_[(head_ + index) % cap_];
  return true;
}

size_t RingBuffer::pop(uint8_t* out, size_t n) {
  if (n > size_) n = size_;
  size_t first = cap_ - head_;
  if (first > n) first = n;
  if (out != nullptr) {
    memcpy(out, buf_ + head_, first);
    memcpy(out + first, buf_, n - first);
  }
  head_ = (head_ + n) % cap_;
  size_ -= n;
  return n;
}

}  // namespace bridge
