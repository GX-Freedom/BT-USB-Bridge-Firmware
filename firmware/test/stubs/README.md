# 어댑터 문법 검사용 스텁

`make -C firmware/test/host syntax`가 `firmware/src/*.cpp`를 `g++ -fsyntax-only`로 검사할 때 쓴다.
실제 빌드에는 쓰이지 않는다(PlatformIO는 이 폴더를 보지 않음).
`make test`의 LED 색 순서 시험은 `Arduino.h`로 `status_led.cpp`를 실제로 빌드하고, `rgbLedWriteOrdered`는 `host/test_led_order.cpp`의 기록용 정의와 링크한다.

- 각 선언 옆 주석은 근거 위치다.
  - `ard:` = arduino-esp32 태그 3.3.12 (`esp32-core-3.3.12.tar.xz`와 같음)
  - `idf:` = esp32-arduino-libs 3.3.12 `esp32s3/include/...` (ESP-IDF v5.5.5)
  - `tusb:` = 같은 libs의 `arduino_tinyusb/tinyusb/src/...`
  - `nim:` = NimBLE-Arduino 태그 2.5.2 (커밋 11876a7) `src/...`
- 시그니처만 옮겼다. 매크로 값 일부(TUD_HID_REPORT_DESC_KEYBOARD 등)는 줄인 가짜 값이다.
- 이 저장소 코드의 오타·시그니처 오용은 잡지만, 실제 헤더와 100% 같다는 보장은 아니다. 최종 확인은 `pio run`.
