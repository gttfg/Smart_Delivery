// 모듈 사이의 공통 인터페이스. docs/rules.md 2절 초안을 따른다 (Q-04 확정 전).
#pragma once
#include <Arduino.h>

struct SensorData {
  float ax, ay, az;                   // 교정된 가속도 (g), 중력 포함, 박스 축
  float gx, gy, gz;                   // 각속도 (deg/s), 박스 축
  float pitch, roll;                  // 지면 기준 자세 (deg)
  float linearAx, linearAy, linearAz; // 중력 제거 추정치 (g), 지면 수평·진행 방향 기준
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

// 비교 실험 모드 (docs/product.md 6절의 비교 대상)
enum ControlMode : uint8_t {
  MODE_FIXED = 0,    // 고정식: 서보를 가운데에 둔다
  MODE_LEVEL = 1,    // 기본 수평 유지: 지면 기준 0도
  MODE_INERTIAL = 2, // 가속도 기반 보상: theta = atan(a/g)
  MODE_JERK = 3      // 저크 기반 보상 (선택): a + J*T
};

// a를 b 쪽으로 최대 step만큼 옮긴다. 속도 제한에 쓴다.
inline float approach(float a, float b, float step) {
  if (b > a + step) return a + step;
  if (b < a - step) return a - step;
  return b;
}
