// BLE 통신 확인 전용 스케치. 센서와 모터를 쓰지 않는다.
// 아래 UUID와 메시지는 시험용이며 정식 BLE 전송 형식이 아니다 (Q-08).
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

const char DEVICE_NAME[] = "SmartBox-BLE-Test";
const char SERVICE_UUID[] = "7a2e0001-5c1d-4b8e-9f3a-2d6c8b1e4f70";
const char TX_UUID[] = "7a2e0002-5c1d-4b8e-9f3a-2d6c8b1e4f70"; // ESP32 -> PC
const char RX_UUID[] = "7a2e0003-5c1d-4b8e-9f3a-2d6c8b1e4f70"; // PC -> ESP32
const uint32_t COUNT_MS = 1000;
const uint32_t RESTART_MS = 500;
const size_t ECHO_MAX = 15; // 기본 MTU의 알림 20바이트 - "ECHO:" 5바이트

BLECharacteristic *tx = nullptr;
volatile bool connected = false;
volatile bool restartAdv = false;
volatile uint32_t disconnectedAt = 0;
uint32_t lastCount = 0;
uint32_t count = 0;

class ServerEvents : public BLEServerCallbacks {
  void onConnect(BLEServer *) override {
    connected = true;
    Serial.println("CONNECTED");
  }
  void onDisconnect(BLEServer *) override {
    connected = false;
    disconnectedAt = millis();
    restartAdv = true;
    Serial.println("DISCONNECTED");
  }
};

class RxEvents : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *c) override {
    String text = c->getValue().c_str(); // ESP32 코어 2.x, 3.x 공용
    text = text.substring(0, ECHO_MAX);
    Serial.print("RX: ");
    Serial.println(text);
    String reply = "ECHO:" + text;
    tx->setValue((uint8_t *)reply.c_str(), reply.length());
    tx->notify();
  }
};

void setup() {
  Serial.begin(115200);
  delay(500);
  BLEDevice::init(DEVICE_NAME);
  BLEServer *server = BLEDevice::createServer();
  server->setCallbacks(new ServerEvents());

  BLEService *service = server->createService(SERVICE_UUID);
  tx = service->createCharacteristic(TX_UUID, BLECharacteristic::PROPERTY_NOTIFY);
  tx->addDescriptor(new BLE2902());
  BLECharacteristic *rx = service->createCharacteristic(
      RX_UUID, BLECharacteristic::PROPERTY_WRITE);
  rx->setCallbacks(new RxEvents());
  service->start();

  BLEAdvertising *adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(SERVICE_UUID);
  adv->setScanResponse(true);
  BLEDevice::startAdvertising();
  Serial.print("ADVERTISING: ");
  Serial.println(DEVICE_NAME);
}

void loop() {
  uint32_t now = millis();
  if (connected && now - lastCount >= COUNT_MS) {
    lastCount = now;
    String text = "COUNT:" + String(++count);
    tx->setValue((uint8_t *)text.c_str(), text.length());
    tx->notify();
    Serial.println("TX: " + text);
  }
  if (restartAdv && now - disconnectedAt >= RESTART_MS) {
    restartAdv = false;
    BLEDevice::startAdvertising();
    Serial.println("ADVERTISING");
  }
  delay(10);
}
