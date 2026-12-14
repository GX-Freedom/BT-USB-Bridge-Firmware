# BT-USB-Bridge 프로토콜 v1 (바이트 명세)

이 문서가 프로토콜의 단일 출처 문서다. 상수 값의 코드 쪽 단일 출처는 `firmware/include/proto.h`(C++)이고, `mac/src/bt_bridge/protocol.py`가 같은 이름·값을 쓴다(동기화 시험이 비교).

- 모든 다바이트 정수는 리틀 엔디언.
- 프레임 하나 = BLE 쓰기 하나(또는 notify 하나). 첫 바이트가 `type`.
- 펌웨어 v0.1.5(EVT_HELLO의 fw 바이트 `00 01 05`), `PROTO_VERSION = 1`. 프로토콜 바이트는 v0.1.3과 같고 fw 바이트만 다름. Mac 프로그램 0.2.0(`bt-bridge resume` 추가)도 프로토콜 1을 그대로 쓴다.

```
[Mac] ── CMD 특성: 응답 있는 쓰기(write with response) ──► [ESP32-S3] ── USB HID 키보드 ──► [대상 PC]
      ◄─ EVT 특성: notify ─────────────────────────────────
```

## 1. GATT

| 이름 | UUID | 속성 |
|---|---|---|
| 서비스 | `48a20001-da0e-495b-aeb3-a430257fecf7` | |
| CMD (Mac→ESP) | `48a20002-da0e-495b-aeb3-a430257fecf7` | WRITE + WRITE_ENC + WRITE_AUTHEN, 최대 길이 244. WRITE_NR 없음 |
| EVT (ESP→Mac) | `48a20003-da0e-495b-aeb3-a430257fecf7` | NOTIFY. 펌웨어가 인증된 연결에만 보냄 |

- 광고: 플래그 + 서비스 UUID(128비트). 스캔 응답: 이름 `BTUSB-XXXX`(efuse MAC 하위 2바이트).
- ESP 선호 MTU 247 → 쓰기 페이로드 최대 244. Mac은 `frame_max = min(mtu_size - 3, 244, EVT_HELLO.max_frame)`을 작업 시작 직전에 다시 계산한다(R18).

### 쓰기 입구 검사 (onWrite)

| 조건 | 결과 |
|---|---|
| 연결이 암호화 + MITM 인증이 아님 | 거부 `E_NOT_AUTHENTICATED`(0x0A) |
| 길이 0 또는 245 이상 | 거부 `E_BAD_FRAME`(0x01). 실제로는 NimBLE가 ATT 단계에서 먼저 막음(최대 길이 244) |

거부된 쓰기는 EVT를 보내지 않고 버린다(로그만). harness는 이 경우 `R <code>`를 출력한다.

## 2. Mac → ESP

| type | 이름 | 형식 (오프셋:크기 필드) | 길이 |
|---|---|---|---|
| 0x01 | HELLO | 0:1 type, 1:1 proto_ver(=1) | 2 |
| 0x10 | JOB_BEGIN | 0:1 type, 1:2 job_id, 3:4 total_bytes, 7:4 total_strokes, 11:1 toggle_mod, 12:1 toggle_usage, 13:1 hold_ms, 14:1 gap_ms, 15:1 mod_lead_ms, 16:1 flags | 17 |
| 0x11 | JOB_DATA | 0:1 type, 1:2 job_id, 3:4 offset, 7:N actions (1 ≤ N ≤ 237) | 8..244 |
| 0x12 | JOB_END | 0:1 type, 1:2 job_id, 3:4 total_bytes | 7 |
| 0x13 | JOB_CANCEL | 0:1 type, 1:2 job_id (0xFFFF = 지금 작업 무엇이든) | 3 |
| 0x20 | TOGGLE_ONCE | 0:1 type, 1:1 mod, 2:1 usage, 3:1 hold_ms | 4 |
| 0x21 | STATUS_QUERY | 0:1 type | 1 |

- `job_id` 0xFFFF는 예약(JOB_ANY). JOB_BEGIN에 쓰면 `E_JOB_ID`.
- JOB_BEGIN `flags`: bit0 `RESTORE_MODE_ON_ABORT`(0x01), bit1 `FIX_CAPSLOCK`(0x02). 나머지 비트는 무시.
- `total_strokes`는 펌웨어가 검사하지 않는다(참고용).
- 길이가 표와 다르거나 모르는 type이면 `EVT_ERROR(E_BAD_FRAME, related_type=type, detail=길이)`.

## 3. ESP → Mac

| type | 이름 | 형식 | 길이 |
|---|---|---|---|
| 0x81 | EVT_HELLO | 0 type, 1 proto_ver, 2 fw_major, 3 fw_minor, 4 fw_patch, 5:2 buf_size(8192), 7:2 max_frame(244), 9 state, 10 flags, 11 leds | 12 |
| 0x82 | EVT_ACK | 0 type, 1 acked_type, 2:2 job_id, 4:4 window_end | 8 |
| 0x83 | EVT_PROGRESS | 0 type, 1:2 job_id, 3:4 consumed_bytes, 7:4 played_strokes, 11:4 window_end | 15 |
| 0x84 | EVT_DONE | 0 type, 1:2 job_id, 3 status, 4:4 played_strokes, 8 err_code | 9 |
| 0x85 | EVT_ERROR | 0 type, 1 code, 2 related_type, 3:2 job_id, 5:4 detail | 9 |
| 0x86 | EVT_STATUS | 0 type, 1 state, 2 flags, 3 leds, 4:2 cur_job_id, 6:4 played_strokes, 10:2 free_bytes, 12:2 last_job_id, 14 last_job_status, 15:4 last_job_played | 19 |

### 필드 값

| 필드 | 값 |
|---|---|
| `state` | 0 IDLE, 1 RUNNING, 2 FINISHING(취소·중단 정리 중) |
| `flags` | bit0 0x01 usb_mounted, bit1 0x02 hid_ready, bit2 0x04 leds_known, bit3 0x08 usb_suspended, bit4 0x10 authenticated |
| `leds` | HID LED 바이트(bit0 NumLock, bit1 0x02 CapsLock, bit2 ScrollLock). 모르면 0xFF |
| DONE `status` | 0 COMPLETED, 1 CANCELLED, 2 ABORTED_DISCONNECT, 3 ABORTED_USB, 4 ABORTED_ERROR |
| `last_job_status` | DONE status와 같음. 0xFF = DONE_NONE(부팅 뒤 끝난 작업 없음, 이때 last_job_id 0) |
| `cur_job_id` | IDLE이면 0xFFFF |
| STATUS `played_strokes` | IDLE이면 0 |
| `free_bytes` | `8192 − (received_total − consumed_total)`. IDLE이면 8192 |
| ACK(TOGGLE_ONCE) | job_id 0, window_end 0 |

### 오류 코드

| 코드 | 이름 | 언제 | 작업 |
|---|---|---|---|
| 0x01 | E_BAD_FRAME | 길이 틀림, 모르는 type, END 뒤 DATA | 유지 |
| 0x02 | E_PROTO_VERSION | HELLO proto_ver ≠ 1 (detail = 받은 값). 이어서 EVT_HELLO도 보냄 | — |
| 0x03 | E_BUSY | RUNNING/FINISHING 또는 TOGGLE_ONCE 처리 중에 BEGIN·TOGGLE_ONCE (detail = 지금 job_id, 없으면 0xFFFF) | 유지 |
| 0x04 | E_JOB_ID | job_id가 다른 DATA/END/CANCEL, IDLE에서 DATA/END/CANCEL, BEGIN에 0xFFFF (detail = 지금 job_id 또는 0xFFFF) | 유지 |
| 0x05 | E_OFFSET | DATA offset ≠ 받은 누계 (detail = 받은 누계) | **중단** |
| 0x06 | E_OVERFLOW | offset + N > window_end (detail = window_end) | **중단** |
| 0x07 | E_USB_NOT_READY | BEGIN·TOGGLE_ONCE 때 USB 안 됨 (detail = flags) | — |
| 0x08 | E_HID_SEND_FAIL | HID 전송 1 + 재시도 3회 실패. DONE의 err_code로 옴(TOGGLE_ONCE는 EVT_ERROR) | 중단 |
| 0x09 | E_BAD_ACTION | DATA에 모르는 opcode나 usage ≥ 0xE0 (detail = 절대 바이트 위치), END 때 반쪽 동작 남음(R8, detail = 받은 누계), BEGIN·TOGGLE_ONCE의 usage ≥ 0xE0 | DATA·END면 **중단** |
| 0x0A | E_NOT_AUTHENTICATED | 입구 검사 거부(EVT 없음) | — |
| 0x0B | E_LENGTH_MISMATCH | END total ≠ BEGIN total 또는 ≠ 받은 누계 (detail = 받은 누계), DATA가 total_bytes를 넘음 (detail = total_bytes) | **중단** |
| 0x0C | E_QUEUE_FULL | onWrite가 내부 큐에 못 넣음 | **중단** |

"중단"은 `EVT_ERROR`를 먼저 보내고, 정리 뒤 `EVT_DONE(ABORTED_ERROR, err_code = 그 코드)`를 보낸다는 뜻이다. 잘못된 DATA 프레임은 링에 넣지 않는다.

## 4. 키 동작(actions)

| opcode | 이름 | 형식 | 획 수 |
|---|---|---|---|
| 0x01 | STROKE | `01 mod usage` | 1 |
| 0x02 | DELAY | `02 ms_lo ms_hi` (0–65535 ms) | 0 |
| 0x03 | TOGGLE | `03` (JOB_BEGIN의 toggle_mod/usage) | 1 |
| 0x04 | RELEASE_ALL | `04` (0 리포트 한 번) | 0 |

- 수정키 비트: LCtrl 0x01, LShift 0x02, LAlt 0x04, LGUI 0x08, RCtrl 0x10, RShift 0x20, RAlt 0x40, RGUI 0x80.
- `usage ≥ 0xE0`은 금지(수정키는 mod 바이트로만). 0x90(LANG1), 0x91(LANG2)은 그대로 나간다.
- 동작은 DATA 프레임 경계에 걸쳐도 된다(펌웨어가 이어서 검사). Mac은 디버깅 편의를 위해 동작 경계로 자른다.
- 전환키 표현: `ralt` = (0x40, 0x00), `rctrl` = (0x10, 0x00), `lang1` = (0x00, 0x90), `shift_space` = (0x02, 0x2C).

### STROKE(mod, usage) 재생 순서

```
mod≠0 :  {mod,[ ]} ── lead ──┐
usage≠0: {mod,[u]} ── hold ── {mod,[ ]} ┐       usage=0: hold만 대기
mod≠0 :                       {0,[ ]}   ┴── gap
```

1. `mod ≠ 0`이면 `{mod,[]}` 보내고 `mod_lead_ms` 대기
2. `usage ≠ 0`이면 `{mod,[usage]}` → `hold_ms` → `{mod,[]}`. `usage = 0`이면 `hold_ms`만 대기
3. `mod ≠ 0`이면 `{0,[]}`
4. `gap_ms` 대기

- `played_strokes`는 그 획의 마지막 리포트를 보낸 뒤(gap 전) 1 늘어난다.
- TOGGLE은 같은 순서로 전환키를 친다. 전환키가 눌린 리포트(usage가 있으면 `{mod,[usage]}`, 없으면 `{mod,[]}`)를 보내는 데 성공한 같은 단계에서 전환 홀짝이 뒤집힌다. 그 사이에 취소 검사가 끼지 않으므로, 누름 리포트가 나간 직후 취소가 와도 홀수로 기록되어 복원 전환이 나간다(v0.1.4). 리포트가 끝내 안 나가면(HID 실패) 뒤집지 않는다. [실기 확인] IME가 누를 때 바뀌는지.
- TOGGLE_ONCE: `mod_lead` 2 ms, `gap` 0 ms로 한 번 친다. 홀짝은 세지 않는다. 끝난 뒤 `EVT_ACK(0x20)`.

### 시작·끝·중단 정리

```
시작  : (FIX_CAPSLOCK 이고 leds 앎 이고 CapsLock 켜짐) → STROKE(0, 0x39)로 끔
완료  : 링 비고 END 받음 → (CapsLock 껐으면) 다시 켬 → PROGRESS → DONE(COMPLETED)
중단  : 0 리포트 → (RESTORE_MODE_ON_ABORT 이고 홀짝 홀수) 전환 1회 → (CapsLock 껐으면) 켬
        → last_job 기록 → PROGRESS → DONE(status)
        ABORTED_USB는 0 리포트만 시도
HID 실패: 0 리포트 한 번 시도 → DONE(USB가 안 되면 ABORTED_USB, 되면 ABORTED_ERROR, err=0x08)
```

정리 단계의 전환·CapsLock 획은 `played_strokes`에 세지 않는다. 홀짝 복원은 "작업 시작 때 모드"로 되돌린다(보통 영문).

"CapsLock 껐으면"은 시작 때 끄는 키의 누름 리포트가 실제로 나갔다는 뜻이다(v0.1.4). 끄는 획을 큐에 넣기만 하고 누르기 전에 취소되면 CapsLock을 건드리지 않았으므로 복원하지 않는다(켜진 그대로).

## 5. 흐름 제어 (절대 오프셋 크레딧)

```
window_end = consumed_total + 8192
Mac: offset + len ≤ window_end 일 때만 DATA 전송
갱신: ACK(JOB_BEGIN) = 8192, PROGRESS마다 새 값(절대값이라 몇 개 빠져도 다음 것으로 회복)
복구(R6): STATUS 응답의  window_end = STATUS_QUERY를 보낸 시점의 송신 누계 + free_bytes
         (답을 못 받은 질의가 여럿이면 가장 오래된 질의 시점)
```

- `consumed_total`은 Player가 동작 하나를 링에서 꺼낸 순간 늘어난다.
- 펌웨어 검사 순서(DATA): job/state → END 뒤인지 → `offset == received_total`(E_OFFSET) → `offset+N ≤ window_end`(E_OVERFLOW) → `offset+N ≤ total_bytes`(E_LENGTH_MISMATCH) → 동작 검사(E_BAD_ACTION) → 링에 넣음.
- PROGRESS 보내는 조건: `consumed − 마지막 보고 ≥ 512` 또는 (consumed나 played가 바뀌었고 마지막 PROGRESS 뒤 250 ms 지남). 작업 끝에는 무조건 한 번(DONE 바로 앞).
- BLE 쓰기 응답은 onWrite가 큐에 넣은 뒤 나간다. 큐는 순서를 지키므로, 앞선 DATA를 다 처리한 뒤 STATUS_QUERY를 처리한다.
- R6 기준을 질의 시점으로 두는 이유(v0.1.4): 질의를 보낸 뒤 STATUS보다 PROGRESS가 먼저 오면 Mac은 DATA를 더 쓸 수 있다. 이때 지금의 송신 누계에 free_bytes를 더하면 창이 실제보다 커져 E_OVERFLOW가 난다. 질의 시점 누계는 STATUS 스냅샷 때 ESP 수신 누계보다 크지 않으므로, 그 값에 free_bytes를 더한 창은 실제 창을 넘지 않는다.

## 6. 순서도

```
Mac                                   ESP
 │ start_notify(EVT)                   │
 │── HELLO 01 01 ─────────────────────►│ (첫 연결: 페어링 모드에서 PIN 입력 → 본딩)
 │◄────────────────────── EVT_HELLO ───│
 │── JOB_BEGIN ───────────────────────►│ USB 확인, IDLE→RUNNING
 │◄──────────── EVT_ACK(window 8192) ──│
 │── JOB_DATA(off=0) ─────────────────►│ 검사 → 링 → Player 재생 시작
 │── JOB_DATA(off=n) ─────────────────►│
 │◄── EVT_PROGRESS(consumed, window) ──│ (창이 막히면 Mac은 PROGRESS를 기다림. 1.5초 조용하면 STATUS_QUERY)
 │── JOB_END(total) ──────────────────►│
 │◄── EVT_PROGRESS ─── EVT_DONE ───────│ 링이 비고 마지막 키를 뗀 뒤
```

- 취소: `JOB_CANCEL` → 펌웨어는 onWrite에서 원자 플래그를 바로 세우고(R9) 큐 처리 뒤 state=FINISHING. 정리 뒤 `DONE(CANCELLED)`. 이미 FINISHING이면 조용히 무시, 작업이 없으면 `E_JOB_ID(detail 0xFFFF)`.
- 끊김: 즉시 중단(원자 플래그) → 정리(키 놓기, 홀수면 전환) → last_job = ABORTED_DISCONNECT. DONE은 못 보낸다. 다시 연결한 뒤 STATUS로 확인. 보드는 자동 재개하지 않는다. Mac `bt-bridge resume`(0.2.0)이 다시 연결한 뒤 STATUS의 `last_job_id`·`last_job_status`·`last_job_played`로 위치를 계산해 새 작업(새 job_id)으로 보낸다. 프레임·바이트 변경 없음.
- BOOT 버튼 짧게: 작업 중(RUNNING이면 CANCELLED, 정리 중·TOGGLE_ONCE 대기 중이면 할 일 없음)이면 취소만 하고 창은 열지 않음, 작업이 없으면 60초 페어링 모드. BOOT 5초(본드 삭제)는 페어링 모드 안에서만(프로토콜 프레임과는 무관, `docs/hardware.md`).

## 7. 골든 벡터

### 7.1 "한a", windows(오른쪽 Alt), hold 10 / gap 10 / lead 2, flags 0x03

동작 열 20바이트, strokes = 4 + TOGGLE 2 = 6:
```
03 | 02 3C 00 | 01 00 0A | 01 00 0E | 01 00 16 | 03 | 02 3C 00 | 01 00 04
```
프레임:
```
JOB_BEGIN : 10 34 12 14 00 00 00 06 00 00 00 40 00 0A 0A 02 03
JOB_DATA  : 11 34 12 00 00 00 00 03 02 3C 00 01 00 0A 01 00 0E 01 00 16 03 02 3C 00 01 00 04
JOB_END   : 12 34 12 14 00 00 00
```
EVT:
```
ACK      : 82 10 34 12 00 20 00 00
PROGRESS : 83 34 12 14 00 00 00 06 00 00 00 14 20 00 00   (consumed 20, played 6, window 8212)
DONE     : 84 34 12 00 06 00 00 00 00
```
HID 리포트(8바이트 mod,00,keys)와 작업 시작 기준 시각(ms):
```
  0  40 00 00 00 00 00 00 00   TOGGLE 누름(RAlt)
 12  00 00 00 00 00 00 00 00   (lead 2 + hold 10)
 82  00 00 0A 00 00 00 00 00   g   (gap 10 + DELAY 60)
 92  00 00 00 00 00 00 00 00
102  00 00 0E 00 00 00 00 00   k
112  00 ...
122  00 00 16 00 00 00 00 00   s
132  00 ...
142  40 00 00 00 00 00 00 00   TOGGLE
154  00 ...
224  00 00 04 00 00 00 00 00   a
234  00 ...                    DONE은 gap 뒤 244 ms
```
FIX_CAPSLOCK이 켜져 있어도 LED를 모르면(0xFF) CapsLock 획은 없다.

### 7.2 기타 EVT 예

| 상황 | EVT |
|---|---|
| HELLO 응답(IDLE, USB+HID+인증, LED 모름, fw 0.1.5) | `81 01 00 01 05 00 20 F4 00 00 13 FF` |
| 부팅 직후 STATUS | `86 00 13 FF FF FF 00 00 00 00 00 20 00 00 FF 00 00 00 00` |
| job 1에 offset 3 DATA(받은 누계 0) | `85 05 11 01 00 00 00 00 00` 뒤 `84 01 00 04 00 00 00 00 05` |
| 작업 없을 때 CANCEL(0xFFFF) | `85 04 13 FF FF FF FF 00 00` |
| BEGIN 길이 2 (`10 00`) | `85 01 10 00 00 02 00 00 00` |

시험: `firmware/test/host`(C++ 단위 시험 + harness 회귀), `make -C firmware/test/host test`.
