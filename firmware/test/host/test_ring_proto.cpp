// 링 버퍼, 입구 검사(R2), 이벤트 인코더, 동작 검사기
#include <cstring>

#include "actions.h"
#include "events.h"
#include "fakes.h"
#include "mini_test.h"
#include "ring_buffer.h"
#include "write_gate.h"

using namespace bridge;
using namespace bridge::test;
using namespace bridge::proto;

TEST(ring_wrap_and_peek_across_boundary) {
  uint8_t s[8];
  RingBuffer r(s, sizeof(s));
  uint8_t a[6] = {1, 2, 3, 4, 5, 6};
  CHECK(r.push(a, 6));
  uint8_t out[8];
  CHECK_EQ(r.pop(out, 5), 5u);
  uint8_t b[6] = {7, 8, 9, 10, 11, 12};
  CHECK(r.push(b, 6));  // 감싸기
  CHECK_EQ(r.size(), 7u);
  uint8_t v = 0;
  CHECK(r.peek(0, &v));
  CHECK_EQ(v, 6);
  CHECK(r.peek(3, &v));  // 경계 넘어 읽기
  CHECK_EQ(v, 9);
  CHECK(!r.peek(7, &v));
  CHECK_EQ(r.pop(out, 7), 7u);
  uint8_t want[7] = {6, 7, 8, 9, 10, 11, 12};
  CHECK(std::memcmp(out, want, 7) == 0);
  CHECK(r.empty());
}

TEST(ring_full_rejects_without_partial_write) {
  uint8_t s[4];
  RingBuffer r(s, sizeof(s));
  uint8_t a[3] = {1, 2, 3};
  CHECK(r.push(a, 3));
  CHECK(!r.push(a, 2));  // 1바이트만 남음
  CHECK_EQ(r.size(), 3u);
  CHECK(r.push(a, 1));
  CHECK_EQ(r.freeBytes(), 0u);
  CHECK_EQ(r.pop(nullptr, 10), 4u);
  CHECK(r.empty());
}

TEST(gate_length_244_245_and_auth) {
  CHECK_EQ(checkWrite(244, true), 0);
  CHECK_EQ(checkWrite(245, true), E_BAD_FRAME);
  CHECK_EQ(checkWrite(0, true), E_BAD_FRAME);
  CHECK_EQ(checkWrite(1, false), E_NOT_AUTHENTICATED);
}

TEST(gate_through_rig_244_accepted_245_rejected) {
  Rig rig;
  rig.write(fBegin(1, 1000));
  std::vector<uint8_t> p(244 - 7, OP_RELEASE_ALL);
  CHECK_EQ(rig.write(fData(1, 0, p)), 0);
  CHECK_EQ(rig.engine.receivedTotal, 237u);
  size_t before = rig.sink.events.size();
  std::vector<uint8_t> p2(245 - 7, OP_RELEASE_ALL);
  CHECK_EQ(rig.write(fData(1, 237, p2)), E_BAD_FRAME);
  CHECK_EQ(rig.sink.events.size(), before);  // 거부는 EVT 없음
  CHECK_EQ(rig.engine.receivedTotal, 237u);
}

TEST(event_encoders_layout) {
  uint8_t b[LEN_EVT_MAX];
  CHECK_EQ(encAck(b, 0x10, 0x1234, 8192), LEN_EVT_ACK);
  CHECK_EQ(toHex(b, 8), std::string("8210341200200000"));
  CHECK_EQ(encProgress(b, 0x1234, 3, 1, 8195), LEN_EVT_PROGRESS);
  CHECK_EQ(toHex(b, 15), std::string("83341203000000010000000320") + "0000");
  CHECK_EQ(encDone(b, 0x1234, DONE_CANCELLED, 6, 0), LEN_EVT_DONE);
  CHECK_EQ(toHex(b, 9), std::string("843412010600000000"));
  CHECK_EQ(encError(b, E_OFFSET, T_JOB_DATA, 0x1234, 7), LEN_EVT_ERROR);
  CHECK_EQ(toHex(b, 9), std::string("850511341207000000"));
  StatusFields s{1, 0x13, 0xff, 0x1234, 6, 8000, 0x0001, DONE_COMPLETED, 9};
  CHECK_EQ(encStatus(b, s), LEN_EVT_STATUS);
  CHECK_EQ(toHex(b, 19), std::string("860113ff341206000000401f0100") + "0009000000");
  CHECK_EQ(encHello(b, 0, 0x13, 0xff), LEN_EVT_HELLO);
  CHECK_EQ(toHex(b, 12), std::string("810100010500") + "20f4000013ff");
}

TEST(validator_known_and_unknown_ops) {
  ActionValidator v;
  size_t bad = 99;
  uint8_t ok[] = {0x01, 0x02, 0x04, 0x02, 0x3c, 0x00, 0x03, 0x04, 0x01, 0x00, 0x90};
  CHECK(v.feed(ok, sizeof(ok), &bad));
  CHECK(!v.midAction());
  CHECK_EQ(v.strokes(), 3u);
  uint8_t bad1[] = {0x03, 0x05};
  CHECK(!v.feed(bad1, sizeof(bad1), &bad));
  CHECK_EQ(bad, 1u);
}

TEST(validator_split_action_and_modifier_usage) {
  ActionValidator v;
  size_t bad = 0;
  uint8_t a[] = {0x01, 0x00};
  CHECK(v.feed(a, 2, &bad));
  CHECK(v.midAction());
  ActionValidator copy = v;
  uint8_t m[] = {0xE0};
  CHECK(!copy.feed(m, 1, &bad));  // usage 0xE0 이상 거부
  CHECK_EQ(bad, 0u);
  uint8_t g[] = {0x0a};
  CHECK(v.feed(g, 1, &bad));
  CHECK(!v.midAction());
  ActionValidator d;
  uint8_t delayHi[] = {0x02, 0xff, 0xff};  // DELAY 값은 아무거나
  CHECK(d.feed(delayHi, 3, &bad));
}
