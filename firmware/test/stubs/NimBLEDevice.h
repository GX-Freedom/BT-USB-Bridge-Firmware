// nim = NimBLE-Arduino 2.5.2 (커밋 11876a7) src/...
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string>

#define BLE_HS_CONN_HANDLE_NONE 0xffff        // nim: nimble/nimble/host/include/host/ble_hs.h:57
#define BLE_HS_IO_DISPLAY_ONLY 0x00           // nim: host/ble_hs.h:219
#define BLE_SM_PAIR_KEY_DIST_ENC 0x01         // nim: host/ble_sm.h:53
#define BLE_SM_PAIR_KEY_DIST_ID 0x02          // nim: host/ble_sm.h:54
#define BLE_HS_ADV_F_DISC_GEN 0x02            // nim: host/ble_hs_adv.h:195
#define BLE_HS_ADV_F_BREDR_UNSUP 0x04         // nim: host/ble_hs_adv.h:196
#define BLE_ERR_REM_USER_CONN_TERM 0x13       // nim: nimble/nimble/include/nimble/ble.h:216

typedef enum {                                 // nim: NimBLELocalValueAttribute.h:35-48
  READ = 0x0002,
  READ_ENC = 0x0200,
  READ_AUTHEN = 0x0400,
  WRITE = 0x0008,
  WRITE_NR = 0x0004,
  WRITE_ENC = 0x1000,
  WRITE_AUTHEN = 0x2000,
  NOTIFY = 0x0010,
  INDICATE = 0x0020
} NIMBLE_PROPERTY;

class NimBLEAddress {                          // nim: NimBLEAddress.h:42
 public:
  std::string toString() const;
};

class NimBLEConnInfo {                         // nim: NimBLEConnInfo.h:33
 public:
  NimBLEAddress getAddress() const;            // :36
  NimBLEAddress getIdAddress() const;          // :39
  uint16_t getConnHandle() const;              // :42
  uint16_t getMTU() const;                     // :54
  bool isBonded() const;                       // :63
  bool isEncrypted() const;                    // :66
  bool isAuthenticated() const;                // :69
};

class NimBLEAttValue {                         // nim: NimBLEAttValue.h:85
 public:
  NimBLEAttValue(const uint8_t* value, uint16_t len, uint16_t max_len);  // :109
  NimBLEAttValue(const NimBLEAttValue&);
  ~NimBLEAttValue();
  uint16_t size() const;                       // :172
  const uint8_t* data() const;                 // :175
};

class NimBLECharacteristic;
class NimBLECharacteristicCallbacks {          // nim: NimBLECharacteristic.h:292
 public:
  virtual ~NimBLECharacteristicCallbacks() {}
  virtual void onRead(NimBLECharacteristic* pCharacteristic, NimBLEConnInfo& connInfo);   // :295
  virtual void onWrite(NimBLECharacteristic* pCharacteristic, NimBLEConnInfo& connInfo);  // :296
};

class NimBLECharacteristic {                   // nim: NimBLECharacteristic.h
 public:
  void setCallbacks(NimBLECharacteristicCallbacks* pCallbacks);                                            // :58
  bool notify(const uint8_t* value, size_t length, uint16_t connHandle = BLE_HS_CONN_HANDLE_NONE) const;   // :62
  NimBLEAttValue getValue() const;                                                                         // NimBLEValueAttribute.h:43
};

class NimBLEService {
 public:
  NimBLECharacteristic* createCharacteristic(const char* uuid, uint32_t properties = READ | WRITE,
                                             uint16_t max_len = 512);  // nim: NimBLEService.h:53-55
};

class NimBLEServer;
class NimBLEServerCallbacks {                  // nim: NimBLEServer.h:149
 public:
  virtual ~NimBLEServerCallbacks() {}
  virtual void onConnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo);              // :159
  virtual void onDisconnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo, int reason);  // :169
  virtual void onMTUChange(uint16_t MTU, NimBLEConnInfo& connInfo);                     // :177
  virtual uint32_t onPassKeyDisplay();                                                  // :183
  virtual void onAuthenticationComplete(NimBLEConnInfo& connInfo);                      // :207
};

class NimBLEServer {                           // nim: NimBLEServer.h:62
 public:
  uint8_t getConnectedCount() const;                                                         // :65
  bool disconnect(uint16_t connHandle, uint8_t reason = BLE_ERR_REM_USER_CONN_TERM) const;   // :66
  bool disconnect(const NimBLEConnInfo& connInfo, uint8_t reason = BLE_ERR_REM_USER_CONN_TERM) const;  // :67
  void setCallbacks(NimBLEServerCallbacks* pCallbacks, bool deleteCallbacks = true);         // :68
  NimBLEService* createService(const char* uuid);                                            // :70
  void advertiseOnDisconnect(bool enable);                                                   // :82
};

class NimBLEAdvertisementData {                // nim: NimBLEAdvertisementData.h
 public:
  bool setFlags(uint8_t flag);                                        // :40
  bool addServiceUUID(const char* serviceUUID);                       // :44
  bool setName(const std::string& name, bool isComplete = true);      // :52
};

class NimBLEAdvertising {                      // nim: NimBLEAdvertising.h
 public:
  bool start(uint32_t duration = 0, const NimBLEAddress* dirAddr = nullptr);   // :54
  void enableScanResponse(bool enable);                                       // :62
  bool setAdvertisementData(const NimBLEAdvertisementData& advertisementData);  // :67
  bool setScanResponseData(const NimBLEAdvertisementData& advertisementData);   // :68
};

class NimBLEDevice {                           // nim: NimBLEDevice.h
 public:
  static bool init(const std::string& deviceName);                  // :128
  static void setSecurityAuth(bool bonding, bool mitm, bool sc);    // :148
  static void setSecurityIOCap(uint8_t iocap);                      // :150
  static void setSecurityInitKey(uint8_t initKey);                  // :151
  static void setSecurityRespKey(uint8_t respKey);                  // :152
  static bool setMTU(uint16_t mtu);                                 // :156
  static NimBLEServer* createServer();                              // :177
  static NimBLEAdvertising* getAdvertising();                       // :198
  static bool startAdvertising(uint32_t duration = 0);              // :199
  static bool stopAdvertising();                                    // :200
  static bool deleteBond(const NimBLEAddress& address);             // :216
  static int getNumBonds();                                         // :217
  static bool deleteAllBonds();                                     // :219
};
