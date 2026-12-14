// BT-USB-Bridge 펌웨어: BLE(Mac) → 키 동작 재생 → USB 키보드(대상 PC)
// 태스크: NimBLE host(core 0, 라이브러리) → frameQueue → ControlTask(core 0) / PlayerTask(core 1) / loop()(LED·버튼)
#include <Arduino.h>
#include <esp_partition.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <stdio.h>

// 남에게 주는 이미지에는 개발자 PIN이 섞이지 않게 secrets.h가 있어도 읽지 않는다
#if BRIDGE_PUBLIC_IMAGE
#elif __has_include("secrets.h")
#include "secrets.h"
#else
#error "firmware/include/secrets.h가 없습니다. secrets.example.h를 secrets.h로 복사하고 BRIDGE_PASSKEY를 정하세요."
#endif

#include "ble_link.h"
#include "board_backend.h"
#include "boot_button.h"
#include "boot_logic.h"
#include "bridge_config.h"
#include "bridge_keyboard.h"
#include "frame_msg.h"
#include "pin_slot.h"
#include "proto.h"
#include "rtos_port.h"
#include "status_led.h"
#include "usb_hid_port.h"

#if !BRIDGE_PUBLIC_IMAGE
// R3: secrets.h에 검사가 빠져 있어도 여기서 다시 막는다
static_assert(BRIDGE_PASSKEY >= 100000 && BRIDGE_PASSKEY <= 999999 && BRIDGE_PASSKEY != 123456,
              "BRIDGE_PASSKEY: 10진수 6자리(앞자리 0 금지, 123456 금지)");
#endif

// 네이티브 USB를 TinyUSB 키보드로 쓰려면 OTG 모드여야 함(platformio.ini build_unflags/build_flags)
#if !defined(ARDUINO_USB_MODE) || ARDUINO_USB_MODE != 0
#error "ARDUINO_USB_MODE=0 이어야 합니다. `pio run -v`로 -DARDUINO_USB_MODE=1이 남았는지 확인하세요."
#endif
#if defined(ARDUINO_USB_CDC_ON_BOOT) && ARDUINO_USB_CDC_ON_BOOT
#error "ARDUINO_USB_CDC_ON_BOOT=0 이어야 합니다(대상 PC에는 키보드만 보이게)."
#endif

using namespace bridge;

namespace {

RtosLock gLock;
RtosClock gClock;
TaskSignal gWake;
BridgeKeyboard gKeyboard;  // 전역 생성자에서 HID 인터페이스 등록. USB.begin()보다 먼저여야 함
UsbHidPort gHid(gKeyboard);
BleLink gBle;
BoardBackend gBoard(gLock, gClock, gBle, gHid, gWake);
QueueHandle_t gQueue = nullptr;
TaskHandle_t gControlTask = nullptr;
TaskHandle_t gPlayerTask = nullptr;
StatusLed gLed;
BootButton gButton;
char gName[16];

void onUsbChanged() {  // Arduino USB 이벤트 태스크
  FrameMsg m;
  m.kind = MSG_USB_STATE;
  m.len = 0;
  xQueueSend(gQueue, &m, 0);
}

void controlTask(void*) {
  static FrameMsg m;
  for (;;) {
    if (xQueueReceive(gQueue, &m, pdMS_TO_TICKS(100)) == pdTRUE) {
      gBoard.control(m);
    }
    if (gBle.takeDroppedFrames() != 0) gBoard.onQueueOverflow();
  }
}

void playerTask(void*) {
  for (;;) {
    BoardDeadline r = gBoard.poll();
    uint32_t waitMs = cfg::kPlayerIdleWaitMs;
    if (r.hasDeadline) {
      int32_t d = static_cast<int32_t>(r.at - gClock.nowMs());
      waitMs = d > 0 ? static_cast<uint32_t>(d) : 0;
    }
    if (waitMs > 0) {
      gWake.wait(waitMs);  // 새 데이터·취소가 오면 notify로 일찍 깸
    } else {
      vTaskDelay(1);  // 할 일이 몰렸을 때 다른 태스크에 양보
    }
  }
}

// 0 = PIN 없음. Mac 앱이 spiffs 파티션 맨 앞에 PIN을 써넣는다(이 펌웨어는 그 파티션에 파일 시스템을 두지 않음)
uint32_t bootPasskey() {
  uint32_t passkey = 0;
  uint8_t slot[kPinSlotSize];
  const esp_partition_t* part =
      esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
  if (part && esp_partition_read(part, 0, slot, sizeof(slot)) == ESP_OK) passkey = pinFromSlot(slot);
#if !BRIDGE_PUBLIC_IMAGE
  if (passkey == 0) passkey = BRIDGE_PASSKEY;
#endif
  return passkey;
}

void logStacks() {
  // ESP-IDF FreeRTOS는 스택 단위가 바이트(StackType_t = uint8_t)
  Serial.printf("[stack] control free min %u B / player free min %u B / loop free min %u B\n",
                static_cast<unsigned>(uxTaskGetStackHighWaterMark(gControlTask)),
                static_cast<unsigned>(uxTaskGetStackHighWaterMark(gPlayerTask)),
                static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
}

}  // namespace

void setup() {
  Serial.begin(115200);  // CDC 끔 → Serial = UART0(GPIO43/44), 보드의 "UART" 포트
  uint64_t mac = ESP.getEfuseMac();
  snprintf(gName, sizeof(gName), "BTUSB-%02X%02X", static_cast<unsigned>((mac >> 32) & 0xFF),
           static_cast<unsigned>((mac >> 40) & 0xFF));

#if BT_BRIDGE_RUST_BOARD == 1
  const bool lockReady = gLock.begin();
#else
  gLock.begin();
#endif
  gQueue = xQueueCreate(cfg::kFrameQueueLen, sizeof(FrameMsg));
#if BT_BRIDGE_RUST_BOARD == 1
  if (!lockReady || !gQueue) {
    Serial.printf("Rust board startup failed (state mutex %u, frame queue %u)\n", lockReady, gQueue != nullptr);
    for (;;) delay(1000);
  }
  const uint8_t status = gBoard.begin();
  if (status != BT_BOARD_OK) {
    Serial.printf("Rust board init failed (0x%02x)\n", status);
    for (;;) delay(1000);
  }
#endif
  gLed.begin(BRIDGE_RGB_PIN);
  gButton.begin(BRIDGE_BOOT_PIN);

  gHid.begin(&onUsbChanged);
  const uint32_t passkey = bootPasskey();
  gBle.begin(gName, passkey, gQueue, gBoard);

  xTaskCreatePinnedToCore(playerTask, "player", cfg::kPlayerStack, nullptr, cfg::kPlayerPrio, &gPlayerTask,
                          cfg::kPlayerCore);
  gWake.bind(gPlayerTask);
  xTaskCreatePinnedToCore(controlTask, "control", cfg::kControlStack, nullptr, cfg::kControlPrio, &gControlTask,
                          cfg::kControlCore);

  // passkey는 찍지 않음
  Serial.printf("\nBT-USB-Bridge fw %u.%u.%u proto %u\n", proto::FW_MAJOR, proto::FW_MINOR, proto::FW_PATCH,
                proto::PROTO_VERSION);
  Serial.printf("name %s, MTU pref %u, bonds %d, usb %s, rgb pin %d\n", gName, cfg::kPreferredMtu, gBle.bondCount(),
                gHid.mounted() ? "mounted" : "not mounted", BRIDGE_RGB_PIN);
  Serial.printf("board %s, rgb order %s\n", BRIDGE_BOARD_NAME,
                BRIDGE_RGB_ORDER == LED_COLOR_ORDER_GRB ? "GRB" : (BRIDGE_RGB_ORDER == LED_COLOR_ORDER_RGB ? "RGB" : "other"));
  if (passkey == 0) Serial.println("PIN 없음: 새 페어링을 모두 거부함");
  if (gBle.bondCount() == 0) Serial.println("본드 없음: BOOT를 짧게 눌러 60초 페어링 모드를 여세요");
  Serial.println("본드 전체 삭제: BOOT 짧게(페어링 모드) → 60초 안에 BOOT 5초");
}

void loop() {
  static uint32_t nextStackLog = cfg::kStackLogFirstMs;
  static bool wasActive = false;
  uint32_t now = millis();

  gBle.tick(now);  // 창 만료를 먼저 반영한 뒤 버튼을 판정

  ButtonEvent ev = gButton.poll(now);
  if (ev != ButtonEvent::None) {
    // 입력은 한 번만 읽어서 순수 함수로 결정(boot_logic.h, 호스트 시험 test_boot.cpp)
    BootDecision d = decideBootAction(ev, gBoard.bootBusy(), gBle.pairingOpen(), gBle.pairingInProgress(),
                                      gBle.bondCount(), gBle.lockedOut());
    switch (d.action) {
      case BootAction::CancelJob:  // 작업 중에는 취소만. 창은 열지 않음
        if (gBoard.cancelLocal()) Serial.println("BOOT: 작업 취소");
        break;
      case BootAction::OpenPairing:
        gBle.openPairingWindow(now);
        break;
      case BootAction::ClearBonds:
        gBle.clearAllBonds();
        gBle.closePairingWindow();
        gLed.flashBondClear(now);
        Serial.println("BOOT 5초: 모든 본드 삭제, 페어링 모드 닫음");
        break;
      case BootAction::DenyClear:
        gLed.flashDenied(now);
        Serial.printf("BOOT 5초: 본드 삭제 안 함(%s)\n", denyReasonText(d.reason));
        break;
      case BootAction::None:
        break;
    }
  }

  const BoardLed led = gBoard.led(wasActive);
  if (wasActive && !led.typing && led.lastStatus != proto::DONE_COMPLETED) gLed.flashError(now);
  wasActive = led.typing;

  uint8_t uf = gHid.usbFlags();
  bool usbUp = (uf & proto::F_USB_MOUNTED) && !(uf & proto::F_USB_SUSPENDED);
  if (gBle.lockedOut()) gLed.set(LedState::LockedOut);
  else if (gBle.pairingInProgress()) gLed.set(LedState::Pairing);
  else if (!gBle.connected() || !gBle.authenticated())
    gLed.set(gBle.pairingOpen() ? LedState::PairingWindow
                                : (gBle.connected() ? LedState::Connected : LedState::Advertising));
  else if (led.typing) gLed.set(LedState::Typing);
  else gLed.set(usbUp ? LedState::Ready : LedState::NoUsb);
  gLed.update(now);

  if (static_cast<int32_t>(now - nextStackLog) >= 0) {
    logStacks();
    nextStackLog = now + cfg::kStackLogEveryMs;
  }
  delay(cfg::kButtonPollMs);
}
