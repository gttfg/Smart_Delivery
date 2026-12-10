// 센서 1개, 서보 1개로 한 축 능동 제어를 시험하는 스케치 (통합 전 테스트 스케치).
// 배선: MPU-6050 SDA GPIO21, SCL GPIO22, 주소 0x68 / 서보 신호 GPIO18.
// 서보 전원은 별도 5~6V를 쓰고 ESP32와 GND를 공유한다 (docs/rules.md 5절).
// 서보 값은 모두 실측 전 예상값이다. 처음에는 받침대에 아무것도 올리지 않는다.
//
// 시리얼 모니터 115200 baud, 한 글자씩 보낸다.
//   0 고정(가운데)  1 수평 유지  2 관성 보상
//   p / r  서보가 맡는 축 Pitch / Roll
//   b / t  센서 위치: 본체(서보가 움직이지 않는 쪽) / 받침대(서보가 움직이는 쪽)
//   d      서보 방향 뒤집기     [ / ]  가운데 펄스 -10us / +10us
//   ?      현재 설정 출력
#include <Wire.h>
#include <math.h>
#include "BleLink.h"

const uint8_t MPU = 0x68;
const int SDA_PIN = 21;
const int SCL_PIN = 22;
const int LED = 25;
const int SERVO_PIN = 18;
const int MOUNT_DEG = 90;  // 본체 A의 장착 각도 (2026-12-01 확인). 센서를 옮겼으면 다시 확인한다

// 예상값
const float US_PER_DEG = 2000.0f / 180.0f; // MG996R 500~2500us = 180도 가정
const int PULSE_MIN_US = 1000;
const int PULSE_MAX_US = 2000;
const float SERVO_LIMIT_DEG = 20.0f;
const float SERVO_RATE_DPS = 180.0f;
const float NEUTRAL_RATE_DPS = 30.0f;
const float TRAY_GAIN = 2.0f;          // 받침대 센서일 때 오차 적분 이득 (1/s)
const float ATTITUDE_TAU_S = 2.0f;
const float ACCEL_TRUST_G = 0.15f;
const float ACCEL_TAU_S = 0.15f;
const float ACCEL_DEADBAND_G = 0.03f;
const float INERTIAL_LIMIT_DEG = 15.0f;
const float TARGET_RATE_DPS = 60.0f;
const unsigned long SAMPLE_US = 10000UL;
const unsigned long PRINT_MS = 100;
const int READ_FAIL_MAX = 50;

int mode = 0;            // 시작은 고정. 방향 확인 전에는 서보가 가운데에만 있다
bool axisPitch = true;
bool sensorOnTray = false;
int servoDir = 1;
int centerUs = 1500;

float biasX = 0, biasY = 0, biasZ = 0;
float roll = 0, pitch = 0, linF = 0, target = 0, cmd = 0;
unsigned long lastSample, lastPrint = 0;
int readFails = 0;
uint8_t i2cError = 0;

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

void toBoxAxes(float &x, float &y) {
  float sx = x, sy = y;
  if (MOUNT_DEG == 90) { x = -sy; y = sx; }
  else if (MOUNT_DEG == 180) { x = -sx; y = -sy; }
  else if (MOUNT_DEG == 270) { x = sy; y = -sx; }
}

bool readMPU(float &ax, float &ay, float &az, float &gx, float &gy, float &gz) {
  Wire.beginTransmission(MPU);
  Wire.write(0x3B);
  i2cError = Wire.endTransmission(false);
  if (i2cError != 0) return false;
  if (Wire.requestFrom(MPU, (uint8_t)14) != 14) return false;
  ax = readWord() / 4096.0f; ay = readWord() / 4096.0f; az = readWord() / 4096.0f;
  readWord();
  gx = readWord() / 65.5f; gy = readWord() / 65.5f; gz = readWord() / 65.5f;
  toBoxAxes(ax, ay);
  toBoxAxes(gx, gy);
  return true;
}

void startI2C() {
  Wire.end();
  pinMode(SDA_PIN, INPUT_PULLUP);
  digitalWrite(SCL_PIN, HIGH);
  pinMode(SCL_PIN, OUTPUT_OPEN_DRAIN);
  for (int i = 0; i < 9; i++) {
    digitalWrite(SCL_PIN, LOW); delayMicroseconds(5);
    digitalWrite(SCL_PIN, HIGH); delayMicroseconds(5);
  }
  digitalWrite(SCL_PIN, LOW);
  digitalWrite(SDA_PIN, LOW);
  pinMode(SDA_PIN, OUTPUT_OPEN_DRAIN); delayMicroseconds(5);
  digitalWrite(SCL_PIN, HIGH); delayMicroseconds(5);
  digitalWrite(SDA_PIN, HIGH); delayMicroseconds(5);
  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(400000);
}

bool initMPU() {
  return writeReg(0x6B, 0x01) && writeReg(0x1A, 0x02) && writeReg(0x19, 9) &&
         writeReg(0x1B, 0x08) && writeReg(0x1C, 0x10);
}

void waitWithError(unsigned long ms) {
  unsigned long start = millis();
  while (millis() - start < ms) {
    bleTick();
    digitalWrite(LED, (millis() / 250) % 2);
    if (millis() - lastPrint >= PRINT_MS) {
      lastPrint = millis();
      bleSend(FLAG_SENSOR_ERROR, 0, 0, 0);
    }
    delay(5);
  }
}

void connectMPU() {
  startI2C();
  while (!initMPU()) {
    Serial.print(F("# MPU6050 not responding at 0x68 (I2C code "));
    Serial.print(i2cError);
    Serial.println(F("). Check SDA GPIO21, SCL GPIO22, VCC 3V3, GND"));
    waitWithError(500);
    startI2C();
  }
  delay(100);
}

bool calibrate() {
  float ax, ay, az, gx, gy, gz, sx = 0, sy = 0, sz = 0;
  int n = 0;
  for (int i = 0; i < 200; i++) {
    if (readMPU(ax, ay, az, gx, gy, gz)) { sx += gx; sy += gy; sz += gz; n++; }
    delay(5);
  }
  if (n < 100) return false;
  biasX = sx / n; biasY = sy / n; biasZ = sz / n;
  if (!readMPU(ax, ay, az, gx, gy, gz)) return false;
  roll = atan2f(ay, az) * RAD_TO_DEG;
  pitch = atan2f(-ax, sqrtf(ay*ay + az*az)) * RAD_TO_DEG;
  return true;
}

void writeServo() {
  float us = centerUs + servoDir * cmd * US_PER_DEG;
  us = constrain(us, (float)PULSE_MIN_US, (float)PULSE_MAX_US);
  ledcWrite(SERVO_PIN, (uint32_t)(us / 20000.0f * 65535.0f));
}

void printSettings() {
  const char *modes[] = {"fixed", "level", "inertial"};
  Serial.print(F("# mode ")); Serial.print(modes[mode]);
  Serial.print(F(", axis ")); Serial.print(axisPitch ? F("pitch") : F("roll"));
  Serial.print(F(", sensor on ")); Serial.print(sensorOnTray ? F("tray") : F("body"));
  Serial.print(F(", dir ")); Serial.print(servoDir);
  Serial.print(F(", center ")); Serial.print(centerUs); Serial.println(F("us"));
}

void readCommand() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c >= '0' && c <= '2') mode = c - '0';
    else if (c == 'p') axisPitch = true;
    else if (c == 'r') axisPitch = false;
    else if (c == 'b') sensorOnTray = false;
    else if (c == 't') sensorOnTray = true;
    else if (c == 'd') servoDir = -servoDir;
    else if (c == '[') centerUs = max(PULSE_MIN_US, centerUs - 10);
    else if (c == ']') centerUs = min(PULSE_MAX_US, centerUs + 10);
    else if (c != '?') continue;
    if (c == 'p' || c == 'r' || c == 'b' || c == 't' || c == 'd') {
      cmd = 0; target = 0; linF = 0; // 설정이 바뀌면 가운데부터 다시 시작한다
    }
    printSettings();
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(LED, OUTPUT);
  if (!ledcAttach(SERVO_PIN, 50, 16)) Serial.println(F("# servo PWM error"));
  writeServo();
  bleBegin();
  delay(100);
  Serial.println(F("# keep still for calibration"));
  do { connectMPU(); } while (!calibrate());
  digitalWrite(LED, LOW);
  Serial.println(F("# keys: 0 fixed, 1 level, 2 inertial, p/r axis, b/t sensor, d dir, [ ] center, ? settings"));
  printSettings();
  Serial.println(F("ms,mode,roll,pitch,lin_g,target,servo"));
  lastSample = micros();
}

void loop() {
  bleTick();
  readCommand();
  unsigned long nowUs = micros();
  if (nowUs - lastSample < SAMPLE_US) return;
  float dt = (nowUs - lastSample) / 1000000.0f;
  if (dt > 0.05f) dt = 0.05f;
  lastSample = nowUs;

  float ax, ay, az, gx, gy, gz;
  if (!readMPU(ax, ay, az, gx, gy, gz)) {
    digitalWrite(LED, HIGH); // 오래된 값으로 제어하지 않는다. 서보는 그 자리에서 멈춘다
    if (++readFails >= READ_FAIL_MAX) {
      Serial.println(F("# MPU6050 read error, reconnecting"));
      connectMPU();
      readFails = 0;
      lastSample = micros();
    }
    return;
  }
  readFails = 0;
  digitalWrite(LED, LOW);
  gx -= biasX; gy -= biasY; gz -= biasZ;

  float A = sqrtf(ax*ax + ay*ay + az*az);
  float ar = atan2f(ay, az) * RAD_TO_DEG;
  float ap = atan2f(-ax, sqrtf(ay*ay + az*az)) * RAD_TO_DEG;
  float alpha = fabsf(A - 1.0f) < ACCEL_TRUST_G ? ATTITUDE_TAU_S / (ATTITUDE_TAU_S + dt) : 1.0f;
  roll = alpha * (roll + gx*dt) + (1 - alpha) * ar;
  pitch = alpha * (pitch + gy*dt) + (1 - alpha) * ap;

  // 지면 수평 축의 이동 가속도 (Ry(pitch)·Rx(roll)로 돌린 뒤 중력 제거)
  float cr = cosf(roll * DEG_TO_RAD), sr = sinf(roll * DEG_TO_RAD);
  float cp = cosf(pitch * DEG_TO_RAD), sp = sinf(pitch * DEG_TO_RAD);
  float z1 = sr*ay + cr*az;
  float lin = axisPitch ? cp*ax + sp*z1 : cr*ay - sr*az;
  linF += dt / (ACCEL_TAU_S + dt) * (lin - linF);

  // 목표각 (지면 기준). 관성 보상은 쏠리는 쪽을 올린다: Pitch = atan(aX), Roll = -atan(aY)
  float want = 0;
  if (mode == 2) {
    float a = fabsf(linF) <= ACCEL_DEADBAND_G ? 0 : linF - copysignf(ACCEL_DEADBAND_G, linF);
    want = (axisPitch ? 1 : -1) * atanf(a) * RAD_TO_DEG;
    want = constrain(want, -INERTIAL_LIMIT_DEG, INERTIAL_LIMIT_DEG);
  }
  target = approach(target, want, TARGET_RATE_DPS * dt);

  float angle = axisPitch ? pitch : roll;
  if (mode == 0) {
    cmd = approach(cmd, 0, NEUTRAL_RATE_DPS * dt);
  } else {
    float desired;
    if (sensorOnTray) desired = cmd + TRAY_GAIN * (target - angle) * dt; // 받침대 자세를 목표로 끌어간다
    else desired = target - angle;                                      // 본체 기울기만큼 반대로 돌린다
    desired = constrain(desired, -SERVO_LIMIT_DEG, SERVO_LIMIT_DEG);
    cmd = approach(cmd, desired, SERVO_RATE_DPS * dt);
  }
  writeServo();

  unsigned long now = millis();
  if (now - lastPrint >= PRINT_MS) {
    lastPrint = now;
    bleSend(A >= 2.5f ? FLAG_IMPACT : 0, roll, pitch, A);
    Serial.print(now); Serial.print(','); Serial.print(mode); Serial.print(',');
    Serial.print(roll, 2); Serial.print(','); Serial.print(pitch, 2); Serial.print(',');
    Serial.print(linF, 3); Serial.print(','); Serial.print(target, 2); Serial.print(',');
    Serial.println(cmd, 2);
  }
}

float approach(float a, float b, float step) {
  if (b > a + step) return a + step;
  if (b < a - step) return a - step;
  return b;
}
