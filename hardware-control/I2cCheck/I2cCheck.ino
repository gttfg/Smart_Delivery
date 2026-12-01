// MPU-6050 연결 진단 전용 스케치. 값을 읽기만 하고 모터와 BLE를 쓰지 않는다.
// 시리얼 모니터 115200 baud. 3초마다 결과를 다시 출력하므로 실행 중 변화를 볼 수 있다.
#include <Wire.h>

const int SDA_PIN = 21; // docs/rules.md 6절
const int SCL_PIN = 22;

// 부팅 설정 핀(0, 2, 5, 12, 15), 시리얼(1, 3), 플래시(6~11), 내부 저항이 없는 34~39는 제외한다.
const int PROBE_PINS[] = {4, 13, 14, 16, 17, 18, 19, 21, 22, 23, 25, 26, 27, 32, 33};

// 내부 풀다운을 켰는데도 HIGH이면 바깥에서 당겨 올리고 있다(센서 모듈의 풀업 저항).
bool pulledUp(int pin) {
  pinMode(pin, INPUT_PULLDOWN);
  delay(2);
  bool high = digitalRead(pin) == HIGH;
  pinMode(pin, INPUT);
  return high;
}

// 내부 풀업을 켰는데도 LOW이면 GND 쪽으로 눌려 있다.
bool heldLow(int pin) {
  pinMode(pin, INPUT_PULLUP);
  delay(2);
  bool low = digitalRead(pin) == LOW;
  pinMode(pin, INPUT);
  return low;
}

int readWhoAmI(uint8_t address) {
  Wire.beginTransmission(address);
  Wire.write(0x75);
  if (Wire.endTransmission(false) != 0) return -1;
  if (Wire.requestFrom(address, (uint8_t)1) != 1) return -1;
  return Wire.read();
}

int scan(int sda, int scl, uint32_t hz) {
  int found = 0;
  Wire.begin(sda, scl);
  Wire.setClock(hz);
  Wire.setTimeOut(20);
  Serial.printf("  SDA=%d SCL=%d %lukHz:", sda, scl, (unsigned long)(hz / 1000));
  for (uint8_t address = 0x08; address < 0x78; address++) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission() != 0) continue;
    found++;
    Serial.printf(" 0x%02X", address);
    if (address == 0x68 || address == 0x69) {
      int id = readWhoAmI(address);
      if (id < 0) Serial.print("(WHO_AM_I 읽기 실패)");
      else Serial.printf("(WHO_AM_I=0x%02X)", id);
    }
  }
  if (found == 0) Serial.print(" 없음");
  Serial.println();
  Wire.end();
  return found;
}

void setup() {
  Serial.begin(115200);
  delay(1000);
}

void loop() {
  Serial.println();
  Serial.println("=== I2C CHECK ===");

  bool sda = pulledUp(SDA_PIN), scl = pulledUp(SCL_PIN);
  Serial.printf("[1] GPIO21(SDA) 풀업=%s  GPIO22(SCL) 풀업=%s\n", sda ? "있음" : "없음", scl ? "있음" : "없음");
  Serial.printf("[2] GPIO21 LOW 고정=%s  GPIO22 LOW 고정=%s\n",
                heldLow(SDA_PIN) ? "예" : "아니오", heldLow(SCL_PIN) ? "예" : "아니오");

  Serial.print("[3] 풀업이 보이는 핀:");
  for (int pin : PROBE_PINS) {
    if (pulledUp(pin)) Serial.printf(" GPIO%d", pin);
  }
  Serial.println();

  Serial.println("[4] I2C 주소 검색");
  scan(SDA_PIN, SCL_PIN, 100000);
  scan(SDA_PIN, SCL_PIN, 400000);
  scan(SCL_PIN, SDA_PIN, 100000); // SDA와 SCL을 바꿔 꽂은 경우
  Serial.println("=== END ===");
  delay(3000);
}
