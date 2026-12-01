#include <Wire.h>
#include <math.h>
#include "BleLink.h"

const uint8_t MPU = 0x68;
// ESP32-WROOM-32 핀. 배선은 docs/rules.md 6절
const int SDA_PIN = 21;
const int SCL_PIN = 22;
const int LED = 25; // 외장 LED
// 위에서 볼 때 박스 앞쪽(X)에서 반시계 방향으로 센서 X축이 돌아간 각도. 0, 90, 180, 270
const int MOUNT_DEG = 90;
const int RETRY_MS = 500;       // 초기화 재시도 간격
const int READ_FAIL_MAX = 50;   // 연속 읽기 실패가 이만큼이면 센서를 다시 초기화
const float TILT_LIMIT = 15.0f;
const float IMPACT_LIMIT = 2.5f;
const float LOW_G_LIMIT = 0.3f;
const unsigned long SAMPLE_US = 10000UL;
const unsigned long PRINT_MS = 100;
const unsigned long ALERT_MS = 1000;

float biasX = 0, biasY = 0, biasZ = 0;
float roll = 0, pitch = 0;
float fx = 0, fy = 0, fz = 1;
unsigned long lastSample, lastPrint = 0, alertStart = 0;
bool alert = false;
int readFails = 0;
uint8_t sendFlags = 0;   // 직전 전송 이후 발생한 충격·저중력
float sendAccel = 1.0f;  // 직전 전송 이후 1g에서 가장 많이 벗어난 합성 가속도
uint8_t i2cError = 0; // 마지막 Wire.endTransmission() 결과

bool writeReg(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(MPU);
  Wire.write(reg); Wire.write(val);
  i2cError = Wire.endTransmission();
  return i2cError == 0;
}

int16_t readWord() {
  uint16_t hi = Wire.read();
  uint16_t lo = Wire.read();
  return (int16_t)((hi << 8) | lo);
}

// 센서 축의 값을 박스 축(X 앞, Y 왼쪽, Z 위)으로 바꾼다. 센서의 위쪽은 Z여야 한다.
void toBoxAxes(float &x, float &y) {
  float sx = x, sy = y;
  if (MOUNT_DEG == 90) { x = -sy; y = sx; }
  else if (MOUNT_DEG == 180) { x = -sx; y = -sy; }
  else if (MOUNT_DEG == 270) { x = sy; y = -sx; }
}

bool readMPU(float &ax, float &ay, float &az,
             float &gx, float &gy, float &gz) {
  Wire.beginTransmission(MPU);
  Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(MPU, (uint8_t)14) != 14) return false;
  ax = readWord() / 4096.0f;
  ay = readWord() / 4096.0f;
  az = readWord() / 4096.0f;
  readWord(); // 온도 데이터 건너뛰기
  gx = readWord() / 65.5f;
  gy = readWord() / 65.5f;
  gz = readWord() / 65.5f;
  toBoxAxes(ax, ay);
  toBoxAxes(gx, gy);
  return true;
}

// 리셋이 통신 도중에 걸리면 센서가 SDA를 붙잡고 있을 수 있어 클럭을 보내 풀어 준다.
void startI2C() {
  Wire.end();
  pinMode(SDA_PIN, INPUT_PULLUP);
  digitalWrite(SCL_PIN, HIGH);
  pinMode(SCL_PIN, OUTPUT_OPEN_DRAIN);
  for (int i = 0; i < 9; i++) {
    digitalWrite(SCL_PIN, LOW); delayMicroseconds(5);
    digitalWrite(SCL_PIN, HIGH); delayMicroseconds(5);
  }
  // SCL이 HIGH일 때 SDA를 LOW에서 HIGH로 올려 STOP을 만든다.
  digitalWrite(SCL_PIN, LOW);
  digitalWrite(SDA_PIN, LOW);
  pinMode(SDA_PIN, OUTPUT_OPEN_DRAIN); delayMicroseconds(5);
  digitalWrite(SCL_PIN, HIGH); delayMicroseconds(5);
  digitalWrite(SDA_PIN, HIGH); delayMicroseconds(5);
  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(400000);
}

bool initMPU() {
  return writeReg(0x6B, 0x01) && // 절전 해제
         writeReg(0x1A, 0x02) && // 저역통과 필터
         writeReg(0x19, 9)    && // 100Hz
         writeReg(0x1B, 0x08) && // 자이로 ±500 deg/s
         writeReg(0x1C, 0x10);   // 가속도 ±8g
}

// 센서를 기다리는 동안에도 BLE 연결을 유지하고 오류를 알린다.
void waitWithError(unsigned long ms) {
  unsigned long start = millis();
  while (millis() - start < ms) {
    bleTick();
    unsigned long now = millis();
    if (now - lastPrint >= PRINT_MS) {
      lastPrint = now;
      bleSend(FLAG_SENSOR_ERROR, 0, 0, 0);
    }
    delay(5);
  }
}

// 센서가 응답할 때까지 다시 시도한다. 나중에 센서를 연결해도 이어서 동작한다.
void connectMPU() {
  startI2C();
  while (!initMPU()) {
    Serial.print(F("MPU6050 init error (I2C code "));
    Serial.print(i2cError);
    Serial.println(F("), retrying"));
    digitalWrite(LED, HIGH); waitWithError(RETRY_MS / 2);
    digitalWrite(LED, LOW); waitWithError(RETRY_MS / 2);
    startI2C();
  }
  delay(200);
}

// 현재 가속도로 자세와 필터의 시작값을 맞춘다.
bool startAttitude() {
  float ax, ay, az, gx, gy, gz;
  if (!readMPU(ax, ay, az, gx, gy, gz)) return false;
  fx = ax; fy = ay; fz = az;
  roll = atan2(ay, az) * RAD_TO_DEG;
  pitch = atan2(-ax, sqrt(ay*ay + az*az)) * RAD_TO_DEG;
  return true;
}

bool calibrate() {
  Serial.println(F("Keep sensor still for calibration"));
  float ax, ay, az, gx, gy, gz;
  float sumX = 0, sumY = 0, sumZ = 0;
  int n = 0;
  for (int i = 0; i < 200; i++) {
    if (readMPU(ax, ay, az, gx, gy, gz)) {
      sumX += gx; sumY += gy; sumZ += gz; n++;
    }
    delay(10);
  }
  if (n == 0) { Serial.println(F("Calibration error, retrying")); return false; }
  biasX = sumX / n; biasY = sumY / n; biasZ = sumZ / n;
  return true;
}

void setup() {
  Serial.begin(115200);
  pinMode(LED, OUTPUT);
  bleBegin();
  delay(100); // 센서 전원이 안정될 시간
  do { connectMPU(); } while (!calibrate() || !startAttitude());
  Serial.println(F("ms,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps,A_g,roll,pitch,targetRoll,targetPitch,impact,lowG"));
  lastSample = micros();
}

void loop() {
  bleTick();
  unsigned long nowUs = micros();
  if (nowUs - lastSample < SAMPLE_US) return;
  float dt = (nowUs - lastSample) / 1000000.0f;
  lastSample = nowUs;
  float ax, ay, az, gx, gy, gz;
  if (!readMPU(ax, ay, az, gx, gy, gz)) {
    digitalWrite(LED, HIGH); // 센서 오류 표시
    if (++readFails >= READ_FAIL_MAX) {
      Serial.println(F("MPU6050 read error, reconnecting"));
      do { connectMPU(); } while (!startAttitude());
      readFails = 0;
      alert = false;
      sendFlags = 0;
      sendAccel = 1.0f;
      lastSample = micros();
    }
    return;
  }
  readFails = 0;
  gx -= biasX; gy -= biasY; gz -= biasZ;
  float A = sqrt(ax*ax + ay*ay + az*az);
  float ar = atan2(ay, az) * RAD_TO_DEG;
  float ap = atan2(-ax, sqrt(ay*ay + az*az)) * RAD_TO_DEG;
  float alpha = fabs(A - 1.0f) < 0.15f ? 0.98f : 1.0f;
  // 소각도/저속 자세 실험용 상보 필터
  roll = alpha * (roll + gx*dt) + (1-alpha)*ar;
  pitch = alpha * (pitch + gy*dt) + (1-alpha)*ap;

  // 겉보기 수직 벡터 저역통과 필터 (시정수 0.08초)
  float k = dt / (0.08f + dt);
  fx += k*(ax-fx); fy += k*(ay-fy); fz += k*(az-fz);
  float targetRoll = constrain(atan2(fy, fz)*RAD_TO_DEG, -15.0f, 15.0f);
  float targetPitch = constrain(atan2(-fx, sqrt(fy*fy+fz*fz))*RAD_TO_DEG, -15.0f, 15.0f);
  unsigned long now = millis();
  bool impact = A >= IMPACT_LIMIT;
  bool lowG = A <= LOW_G_LIMIT;
  if (impact || lowG) { alert = true; alertStart = now; }
  if (impact) sendFlags |= FLAG_IMPACT;
  if (lowG) sendFlags |= FLAG_LOW_G;
  if (fabs(A - 1.0f) >= fabs(sendAccel - 1.0f)) sendAccel = A;
  if (alert && now - alertStart >= ALERT_MS) alert = false;
  if (alert) digitalWrite(LED, (now / 100) % 2);
  else if (fabs(roll) >= TILT_LIMIT || fabs(pitch) >= TILT_LIMIT)
    digitalWrite(LED, (now / 300) % 2);
  else digitalWrite(LED, LOW);

  if (now - lastPrint >= PRINT_MS) {
    lastPrint = now;
    bleSend(sendFlags, roll, pitch, sendAccel);
    sendFlags = 0;
    sendAccel = A;
    Serial.print(now); Serial.print(',');
    Serial.print(ax,3); Serial.print(','); Serial.print(ay,3); Serial.print(',');
    Serial.print(az,3); Serial.print(','); Serial.print(gx,2); Serial.print(',');
    Serial.print(gy,2); Serial.print(','); Serial.print(gz,2); Serial.print(',');
    Serial.print(A,3); Serial.print(','); Serial.print(roll,2); Serial.print(',');
    Serial.print(pitch,2); Serial.print(','); Serial.print(targetRoll,2); Serial.print(',');
    Serial.print(targetPitch,2); Serial.print(',');
    Serial.print(impact); Serial.print(','); Serial.println(lowG);
  }
}
