// 대시보드와의 BLE 링크. 센서 값(TX), 제어 상태(STATE)를 보내고 명령(CMD)을 받는다. 형식은 docs/rules.md 7절
#pragma once
#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

const char BLE_NAME[] = "SmartBox-01";
const char SERVICE_UUID[] = "7a2e0101-5c1d-4b8e-9f3a-2d6c8b1e4f70";
const char TX_UUID[] = "7a2e0102-5c1d-4b8e-9f3a-2d6c8b1e4f70";
const char STATE_UUID[] = "7a2e0103-5c1d-4b8e-9f3a-2d6c8b1e4f70"; // 제어 상태 알림
const char CMD_UUID[] = "7a2e0104-5c1d-4b8e-9f3a-2d6c8b1e4f70";   // 웹 명령 쓰기
const uint8_t PACKET_VERSION = 1;
const uint8_t FLAG_IMPACT = 0x01;
const uint8_t FLAG_LOW_G = 0x02;
const uint8_t FLAG_SENSOR_ERROR = 0x04;
const int ADV_RESTART_MS = 500;
const uint8_t STATE_VERSION = 1;
const uint8_t STATE_SERVOS_ON = 0x01;
const uint8_t STATE_REFERENCE = 0x02; // 기준을 잡는 중
const uint8_t STATE_FEEDBACK = 0x04;  // 받침대 피드백 켜짐
const uint8_t STATE_TRAY = 0x08;      // 받침대 센서 있음

// ESP32는 리틀 엔디언이며 패딩 없이 12바이트이다.
struct __attribute__((packed)) BlePacket {
  uint8_t version;
  uint8_t flags;
  int16_t roll;    // 0.01 deg
  int16_t pitch;   // 0.01 deg
  uint16_t accel;  // 0.001 g
  uint32_t ms;     // millis()
};
static_assert(sizeof(BlePacket) == 12, "BlePacket must be 12 bytes");

// 제어 상태. 각도는 0.01 deg이고 지면 기준이다 (서보는 가운데 기준 명령각).
struct __attribute__((packed)) BleState {
  uint8_t version;
  uint8_t mode;     // 0 고정식, 1 수평 유지, 2 관성 보상, 3 저크 보상
  uint8_t flags;    // STATE_*
  uint8_t reserved; // 0
  int16_t trayRoll, trayPitch;
  int16_t servoRoll, servoPitch;
  int16_t targetRoll, targetPitch;
};
static_assert(sizeof(BleState) == 16, "BleState must be 16 bytes");

BLECharacteristic *bleTx = nullptr;
BLECharacteristic *bleState = nullptr;
volatile char bleCommand = 0; // 웹에서 받은 명령. 제어 루프가 가져간다
volatile bool bleConnected = false;
volatile bool bleRestart = false;
volatile unsigned long bleLostAt = 0;

class BleEvents : public BLEServerCallbacks {
  void onConnect(BLEServer *) override { bleConnected = true; }
  void onDisconnect(BLEServer *) override {
    bleConnected = false;
    bleLostAt = millis();
    bleRestart = true;
  }
};

// 웹 명령은 모드(0~3), 서보 끄기(x), 기준 다시 잡기(z)만 받는다. 시험용 조정은 시리얼로만 한다.
// BLE 작업에서 불리므로 여기서는 저장만 하고, 실행은 제어 루프가 한다.
class BleCommandEvents : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *c) override {
    String v = c->getValue();
    if (v.length() != 1) return;
    char ch = v[0];
    if ((ch >= '0' && ch <= '3') || ch == 'x' || ch == 'z') bleCommand = ch;
  }
};

// 받은 명령이 있으면 꺼내 준다.
bool bleTakeCommand(char &c) {
  if (!bleCommand) return false;
  c = bleCommand;
  bleCommand = 0;
  return true;
}

void bleBegin() {
  BLEDevice::init(BLE_NAME);
  BLEServer *server = BLEDevice::createServer();
  server->setCallbacks(new BleEvents());
  BLEService *service = server->createService(SERVICE_UUID);
  bleTx = service->createCharacteristic(TX_UUID, BLECharacteristic::PROPERTY_NOTIFY);
  bleTx->addDescriptor(new BLE2902());
  bleState = service->createCharacteristic(STATE_UUID, BLECharacteristic::PROPERTY_NOTIFY);
  bleState->addDescriptor(new BLE2902());
  BLECharacteristic *cmd = service->createCharacteristic(
      CMD_UUID, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  cmd->setCallbacks(new BleCommandEvents());
  service->start();
  BLEAdvertising *adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(SERVICE_UUID);
  adv->setScanResponse(true);
  BLEDevice::startAdvertising();
}

// 끊긴 뒤 다시 찾을 수 있게 한다. 자주 호출한다.
void bleTick() {
  if (bleRestart && millis() - bleLostAt >= (unsigned long)ADV_RESTART_MS) {
    bleRestart = false;
    BLEDevice::startAdvertising();
  }
}

void bleSend(uint8_t flags, float roll, float pitch, float accel) {
  if (!bleConnected) return;
  BlePacket p;
  p.version = PACKET_VERSION;
  p.flags = flags;
  p.roll = (int16_t)lroundf(constrain(roll, -180.0f, 180.0f) * 100.0f);
  p.pitch = (int16_t)lroundf(constrain(pitch, -180.0f, 180.0f) * 100.0f);
  p.accel = (uint16_t)lroundf(constrain(accel, 0.0f, 65.0f) * 1000.0f);
  p.ms = millis();
  bleTx->setValue((uint8_t *)&p, sizeof(p));
  bleTx->notify();
}

int16_t centiDeg(float deg) { return (int16_t)lroundf(constrain(deg, -180.0f, 180.0f) * 100.0f); }

void bleSendState(uint8_t mode, uint8_t flags, float trayRoll, float trayPitch,
                  float servoRoll, float servoPitch, float targetRoll, float targetPitch) {
  if (!bleConnected) return;
  BleState s;
  s.version = STATE_VERSION;
  s.mode = mode;
  s.flags = flags;
  s.reserved = 0;
  s.trayRoll = centiDeg(trayRoll);
  s.trayPitch = centiDeg(trayPitch);
  s.servoRoll = centiDeg(servoRoll);
  s.servoPitch = centiDeg(servoPitch);
  s.targetRoll = centiDeg(targetRoll);
  s.targetPitch = centiDeg(targetPitch);
  bleState->setValue((uint8_t *)&s, sizeof(s));
  bleState->notify();
}
