#include "ImpactResponse.h"
#include <math.h>

namespace {
// 모두 예상값이다. 실측 뒤 조정한다.
const float ACCEL_TAU_S = 0.15f;        // 이동 가속도 저역통과 시정수
const float ACCEL_DEADBAND_G = 0.03f;   // 이보다 작은 가속도는 0으로 본다 (잡음)
const float INERTIAL_LIMIT_DEG = 15.0f; // 관성 보상 목표각 한계
const float TARGET_RATE_DPS = 60.0f;    // 목표각 변화 속도 한계
const unsigned long IMPACT_HOLD_MS = 300; // 충격 뒤 이 시간 동안 가속도 갱신을 멈춘다
const float JERK_LEAD_S = 0.03f;        // a_pred = a + J*T의 T (20~50ms 범위에서 검증)
const float JERK_PRED_LIMIT_G = 0.3f;   // 예측으로 더하는 가속도 한계

ControlMode mode = MODE_FIXED;
bool started = false;
uint32_t lastUs = 0;
unsigned long holdUntil = 0;
float fx = 0, fy = 0;            // 저역통과한 이동 가속도 (g)
TargetAngle out = {0, 0};

float deadband(float a) {
  if (fabsf(a) <= ACCEL_DEADBAND_G) return 0;
  return a > 0 ? a - ACCEL_DEADBAND_G : a + ACCEL_DEADBAND_G;
}
} // namespace

void setControlMode(ControlMode m) { mode = m; }
ControlMode controlMode() { return mode; }

const char *modeName(ControlMode m) {
  switch (m) {
    case MODE_FIXED: return "fixed";
    case MODE_LEVEL: return "level";
    case MODE_INERTIAL: return "inertial";
    case MODE_JERK: return "jerk";
  }
  return "?";
}

TargetAngle calculateTarget(const SensorData& body, const ImpactData& impact) {
  float dt = started ? (uint32_t)(body.timestampUs - lastUs) / 1000000.0f : 0;
  if (dt > 0.1f) dt = 0.1f;
  started = true;
  lastUs = body.timestampUs;

  // 순간 충격의 가속도는 쏠림을 만들 만큼 오래가지 않는다. 과잉 반응을 막으려고 갱신을 멈춘다.
  unsigned long now = millis();
  if (impact.detected) holdUntil = now + IMPACT_HOLD_MS;
  bool hold = (long)(holdUntil - now) > 0;
  if (!hold) {
    float k = dt / (ACCEL_TAU_S + dt);
    fx += k * (body.linearAx - fx);
    fy += k * (body.linearAy - fy);
  }

  TargetAngle want = {0, 0}; // 고정식, 기본 수평 유지: 지면 기준 0도
  if (mode == MODE_INERTIAL || mode == MODE_JERK) {
    float px = fx, py = fy;
    if (mode == MODE_JERK && !hold) {
      px += constrain(impact.jerkX * JERK_LEAD_S, -JERK_PRED_LIMIT_G, JERK_PRED_LIMIT_G);
      py += constrain(impact.jerkY * JERK_LEAD_S, -JERK_PRED_LIMIT_G, JERK_PRED_LIMIT_G);
    }
    // 받침대 법선을 겉보기 중력 반대 방향에 맞춘다. 음식물이 쏠리는 쪽이 올라간다.
    // 앞으로 가속(+X) → 앞쪽을 낮춤(Pitch +). 왼쪽으로 가속(+Y) → 오른쪽을 높임(Roll -).
    want.pitch = atanf(deadband(px)) * RAD_TO_DEG;
    want.roll = -atanf(deadband(py)) * RAD_TO_DEG;
    want.pitch = constrain(want.pitch, -INERTIAL_LIMIT_DEG, INERTIAL_LIMIT_DEG);
    want.roll = constrain(want.roll, -INERTIAL_LIMIT_DEG, INERTIAL_LIMIT_DEG);
  }
  out.pitch = approach(out.pitch, want.pitch, TARGET_RATE_DPS * dt);
  out.roll = approach(out.roll, want.roll, TARGET_RATE_DPS * dt);
  return out;
}
