// NimBLE GATT 서버, 보안(패스키 본딩 + 페어링 창), onWrite → 큐, notify 직렬화
#pragma once

#include <atomic>

#include <NimBLEDevice.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>

#include "ports.h"

namespace bridge {

class BoardBackend;

class BleLink : public IEventSink {
 public:
  // passkey 0 = PIN 없음(새 페어링을 모두 거부)
  void begin(const char* name, uint32_t passkey, QueueHandle_t queue, BoardBackend& board);

  void emit(const uint8_t* data, size_t len) override;  // 인증된 연결에만 notify(R10 뮤텍스)
  void tick(uint32_t now);                               // loop()에서 20 ms마다

  void openPairingWindow(uint32_t now);                  // BOOT 짧게 누름(작업 없을 때)
  void closePairingWindow();                             // 본드 삭제 뒤 창 닫기
  void clearAllBonds();                                  // 창 안에서 BOOT 5초(판정은 decideBootAction)

  bool connected() const { return connected_.load(); }
  bool authenticated() const { return authed_.load(); }
  bool pairingOpen() const { return pairingOpen_.load(); }
  // 연결된 상태에서 새 페어링(PIN 입력)이 진행 중. 실패로 끊기면 false
  bool pairingInProgress() const { return connected_.load() && passkeyShown_.load() && !authed_.load(); }
  bool lockedOut() const { return locked_.load(); }
  uint32_t takeDroppedFrames() { return dropped_.exchange(0); }
  uint16_t mtu() const { return mtu_.load(); }
  int bondCount();

 private:
  class ServerCb : public NimBLEServerCallbacks {
   public:
    explicit ServerCb(BleLink& l) : l_(l) {}
    void onConnect(NimBLEServer* s, NimBLEConnInfo& info) override;
    void onDisconnect(NimBLEServer* s, NimBLEConnInfo& info, int reason) override;
    void onMTUChange(uint16_t mtu, NimBLEConnInfo& info) override;
    uint32_t onPassKeyDisplay() override;
    void onAuthenticationComplete(NimBLEConnInfo& info) override;

   private:
    BleLink& l_;
  };

  class CmdCb : public NimBLECharacteristicCallbacks {
   public:
    explicit CmdCb(BleLink& l) : l_(l) {}
    void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& info) override;

   private:
    BleLink& l_;
  };

  void post(uint8_t kind);
  void countFailure(uint32_t now);

  ServerCb serverCb_{*this};
  CmdCb cmdCb_{*this};
  NimBLEServer* server_ = nullptr;
  NimBLECharacteristic* evtChr_ = nullptr;
  QueueHandle_t queue_ = nullptr;
  BoardBackend* board_ = nullptr;
  SemaphoreHandle_t emitMutex_ = nullptr;
  uint32_t passkey_ = 0;

  std::atomic<uint16_t> connHandle_{BLE_HS_CONN_HANDLE_NONE};
  std::atomic<bool> connected_{false};
  std::atomic<bool> authed_{false};
  std::atomic<uint32_t> connectAt_{0};
  std::atomic<uint16_t> mtu_{23};

  std::atomic<bool> pairingOpen_{false};
  std::atomic<uint32_t> pairingUntil_{0};
  std::atomic<bool> passkeyShown_{false};     // 이 연결에서 새 페어링이 시작됨
  std::atomic<bool> pairAllowed_{false};      // 그 페어링이 창 안에서 시작됨
  std::atomic<uint8_t> failures_{0};
  std::atomic<bool> locked_{false};
  std::atomic<uint32_t> lockUntil_{0};
  std::atomic<bool> lockPending_{false};
  std::atomic<bool> kickPending_{false};
  std::atomic<uint32_t> dropped_{0};
};

}  // namespace bridge
