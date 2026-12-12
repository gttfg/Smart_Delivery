#include "IMUSensor.h"
#include <Wire.h>
#include <math.h>

namespace {

const int SDA_PIN = 21; // docs/rules.md 6절
const int SCL_PIN = 22;
// 위에서 볼 때 박스 앞쪽(X)에서 반시계 방향으로 센서 X축이 돌아간 각도. 0, 90, 180, 270
const int MOUNT_BODY = 90; // 2026-12-01 확인
const int MOUNT_TRAY = 90; // 2026-12-10 확인: 박스를 앞·오른쪽으로 기울여 외곽 센서와 같은 축으로 반응함
// 절대 영점: 외곽 프레임과 받침대를 눈으로 수평으로 맞췄을 때 각 센서가 읽은 자세 (2026-12-10, 서보 꺼짐).
// 측정값을 이만큼 되돌려 이 자세를 Roll 0, Pitch 0으로 본다. 부팅 때 다시 잡지 않는다.
// 센서를 떼었다 붙이거나 받침대 혼을 다시 끼우면 다시 측정한다.
const float BODY_LEVEL_ROLL_DEG = 0.37f, BODY_LEVEL_PITCH_DEG = 3.89f;
// MOUNT_TRAY를 0에서 90으로 바꾸며 2026-12-10 측정값(0°에서 Roll 0.05, Pitch -2.47)을 축만 옮겼다
const float TRAY_LEVEL_ROLL_DEG = 2.47f, TRAY_LEVEL_PITCH_DEG = 0.05f;
// 상보 필터 시정수. 길수록 지속 가속을 기울기로 착각하는 일이 줄고 자이로 드리프트는 늘어난다 (예상값)
const float ATTITUDE_TAU_S = 2.0f;
// 합성 가속도가 1g에서 이만큼 이상 벗어나면 가속도로 자세를 보정하지 않는다
const float ACCEL_TRUST_G = 0.15f;
const int CALIBRATION_SAMPLES = 200;
// 영점을 잡는 동안 자이로 값이 이 범위(최댓값 - 최솟값) 넘게 흔들리면 움직인 것으로 보고 다시 한다 (예상값)
const float CALIBRATION_MOTION_DPS = 3.0f;
// 가상 데이터: 본체가 Roll ±10°, Pitch ±8°로 흔들리고 5초마다 30ms 동안 앞쪽으로 3g 충격.
// 진폭과 충격 간격은 팀 IMU 시험 코드의 가상 데이터를 따르고 주기는 임의로 정했다.
const float SIM_ROLL_DEG = 10.0f, SIM_ROLL_PERIOD_S = 4.0f;
const float SIM_PITCH_DEG = 8.0f, SIM_PITCH_PERIOD_S = 5.0f;
const float SIM_SHOCK_PERIOD_S = 5.0f, SIM_SHOCK_S = 0.03f, SIM_SHOCK_G = 3.0f;

struct Imu {
  uint8_t address;
  int mountDeg;
  float levelRoll, levelPitch; // 절대 영점 (deg)
  float biasX, biasY, biasZ;
  float roll, pitch;
  uint32_t lastUs;
  bool started;
  bool present; // 받침대 센서는 부팅 때 응답하면 사용한다
};

Imu imus[2] = {
  {ADDR_BODY, MOUNT_BODY, BODY_LEVEL_ROLL_DEG, BODY_LEVEL_PITCH_DEG, 0, 0, 0, 0, 0, 0, false, true},
  {ADDR_TRAY, MOUNT_TRAY, TRAY_LEVEL_ROLL_DEG, TRAY_LEVEL_PITCH_DEG, 0, 0, 0, 0, 0, 0, false, false},
};
uint8_t i2cError = 0;
const uint8_t SENSOR_ASLEEP = 0xF0; // I2C는 됐지만 센서가 절전 상태 (가속도가 모두 0)
bool calibrationMoved = false;
bool sim = false;
uint32_t simStartUs = 0;

Imu *findImu(uint8_t address) {
  for (Imu &s : imus) if (s.address == address) return &s;
  return nullptr;
}

bool writeReg(uint8_t address, uint8_t reg, uint8_t val) {
  Wire.beginTransmission(address);
  Wire.write(reg); Wire.write(val);
  i2cError = Wire.endTransmission();
  return i2cError == 0;
}

int16_t readWord() {
  uint16_t hi = Wire.read();
  uint16_t lo = Wire.read();
  return (int16_t)((hi << 8) | lo);
}

// 센서 축을 박스 축(X 앞, Y 왼쪽, Z 위)으로 바꾼다. 센서의 위쪽은 Z여야 한다.
void toBoxAxes(int mountDeg, float &x, float &y) {
  float sx = x, sy = y;
  if (mountDeg == 90) { x = -sy; y = sx; }
  else if (mountDeg == 180) { x = -sx; y = -sy; }
  else if (mountDeg == 270) { x = sy; y = -sx; }
}

// 센서가 수평에서 (levelRoll, levelPitch)만큼 기울어 붙어 있다고 보고 박스 축으로 되돌린다.
// 박스 = Ry(levelPitch)·Rx(levelRoll)·센서. 수평에서 가속도가 (0, 0, 1)이 된다.
void toLevel(const Imu &s, float &x, float &y, float &z) {
  float cr = cosf(s.levelRoll * DEG_TO_RAD), sr = sinf(s.levelRoll * DEG_TO_RAD);
  float cp = cosf(s.levelPitch * DEG_TO_RAD), sp = sinf(s.levelPitch * DEG_TO_RAD);
  float y1 = cr*y - sr*z;
  float z1 = sr*y + cr*z;
  float x2 = cp*x + sp*z1;
  z = -sp*x + cp*z1;
  x = x2;
  y = y1;
}

bool readRaw(const Imu &s, float &ax, float &ay, float &az,
             float &gx, float &gy, float &gz) {
  Wire.beginTransmission(s.address);
  Wire.write(0x3B);
  i2cError = Wire.endTransmission(false);
  if (i2cError != 0) return false;
  if (Wire.requestFrom(s.address, (uint8_t)14) != 14) return false;
  int16_t raw[7];
  for (int i = 0; i < 7; i++) raw[i] = readWord();
  // 전원이 순간적으로 떨어져 센서가 다시 켜지면 절전 상태가 되어 모두 0을 보낸다.
  // 실제 센서는 중력 때문에 가속도 세 축이 모두 0일 수 없으므로 읽기 실패로 본다.
  if (raw[0] == 0 && raw[1] == 0 && raw[2] == 0) { i2cError = SENSOR_ASLEEP; return false; }
  ax = raw[0] / 4096.0f;
  ay = raw[1] / 4096.0f;
  az = raw[2] / 4096.0f;
  gx = raw[4] / 65.5f; // raw[3]은 온도
  gy = raw[5] / 65.5f;
  gz = raw[6] / 65.5f;
  toBoxAxes(s.mountDeg, ax, ay);
  toBoxAxes(s.mountDeg, gx, gy);
  toLevel(s, ax, ay, az);
  toLevel(s, gx, gy, gz);
  return true;
}

// 리셋이 통신 도중에 걸리면 센서가 SDA를 붙잡고 있을 수 있어 클럭을 보내 풀어 준다.
void startBus() {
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

bool initRegs(uint8_t address) {
  return writeReg(address, 0x6B, 0x01) && // 절전 해제
         writeReg(address, 0x1A, 0x02) && // 저역통과 필터
         writeReg(address, 0x19, 9)    && // 100Hz
         writeReg(address, 0x1B, 0x08) && // 자이로 ±500 deg/s
         writeReg(address, 0x1C, 0x10);   // 가속도 ±8g
}

// 본체 센서는 반드시 있어야 한다. 받침대 센서는 부팅 때(probeTray) 응답하면 쓰고,
// 그 뒤에는 부팅 때 있었으면 계속 있어야 한다.
bool initAll(bool probeTray) {
  startBus();
  Imu &body = imus[0], &tray = imus[1];
  if (!initRegs(body.address)) return false;
  if (probeTray) {
    tray.present = initRegs(tray.address);
    i2cError = 0; // 받침대가 없어서 난 오류는 오류로 보지 않는다
  } else if (tray.present && !initRegs(tray.address)) {
    return false;
  }
  for (Imu &s : imus) s.started = false; // 다음 읽기에서 가속도로 자세를 새로 잡는다
  delay(50);
  return true;
}


// 측정값(박스 축)을 자세로 돌려 지면 수평·진행 방향 축으로 옮긴 뒤 중력 1g를 뺀다.
// 박스→지면 회전은 Ry(pitch)·Rx(roll)이다. 방위각은 무시한다.
void fillLinear(SensorData &d) {
  float cr = cosf(d.roll * DEG_TO_RAD), sr = sinf(d.roll * DEG_TO_RAD);
  float cp = cosf(d.pitch * DEG_TO_RAD), sp = sinf(d.pitch * DEG_TO_RAD);
  float y1 = cr*d.ay - sr*d.az;
  float z1 = sr*d.ay + cr*d.az;
  d.linearAx = cp*d.ax + sp*z1;
  d.linearAy = y1;
  d.linearAz = -sp*d.ax + cp*z1 - 1.0f;
}

SensorData simBody(uint32_t now) {
  SensorData d = {};
  float t = (uint32_t)(now - simStartUs) / 1000000.0f;
  float wr = TWO_PI / SIM_ROLL_PERIOD_S, wp = TWO_PI / SIM_PITCH_PERIOD_S;
  d.roll = SIM_ROLL_DEG * sinf(wr * t);
  d.pitch = SIM_PITCH_DEG * sinf(wp * t);
  d.gx = SIM_ROLL_DEG * wr * cosf(wr * t);
  d.gy = SIM_PITCH_DEG * wp * cosf(wp * t);
  // 정지한 박스가 그 자세일 때 가속도계가 읽는 값
  float r = d.roll * DEG_TO_RAD, p = d.pitch * DEG_TO_RAD;
  d.ax = -sinf(p);
  d.ay = sinf(r) * cosf(p);
  d.az = cosf(r) * cosf(p);
  if (t > 1.0f && fmodf(t, SIM_SHOCK_PERIOD_S) < SIM_SHOCK_S) d.ax += SIM_SHOCK_G;
  fillLinear(d);
  d.timestampUs = now;
  d.valid = true;
  return d;
}

} // namespace

bool imuBegin() { return initAll(true); }
bool imuRecover() { return initAll(false); }
bool imuHasTray() { return !sim && imus[1].present; }
uint8_t imuLastError() { return i2cError; }
bool imuCalibrationMoved() { return calibrationMoved; }

void imuSetSim(bool on) {
  sim = on;
  simStartUs = micros();
  for (Imu &s : imus) s.started = false; // 실제 센서로 돌아오면 자세를 새로 잡는다
}
bool imuSim() { return sim; }

// 모든 센서의 영점을 구한 뒤에만 바꾼다. 실패하면 이전 영점을 그대로 쓴다.
bool imuCalibrate() {
  calibrationMoved = false;
  float bias[2][3];
  for (int k = 0; k < 2; k++) {
    Imu &s = imus[k];
    if (!s.present) continue;
    float ax, ay, az, g[3];
    float sum[3] = {0, 0, 0}, lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
    int n = 0;
    for (int i = 0; i < CALIBRATION_SAMPLES; i++) {
      if (readRaw(s, ax, ay, az, g[0], g[1], g[2])) {
        for (int j = 0; j < 3; j++) {
          sum[j] += g[j];
          lo[j] = min(lo[j], g[j]);
          hi[j] = max(hi[j], g[j]);
        }
        n++;
      }
      delay(5);
    }
    if (n < CALIBRATION_SAMPLES / 2) return false;
    for (int j = 0; j < 3; j++) {
      if (hi[j] - lo[j] > CALIBRATION_MOTION_DPS) { calibrationMoved = true; return false; }
      bias[k][j] = sum[j] / n;
    }
  }
  for (int k = 0; k < 2; k++) {
    Imu &s = imus[k];
    if (!s.present) continue;
    s.biasX = bias[k][0]; s.biasY = bias[k][1]; s.biasZ = bias[k][2];
    s.started = false;
  }
  return true;
}

SensorData readSensor(uint8_t address) {
  SensorData d = {};
  d.valid = false;
  uint32_t now = micros();
  if (sim) return address == ADDR_BODY ? simBody(now) : d; // 가상 모드에서 받침대 센서는 없는 것으로 본다
  Imu *s = findImu(address);
  if (!s || !s->present) return d;
  float ax, ay, az, gx, gy, gz;
  if (!readRaw(*s, ax, ay, az, gx, gy, gz)) return d;
  gx -= s->biasX; gy -= s->biasY; gz -= s->biasZ;

  float A = sqrtf(ax*ax + ay*ay + az*az);
  float accRoll = atan2f(ay, az) * RAD_TO_DEG;
  float accPitch = atan2f(-ax, sqrtf(ay*ay + az*az)) * RAD_TO_DEG;
  if (!s->started) {
    s->roll = accRoll; s->pitch = accPitch; s->started = true;
  } else {
    float dt = (uint32_t)(now - s->lastUs) / 1000000.0f;
    if (dt > 0.1f) dt = 0.1f;
    float alpha = fabsf(A - 1.0f) < ACCEL_TRUST_G ? ATTITUDE_TAU_S / (ATTITUDE_TAU_S + dt) : 1.0f;
    s->roll = alpha * (s->roll + gx*dt) + (1 - alpha) * accRoll;
    s->pitch = alpha * (s->pitch + gy*dt) + (1 - alpha) * accPitch;
  }
  s->lastUs = now;

  d.ax = ax; d.ay = ay; d.az = az;
  d.gx = gx; d.gy = gy; d.gz = gz;
  d.roll = s->roll; d.pitch = s->pitch;
  fillLinear(d);
  d.timestampUs = now;
  d.valid = true;
  return d;
}
