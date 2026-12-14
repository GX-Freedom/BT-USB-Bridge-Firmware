# BT-USB-Bridge 펌웨어

Mac 에서 Bluetooth(BLE)로 받은 글을 USB 키보드 입력으로 대상 PC 에 치는 ESP32-S3 보드용 펌웨어입니다.
BT-USB-Bridge Mac 앱(.dmg)에 들어 있는 펌웨어의 소스이며, 앱의 [펌웨어 굽기] 가 굽는 이미지를 여기서 만들 수 있습니다.
앱에 든 펌웨어 판마다 태그가 있습니다(예: `v0.1.5`). 앱에 든 펌웨어와 같은 소스는 그 태그에서 받습니다.

## 지원 보드

- ESP32-S3 (USB 네이티브 포트가 있는 보드. 예: ESP32-S3 Super Mini, DevKitC-1)
- ESP32-C3 는 USB 키보드(USB HID) 기능이 없어 쓸 수 없습니다.

## 빌드

PlatformIO 가 필요합니다. 저장소 폴더에서:

```bash
python3 -m venv .pio/venv
.pio/venv/bin/pip install platformio
export PLATFORMIO_CORE_DIR=$PWD/.pio/core
```

- 앱에 들어가는 공용 이미지(PIN 없음): `PLATFORMIO_OFFLINE=0 bash firmware/build-app-image.sh`
  마지막 줄에 만들어진 `firmware.factory.bin` 경로가 나옵니다. PIN 은 앱이 구울 때 따로 씁니다.
- 직접 굽는 개발용 빌드: `firmware/include/secrets.example.h` 를 `secrets.h` 로 복사해 PIN 6자리를 정한 뒤
  `.pio/venv/bin/pio run -d firmware -e esp32s3-supermini -t upload`
  보드 종류별 env 는 `firmware/platformio.ini` 머리말에 있습니다.

`secrets.h` 는 git 에 올리지 않습니다(`.gitignore`). 빌드 스크립트는 macOS 를 기준으로 썼습니다.

호스트 시험: `make -C firmware/test/host` . 이 가운데 `syntax-backends`·`board-backend` 타깃은 이 저장소에 없는 Mac 앱 저장소의 Rust 파일이 있어야 해서 여기서는 실패합니다.

## 문서

- `docs/protocol.md`: Mac 앱과 보드 사이의 BLE 프로토콜
- `docs/hardware.md`: 포트, 핀, LED, BOOT 버튼

## 라이선스

이 저장소의 코드는 MIT 라이선스입니다(`LICENSE`). Copyright (c) 2026 Jin.

빌드한 펌웨어에는 아래 오픈소스가 함께 들어갑니다. 각 라이선스 전문은 `licenses/` 에 있습니다.

| 소프트웨어 | 라이선스 | 소스 |
|---|---|---|
| Arduino core for ESP32 3.3.12 | LGPL-2.1-or-later | https://github.com/espressif/arduino-esp32 (태그 3.3.12) |
| ESP-IDF 5.5 · Espressif Bluetooth·RF 라이브러리 · ESP Insights esp_diagnostics · Mbed TLS | Apache-2.0 | https://github.com/espressif/esp-idf |
| NimBLE-Arduino 2.5.2 · Apache Mynewt NimBLE | Apache-2.0 | https://github.com/h2zero/NimBLE-Arduino |
| TinyUSB · FreeRTOS Kernel · Xtensa HAL | MIT | ESP-IDF 에 포함 |
| newlib · TinyCrypt · micro-ecc · TLSF | BSD 계열 | ESP-IDF·NimBLE 에 포함 |
| GCC 실행 라이브러리(libstdc++·libgcc) | GPL-3.0 + GCC Runtime Library Exception | 툴체인에 포함 |

Arduino core for ESP32 는 LGPL-2.1 입니다. 이 저장소의 소스와 위 Arduino core 소스로, Arduino core 를 고친 판으로 펌웨어를 다시 빌드할 수 있습니다.
