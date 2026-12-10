// 대시보드로 센서 값을 보내는 BLE 링크. 전송 형식은 docs/rules.md 7절
#pragma once
#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

const char BLE_NAME[] = "SmartBox-01";
const char SERVICE_UUID[] = "7a2e0101-5c1d-4b8e-9f3a-2d6c8b1e4f70";
const char TX_UUID[] = "7a2e0102-5c1d-4b8e-9f3a-2d6c8b1e4f70";
const uint8_t PACKET_VERSION = 1;
const uint8_t FLAG_IMPACT = 0x01;
const uint8_t FLAG_LOW_G = 0x02;
const uint8_t FLAG_SENSOR_ERROR = 0x04;
const int ADV_RESTART_MS = 500;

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

BLECharacteristic *bleTx = nullptr;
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

void bleBegin() {
  BLEDevice::init(BLE_NAME);
  BLEServer *server = BLEDevice::createServer();
  server->setCallbacks(new BleEvents());
  BLEService *service = server->createService(SERVICE_UUID);
  bleTx = service->createCharacteristic(TX_UUID, BLECharacteristic::PROPERTY_NOTIFY);
  bleTx->addDescriptor(new BLE2902());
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
