// Session: 프레임 검사, 크레딧 창, 취소, 끊김, END 검사(R8), 모르는 opcode
#include "fakes.h"
#include "mini_test.h"

using namespace bridge;
using namespace bridge::test;
using namespace bridge::proto;

namespace {
std::string hexOf(const std::vector<uint8_t>& v) { return toHex(v.data(), v.size()); }
uint8_t errCode(const std::vector<uint8_t>& e) { return e.size() == LEN_EVT_ERROR && e[0] == EVT_ERROR ? e[1] : 0; }
}  // namespace

TEST(hello_reply_fields) {
  Rig rig;
  CHECK_EQ(rig.writeHex("0101"), 0);
  CHECK_EQ(hexOf(rig.lastEvent()), std::string("8101000105") + "0020" + "f400" + "00" + "13" + "ff");
}

TEST(hello_wrong_version_sends_error_then_hello) {
  Rig rig;
  rig.writeHex("0102");
  CHECK_EQ(rig.sink.events.size(), 2u);
  CHECK_EQ(hexOf(rig.sink.events[0]), std::string("850201000002000000"));
  CHECK_EQ(rig.sink.events[1][0], EVT_HELLO);
}

TEST(golden_frames_6_6_accepted_and_completed) {
  Rig rig;
  rig.writeHex("10 34 12 14 00 00 00 06 00 00 00 40 00 0A 0A 02 03");
  CHECK_EQ(hexOf(rig.lastEvent()), std::string("8210341200200000"));
  rig.writeHex("11 34 12 00 00 00 00 03 02 3C 00 01 00 0A 01 00 0E 01 00 16 03 02 3C 00 01 00 04");
  rig.writeHex("12 34 12 14 00 00 00");
  CHECK_EQ(rig.engine.receivedTotal, 20u);
  rig.runToIdle();
  auto done = rig.lastEvent();
  CHECK_EQ(hexOf(done), std::string("843412000600000000"));  // COMPLETED, 6획
}

TEST(begin_busy_keeps_current_job) {
  Rig rig;
  rig.write(fBegin(1, 10));
  rig.write(fBegin(2, 10));
  CHECK_EQ(hexOf(rig.lastEvent()), std::string("850310020001000000"));
  CHECK_EQ(rig.engine.job.id, 1);
  CHECK_EQ(rig.engine.state, STATE_RUNNING);
}

TEST(begin_usb_not_ready) {
  Rig rig;
  rig.hid.mounted = false;
  rig.write(fBegin(5, 3));
  CHECK_EQ(errCode(rig.lastEvent()), E_USB_NOT_READY);
  CHECK_EQ(rig.engine.state, STATE_IDLE);
}

TEST(begin_job_any_and_modifier_toggle_rejected) {
  Rig rig;
  rig.write(fBegin(JOB_ANY, 3));
  CHECK_EQ(errCode(rig.lastEvent()), E_JOB_ID);
  rig.write(fBegin(1, 3, 0, 0, 0xE6));
  CHECK_EQ(errCode(rig.lastEvent()), E_BAD_ACTION);
  CHECK_EQ(rig.engine.state, STATE_IDLE);
}

TEST(data_wrong_job_ignored_job_continues) {
  Rig rig;
  rig.write(fBegin(1, 3));
  rig.write(fData(9, 0, {0x01, 0x00, 0x04}));
  CHECK_EQ(errCode(rig.lastEvent()), E_JOB_ID);
  CHECK_EQ(rig.engine.state, STATE_RUNNING);
  rig.write(fData(1, 0, {0x01, 0x00, 0x04}));
  rig.write(fEnd(1, 3));
  rig.runToIdle();
  CHECK_EQ(rig.lastEvent()[3], DONE_COMPLETED);
}

TEST(data_offset_mismatch_aborts) {
  Rig rig;
  rig.write(fBegin(1, 6));
  rig.write(fData(1, 3, {0x01, 0x00, 0x04}));
  auto e = rig.lastEvent();
  CHECK_EQ(hexOf(e), std::string("850511010000000000"));
  CHECK_EQ(rig.engine.state, STATE_FINISHING);
  rig.runToIdle();
  CHECK_EQ(hexOf(rig.lastEvent()), std::string("840100040000000005"));  // ABORTED_ERROR, err=E_OFFSET
}

TEST(credit_window_exact_fill_then_overflow) {
  Rig rig;
  rig.write(fBegin(1, 20000));
  uint32_t off = 0;
  while (off < RING_BYTES) {
    uint32_t n = RING_BYTES - off < 237 ? RING_BYTES - off : 237;
    CHECK_EQ(rig.write(fData(1, off, std::vector<uint8_t>(n, OP_RELEASE_ALL))), 0);
    off += n;
  }
  CHECK_EQ(rig.engine.receivedTotal, RING_BYTES);
  CHECK_EQ(rig.countEvents(EVT_ERROR), 0);
  rig.write(fData(1, off, {OP_RELEASE_ALL}));
  CHECK_EQ(hexOf(rig.lastEvent()), std::string("850611010000200000"));  // detail = window_end 8192
  rig.runToIdle();
  CHECK_EQ(rig.lastEvent()[3], DONE_ABORTED_ERROR);
  CHECK_EQ(rig.lastEvent()[8], E_OVERFLOW);
}

TEST(credit_window_moves_with_consumption) {
  Rig rig;
  // STROKE 3바이트 x 2731 = 8193 > 8192 이므로 창이 막혔다가 열리는지 본다
  std::vector<uint8_t> acts;
  for (int i = 0; i < 2800; ++i) {
    acts.push_back(0x01);
    acts.push_back(0x00);
    acts.push_back(0x04);
  }
  rig.write(fBegin(7, static_cast<uint32_t>(acts.size()), 2800, 0x40, 0, 1, 1, 1, 1));
  uint32_t off = 0;
  uint32_t windowEnd = RING_BYTES;
  int guard = 0;
  while (off < acts.size() && guard++ < 100000) {
    // Mac처럼 창 안에서만 보냄(동작 경계 맞춤)
    uint32_t room = windowEnd - off;
    uint32_t n = static_cast<uint32_t>(acts.size()) - off;
    if (n > 237) n = 237;
    if (n > room) n = room;
    n -= n % 3;
    if (n == 0) {
      rig.advance(20);
      for (auto& e : rig.sink.events)
        if (e[0] == EVT_PROGRESS) windowEnd = rd32(&e[11]);
      continue;
    }
    std::vector<uint8_t> p(acts.begin() + off, acts.begin() + off + n);
    CHECK_EQ(rig.write(fData(7, off, p)), 0);
    off += n;
  }
  rig.write(fEnd(7, static_cast<uint32_t>(acts.size())));
  rig.runToIdle();
  CHECK_EQ(rig.countEvents(EVT_ERROR), 0);
  CHECK_EQ(hexOf(rig.lastEvent()), std::string("84070000f00a000000"));
  CHECK_EQ(rig.hid.sent.size(), 5600u);
  // 모든 PROGRESS의 window_end = consumed + 8192
  for (auto& e : rig.sink.events) {
    if (e[0] != EVT_PROGRESS) continue;
    CHECK_EQ(rd32(&e[11]), rd32(&e[3]) + RING_BYTES);
  }
}

TEST(end_length_mismatch_aborts) {
  Rig rig;
  rig.write(fBegin(1, 6));
  rig.write(fData(1, 0, {0x01, 0x00, 0x04}));
  rig.write(fEnd(1, 6));
  CHECK_EQ(hexOf(rig.lastEvent()), std::string("850b12010003000000"));
  rig.runToIdle();
  CHECK_EQ(rig.lastEvent()[8], E_LENGTH_MISMATCH);
}

TEST(end_with_incomplete_action_aborts_R8) {
  Rig rig;
  rig.write(fBegin(1, 2));
  rig.write(fData(1, 0, {0x01, 0x00}));
  rig.write(fEnd(1, 2));
  CHECK_EQ(hexOf(rig.lastEvent()), std::string("850912010002000000"));
  rig.runToIdle();
  CHECK_EQ(rig.lastEvent()[0], EVT_DONE);
  CHECK_EQ(rig.lastEvent()[3], DONE_ABORTED_ERROR);
  CHECK_EQ(rig.lastEvent()[8], E_BAD_ACTION);
}

TEST(unknown_opcode_rejected_at_data_time) {
  Rig rig;
  rig.write(fBegin(1, 10));
  rig.write(fData(1, 0, {0x01, 0x00, 0x04}));
  rig.write(fData(1, 3, {0x04, 0x07}));
  CHECK_EQ(hexOf(rig.lastEvent()), std::string("850911010004000000"));  // detail = 절대 위치 4
  CHECK_EQ(rig.engine.receivedTotal, 3u);  // 거부된 프레임은 링에 안 들어감
  rig.runToIdle();
  CHECK_EQ(rig.lastEvent()[8], E_BAD_ACTION);
}

TEST(modifier_usage_across_frames_rejected) {
  Rig rig;
  rig.write(fBegin(1, 3));
  rig.write(fData(1, 0, {0x01, 0x00}));
  rig.write(fData(1, 2, {0xE1}));
  CHECK_EQ(errCode(rig.lastEvent()), E_BAD_ACTION);
}

TEST(action_split_across_frames_plays) {
  Rig rig;
  rig.write(fBegin(1, 3, 1, 0x40, 0, 10, 10, 2, 0));
  rig.write(fData(1, 0, {0x01, 0x00}));
  rig.advance(100);
  CHECK_EQ(rig.hid.sent.size(), 0u);  // 반쪽 동작은 기다림
  rig.write(fData(1, 2, {0x0a}));
  rig.write(fEnd(1, 3));
  rig.runToIdle();
  CHECK_EQ(reportList(rig.hid).size(), 2u);
  CHECK_EQ(reportList(rig.hid)[0], std::string("00000a0000000000"));
}

TEST(data_after_end_rejected) {
  Rig rig;
  rig.write(fBegin(1, 1));
  rig.write(fData(1, 0, {0x04}));
  rig.write(fEnd(1, 1));
  rig.write(fData(1, 1, {0x04}));
  CHECK_EQ(errCode(rig.lastEvent()), E_BAD_FRAME);
}

TEST(cancel_sets_atomic_before_queue_and_finishes) {
  Rig rig;
  rig.write(fBegin(3, 6));
  rig.write(fData(3, 0, {0x02, 0x10, 0x27, 0x01, 0x00, 0x04}));  // DELAY 10초
  rig.advance(50);
  auto c = fCancel(3);
  Session::fastPathWrite(rig.engine, rig.signal, c.data(), c.size());
  CHECK_EQ(rig.engine.abortReq.load(), ABORT_CANCEL);  // 큐 처리 전에 이미 섬
  rig.session.onFrame(c.data(), c.size());
  CHECK_EQ(rig.engine.state, STATE_FINISHING);
  rig.runToIdle(1000);
  CHECK_EQ(hexOf(rig.lastEvent()), std::string("840300010000000000"));
  CHECK_EQ(rig.engine.lastJobStatus, DONE_CANCELLED);
}

TEST(cancel_any_and_wrong_id) {
  Rig rig;
  rig.write(fCancel(JOB_ANY));
  CHECK_EQ(hexOf(rig.lastEvent()), std::string("850413ffffffff0000"));
  rig.write(fBegin(3, 3));
  rig.write(fCancel(4));
  CHECK_EQ(errCode(rig.lastEvent()), E_JOB_ID);
  CHECK_EQ(rig.engine.state, STATE_RUNNING);
  rig.write(fCancel(JOB_ANY));
  rig.runToIdle();
  CHECK_EQ(rig.lastEvent()[3], DONE_CANCELLED);
}

TEST(disconnect_aborts_and_status_shows_last_job) {
  Rig rig;
  sendJob(rig, 0x0102, {0x03, 0x02, 0x3c, 0x00, 0x01, 0x00, 0x0a, 0x02, 0x10, 0x27, 0x01, 0x00, 0x0e});
  rig.advance(150);  // TOGGLE, DELAY, g 까지
  size_t evBefore = rig.sink.events.size();
  rig.disconnect();
  rig.runToIdle(2000);
  CHECK_EQ(rig.sink.events.size(), evBefore);  // 끊긴 동안 EVT 없음
  // 0 리포트 → 홀수라서 전환 1회(40, 00)
  auto r = reportList(rig.hid);
  CHECK(r.size() >= 3);
  CHECK_EQ(r[r.size() - 3], std::string("0000000000000000"));
  CHECK_EQ(r[r.size() - 2], std::string("4000000000000000"));
  CHECK_EQ(r[r.size() - 1], std::string("0000000000000000"));
  rig.reconnect();
  rig.writeHex("21");
  auto s = rig.lastEvent();
  CHECK_EQ(s[0], EVT_STATUS);
  CHECK_EQ(s[1], STATE_IDLE);
  CHECK_EQ(rd16(&s[4]), JOB_ANY);
  CHECK_EQ(rd16(&s[12]), 0x0102);
  CHECK_EQ(s[14], DONE_ABORTED_DISCONNECT);
  CHECK_EQ(rd32(&s[15]), 2u);  // TOGGLE + g
}

TEST(status_free_bytes_restores_window_R6) {
  Rig rig;
  rig.writeHex("21");
  auto s0 = rig.lastEvent();
  CHECK_EQ(s0[14], DONE_NONE);
  CHECK_EQ(rd16(&s0[10]), RING_BYTES);
  rig.write(fBegin(2, 30, 0, 0x40, 0, 10, 10, 2, 0));
  rig.write(fData(2, 0, std::vector<uint8_t>{0x01, 0x00, 0x04, 0x01, 0x00, 0x05, 0x01, 0x00, 0x06}));
  rig.advance(5);  // 첫 동작만 꺼냄
  rig.writeHex("21");
  auto s = rig.lastEvent();
  CHECK_EQ(s[1], STATE_RUNNING);
  CHECK_EQ(rd16(&s[4]), 2);
  uint16_t freeBytes = rd16(&s[10]);
  CHECK_EQ(freeBytes, RING_BYTES - (9 - 3));
  CHECK_EQ(9u + freeBytes, rig.engine.windowEnd());  // sent_total + free = window_end
}

TEST(bad_lengths_and_unknown_type) {
  Rig rig;
  rig.writeHex("1000");
  CHECK_EQ(hexOf(rig.lastEvent()), std::string("850110000002000000"));
  rig.writeHex("55");
  CHECK_EQ(hexOf(rig.lastEvent()), std::string("850155000001000000"));
  rig.writeHex("2100");
  CHECK_EQ(errCode(rig.lastEvent()), E_BAD_FRAME);
  rig.writeHex("11010000000000");  // DATA 헤더만, 동작 0개
  CHECK_EQ(errCode(rig.lastEvent()), E_BAD_FRAME);
}

TEST(usb_unplug_during_job_aborts_usb) {
  Rig rig;
  sendJob(rig, 1, {0x02, 0x10, 0x27});
  rig.advance(10);
  rig.hid.mounted = false;
  rig.session.onUsbChanged();
  rig.runToIdle(1000);
  CHECK_EQ(rig.lastEvent()[3], DONE_ABORTED_USB);
}

TEST(queue_overflow_reports_and_aborts) {
  Rig rig;
  sendJob(rig, 1, {0x02, 0x10, 0x27});
  rig.session.onQueueOverflow();
  CHECK_EQ(errCode(rig.sink.events[rig.sink.events.size() - 1]), E_QUEUE_FULL);
  rig.runToIdle(1000);
  CHECK_EQ(rig.lastEvent()[8], E_QUEUE_FULL);
}

TEST(progress_cadence_250ms_or_512_bytes) {
  Rig rig;
  std::vector<uint32_t> at;
  rig.sink.onEmit = [&](const uint8_t* d, size_t) {
    if (d[0] == EVT_PROGRESS) at.push_back(rig.clock.now);
  };
  std::vector<uint8_t> acts;
  for (int i = 0; i < 70; ++i) {
    acts.push_back(0x01);
    acts.push_back(0x00);
    acts.push_back(0x04);
  }
  sendJob(rig, 1, acts, 0, 0x40, 0, 10, 10, 2);  // 한 획 20 ms, 총 1400 ms
  rig.runToIdle();
  CHECK(at.size() >= 5 && at.size() <= 8);
  for (size_t i = 1; i + 1 < at.size(); ++i) CHECK(at[i] - at[i - 1] >= PROGRESS_MS);
  auto* last = &rig.sink.events[rig.sink.events.size() - 2];  // DONE 바로 앞은 마지막 PROGRESS
  CHECK_EQ((*last)[0], EVT_PROGRESS);
  CHECK_EQ(rd32(&(*last)[3]), 210u);
  CHECK_EQ(rd32(&(*last)[7]), 70u);
}

TEST(progress_512_bytes_rule) {
  Rig rig;
  sendJob(rig, 1, std::vector<uint8_t>(1200, OP_RELEASE_ALL), 0);
  rig.runToIdle();
  // 시간이 안 흘러도 512바이트마다 PROGRESS: 512, 1024, 마지막 1200
  CHECK_EQ(rig.countEvents(EVT_PROGRESS), 3);
}

// jobActive(BOOT 판정용): TOGGLE_ONCE 대기와 정리 중(FINISHING)도 "작업 중".
// 각 시험은 자기 Rig만 쓰고, 끝에 반드시 IDLE로 돌려놓는다(중간 CHECK가 실패해도).
TEST(job_active_true_while_toggle_once_pending) {
  Rig rig;
  CHECK(!rig.session.jobActive());
  rig.writeHex("20 40 00 0a");
  CHECK(rig.engine.oneshotPending);  // 전제: TOGGLE_ONCE가 접수됨
  CHECK(rig.engine.state == STATE_IDLE);
  CHECK(rig.session.jobActive());    // state는 IDLE이지만 대기 중이면 작업 중
  rig.runToIdle();
  CHECK(!rig.engine.oneshotPending);
  CHECK(!rig.session.jobActive());
}

TEST(job_active_true_while_running_and_finishing) {
  Rig rig;
  sendJob(rig, 1, {0x02, 0x10, 0x27});  // DELAY 10초
  CHECK(rig.session.jobActive());
  rig.write(fCancel(1));
  CHECK_EQ(rig.engine.state, STATE_FINISHING);
  CHECK(rig.session.jobActive());     // 정리 중(FINISHING)도 작업 중
  CHECK(!rig.session.cancelLocal());  // 이미 정리 중이면 BOOT 취소는 할 일 없음
  rig.runToIdle(1000);
  CHECK_EQ(rig.engine.state, STATE_IDLE);
  CHECK(!rig.session.jobActive());
}
