#include <Wire.h>
#include <math.h>

const uint8_t MPU = 0x68;
// ESP32-WROOM-32 핀. 배선은 docs/rules.md 6절
const int SDA_PIN = 21;
const int SCL_PIN = 22;
const int LED = 25; // 외장 LED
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

bool writeReg(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(MPU);
  Wire.write(reg); Wire.write(val);
  return Wire.endTransmission() == 0;
}

int16_t readWord() {
  uint16_t hi = Wire.read();
  uint16_t lo = Wire.read();
  return (int16_t)((hi << 8) | lo);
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
  return true;
}

void setup() {
  Serial.begin(115200);
  pinMode(LED, OUTPUT);
  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(400000);
  if (!writeReg(0x6B, 0x01) || // 절전 해제
      !writeReg(0x1A, 0x02) || // 저역통과 필터
      !writeReg(0x19, 9)    || // 100Hz
      !writeReg(0x1B, 0x08) || // 자이로 ±500 deg/s
      !writeReg(0x1C, 0x10)) { // 가속도 ±8g
    Serial.println(F("MPU6050 init error"));
    while (true) { digitalWrite(LED, HIGH); delay(200);
                   digitalWrite(LED, LOW); delay(200); }
  }
  delay(200);
  Serial.println(F("Keep sensor still for calibration"));
  float ax, ay, az, gx, gy, gz;
  int n = 0;
  for (int i = 0; i < 200; i++) {
    if (readMPU(ax, ay, az, gx, gy, gz)) {
      biasX += gx; biasY += gy; biasZ += gz; n++;
    }
    delay(10);
  }
  if (n == 0) { Serial.println(F("Calibration error")); while (true) {} }
  biasX /= n; biasY /= n; biasZ /= n;
  if (readMPU(ax, ay, az, gx, gy, gz)) {
    fx = ax; fy = ay; fz = az;
    roll = atan2(ay, az) * RAD_TO_DEG;
    pitch = atan2(-ax, sqrt(ay*ay + az*az)) * RAD_TO_DEG;
  }
  Serial.println(F("ms,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps,A_g,roll,pitch,targetRoll,targetPitch,impact,lowG"));
  lastSample = micros();
}

void loop() {
  unsigned long nowUs = micros();
  if (nowUs - lastSample < SAMPLE_US) return;
  float dt = (nowUs - lastSample) / 1000000.0f;
  lastSample = nowUs;
  float ax, ay, az, gx, gy, gz;
  if (!readMPU(ax, ay, az, gx, gy, gz)) {
    digitalWrite(LED, HIGH); // 센서 오류 표시
    return;
  }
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
  if (alert && now - alertStart >= ALERT_MS) alert = false;
  if (alert) digitalWrite(LED, (now / 100) % 2);
  else if (fabs(roll) >= TILT_LIMIT || fabs(pitch) >= TILT_LIMIT)
    digitalWrite(LED, (now / 300) % 2);
  else digitalWrite(LED, LOW);

  if (now - lastPrint >= PRINT_MS) {
    lastPrint = now;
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
