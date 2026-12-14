// Player: 리포트 열, 타이밍, 전환 홀짝, 취소 정리, HID 실패, CapsLock, TOGGLE_ONCE
#include "fakes.h"
#include "mini_test.h"

using namespace bridge;
using namespace bridge::test;
using namespace bridge::proto;

namespace {
using V = std::vector<std::string>;
const char* Z = "0000000000000000";

// 보낸 리포트 가운데 keys[0]이 usage인 것(그 키 누름)의 개수
int countKeyPress(const FakeHid& h, uint8_t usage) {
  int n = 0;
  for (const auto& r : h.sent)
    if (r.keys[0] == usage) ++n;
  return n;
}

V play(const std::vector<uint8_t>& acts, uint8_t flags = 0, uint8_t mod = 0x40, uint8_t usage = 0) {
  Rig rig;
  sendJob(rig, 1, acts, flags, mod, usage);
  rig.runToIdle();
  return reportList(rig.hid);
}
}  // namespace

TEST(stroke_plain) {
  CHECK(play({0x01, 0x00, 0x04}) == V({"0000040000000000", Z}));
}

TEST(stroke_with_shift) {
  CHECK(play({0x01, 0x02, 0x04}) == V({"0200000000000000", "0200040000000000", "0200000000000000", Z}));
}

TEST(modifier_only_stroke_ralt) {
  CHECK(play({0x01, 0x40, 0x00}) == V({"4000000000000000", Z}));
}

TEST(lang1_0x90_passes_unchanged) {
  // press(0x90) 함정(0x90 -> 0x08)이 없어야 함
  V r = play({0x01, 0x00, 0x90, 0x01, 0x00, 0x91});
  CHECK(r == V({"0000900000000000", Z, "0000910000000000", Z}));
}

TEST(release_all_action) {
  CHECK(play({0x04}) == V({Z}));
}

TEST(golden_han_a_reports_and_timing) {
  Rig rig;
  rig.writeHex("10 34 12 14 00 00 00 06 00 00 00 40 00 0A 0A 02 03");
  rig.writeHex("11 34 12 00 00 00 00 03 02 3C 00 01 00 0A 01 00 0E 01 00 16 03 02 3C 00 01 00 04");
  rig.writeHex("12 34 12 14 00 00 00");
  uint32_t t0 = rig.clock.now;
  rig.runToIdle();
  V want = {"4000000000000000", Z, "00000a0000000000", Z, "00000e0000000000", Z,
            "0000160000000000", Z, "4000000000000000", Z, "0000040000000000", Z};
  CHECK(reportList(rig.hid) == want);
  std::vector<uint32_t> at;
  for (auto t : rig.hid.sentAt) at.push_back(t - t0);
  std::vector<uint32_t> wantAt = {0, 12, 82, 92, 102, 112, 122, 132, 142, 154, 224, 234};
  CHECK(at == wantAt);
  CHECK(!rig.player.toggleParityOdd());  // 두 번 전환 → 짝수
}

TEST(delay_uses_clock) {
  Rig rig;
  sendJob(rig, 1, {0x01, 0x00, 0x04, 0x02, 0xf4, 0x01, 0x01, 0x00, 0x05});  // DELAY 500
  rig.runToIdle();
  CHECK_EQ(rig.hid.sentAt.size(), 4u);
  CHECK_EQ(rig.hid.sentAt[2] - rig.hid.sentAt[0], 20u + 500u);
}

TEST(cancel_restores_mode_when_parity_odd) {
  Rig rig;
  sendJob(rig, 1, {0x03, 0x02, 0x10, 0x27, 0x01, 0x00, 0x04}, JOB_FLAG_RESTORE_MODE_ON_ABORT);
  rig.advance(100);
  CHECK(rig.player.toggleParityOdd());
  rig.write(fCancel(1));
  rig.runToIdle(1000);
  CHECK(reportList(rig.hid) == V({"4000000000000000", Z, Z, "4000000000000000", Z}));
  CHECK(!rig.player.toggleParityOdd());
  CHECK_EQ(rig.lastEvent()[3], DONE_CANCELLED);
  CHECK_EQ(rd32(&rig.lastEvent()[4]), 1u);  // 복원 전환은 획 수에 안 셈
}

TEST(cancel_no_restore_when_parity_even) {
  Rig rig;
  sendJob(rig, 1, {0x03, 0x03, 0x02, 0x10, 0x27}, JOB_FLAG_RESTORE_MODE_ON_ABORT);
  rig.advance(200);
  rig.write(fCancel(JOB_ANY));
  rig.runToIdle(1000);
  CHECK(reportList(rig.hid) == V({"4000000000000000", Z, "4000000000000000", Z, Z}));
}

TEST(cancel_no_restore_without_flag) {
  Rig rig;
  sendJob(rig, 1, {0x03, 0x02, 0x10, 0x27}, 0);
  rig.advance(100);
  rig.write(fCancel(1));
  rig.runToIdle(1000);
  CHECK(reportList(rig.hid) == V({"4000000000000000", Z, Z}));
}

TEST(cancel_while_key_held_releases_first) {
  Rig rig;
  sendJob(rig, 1, {0x01, 0x02, 0x04}, 0, 0x40, 0, 200, 10, 2);  // hold 200 ms
  rig.advance(50);  // Shift+a 누른 상태
  CHECK_EQ(reportList(rig.hid).back(), std::string("0200040000000000"));
  rig.write(fCancel(1));
  rig.advance(0);
  CHECK_EQ(reportList(rig.hid).back(), std::string(Z));
  rig.runToIdle(1000);
  CHECK_EQ(rig.lastEvent()[3], DONE_CANCELLED);
}

TEST(cancel_during_toggle_press_counts_as_switched) {
  Rig rig;
  sendJob(rig, 1, {0x03}, JOB_FLAG_RESTORE_MODE_ON_ABORT, 0x00, 0x90, 100, 10, 2);  // LANG1, hold 100
  rig.advance(10);
  rig.write(fCancel(1));
  rig.runToIdle(1000);
  CHECK(reportList(rig.hid) == V({"0000900000000000", Z, "0000900000000000", Z}));
}

// 전환키 누름 리포트가 나간 바로 그 순간 취소가 들어와도 홀짝이 홀수로 기록되어 복원 전환이 나가야 한다
TEST(cancel_during_toggle_press_send_restores_lang1) {
  Rig rig;
  bool fired = false;
  rig.hid.onSent = [&](const KeyReport& r) {
    if (!fired && r.keys[0] == 0x90) {
      fired = true;
      rig.write(fCancel(1));
    }
  };
  sendJob(rig, 1, {0x03, 0x01, 0x00, 0x04}, JOB_FLAG_RESTORE_MODE_ON_ABORT, 0x00, 0x90, 100, 10, 2);
  rig.runToIdle(1000);
  CHECK(reportList(rig.hid) == V({"0000900000000000", Z, "0000900000000000", Z}));
  CHECK(!rig.player.toggleParityOdd());
  CHECK_EQ(rig.lastEvent()[3], DONE_CANCELLED);
  CHECK_EQ(rd32(&rig.lastEvent()[4]), 0u);
}

TEST(cancel_during_toggle_mod_only_press_restores_ralt) {
  Rig rig;
  bool fired = false;
  rig.hid.onSent = [&](const KeyReport& r) {
    if (!fired && r.mod == 0x40) {
      fired = true;
      rig.write(fCancel(1));
    }
  };
  sendJob(rig, 1, {0x03, 0x01, 0x00, 0x04}, JOB_FLAG_RESTORE_MODE_ON_ABORT, 0x40, 0x00, 100, 10, 2);
  rig.runToIdle(1000);
  CHECK(reportList(rig.hid) == V({"4000000000000000", Z, "4000000000000000", Z}));
}

TEST(cancel_during_shift_space_usage_press_restores) {
  Rig rig;
  bool fired = false;
  rig.hid.onSent = [&](const KeyReport& r) {
    if (!fired && r.keys[0] == 0x2C) {
      fired = true;
      rig.write(fCancel(1));
    }
  };
  sendJob(rig, 1, {0x03, 0x01, 0x00, 0x04}, JOB_FLAG_RESTORE_MODE_ON_ABORT, 0x02, 0x2C, 100, 10, 2);
  rig.runToIdle(1000);
  CHECK(reportList(rig.hid) == V({"0200000000000000", "02002c0000000000", Z, "0200000000000000",
                                  "02002c0000000000", "0200000000000000", Z}));
}

// Shift만 눌린 순간의 취소는 아직 전환이 아니므로 복원하지 않는다
TEST(cancel_during_shift_space_mod_press_no_restore) {
  Rig rig;
  bool fired = false;
  rig.hid.onSent = [&](const KeyReport& r) {
    if (!fired && r.mod == 0x02 && r.keys[0] == 0) {
      fired = true;
      rig.write(fCancel(1));
    }
  };
  sendJob(rig, 1, {0x03, 0x01, 0x00, 0x04}, JOB_FLAG_RESTORE_MODE_ON_ABORT, 0x02, 0x2C, 100, 10, 2);
  rig.runToIdle(1000);
  CHECK(reportList(rig.hid) == V({"0200000000000000", Z}));
}

// 어느 시각에 취소해도 전환키 누름 횟수 합계는 짝수(원래 입력 모드로 돌아옴)
TEST(cancel_at_every_poll_boundary_keeps_toggle_parity_even) {
  int bad = 0, tried = 0;
  for (uint32_t at = 0; at < 200; ++at) {
    Rig rig;
    sendJob(rig, 1, {0x03, 0x01, 0x00, 0x04, 0x03}, JOB_FLAG_RESTORE_MODE_ON_ABORT, 0x00, 0x90, 10, 10, 2);
    rig.advance(at);
    if (rig.engine.state != STATE_RUNNING) break;
    rig.write(fCancel(1));
    rig.runToIdle(1000);
    ++tried;
    if (countKeyPress(rig.hid, 0x90) % 2) ++bad;
  }
  CHECK_EQ(bad, 0);
  CHECK(tried > 10);
}

// USB가 빠진 경우는 지금처럼 복원하지 않는다
TEST(usb_abort_during_toggle_press_no_restore) {
  Rig rig;
  bool fired = false;
  rig.hid.onSent = [&](const KeyReport& r) {
    if (!fired && r.keys[0] == 0x90) {
      fired = true;
      rig.hid.mounted = false;
      rig.session.onUsbChanged();
    }
  };
  sendJob(rig, 1, {0x03, 0x01, 0x00, 0x04}, JOB_FLAG_RESTORE_MODE_ON_ABORT, 0x00, 0x90, 100, 10, 2);
  rig.runToIdle(1000);
  CHECK(reportList(rig.hid) == V({"0000900000000000"}));
  CHECK_EQ(rig.lastEvent()[3], DONE_ABORTED_USB);
  CHECK_EQ(rig.lastEvent()[8], E_HID_SEND_FAIL);
}

// 전환키 누름 리포트가 끝내 안 나가면 홀짝을 바꾸지 않는다
TEST(toggle_press_hid_failure_no_restore) {
  Rig rig;
  sendJob(rig, 1, {0x03, 0x01, 0x00, 0x04}, JOB_FLAG_RESTORE_MODE_ON_ABORT, 0x00, 0x90, 100, 10, 2);
  rig.hid.failNext = 1 + HID_RETRY;
  rig.runToIdle(1000);
  CHECK(reportList(rig.hid) == V({Z}));
  CHECK_EQ(rig.lastEvent()[3], DONE_ABORTED_ERROR);
  CHECK_EQ(rig.lastEvent()[8], E_HID_SEND_FAIL);
  CHECK(!rig.player.toggleParityOdd());
}

TEST(shift_space_toggle_profile) {
  V r = play({0x03}, 0, 0x02, 0x2C);
  CHECK(r == V({"0200000000000000", "02002c0000000000", "0200000000000000", Z}));
}

TEST(hid_transient_failure_retries_R13) {
  Rig rig;
  sendJob(rig, 1, {0x01, 0x00, 0x04});
  rig.hid.failNext = 2;
  rig.runToIdle();
  CHECK(reportList(rig.hid) == V({"0000040000000000", Z}));
  CHECK_EQ(rig.hid.attempts, 4);
  CHECK_EQ(rig.clock.slept, 2 * HID_RETRY_GAP_MS);
  CHECK_EQ(rig.lastEvent()[3], DONE_COMPLETED);
}

TEST(hid_permanent_failure_aborts_after_3_retries) {
  Rig rig;
  sendJob(rig, 1, {0x01, 0x00, 0x04, 0x01, 0x00, 0x05});
  rig.hid.failNext = 1 + HID_RETRY;  // 처음 + 재시도 3번 모두 실패
  rig.runToIdle();
  CHECK_EQ(rig.hid.attempts, 1 + HID_RETRY + 1);  // + 마지막 0 리포트 시도
  CHECK(reportList(rig.hid) == V({Z}));          // 0 리포트는 성공
  CHECK_EQ(rig.lastEvent()[0], EVT_DONE);
  CHECK_EQ(rig.lastEvent()[3], DONE_ABORTED_ERROR);
  CHECK_EQ(rig.lastEvent()[8], E_HID_SEND_FAIL);
}

TEST(hid_unplugged_mid_job_aborted_usb) {
  Rig rig;
  sendJob(rig, 1, {0x01, 0x00, 0x04, 0x01, 0x00, 0x05});
  rig.advance(5);
  rig.hid.mounted = false;
  rig.runToIdle();
  CHECK_EQ(rig.lastEvent()[3], DONE_ABORTED_USB);
  CHECK_EQ(rig.lastEvent()[8], E_HID_SEND_FAIL);
  CHECK_EQ(rig.engine.state, STATE_IDLE);
}

TEST(capslock_fix_on_known_capslock) {
  Rig rig;
  rig.hid.ledByte = LED_CAPSLOCK;
  sendJob(rig, 1, {0x01, 0x00, 0x04}, JOB_FLAG_FIX_CAPSLOCK);
  rig.runToIdle();
  CHECK(reportList(rig.hid) == V({"0000390000000000", Z, "0000040000000000", Z, "0000390000000000", Z}));
  CHECK_EQ(rd32(&rig.lastEvent()[4]), 1u);
}

TEST(capslock_fix_skipped_when_off_or_unknown) {
  Rig a;
  a.hid.ledByte = 0x00;
  sendJob(a, 1, {0x01, 0x00, 0x04}, JOB_FLAG_FIX_CAPSLOCK);
  a.runToIdle();
  CHECK_EQ(a.hid.sent.size(), 2u);
  Rig b;  // LEDS_UNKNOWN
  sendJob(b, 1, {0x01, 0x00, 0x04}, JOB_FLAG_FIX_CAPSLOCK);
  b.runToIdle();
  CHECK_EQ(b.hid.sent.size(), 2u);
}

TEST(capslock_restored_on_cancel) {
  Rig rig;
  rig.hid.ledByte = LED_CAPSLOCK;
  sendJob(rig, 1, {0x02, 0x10, 0x27}, JOB_FLAG_FIX_CAPSLOCK);
  rig.advance(100);
  rig.write(fCancel(1));
  rig.runToIdle(1000);
  CHECK(reportList(rig.hid) == V({"0000390000000000", Z, Z, "0000390000000000", Z}));
}

// CapsLock 보정 키를 누르기 전에 취소되면 CapsLock을 건드리지 않는다(켜진 그대로)
TEST(capslock_cancel_before_first_poll_keeps_state) {
  Rig rig;
  rig.hid.ledByte = LED_CAPSLOCK;
  sendJob(rig, 1, {0x01, 0x00, 0x04}, JOB_FLAG_FIX_CAPSLOCK | JOB_FLAG_RESTORE_MODE_ON_ABORT);
  rig.write(fCancel(1));
  rig.runToIdle(1000);
  CHECK(reportList(rig.hid) == V({Z}));
  CHECK_EQ(countKeyPress(rig.hid, 0x39), 0);
  CHECK_EQ(rig.lastEvent()[0], EVT_DONE);
  CHECK_EQ(rig.lastEvent()[3], DONE_CANCELLED);
  CHECK_EQ(rd32(&rig.lastEvent()[4]), 0u);
}

// 대조군: 보정 키 누름이 나간 뒤 취소되면 복원한다
TEST(capslock_cancel_during_fix_press_restores) {
  Rig rig;
  rig.hid.ledByte = LED_CAPSLOCK;
  bool fired = false;
  rig.hid.onSent = [&](const KeyReport& r) {
    if (!fired && r.keys[0] == 0x39) {
      fired = true;
      rig.write(fCancel(1));
    }
  };
  sendJob(rig, 1, {0x01, 0x00, 0x04}, JOB_FLAG_FIX_CAPSLOCK | JOB_FLAG_RESTORE_MODE_ON_ABORT);
  rig.runToIdle(1000);
  CHECK(reportList(rig.hid) == V({"0000390000000000", Z, "0000390000000000", Z}));
}

TEST(capslock_fix_press_hid_failure_no_restore) {
  Rig rig;
  rig.hid.ledByte = LED_CAPSLOCK;
  sendJob(rig, 1, {0x01, 0x00, 0x04}, JOB_FLAG_FIX_CAPSLOCK);
  rig.hid.failNext = 1 + HID_RETRY;
  rig.runToIdle(1000);
  CHECK(reportList(rig.hid) == V({Z}));
  CHECK_EQ(countKeyPress(rig.hid, 0x39), 0);
  CHECK_EQ(rig.lastEvent()[3], DONE_ABORTED_ERROR);
  CHECK_EQ(rig.lastEvent()[8], E_HID_SEND_FAIL);
}

// 두 기록이 겹칠 때: 정리 단계는 전환 복원 → CapsLock 복원 순서
TEST(capslock_and_toggle_cancel_during_toggle_press) {
  Rig rig;
  rig.hid.ledByte = LED_CAPSLOCK;
  bool fired = false;
  rig.hid.onSent = [&](const KeyReport& r) {
    if (!fired && r.keys[0] == 0x90) {
      fired = true;
      rig.write(fCancel(1));
    }
  };
  sendJob(rig, 1, {0x03, 0x01, 0x00, 0x04}, JOB_FLAG_FIX_CAPSLOCK | JOB_FLAG_RESTORE_MODE_ON_ABORT, 0x00, 0x90, 100,
          10, 2);
  rig.runToIdle(1000);
  CHECK(reportList(rig.hid) == V({"0000390000000000", Z, "0000900000000000", Z, "0000900000000000", Z,
                                  "0000390000000000", Z}));
}

TEST(cancel_before_first_poll_with_toggle_and_capslock) {
  Rig rig;
  rig.hid.ledByte = LED_CAPSLOCK;
  sendJob(rig, 1, {0x03, 0x01, 0x00, 0x04}, JOB_FLAG_FIX_CAPSLOCK | JOB_FLAG_RESTORE_MODE_ON_ABORT, 0x00, 0x90, 100,
          10, 2);
  rig.write(fCancel(1));
  rig.runToIdle(1000);
  CHECK(reportList(rig.hid) == V({Z}));
}

TEST(toggle_once_plays_then_acks) {
  Rig rig;
  rig.writeHex("20 40 00 0a");
  CHECK_EQ(rig.sink.events.size(), 0u);  // ACK는 실행 뒤
  CHECK(rig.engine.oneshotPending);
  rig.writeHex("20 40 00 0a");
  CHECK_EQ(rig.lastEvent()[1], E_BUSY);
  rig.runToIdle();
  CHECK(reportList(rig.hid) == V({"4000000000000000", Z}));
  CHECK_EQ(toHex(rig.lastEvent().data(), 8), std::string("8220000000000000"));
  CHECK(!rig.engine.oneshotPending);
}

TEST(toggle_once_busy_during_job) {
  Rig rig;
  rig.write(fBegin(1, 3));
  rig.writeHex("20 40 00 0a");
  CHECK_EQ(rig.lastEvent()[1], E_BUSY);
}

TEST(begin_busy_while_toggle_once_pending) {
  Rig rig;
  rig.writeHex("20 40 00 0a");
  rig.write(fBegin(1, 3));
  CHECK_EQ(rig.lastEvent()[1], E_BUSY);
}

TEST(next_job_after_cancel_starts_clean) {
  Rig rig;
  sendJob(rig, 1, {0x03, 0x02, 0x10, 0x27});
  rig.advance(50);
  rig.write(fCancel(1));
  rig.runToIdle(1000);
  // 늦게 온 취소 흔적이 있어도 새 작업은 정상 완료
  rig.engine.requestAbort(ABORT_CANCEL);
  sendJob(rig, 2, {0x01, 0x00, 0x04});
  rig.runToIdle();
  CHECK_EQ(rig.lastEvent()[3], DONE_COMPLETED);
  CHECK_EQ(rd16(&rig.lastEvent()[1]), 2);
}
