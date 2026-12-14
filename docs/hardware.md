# 하드웨어: ESP32-S3 Super Mini (기본) / ESP32-S3-DevKitC-1

| 보드 | env | 칩·메모리 | USB |
|---|---|---|---|
| ESP32-S3 Super Mini (기본) | `esp32s3-supermini`, `-rgb`, `-release`, `-rgb-release` | 흔히 ESP32-S3FH4R2: 내장 플래시 4 MB, 내장 PSRAM 2 MB(QSPI). PSRAM은 쓰지 않음 | USB-C 하나 |
| ESP32-S3-DevKitC-1 N8 | `esp32s3`, `esp32s3-release`, `esp32s3-led38` | 플래시 8 MB, PSRAM 없음 | "UART" + "USB" 2개 |

다른 모듈이면 `platformio.ini`의 보드 설정을 조정한다.

## Super Mini (기본 보드)

무명 제조사 보드라 공장마다 플래시/PSRAM, LED 배선, LED 색 순서가 다를 수 있다(실물로 확인하지 않은 값). 아래 값은 흔한 ESP32-S3FH4R2 기준이고, 실제 보드는 Gate 0에서 확인한다.

```
 평소(펌웨어 실행 중)                          굽기 모드(BOOT 누른 채 RESET)
 USB-C ── 대상 PC: USB 키보드                    USB-C ── Mac: ROM 굽기 포트
          "BT-USB-Bridge Keyboard" 303A:1001             "USB JTAG/serial debug unit" 303A:1001
          시리얼 포트 없음                               /dev/cu.usbmodem*
 패드 TX43/RX44/GND ── 3.3 V USB-UART 변환기 ── Mac: 로그(115200)
```

| 항목 | 내용 |
|---|---|
| 보드 정의 | `esp32-s3-devkitc-1` + `board_upload.flash_size = 4MB` + `board_build.partitions = default.csv`. `esp32-s3-devkitc1-n4r2.json`은 `default_4MB.csv`를 가리키는데 3.3.12 코어 `tools/partitions`에 그 파일이 없어(코어 `pioarduino-build.py` 49-65행 → builder `main.py` 328-334행에서 빌드 멈춤) 쓰지 않음 |
| 파티션 | `default.csv`: nvs 0x9000(20 KB), otadata, app0·app1 각 1.25 MB, spiffs, coredump 0x3F0000. 앱 크기 한도는 app0 크기(빌드 때 `maximum_size`가 이 값으로 바뀜). v0.1.3 펌웨어 이미지는 약 0.67 MB(51%) |
| 플래시 크기 | `board_upload.flash_size`는 이미지 헤더(elf2image)용. 업로드 때 esptool은 `--flash-size detect`로 칩을 읽음 |
| PSRAM | 쓰지 않음. **`-DBOARD_HAS_PSRAM`을 넣지 말 것.** 없으면 `esp32-hal-psram.h`가 `CONFIG_SPIRAM`을 지워 부팅 때 `psramInit`이 들어가지 않음(빌드한 ELF에 심볼 없음을 확인) |
| USB 모드 | OTG(TinyUSB) 그대로: `ARDUINO_USB_MODE=0`, `ARDUINO_USB_CDC_ON_BOOT=0` |
| BOOT / RESET | BOOT = GPIO0(누르면 LOW). RESET = EN |
| RGB LED | WS2812, GPIO48(`BRIDGE_RGB_PIN` 기본). 색 순서 기본 GRB, RGB 보드(예: HW747 V0.0.2)는 `esp32s3-supermini-rgb`(`-DBRIDGE_RGB_ORDER=LED_COLOR_ORDER_RGB`), 릴리스는 `esp32s3-supermini-rgb-release` |
| 전원 LED | 빨간 전원 LED가 GPIO48(RGB LED 데이터선)에 같이 물려 있다는 자료가 있으나 실물로 확인하지 않음 → 빨간 LED가 깜박이거나 RGB 색이 틀어질 수 있음 [추정, 실기 확인]. 펌웨어로 따로 끌 수 없음 |
| 로그 | UART0 = TX GPIO43 / RX GPIO44 패드. 3.3 V USB-UART 변환기를 연결(보드 TX → 변환기 RX, 보드 RX → 변환기 TX, GND). 변환기 VCC는 연결하지 않음 |

### 굽기 절차 (업로드할 때마다)

펌웨어가 돌면 USB-C가 키보드가 되어 PC 쪽에서 보드를 굽기 모드로 보낼 방법이 없다. 1200 bps 터치 재부팅은 USB CDC에만 있고(`USBCDC.cpp` 282-284행), 이 펌웨어는 CDC를 만들지 않는다. 그래서 업로드할 때마다 BOOT + RESET이 필요하다.

1. USB-C를 Mac에 꽂는다.
2. BOOT를 누른 채 RESET을 눌렀다 떼고, BOOT를 뗀다 → ROM 굽기 모드(`/dev/cu.usbmodem*`가 생김).
3. `pio run -t upload --upload-port /dev/cu.usbmodemXXXX` (기본 env가 `esp32s3-supermini`). 다시 꽂거나 모드가 바뀌면 포트 번호가 바뀔 수 있다.
4. esptool이 `--after hard-reset`으로 재시작한다. 그대로 굽기 모드에 남으면 RESET 한 번.
5. 대상 PC에 꽂으면 키보드로 보인다.

- esptool 기본 인자는 `--before default-reset --after hard-reset`(builder `main.py` 1907-1910행). 굽기 모드에서 문제가 있으면 `board_upload.before_reset = no-reset`으로 바꿔 본다 [실기 확인].
- 펌웨어가 부팅 중 계속 죽어도 ROM 굽기 모드(BOOT + RESET)는 항상 살아 있어 복구할 수 있다.
- 케이스에 넣은 뒤에는 BOOT·RESET을 도구 핀으로 누른다(`hardware/case` 설계서).

## DevKitC-1: USB 포트 2개

```
           ┌──────────── ESP32-S3-DevKitC-1 ────────────┐
 Mac  ◄────┤ "UART" 포트  (USB-UART 브리지 칩, GPIO43/44)│  업로드 + 로그(115200)
           │                                             │
 대상 PC ◄─┤ "USB" 포트   (네이티브 USB, GPIO19/20)      │  USB 키보드(TinyUSB OTG)
           └─────────────────────────────────────────────┘
                 ▲ BLE (Mac과 페어링)
```

| 포트 | 연결 | 용도 |
|---|---|---|
| UART | Mac(개발할 때만) | `pio run -e esp32s3 -t upload`, `pio device monitor -e esp32s3`. `Serial` = UART0 |
| USB | 대상 PC(Windows/Linux) | 키보드로만 보임(VID 0x303A, PID 0x1001, 이름 "BT-USB-Bridge Keyboard"). CDC 시리얼 포트는 안 생김 |

- v0.1.3부터 기본 env가 Super Mini다. DevKitC-1은 `-e esp32s3`(또는 `esp32s3-release`, `esp32s3-led38`)를 꼭 붙인다. 붙이지 않으면 4 MB 이미지·`default.csv` 파티션이 올라가 8 MB 중 4 MB만 쓰게 된다(동작은 하지만 의도한 설정이 아님).
- 네이티브 USB 포트로 올리려면 Super Mini처럼 BOOT를 누른 채 RESET해야 한다. 보통은 UART 포트로 올린다.
- 두 케이블을 동시에 꽂아도 된다. 실사용은 대상 PC 쪽 하나만(전원도 여기서).
- 포트가 여러 개 보이면 `platformio.ini`의 `upload_port`/`monitor_port`에 UART 포트(예: `/dev/cu.usbserial-*`, `/dev/cu.SLAB_USBtoUART`)를 적는다.

## 공통

- 펌웨어는 `ARDUINO_USB_MODE=0`(OTG), `ARDUINO_USB_CDC_ON_BOOT=0`으로 빌드한다. 값이 다르면 `main.cpp`의 `#error`로 빌드가 멈춘다.
- USB ID는 303A:1001이다. `USB.cpp`(20행)가 variant `pins_arduino.h`(`USB_PID 0x1001`)를 먼저 읽어 28-33행의 기본값 0x0002를 쓰지 않는다. v0.1.2까지 문서의 0x0002는 틀렸다. ROM 굽기 모드도 303A:1001이라 ID가 같다 → Windows에서 드라이버·포트를 헷갈릴 수 있다 [추정, 실기 확인].
- PlatformIO Core 6.2.0 이상. 첫 빌드 뒤 `pio run -v`에서 `-DARDUINO_USB_MODE=0`만 있는지 확인한다.
- 절전 중인 PC는 깨우지 못한다(원격 깨우기는 v0.2 후보). 절전 중이면 작업 시작이 `E_USB_NOT_READY`로 거부되거나 중단(ABORTED_USB)된다.

## 핀

| 기능 | 핀 | 설정 |
|---|---|---|
| RGB LED(WS2812) | 48 | `BRIDGE_RGB_PIN`(기본 48 = variant `PIN_RGB_LED`). 색 순서 `BRIDGE_RGB_ORDER`(기본 `LED_COLOR_ORDER_GRB`, Super Mini RGB 보드는 `esp32s3-supermini-rgb`). DevKitC-1 v1.1은 38이라는 설명이 있음 [실기 확인] → `pio run -e esp32s3-led38` |
| BOOT 버튼 | 0 | `BRIDGE_BOOT_PIN`. 누르면 LOW(내부 풀업) |
| 로그 UART0 | TX 43 / RX 44 | DevKitC-1: UART 포트에 연결됨. Super Mini: 패드 → 외부 USB-UART 변환기 |
| 네이티브 USB | D− 19 / D+ 20 | DevKitC-1 "USB" 포트 / Super Mini USB-C |

## LED 색

우선순위 위에서부터. 본드 삭제·거부·오류 깜박임은 다른 상태보다 먼저 보인다.

| 상태 | 색 |
|---|---|
| 본드 삭제(페어링 모드 안에서 BOOT 5초) | 빨강 1초 동안 5회 빠르게 |
| BOOT 5초 거부(지우지 않음) | 청록(초록+파랑) 0.6초 동안 3회 빠르게. 다른 상태에서 안 쓰는 색 |
| 작업이 COMPLETED가 아니게 끝남(취소·끊김·오류) | 빨강 3초 |
| 페어링 실패 3회, 광고 60초 중지 | 빨강 천천히 깜박 |
| 페어링 진행 중(Mac에 PIN 창) | 보라 고정 |
| 페어링 모드(60초 창), 아직 인증 전 | 보라 천천히 깜박 |
| 광고 중(연결 없음) | 파랑 천천히 깜박 |
| 연결됨, 인증 전 | 파랑 고정 |
| 타이핑 중 | 하양 빠르게 깜박 |
| 인증됨 + USB 연결 + 대기 | 초록 고정 |
| 인증됨 + USB 없음(또는 절전) | 노랑 고정 |

색 순서가 맞지 않는 보드(GRB/RGB)에서는 빨강↔초록이 바뀌어 보라↔청록도 바뀌어 보인다(파랑·노랑·하양은 그대로). 대기 상태가 빨강으로 보이면 `esp32s3-supermini-rgb`로 다시 굽는다.

## BOOT 버튼

| 누름 | 동작 |
|---|---|
| 짧게(1초 미만) + 작업 중 | 작업 취소 시도(RUNNING이면 DONE CANCELLED, 키 놓기 + 영문 복귀). 정리 중(FINISHING)이나 TOGGLE_ONCE 대기 중이면 할 일 없음. 창은 열지 않음 |
| 짧게(1초 미만) + 작업 없음 | 페어링 모드 60초. 이 창 안에서만 새 기기 페어링 가능. 한 기기가 본딩되면 창이 바로 닫힘. 광고 중지 중이면 열리지 않음 |
| 5초 누르고 있기 + 페어링 모드 안 + 본드 있음 | 모든 본드 삭제 + 지금 연결 끊기 + 페어링 모드 닫기(빨강 5회) |
| 5초 누르고 있기 + 그 밖(창 밖, 작업 중, 페어링 진행 중, 광고 중지 중, 본드 0개) | 지우지 않음(청록 3회, 시리얼 로그에 이유). 본드 0개면 창은 그대로 |
| 1~5초 사이에 뗌 | 아무 일 없음 |

- 판정 시간: 눌림·뗌은 40 ms 동안 같은 값이어야 확정(20 ms 폴링). "짧게"는 확정된 눌림부터 확정된 뗌까지 1000 ms 미만이라, 실제로는 약 1초(폴링 간격 ±20 ms)까지 짧게로 인정된다. 5초 판정은 손가락을 댄 뒤 약 5.04초(디바운스 40 ms + 5000 ms)에 누른 채로 일어난다.
- 누름 한 번이 짧게이면서 5초일 수는 없다. 본드 삭제는 "짧게(창 열기) → 다시 5초", 누름 두 번이다.
- 5초 판정 순간에 창이 이미 끝났으면 지우지 않는다. 판정 로직은 `firmware/lib/bridge_core/src/boot_logic.*`(순수 C++, 호스트 시험 `test_boot.cpp`).
- 본드 삭제 뒤 창을 닫는 이유: 옛 키를 가진 Mac이 자동으로 다시 붙어도 "본드 0개 + 창 닫힘"이라 연결 즉시 끊기고, 실패 횟수(3회면 광고 중지)가 쌓이지 않는다.

## 보안 동작 요약

- 고정 6자리 PIN(`firmware/include/secrets.h`의 `BRIDGE_PASSKEY`) + 본딩 + Secure Connections + MITM. ESP는 DisplayOnly라 Mac 쪽에서 PIN을 입력한다.
- 고정 PIN의 한계: 엿보거나 같은 PIN을 오래 쓰면 MITM 보호가 약해진다. 그래서 새 페어링은 페어링 모드(60초)에서만 받는다.
  - 창 밖에서 페어링을 시도하면 아무도 모르는 무작위 패스키를 주고 연결을 끊는다(페어링은 실패).
  - 본드가 하나도 없고 페어링 모드도 아니면 연결 자체를 바로 끊는다.
  - 페어링·인증 실패 3회 → 페어링 모드 종료 + 광고 60초 중지.
  - 연결 뒤 30초 안에 인증(암호화 + MITM)이 안 되면 끊는다.
- 같은 기기의 재페어링(REPEAT_PAIRING)은 NimBLE-Arduino 2.5.2가 옛 본드를 지우고 다시 페어링을 받는다. 이 동작은 앱에서 바꿀 수 없다(이 이벤트는 연결 콜백에만 가고 `setCustomGapHandler` 리스너에는 가지 않음: NimBLE 2.5.2 `ble_gap.c` 8518-8532행, `NimBLEServer.cpp` 608-626행). 창 밖이면 위 규칙대로 새 페어링이 실패하므로 침입은 안 되지만, 그 기기의 옛 본드는 지워질 수 있다 → Mac에서 기기를 지우고 페어링 모드에서 다시 페어링.
- 펌웨어의 GATT를 바꾼 뒤에는 BOOT 짧게(페어링 모드) → 60초 안에 BOOT 5초(본드 삭제) → Mac Bluetooth 설정에서 기기 삭제 → BOOT 짧게 → `bt-bridge pair` 순서로 다시 페어링한다.

## 부팅 로그(UART0 115200, Super Mini는 TX43/RX44 변환기)

```
BT-USB-Bridge fw 0.1.5 proto 1
name BTUSB-1A2B, MTU pref 247, bonds 1, usb mounted, rgb pin 48
board supermini, rgb order GRB          (DevKitC-1 env는 board devkitc1)
본드 전체 삭제: BOOT 짧게(페어링 모드) → 60초 안에 BOOT 5초
[stack] control free min ... B / player free min ... B / loop free min ... B   (3초 뒤, 이후 60초마다)
```
PIN은 출력하지 않는다.

## 펌웨어 태스크

| 태스크 | 스택 | 우선순위 | 코어 | 역할 |
|---|---|---|---|---|
| NimBLE host | 5120 B(sdkconfig) | 라이브러리 | 0 | onWrite → 큐(HID 호출 안 함), 취소·끊김 원자 플래그 |
| ControlTask | 6144 B | 4 | 0 | 큐 → Session(프레임 해석, 크레딧) |
| PlayerTask | 8192 B | 5 | 1 | Player(키 동작 재생, `USBHID::SendReport`) |
| loop() | 8192 B(Arduino) | 1 | 1 | BOOT 버튼, LED, 보안 타이머, 스택 로그 |

EVT notify는 뮤텍스로 직렬화한다(ControlTask와 PlayerTask가 둘 다 보냄).
