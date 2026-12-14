#include <Arduino.h>
#include <NimBLEDevice.h>
#include <USB.h>
#include <USBHID.h>
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <esp_partition.h>

#include "bridge_config.h"
#include "frame_msg.h"
#include "fakes.h"

using namespace bridge;
using namespace bridge::test;
using Bytes = std::vector<uint8_t>;

void setup();
void loop();

struct QueueDefinition {
  bool locked = false;
  unsigned capacity = 0;
  std::deque<FrameMsg> messages;
};
struct tskTaskControlBlock { TaskFunction_t run = nullptr; };

namespace {
struct EndTaskStep {};
struct StartupStopped {};
QueueDefinition frames, stateLock, emitLock;
tskTaskControlBlock control, player, arduino, ble;
TaskHandle_t current = &arduino;
NimBLEServer server;
NimBLEService service;
NimBLEAdvertising advertising;
NimBLECharacteristic command, events;
NimBLEConnInfo info;
NimBLEServerCallbacks* serverCb = nullptr;
NimBLECharacteristicCallbacks* commandCb = nullptr;
esp_event_handler_t usbCb = nullptr;
USBHIDDevice* keyboard = nullptr;
uint16_t peer = 7;
uint32_t now = 1000, lastWait = 0;
unsigned mutexCreates = 0, tasksCreated = 0, usbStarts = 0, bleStarts = 0;
unsigned wakes = 0, wakesAtEnqueue = 0, receives = 0;
bool encrypted = true, authenticated = true, pressed = false, mounted = false;
std::string startupCase, lastLog;
Bytes writeValue, attBytes;
std::vector<Bytes> reports;
std::vector<std::pair<uint16_t, Bytes>> notifications;
std::array<uint8_t, 3> color;

void runTask(tskTaskControlBlock& task) {
  receives = 0;
  current = &task;
  try { task.run(nullptr); }
  catch (EndTaskStep&) { current = &arduino; return; }
  std::abort();
}
void drain() {
  while (!frames.messages.empty()) runTask(control);
}
void writeCommand(const Bytes& bytes) {
  current = &ble;
  writeValue = bytes;
  commandCb->onWrite(&command, info);
  std::fill(attBytes.begin(), attBytes.end(), 0xee);
  current = &arduino;
}
bool notified(uint16_t handle, const char* hex) {
  return std::find(notifications.begin(), notifications.end(), std::make_pair(handle, fromHex(hex))) != notifications.end();
}
void beginJob(uint16_t id) {
  writeCommand(fBegin(id, 3, 1, 0, 0, 10, 7, 2, 0));
  writeCommand(fData(id, 0, {proto::OP_STROKE, 0, 4}));
  writeCommand(fEnd(id, 3));
  drain();
}
void connect(uint16_t handle) {
  current = &ble;
  peer = handle;
  serverCb->onConnect(&server, info);
  serverCb->onAuthenticationComplete(info);
  current = &arduino;
}
void usbEvent(int32_t event) { usbCb(nullptr, ARDUINO_USB_EVENTS, event, nullptr); }
}  // namespace

HardwareSerial Serial0;
EspClass ESP;
ESPUSB USB;
esp_event_base_t const ARDUINO_USB_EVENTS = "USB";
uint64_t EspClass::getEfuseMac() { return 0; }
void HardwareSerial::begin(unsigned long) {}
size_t HardwareSerial::printf(const char* fmt, ...) {
  char text[256];
  va_list args;
  va_start(args, fmt);
  int n = std::vsnprintf(text, sizeof(text), fmt, args);
  va_end(args);
  lastLog = text;
  return n;
}
size_t HardwareSerial::println(const char*) { return 0; }
int log_printf(const char*, ...) { return 0; }
unsigned long millis() { return now; }
void delay(uint32_t ms) { if (ms == 1000 && !startupCase.empty()) throw StartupStopped{}; }
void pinMode(uint8_t, uint8_t) {}
int digitalRead(uint8_t) { return pressed ? LOW : 1; }
void rgbLedWriteOrdered(uint8_t, rgb_led_color_order_t order, uint8_t r, uint8_t g, uint8_t b) {
  assert(order == BRIDGE_RGB_ORDER);
  color = {r, g, b};
}
extern "C" uint32_t esp_random() { return 123; }
extern "C" const esp_partition_t* esp_partition_find_first(esp_partition_type_t, esp_partition_subtype_t, const char*) {
  return nullptr;
}
extern "C" esp_err_t esp_partition_read(const esp_partition_t*, size_t, void*, size_t) { return -1; }

QueueHandle_t xQueueCreateMutex(uint8_t) {
  if (++mutexCreates == 1 && startupCase == "no-mutex") return nullptr;
  return mutexCreates == 1 ? &stateLock : &emitLock;
}
QueueHandle_t xQueueGenericCreate(UBaseType_t length, UBaseType_t size, uint8_t) {
  assert(length == cfg::kFrameQueueLen && size == sizeof(FrameMsg));
  frames.capacity = length;
  return startupCase == "no-queue" ? nullptr : &frames;
}
BaseType_t xQueueSemaphoreTake(QueueHandle_t q, TickType_t wait) {
  assert(q && !q->locked && wait == portMAX_DELAY);
  q->locked = true;
  return pdTRUE;
}
BaseType_t xQueueGenericSend(QueueHandle_t q, const void* data, TickType_t wait, BaseType_t) {
  if (q != &frames) {
    assert(q->locked && data == nullptr);
    q->locked = false;
    return pdTRUE;
  }
  const auto& msg = *static_cast<const FrameMsg*>(data);
  assert(wait == ((msg.kind == MSG_AUTHENTICATED || msg.kind == MSG_DISCONNECT) ? pdMS_TO_TICKS(10) : 0));
  wakesAtEnqueue = wakes;
  if (q->messages.size() == q->capacity) return pdFALSE;
  q->messages.push_back(msg);
  return pdTRUE;
}
BaseType_t xQueueReceive(QueueHandle_t q, void* data, TickType_t wait) {
  assert(current == &control && q == &frames && wait == pdMS_TO_TICKS(100));
  if (receives++) throw EndTaskStep{};
  if (q->messages.empty()) return pdFALSE;
  *static_cast<FrameMsg*>(data) = q->messages.front();
  q->messages.pop_front();
  return pdTRUE;
}
TaskHandle_t xTaskGetCurrentTaskHandle() { return current; }
BaseType_t xTaskCreatePinnedToCore(TaskFunction_t fn, const char* name, uint32_t stack, void*, UBaseType_t prio,
                                  TaskHandle_t* handle, BaseType_t core) {
  const bool isPlayer = std::strcmp(name, "player") == 0;
  assert(stack == (isPlayer ? cfg::kPlayerStack : cfg::kControlStack));
  assert(prio == (isPlayer ? cfg::kPlayerPrio : cfg::kControlPrio));
  assert(core == (isPlayer ? cfg::kPlayerCore : cfg::kControlCore));
  *handle = isPlayer ? &player : &control;
  (*handle)->run = fn;
  ++tasksCreated;
  return pdTRUE;
}
BaseType_t xTaskGenericNotify(TaskHandle_t task, UBaseType_t, uint32_t, int, uint32_t*) {
  assert(task == &player);
  ++wakes;
  return pdTRUE;
}
uint32_t ulTaskGenericNotifyTake(UBaseType_t, BaseType_t clear, TickType_t wait) {
  assert(current == &player && clear == pdTRUE);
  lastWait = wait;
  throw EndTaskStep{};
}
void vTaskDelay(TickType_t ticks) { now += ticks; }
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t) { return 100; }

void ESPUSB::onEvent(esp_event_handler_t cb) { usbCb = cb; }
bool ESPUSB::productName(const char*) { return true; }
bool ESPUSB::manufacturerName(const char*) { return true; }
bool ESPUSB::begin() { ++usbStarts; mounted = true; usbEvent(ARDUINO_USB_STARTED_EVENT); return true; }
ESPUSB::operator bool() const { return mounted; }
USBHID::USBHID(hid_interface_protocol_enum_t p) { assert(p == HID_ITF_PROTOCOL_KEYBOARD); }
bool USBHID::addDevice(USBHIDDevice* device, uint16_t) { keyboard = device; return true; }
void USBHID::begin() {}
bool USBHID::ready() { return mounted; }
bool USBHID::SendReport(uint8_t id, const void* data, size_t len, uint32_t timeout) {
  assert(!stateLock.locked && id == HID_REPORT_ID_KEYBOARD && len == 8 && timeout == proto::HID_TIMEOUT_MS);
  auto bytes = static_cast<const uint8_t*>(data);
  reports.emplace_back(bytes, bytes + len);
  return true;
}

bool NimBLEDevice::init(const std::string&) { ++bleStarts; return true; }
void NimBLEDevice::setSecurityAuth(bool b, bool m, bool s) { assert(b && m && s); }
void NimBLEDevice::setSecurityIOCap(uint8_t cap) { assert(cap == BLE_HS_IO_DISPLAY_ONLY); }
void NimBLEDevice::setSecurityInitKey(uint8_t) {}
void NimBLEDevice::setSecurityRespKey(uint8_t) {}
bool NimBLEDevice::setMTU(uint16_t mtu) { return mtu == cfg::kPreferredMtu; }
NimBLEServer* NimBLEDevice::createServer() { return &server; }
NimBLEAdvertising* NimBLEDevice::getAdvertising() { return &advertising; }
bool NimBLEDevice::startAdvertising(uint32_t) { return true; }
bool NimBLEDevice::stopAdvertising() { return true; }
int NimBLEDevice::getNumBonds() { return 1; }
bool NimBLEDevice::deleteAllBonds() { return true; }
bool NimBLEDevice::deleteBond(const NimBLEAddress&) { return true; }
void NimBLEServerCallbacks::onConnect(NimBLEServer*, NimBLEConnInfo&) {}
void NimBLEServerCallbacks::onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) {}
void NimBLEServerCallbacks::onMTUChange(uint16_t, NimBLEConnInfo&) {}
uint32_t NimBLEServerCallbacks::onPassKeyDisplay() { return 0; }
void NimBLEServerCallbacks::onAuthenticationComplete(NimBLEConnInfo&) {}
void NimBLECharacteristicCallbacks::onRead(NimBLECharacteristic*, NimBLEConnInfo&) {}
void NimBLECharacteristicCallbacks::onWrite(NimBLECharacteristic*, NimBLEConnInfo&) {}
void NimBLEServer::setCallbacks(NimBLEServerCallbacks* cb, bool) { serverCb = cb; }
uint8_t NimBLEServer::getConnectedCount() const { return 1; }
bool NimBLEServer::disconnect(uint16_t, uint8_t) const { return true; }
bool NimBLEServer::disconnect(const NimBLEConnInfo&, uint8_t) const { return true; }
void NimBLEServer::advertiseOnDisconnect(bool) {}
NimBLEService* NimBLEServer::createService(const char*) { return &service; }
NimBLECharacteristic* NimBLEService::createCharacteristic(const char* uuid, uint32_t properties, uint16_t) {
  if (std::strcmp(uuid, proto::CMD_UUID) == 0) {
    assert(properties == (WRITE | WRITE_ENC | WRITE_AUTHEN));
    return &command;
  }
  assert(properties == NOTIFY);
  return &events;
}
void NimBLECharacteristic::setCallbacks(NimBLECharacteristicCallbacks* cb) { commandCb = cb; }
NimBLEAttValue NimBLECharacteristic::getValue() const {
  return NimBLEAttValue(writeValue.data(), writeValue.size(), 512);
}
NimBLEAttValue::NimBLEAttValue(const uint8_t* bytes, uint16_t len, uint16_t) {
  attBytes.clear();
  if (len) attBytes.assign(bytes, bytes + len);
}
NimBLEAttValue::NimBLEAttValue(const NimBLEAttValue&) = default;
NimBLEAttValue::~NimBLEAttValue() = default;
uint16_t NimBLEAttValue::size() const { return attBytes.size(); }
const uint8_t* NimBLEAttValue::data() const { return attBytes.data(); }
bool NimBLECharacteristic::notify(const uint8_t* data, size_t len, uint16_t handle) const {
  assert(emitLock.locked && this == &events);
  notifications.emplace_back(handle, Bytes(data, data + len));
  return true;
}
uint16_t NimBLEConnInfo::getConnHandle() const { return peer; }
uint16_t NimBLEConnInfo::getMTU() const { return 247; }
bool NimBLEConnInfo::isBonded() const { return true; }
bool NimBLEConnInfo::isEncrypted() const { return encrypted; }
bool NimBLEConnInfo::isAuthenticated() const { return authenticated; }
NimBLEAddress NimBLEConnInfo::getIdAddress() const { return {}; }
bool NimBLEAdvertisementData::setFlags(uint8_t) { return true; }
bool NimBLEAdvertisementData::addServiceUUID(const char*) { return true; }
bool NimBLEAdvertisementData::setName(const std::string&, bool) { return true; }
bool NimBLEAdvertising::setAdvertisementData(const NimBLEAdvertisementData&) { return true; }
bool NimBLEAdvertising::setScanResponseData(const NimBLEAdvertisementData&) { return true; }
void NimBLEAdvertising::enableScanResponse(bool) {}
bool NimBLEAdvertising::start(uint32_t, const NimBLEAddress*) { return true; }

static void runFirmware() {
  setup();
  assert(usbStarts == 1 && bleStarts == 1 && tasksCreated == 2);
  connect(7);
  drain();
  loop();
  assert((color == std::array<uint8_t, 3>{0, 40, 0}));

  encrypted = false;
  writeCommand({0x21});
  encrypted = true;
  authenticated = false;
  writeCommand({0x21});
  authenticated = true;
  peer = 99;
  writeCommand({0x21});
  peer = 7;
  writeCommand({});
  writeCommand(Bytes(245, 0));
  assert(frames.messages.empty() && notifications.empty());

  for (unsigned i = 0; i < frames.capacity; ++i) writeCommand({0x21});
  usbEvent(ARDUINO_USB_RESUME_EVENT);
  drain();
  assert(notifications.size() == frames.capacity);
  for (const auto& record : notifications) assert(record.second.at(0) == proto::EVT_STATUS);

  beginJob(7);
  loop();
  assert((color == std::array<uint8_t, 3>{40, 40, 40}));
  now = UINT32_MAX - 4;
  runTask(player);
  assert(lastWait == 10 && reports == std::vector<Bytes>{fromHex("0000040000000000")});
  for (unsigned i = 0; i < frames.capacity; ++i) writeCommand({0x21});
  unsigned beforeCancel = wakes;
  writeCommand(fCancel(8));
  assert(wakes == beforeCancel);
  writeCommand(fCancel(7));
  assert(wakesAtEnqueue == beforeCancel + 1 && frames.messages.size() == frames.capacity);
  drain();
  runTask(player);
  assert(notified(7, "850c00070000000000") && notified(7, "840700010000000000"));
  assert(reports.back() == Bytes(8, 0));
  now = 1100;
  loop();
  assert((color == std::array<uint8_t, 3>{40, 0, 0}));

  beginJob(8);
  pressed = true; loop();
  now += 60; loop();
  pressed = false; loop();
  now += 60; loop();
  runTask(player);
  assert(notified(7, "840800010000000000"));

  beginJob(9);
  usbEvent(ARDUINO_USB_SUSPEND_EVENT);
  drain();
  runTask(player);
  assert(notified(7, "840900030000000000"));
  usbEvent(ARDUINO_USB_RESUME_EVENT);
  drain();
  const uint8_t leds = 2;
  keyboard->_onOutput(HID_REPORT_ID_KEYBOARD, &leds, 1);
  writeCommand({0x01, 0x01});
  drain();
  assert(notified(7, "81010001050020f400001702"));

  beginJob(10);
  beforeCancel = wakes;
  serverCb->onDisconnect(&server, info, 0);
  assert(wakesAtEnqueue == beforeCancel + 1);
  connect(12);
  drain();
  runTask(player);
  assert(notified(12, "840a00020000000000"));

  writeCommand({proto::T_TOGGLE_ONCE, 0x40, 0x00, 10});
  drain();
  beforeCancel = wakes;
  serverCb->onDisconnect(&server, info, 0);
  assert(wakesAtEnqueue == beforeCancel);
  connect(22);
  drain();
  runTask(player);
  assert(lastWait == 2 && reports.back() == fromHex("4000000000000000"));
  now += 2;
  runTask(player);
  assert(lastWait == 10);
  now += 10;
  runTask(player);
  assert(notified(22, "8220000000000000"));
}

int main(int argc, char** argv) {
  if (argc == 1) {
    runFirmware();
  } else {
    startupCase = argv[1];
    if (startupCase == "repeated-init") setup();
    const auto previousStarts = usbStarts;
    try { setup(); }
    catch (StartupStopped&) {
      assert(lastLog.find("Rust board") == 0 && lastLog.find("failed") != std::string::npos);
      assert(usbStarts == previousStarts && bleStarts == previousStarts && tasksCreated == 2 * previousStarts);
      return 0;
    }
    return 1;
  }
}
