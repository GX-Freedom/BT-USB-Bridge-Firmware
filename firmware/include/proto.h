// BT-USB-Bridge 프로토콜 v1 상수. C++ 쪽 단일 출처.
// 이름은 mac/src/bt_bridge/protocol.py와 같게 맞춤(test_constants_sync.py가 비교).
// 형식: `constexpr <타입> <이름> = <값>;` 한 줄에 하나. 바이트 명세는 docs/protocol.md.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace bridge {
namespace proto {

constexpr uint8_t PROTO_VERSION = 1;

constexpr uint8_t FW_MAJOR = 0;
constexpr uint8_t FW_MINOR = 1;
constexpr uint8_t FW_PATCH = 5;

// UUID 접미사 da0e-495b-aeb3-a430257fecf7
constexpr const char* SVC_UUID = "48a20001-da0e-495b-aeb3-a430257fecf7";
constexpr const char* CMD_UUID = "48a20002-da0e-495b-aeb3-a430257fecf7";
constexpr const char* EVT_UUID = "48a20003-da0e-495b-aeb3-a430257fecf7";

// Mac -> ESP (CMD 특성, 응답 있는 쓰기)
constexpr uint8_t T_HELLO = 0x01;
constexpr uint8_t T_JOB_BEGIN = 0x10;
constexpr uint8_t T_JOB_DATA = 0x11;
constexpr uint8_t T_JOB_END = 0x12;
constexpr uint8_t T_JOB_CANCEL = 0x13;
constexpr uint8_t T_TOGGLE_ONCE = 0x20;
constexpr uint8_t T_STATUS_QUERY = 0x21;

// ESP -> Mac (EVT 특성, notify)
constexpr uint8_t EVT_HELLO = 0x81;
constexpr uint8_t EVT_ACK = 0x82;
constexpr uint8_t EVT_PROGRESS = 0x83;
constexpr uint8_t EVT_DONE = 0x84;
constexpr uint8_t EVT_ERROR = 0x85;
constexpr uint8_t EVT_STATUS = 0x86;

// 프레임 길이
constexpr size_t LEN_HELLO = 2;
constexpr size_t LEN_JOB_BEGIN = 17;
constexpr size_t LEN_JOB_END = 7;
constexpr size_t LEN_JOB_CANCEL = 3;
constexpr size_t LEN_TOGGLE_ONCE = 4;
constexpr size_t LEN_STATUS_QUERY = 1;
constexpr size_t LEN_EVT_HELLO = 12;
constexpr size_t LEN_EVT_ACK = 8;
constexpr size_t LEN_EVT_PROGRESS = 15;
constexpr size_t LEN_EVT_DONE = 9;
constexpr size_t LEN_EVT_ERROR = 9;
constexpr size_t LEN_EVT_STATUS = 19;
constexpr size_t LEN_EVT_MAX = 19;

// 키 동작 opcode
constexpr uint8_t OP_STROKE = 0x01;
constexpr uint8_t OP_DELAY = 0x02;
constexpr uint8_t OP_TOGGLE = 0x03;
constexpr uint8_t OP_RELEASE_ALL = 0x04;

// 오류 코드
constexpr uint8_t E_BAD_FRAME = 0x01;
constexpr uint8_t E_PROTO_VERSION = 0x02;
constexpr uint8_t E_BUSY = 0x03;
constexpr uint8_t E_JOB_ID = 0x04;
constexpr uint8_t E_OFFSET = 0x05;
constexpr uint8_t E_OVERFLOW = 0x06;
constexpr uint8_t E_USB_NOT_READY = 0x07;
constexpr uint8_t E_HID_SEND_FAIL = 0x08;
constexpr uint8_t E_BAD_ACTION = 0x09;
constexpr uint8_t E_NOT_AUTHENTICATED = 0x0A;
constexpr uint8_t E_LENGTH_MISMATCH = 0x0B;
constexpr uint8_t E_QUEUE_FULL = 0x0C;

// DONE status. DONE_NONE은 EVT_STATUS의 last_job_status 전용(부팅 후 작업 없음)
constexpr uint8_t DONE_COMPLETED = 0;
constexpr uint8_t DONE_CANCELLED = 1;
constexpr uint8_t DONE_ABORTED_DISCONNECT = 2;
constexpr uint8_t DONE_ABORTED_USB = 3;
constexpr uint8_t DONE_ABORTED_ERROR = 4;
constexpr uint8_t DONE_NONE = 0xFF;

// 상태
constexpr uint8_t STATE_IDLE = 0;
constexpr uint8_t STATE_RUNNING = 1;
constexpr uint8_t STATE_FINISHING = 2;

// EVT flags 비트
constexpr uint8_t F_USB_MOUNTED = 0x01;
constexpr uint8_t F_HID_READY = 0x02;
constexpr uint8_t F_LEDS_KNOWN = 0x04;
constexpr uint8_t F_USB_SUSPENDED = 0x08;
constexpr uint8_t F_AUTHENTICATED = 0x10;

constexpr uint8_t LED_CAPSLOCK = 0x02;
constexpr uint8_t LEDS_UNKNOWN = 0xFF;

// JOB_BEGIN flags
constexpr uint8_t JOB_FLAG_RESTORE_MODE_ON_ABORT = 0x01;
constexpr uint8_t JOB_FLAG_FIX_CAPSLOCK = 0x02;

// 흐름 제어·타이밍
constexpr uint32_t RING_BYTES = 8192;
constexpr size_t MAX_FRAME = 244;
constexpr size_t DATA_HEADER = 7;
constexpr uint16_t JOB_ANY = 0xFFFF;
constexpr uint32_t PROGRESS_BYTES = 512;
constexpr uint32_t PROGRESS_MS = 250;
constexpr uint8_t HID_RETRY = 3;
constexpr uint32_t HID_TIMEOUT_MS = 100;
constexpr uint32_t HID_RETRY_GAP_MS = 8;
constexpr uint32_t SLEEP_SLICE_MS = 10;

// HID usage
constexpr uint8_t USAGE_CAPS_LOCK = 0x39;
constexpr uint8_t USAGE_FIRST_MODIFIER = 0xE0;  // 이 값 이상은 mod 바이트로만 표현

}  // namespace proto
}  // namespace bridge
