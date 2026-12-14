// PIN 자리: 바른 값만 통과하고 하나라도 어긋나면 0
#include <string.h>

#include "le.h"
#include "mini_test.h"
#include "pin_slot.h"

using namespace bridge;

namespace {

struct Slot {
  uint8_t b[kPinSlotSize];
};

Slot make(uint32_t passkey, uint32_t version = 1) {
  Slot s;
  memcpy(s.b, "BTUB", 4);
  wr32(s.b + 4, version);
  wr32(s.b + 8, passkey);
  wr32(s.b + 12, ~passkey);
  return s;
}

}  // namespace

TEST(pin_slot_shared_vector) {  // 앱(Rust) 시험과 같은 바이트
  const uint8_t v[kPinSlotSize] = {0x42, 0x54, 0x55, 0x42, 0x01, 0x00, 0x00, 0x00,
                                   0xF1, 0xFB, 0x09, 0x00, 0x0E, 0x04, 0xF6, 0xFF};
  CHECK_EQ(pinFromSlot(v), 654321u);
  CHECK(memcmp(make(654321).b, v, sizeof(v)) == 0);
}

TEST(pin_slot_passkey_range) {
  CHECK_EQ(pinFromSlot(make(100000).b), 100000u);
  CHECK_EQ(pinFromSlot(make(999999).b), 999999u);
  CHECK_EQ(pinFromSlot(make(99999).b), 0u);
  CHECK_EQ(pinFromSlot(make(1000000).b), 0u);
  CHECK_EQ(pinFromSlot(make(123456).b), 0u);
}

TEST(pin_slot_bad_version) {
  CHECK_EQ(pinFromSlot(make(654321, 0).b), 0u);
  CHECK_EQ(pinFromSlot(make(654321, 2).b), 0u);
}

TEST(pin_slot_any_flipped_bit_rejected) {
  for (size_t bit = 0; bit < kPinSlotSize * 8; ++bit) {
    Slot s = make(654321);
    s.b[bit / 8] ^= static_cast<uint8_t>(1u << (bit % 8));
    CHECK_EQ(pinFromSlot(s.b), 0u);
  }
}

TEST(pin_slot_blank_flash) {
  Slot s;
  memset(s.b, 0xFF, sizeof(s.b));
  CHECK_EQ(pinFromSlot(s.b), 0u);
  memset(s.b, 0, sizeof(s.b));
  CHECK_EQ(pinFromSlot(s.b), 0u);
}
