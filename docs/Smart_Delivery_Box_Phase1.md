# Smart Delivery Box — 1차 프로토타입 개발 가이드

## 1. 개발 목적

Arduino Uno, MPU6050, LED만으로 외부 프레임의 기울기와 충격을 측정하고 상태를 표시한다. 이후 2축 짐벌 및 가속도 기반 관성 보상 알고리즘에 사용할 센서 데이터를 확보한다. 이번 단계에서는 모터가 없으므로 실제 수평 보정이나 충격 완화는 수행하지 않는다.

## 2. 보유 부품 및 배선

| 부품 | 수량 | 역할 |
|---|---:|---|
| Arduino Uno | 1 | 센서 읽기 및 상태 판단 |
| MPU6050 (GY-521 가정) | 1 | 3축 가속도 및 각속도 측정 |
| LED | 1 | 충격·기울기 경고 |

별도 저항이 없다면 Uno 내장 LED(D13)를 사용한다. 일반 외장 LED를 사용하는 경우 220~330Ω 직렬 저항이 필요하다. RGB 또는 WS2812B LED인 경우 종류에 따라 별도의 배선 및 코드가 필요하다.

| MPU6050 | Arduino Uno |
|---|---|
| VCC | 모듈 사양에 맞는 전원 (5V 입력 지원 GY-521이면 5V, 아니면 3.3V 및 필요한 레벨 변환) |
| GND | GND |
| SDA | A4 |
| SCL | A5 |
| AD0 | GND (주소 0x68) |
| INT | 미연결 |

센서 보드를 프레임에 단단하게 고정한다. X축을 전후, Y축을 좌우, Z축을 위쪽으로 두는 것을 기준으로 한다. 모듈에 5V 입력 및 Uno I2C 신호 호환성이 있는지 확인하고, MPU6050 칩 자체에 5V를 직접 공급하지 않는다.

## 3. 구현 기능 및 초기 기준

- 정지 상태: 합성 가속도 약 1g, LED OFF.
- 기울기 경고: Roll 또는 Pitch 절댓값 15° 이상, LED 느린 점멸.
- 강한 충격 후보: 합성 가속도 2.5g 이상 또는 0.3g 이하, LED 빠른 점멸을 1초 유지.
- 시리얼 모니터: 가속도, 각속도, 기울기, 충격 상태 출력.
- 목표 보정각: 받침대가 따라야 할 겉보기 수직 방향의 Roll/Pitch를 외부 센서 좌표계에서 계산하여 출력만 한다.

기준값은 교육용 실험을 위한 초기값이며 실제 충돌 판정 기준이 아니다. 낮은 가속도는 자유낙하 후보이지 충돌 자체가 아니다. 기울기와 병진 가속도는 가속도 센서만으로 완전히 분리되지 않는다.

## 4. 알고리즘

가속도 크기: `A = sqrt(ax² + ay² + az²)` (g 단위)

가속도 기반 자세: `roll = atan2(ay, az)`, `pitch = atan2(-ax, sqrt(ay² + az²))`.

자이로 적분과 가속도 기반 자세를 상보 필터로 결합한다. 합성 가속도가 1g에서 크게 벗어나면 가속도 보정 비중을 줄인다. 이 방법도 지속적인 이동 가속도와 중력을 완벽히 구분하지 못한다.

관성 보상: 저역통과 필터를 적용한 가속도 벡터에 받침대의 법선이 정렬되도록 목표를 계산한다. 이는 실제 지면 기준 수평이 아니라 겉보기 중력에 대한 정렬이다. 순수 수평 가속도 a에서 이론적인 기울기 크기는 `atan(a/g)`이다. 이번 단계에서는 모터 명령을 생성하지 않고 목표각만 출력한다. 실제 짐벌의 축 순서·부호·회전 범위를 확인한 뒤 모터 명령으로 변환해야 한다.

## 5. Arduino IDE 코드

외부 라이브러리 없이 기본 `Wire.h`를 사용한다. MPU6050 가속도 범위 ±8g, 자이로 범위 ±500°/s, 센서 읽기 목표 100Hz, 시리얼 출력 10Hz로 설정한다. 짧은 충격은 샘플링 사이에 발생하면 놓칠 수 있다.

```cpp
#include <Wire.h>
#include <math.h>

const uint8_t MPU = 0x68;
const int LED = LED_BUILTIN;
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
  Wire.begin();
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
```

## 6. 실행 및 실험

1. Arduino IDE에서 Arduino Uno 및 포트를 선택하고 코드를 업로드한다.
2. 전원을 켠 뒤 센서를 약 3초간 움직이지 않는다.
3. 시리얼 모니터를 115200 baud로 설정한다.
4. 아래 실험을 실시하고 센서 값과 LED 상태를 확인한다.

| 시험 | 방법 | 예상 결과 |
|---|---|---|
| 정지 | 평평한 책상에 놓기 | A 약 1g, 각도 약 0°, LED OFF |
| 기울기 | 5°, 10°, 20°로 천천히 기울이기 | 각도 변화, 15° 이상 경고 |
| 이동 | 센서를 단단히 고정한 모형을 수평 이동·정지 | 목표 보정각 변화 |
| 충격 | 고정한 모형에 가벼운 반복 충격을 가하기 | 기준 초과 시 빠른 점멸 |
| 복귀 | 다시 정지 | 경고 유지 시간 후 정상 복귀 |

센서나 보드를 떨어뜨리거나 직접 강하게 타격하지 않는다. 충격이 기록되지 않으면 임계값을 조정하고 샘플링 및 필터 설정을 점검한다. CSV 출력은 10Hz이므로 짧은 충격 피크를 놓칠 수 있다. 정량 실험에서는 이벤트 피크를 별도로 저장하거나 출력해야 한다.

## 7. 이후 개발 계획

- 2차: MG996R 2개 연결, 별도 고전류 전원 및 공통 GND 구성, 각 축 방향과 기계적 한계 확인.
- 3차: 기본 수평 제어 및 두 번째 MPU6050을 이용한 실제 받침대 자세 피드백.
- 4차: 겉보기 수직 정렬 기반 관성 보상 및 제어 속도 제한. 일반 수평 유지와 관성 보상은 서로 다른 목표이므로 모드 전환 또는 목표 혼합을 검토한다.
- 5차: 저크 기반 단기 예측은 필터·예측 제한·응답 지연 측정 이후 추가한다. 갑작스러운 충돌을 사전에 예측할 수 있다고 가정하지 않는다.
- 6차: 고정식/수평 유지/관성 보상 모드를 비교하여 액체 쏠림, 넘친 양, 받침대 접선 방향 가속도 및 응답 시간을 측정한다.

수직 충격을 줄이는 기능은 회전식 짐벌만으로 보장할 수 없다. 기존 실리콘 패드의 완충 효과는 별도 실험으로 확인한다.
