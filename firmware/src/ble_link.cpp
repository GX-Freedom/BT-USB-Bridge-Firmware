#include "ble_link.h"

#include <Arduino.h>
#include <esp_random.h>
#include <string.h>

#include "board_backend.h"
#include "bridge_config.h"
#include "frame_msg.h"
#include "proto.h"

// 근거 줄 번호는 NimBLE-Arduino 2.5.2 (태그 2.5.2, 커밋 11876a7) 기준
namespace bridge {

void BleLink::begin(const char* name, uint32_t passkey, QueueHandle_t queue, BoardBackend& board) {
  queue_ = queue;
  board_ = &board;
  passkey_ = passkey;
  emitMutex_ = xSemaphoreCreateMutex();

  NimBLEDevice::init(name);
  NimBLEDevice::setSecurityAuth(true, true, true);  // 본딩, MITM, Secure Connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);
  // 기본값은 ENC만(NimBLEDevice.cpp 1000-1005행). Mac의 RPA를 풀려면 ID 키(IRK)도 주고받아야 함
  NimBLEDevice::setSecurityInitKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
  NimBLEDevice::setSecurityRespKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
  // setSecurityPasskey()는 일부러 부르지 않는다. 고정 패스키가 기본값 123456일 때만
  // 페어링마다 onPassKeyDisplay()가 불린다(NimBLEServer.cpp 666-675행). 거기서 페어링 창을 검사한다(R1).
  NimBLEDevice::setMTU(cfg::kPreferredMtu);

  server_ = NimBLEDevice::createServer();
  server_->setCallbacks(&serverCb_, false);
  server_->advertiseOnDisconnect(true);  // 기본값 false

  NimBLEService* svc = server_->createService(proto::SVC_UUID);
  // WRITE_NR 없음: macOS의 응답 없는 쓰기는 흐름 제어가 없음. 최대 길이 244(R2, 넘으면 ATT 오류 NimBLEServer.cpp 750-753행)
  NimBLECharacteristic* cmd = svc->createCharacteristic(
      proto::CMD_UUID, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_ENC | NIMBLE_PROPERTY::WRITE_AUTHEN,
      static_cast<uint16_t>(proto::MAX_FRAME));
  evtChr_ = svc->createCharacteristic(proto::EVT_UUID, NIMBLE_PROPERTY::NOTIFY);
  cmd->setCallbacks(&cmdCb_);
  // svc->start()는 2.5.0부터 아무 일도 안 함(NimBLEService.h 45-51행). 서버가 광고 시작 때 올림

  NimBLEAdvertisementData adv;
  adv.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  adv.addServiceUUID(proto::SVC_UUID);  // 3 + 18 = 21바이트
  NimBLEAdvertisementData scan;
  scan.setName(name);
  NimBLEAdvertising* a = NimBLEDevice::getAdvertising();
  // set*Data()는 내부 사본(m_advData/m_scanData)도 갱신한다. enableScanResponse()가 m_advDataSet을
  // false로 돌려서 start()가 두 사본을 다시 올리지만 내용은 같다(NimBLEAdvertising.cpp 148-151, 207-216,
  // 331-341, 359-369행). 순서는 결과에 영향 없음(R16).
  a->setAdvertisementData(adv);
  a->setScanResponseData(scan);
  a->enableScanResponse(true);
  a->start();
}

int BleLink::bondCount() { return NimBLEDevice::getNumBonds(); }

void BleLink::post(uint8_t kind) {
  FrameMsg m;
  m.kind = kind;
  m.len = 0;
  if (xQueueSend(queue_, &m, pdMS_TO_TICKS(10)) != pdTRUE) dropped_.fetch_add(1);
}

void BleLink::emit(const uint8_t* data, size_t len) {
  xSemaphoreTake(emitMutex_, portMAX_DELAY);  // ControlTask·PlayerTask가 동시에 보내지 않게(R10)
  if (connected_.load() && authed_.load() && evtChr_ != nullptr) {
    evtChr_->notify(data, len, connHandle_.load());  // NimBLECharacteristic.h 62행
  }
  xSemaphoreGive(emitMutex_);
}

void BleLink::openPairingWindow(uint32_t now) {
  if (locked_.load()) {
    log_w("페어링 모드 거부: 실패가 많아 광고 중지 중");
    return;
  }
  pairingUntil_.store(now + cfg::kPairingWindowMs);
  pairingOpen_.store(true);
  failures_.store(0);
  log_i("페어링 모드 60초");
  if (!connected_.load()) NimBLEDevice::startAdvertising();
}

// 삭제 뒤 창을 닫아 두면, 옛 키로 다시 붙는 Mac은 onConnect에서 바로 끊겨 실패 횟수가 늘지 않는다
void BleLink::closePairingWindow() {
  pairingOpen_.store(false);
  failures_.store(0);
  log_i("페어링 모드 끝(본드 삭제)");
}

void BleLink::clearAllBonds() {
  NimBLEDevice::deleteAllBonds();
  log_w("모든 본드 삭제");
  uint16_t h = connHandle_.load();
  if (connected_.load() && server_) server_->disconnect(h);
}

void BleLink::countFailure(uint32_t now) {
  uint8_t n = static_cast<uint8_t>(failures_.fetch_add(1) + 1);
  log_w("페어링·인증 실패 %u회", n);
  if (n >= cfg::kMaxPairFailures) {
    pairingOpen_.store(false);
    lockUntil_.store(now + cfg::kAdvLockoutMs);
    locked_.store(true);
    lockPending_.store(true);  // 광고 중지는 tick()에서
  }
}

void BleLink::tick(uint32_t now) {
  if (pairingOpen_.load() && static_cast<int32_t>(now - pairingUntil_.load()) >= 0) {
    pairingOpen_.store(false);
    log_i("페어링 모드 끝");
  }
  if (lockPending_.exchange(false)) {
    server_->advertiseOnDisconnect(false);  // 끊긴 직후 라이브러리가 광고를 다시 켜지 않게(NimBLEServer.cpp 509행)
    NimBLEDevice::stopAdvertising();
    kickPending_.store(true);
    log_w("실패 %u회: 광고 60초 중지", cfg::kMaxPairFailures);
  }
  if (locked_.load() && static_cast<int32_t>(now - lockUntil_.load()) >= 0) {
    locked_.store(false);
    failures_.store(0);
    server_->advertiseOnDisconnect(true);
    if (!connected_.load()) NimBLEDevice::startAdvertising();
    log_i("광고 다시 시작");
  }
  // R9: 연결 뒤 30초 안에 인증 안 되면 끊음
  if (connected_.load() && !authed_.load() && now - connectAt_.load() >= cfg::kUnauthTimeoutMs) {
    log_w("30초 동안 인증 안 됨: 끊음");
    kickPending_.store(true);
  }
  if (kickPending_.exchange(false) && connected_.load()) {
    server_->disconnect(connHandle_.load());
  }
}

// ---- NimBLE 콜백(NimBLE host 태스크) ----

void BleLink::ServerCb::onConnect(NimBLEServer* s, NimBLEConnInfo& info) {
  if (l_.locked_.load() || s->getConnectedCount() > 1 || l_.connected_.load()) {
    s->disconnect(info);  // Mac 한 대만, 잠금 중이면 거부
    return;
  }
  if (!l_.pairingOpen_.load() && NimBLEDevice::getNumBonds() == 0) {
    log_w("본드 없음 + 페어링 모드 아님: 연결 거부 (BOOT 짧게 눌러 페어링 모드)");
    s->disconnect(info);
    return;
  }
  l_.connHandle_.store(info.getConnHandle());
  l_.authed_.store(false);
  l_.passkeyShown_.store(false);
  l_.pairAllowed_.store(false);
  l_.connectAt_.store(millis());
  l_.mtu_.store(info.getMTU());
  l_.connected_.store(true);
  log_i("연결됨 handle=%u", info.getConnHandle());
}

void BleLink::ServerCb::onDisconnect(NimBLEServer* s, NimBLEConnInfo& info, int reason) {
  if (l_.locked_.load()) s->advertiseOnDisconnect(false);
  if (!l_.connected_.load() || info.getConnHandle() != l_.connHandle_.load()) return;  // 거부한 두 번째 연결
  l_.connected_.store(false);
  l_.authed_.store(false);
  l_.connHandle_.store(BLE_HS_CONN_HANDLE_NONE);
  // R9: 원자 플래그를 먼저 세워 Player가 바로 멈추게 하고, 큐는 Session 정리용
  l_.board_->fastDisconnect();
  l_.post(MSG_DISCONNECT);
  log_i("끊김 reason=%d", reason);
}

void BleLink::ServerCb::onMTUChange(uint16_t mtu, NimBLEConnInfo&) {
  l_.mtu_.store(mtu);
  log_i("MTU %u", mtu);
}

// 새 페어링(같은 기기의 재페어링 포함)이 시작될 때마다 불림
uint32_t BleLink::ServerCb::onPassKeyDisplay() {
  l_.passkeyShown_.store(true);
  const bool hasPin = l_.passkey_ != 0;
  if (hasPin && l_.pairingOpen_.load() && !l_.locked_.load()) {
    l_.pairAllowed_.store(true);
    log_i("페어링 요청: Mac에 PIN 입력 창이 떠야 함");
    return l_.passkey_;
  }
  // 창 밖이거나 PIN 없음: 아무도 모르는 패스키를 주고 끊는다. 이 페어링은 실패로 끝남.
  // esp_random()은 BLE가 켜진 뒤라야 참 난수라 부팅 때가 아니라 여기서 시도마다 뽑는다
  l_.pairAllowed_.store(false);
  l_.kickPending_.store(true);
  log_w("%s 거부", hasPin ? "페어링 모드가 아닌데 페어링 시도:" : "PIN 없음: 페어링");
  uint32_t v;
  do {
    v = 100000 + (esp_random() % 900000);
  } while (v == l_.passkey_ || v == 123456);
  return v;
}

void BleLink::ServerCb::onAuthenticationComplete(NimBLEConnInfo& info) {
  if (info.getConnHandle() != l_.connHandle_.load()) return;
  uint32_t now = millis();
  bool newPairing = l_.passkeyShown_.load();
  bool ok = info.isEncrypted() && info.isAuthenticated();
  if (newPairing && !l_.pairAllowed_.load()) ok = false;
  if (ok) {
    l_.authed_.store(true);
    l_.failures_.store(0);
    if (newPairing) {
      l_.pairingOpen_.store(false);  // 창 하나에 기기 하나
      log_i("새 기기 본딩 완료");
    }
    l_.post(MSG_AUTHENTICATED);
    log_i("인증됨 bonded=%d", info.isBonded() ? 1 : 0);
    return;
  }
  // 창 밖에서 만들어진 본드는 지운다(ble_gap_unpair는 연결도 끊음, NimBLEDevice.cpp 652-654행)
  if (info.isBonded() && newPairing && !l_.pairAllowed_.load()) NimBLEDevice::deleteBond(info.getIdAddress());
  l_.countFailure(now);
  l_.kickPending_.store(true);
}

// 쓰기 한 번 = 프레임 하나. 여기서 HID는 절대 부르지 않는다(큐로 넘김).
void BleLink::CmdCb::onWrite(NimBLECharacteristic* c, NimBLEConnInfo& info) {
  static FrameMsg m;  // NimBLE host 태스크 하나에서만 불리므로 static으로 스택 절약
  bool authed = info.isEncrypted() && info.isAuthenticated() && info.getConnHandle() == l_.connHandle_.load();
  NimBLEAttValue v = c->getValue();
  uint8_t code = l_.board_->fastWrite(authed, v.data(), v.size());
  if (code != 0) {
    log_w("쓰기 거부 code=%u len=%u", code, static_cast<unsigned>(v.size()));
    return;
  }
  m.kind = MSG_FRAME;
  m.len = v.size();
  memcpy(m.data, v.data(), v.size());
  if (xQueueSend(l_.queue_, &m, 0) != pdTRUE) l_.dropped_.fetch_add(1);
}

}  // namespace bridge
