# 규칙과 데이터 계약

> 종류: 현재 정답. 여러 모듈이 함께 기대는 기준이다.
> 이 문서를 바꾸는 PR은 관련 코드와 `tools/check_repo.py`를 함께 확인하고, 머지 전에 팀장의 확인을 받는다.

## 1. 좌표계와 단위

상태: 팀 확정 전 초안

- 차량 기준 X 전방, Y 좌측, Z 상방의 오른손 좌표계
- Roll은 X축, Pitch는 Y축의 오른손 양의 회전
- 가속도 g, 각속도 deg/s, 각도 deg, 저크 g/s
- 측정 시각은 `micros()`, 시간 차이는 unsigned 차이를 초로 변환
- 센서 주소: 본체 A `0x68`, 받침대 B `0x69`

## 2. 공통 인터페이스

상태: 팀 확정 전 초안. 아직 구현 파일은 없다.

```cpp
struct SensorData {
    float ax, ay, az;                   // 교정된 가속도 (g), 중력 포함
    float gx, gy, gz;                   // 각속도 (deg/s)
    float pitch, roll;                  // 지면 기준 자세 (deg)
    float linearAx, linearAy, linearAz; // 중력 제거 추정치 (g)
    uint32_t timestampUs;               // 측정 시각 (micros)
    bool valid;
};

struct ImpactData {
    bool detected;                      // 충격 후보 여부
    float magnitude;                    // 합성 가속도 (g), 중력 포함
    float jerkX, jerkY, jerkZ;          // 이동 가속도 변화율 (g/s)
    int level;                          // 0 정상, 1 약, 2 강
};

struct TargetAngle {
    float pitch, roll;                  // 지면 기준 받침대 목표각 (deg)
};

SensorData readSensor(uint8_t address);
ImpactData detectImpact(const SensorData& body);
TargetAngle calculateTarget(const SensorData& body, const ImpactData& impact);
void controlMotor(const SensorData& body, const SensorData& tray,
                  const TargetAngle& target);
```

## 3. 1차 프로토타입 기준값

`Phase1Sensor.ino`의 상수이며 `TILT_LIMIT`는 기울기 그래프(`sensor-web/tilt-chart.js`)도 사용한다. 실험용 초기값이며 실제 사고 판정 기준이 아니다.

| 상수 | 값 | 의미 |
| --- | --- | --- |
| `TILT_LIMIT` | 15.0 | Roll 또는 Pitch 절댓값 기울기 경고 (deg) |
| `IMPACT_LIMIT` | 2.5 | 이상이면 충격 후보 (g) |
| `LOW_G_LIMIT` | 0.3 | 이하이면 저중력 후보 (g) |
| `SAMPLE_US` | 10000 | 센서 읽기 주기 (us) |
| `PRINT_MS` | 100 | 시리얼 출력 주기 (ms) |
| `ALERT_MS` | 1000 | 충격·저중력 경고 유지 시간 (ms) |

LED: 정상 꺼짐, 기울기 경고 느린 점멸, 충격·저중력 후보 빠른 점멸, 센서 읽기 오류 켜짐, 초기화 오류는 점멸하며 응답할 때까지 다시 시도.

## 4. 시리얼 출력

115200 baud. 아래 헤더 뒤에 CSV 한 줄이 한 측정이다.

```csv
ms,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps,A_g,roll,pitch,targetRoll,targetPitch,impact,lowG
```

## 5. 모듈 경계

상태: 팀 확정 전 초안

- 서보 명령은 모터 제어 모듈만 내린다.
- 충격 감지는 결과만 반환하고 모터를 제어하지 않는다.
- 목표각은 충격 대응 모듈이 정하며 `Servo.write()`를 호출하지 않는다.
- `setup()`과 `loop()`는 통합 스케치에만 둔다. 센서만 쓰는 초기 테스트 스케치는 예외이다.
- I2C 오류 시 안전 상태로 전환하고 오래된 값으로 제어하지 않는다.
- 서보는 별도 5~6V 적정 전류 전원을 쓰고 ESP32와 GND를 공유한다. ESP32 보드의 전원 핀으로 구동하지 않는다.

미확인 (Q-05): 1차 코드는 필터링한 겉보기 중력 방향을 센서 좌표계 목표각으로 출력한다. 위 인터페이스는 지면 기준 목표각을 요구한다. 통합 전에 기준을 하나로 정해야 한다.

## 6. 보드와 배선

보드는 ESP32-WROOM-32 개발보드이다 (D-05). 센서는 GY-521 모듈을 가정하며 본체 A는 이 배선으로 응답을 확인했고(2026-12-01) 받침대 B는 미확인이다.

| 센서 핀 | 본체 A | 받침대 B |
| --- | --- | --- |
| VCC | 3V3 | 3V3 |
| GND | GND | GND |
| SDA | GPIO21 | GPIO21 |
| SCL | GPIO22 | GPIO22 |
| AD0 | GND (`0x68`) | 3V3 (`0x69`) |
| INT, XDA, XCL | 미연결 | 미연결 |

- 센서 VCC와 AD0에 5V를 연결하지 않는다.
- LED는 GPIO25 → 220~330Ω 저항 → LED 긴 다리(+), LED 짧은 다리(-) → GND로 연결한다.
- 1차 스케치는 본체 A만 읽는다.
- 본체 A는 센서 X축이 박스 앞쪽에서 반시계 방향으로 90° 돌아가 있어 `MOUNT_DEG`로 박스 축에 맞춘다. 좌우·앞뒤와 부호는 기울여서 확인했다(2026-12-01). 센서를 다시 붙이면 다시 확인한다. 시리얼과 BLE의 값은 모두 변환한 값이다.
- 부호: 오른쪽이 내려가면 Roll +, 앞쪽이 내려가면 Pitch +.

## 7. BLE 전송 형식

ESP32 → PC 알림(notify) 한 개가 한 묶음이다 (D-06). 0.1초(`PRINT_MS`)마다 보내고 리틀 엔디언 12바이트이다.

| 바이트 | 형식 | 내용 |
| --- | --- | --- |
| 0 | uint8 | 형식 버전 1 |
| 1 | uint8 | 상태 비트: `0x01` 충격 후보, `0x02` 저중력 후보, `0x04` 센서 오류 |
| 2~3 | int16 | Roll, 0.01 deg |
| 4~5 | int16 | Pitch, 0.01 deg |
| 6~7 | uint16 | 합성 가속도, 0.001 g |
| 8~11 | uint32 | 측정 시각, 부팅 후 ms |

- 장치 이름 `SmartBox-01`, 서비스 `7a2e0101-5c1d-4b8e-9f3a-2d6c8b1e4f70`, 특성 `7a2e0102-5c1d-4b8e-9f3a-2d6c8b1e4f70`.
- 충격·저중력 비트와 합성 가속도는 직전 전송 이후를 대표한다. 비트는 한 번이라도 발생하면 켜지고, 합성 가속도는 1g에서 가장 많이 벗어난 값이다.
- 센서 오류이면 나머지 값을 사용하지 않는다. 받는 쪽은 버전이나 길이가 다르면 값을 표시하지 않는다.
- 형식을 바꾸면 버전을 올린다.

## 8. 센서 데이터 저장 형식

운행 중 BLE로 받은 값을 브라우저 IndexedDB `smart-delivery`에 저장한다 (D-08). 운행은 시작 시각(ms)으로 구분하며 `localStorage`의 운행 목록과 같은 값이다.

- `chunks`: `{ drive, data }`. 약 2초마다 한 개이며 `data`는 아래 12바이트 기록을 이어 붙인 것이다. 리틀 엔디언.

| 바이트 | 형식 | 내용 |
| --- | --- | --- |
| 0~3 | uint32 | 운행 시작 후 ms |
| 4~5 | int16 | Roll, 0.01 deg |
| 6~7 | int16 | Pitch, 0.01 deg |
| 8~9 | uint16 | 합성 가속도, 0.001 g |
| 10 | uint8 | 7절의 상태 비트 |
| 11 | uint8 | 0 (예비) |

- `meta`: `{ drive, count, events, last }`. 이벤트는 충격 후보(`impact`), 저중력 후보(`lowg`), 기울기 경고(`tilt`, `TILT_LIMIT` 이상)이다. 같은 상태가 `ALERT_MS` 이상 멈췄다가 다시 나타나면 새 이벤트이다.
- 시각은 장치 시각의 간격을 따르고, 장치가 재시작하거나 PC 시각과 1초 넘게 어긋나면 다시 맞춘다.
- 그래프는 300구간마다 Roll과 Pitch의 최댓값·최솟값만 남겨 그린다. 1초 넘게 값이 없으면 선을 끊는다. 저장된 값은 줄이지 않는다.
- 운행을 삭제하면 그 운행의 `chunks`와 `meta`를 먼저 지우고 목록에서 뺀다. 센서 값을 지우지 못하면 목록도 그대로 둔다. 되돌릴 수 없다.
- 급정거·급커브와 안전 점수는 계산하지 않는다 (Q-06).
