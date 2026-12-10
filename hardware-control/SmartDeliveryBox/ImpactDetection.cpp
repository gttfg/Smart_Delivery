#include "ImpactDetection.h"
#include <math.h>

namespace {
const float IMPACT_LIMIT = 2.5f;  // 이상이면 충격 후보 (g). docs/rules.md 3절
const float IMPACT_STRONG = 4.0f; // 이상이면 강한 충격 (g). 예상값
const float JERK_TAU_S = 0.05f;   // 저크 저역통과 시정수. 예상값

bool started = false;
float lastX, lastY, lastZ;
float jx, jy, jz;
uint32_t lastUs;
} // namespace

ImpactData detectImpact(const SensorData& body) {
  ImpactData out = {};
  out.magnitude = sqrtf(body.ax*body.ax + body.ay*body.ay + body.az*body.az);
  if (!started) {
    started = true;
    jx = jy = jz = 0;
  } else {
    float dt = (uint32_t)(body.timestampUs - lastUs) / 1000000.0f;
    if (dt > 0.0005f && dt < 0.1f) {
      // 미분은 잡음을 키우므로 저역통과한다.
      float k = dt / (JERK_TAU_S + dt);
      jx += k * ((body.linearAx - lastX) / dt - jx);
      jy += k * ((body.linearAy - lastY) / dt - jy);
      jz += k * ((body.linearAz - lastZ) / dt - jz);
    } else {
      jx = jy = jz = 0; // 측정이 끊겼다가 이어지면 저크를 새로 시작한다
    }
  }
  lastX = body.linearAx; lastY = body.linearAy; lastZ = body.linearAz;
  lastUs = body.timestampUs;

  out.jerkX = jx; out.jerkY = jy; out.jerkZ = jz;
  out.level = out.magnitude >= IMPACT_STRONG ? 2 : out.magnitude >= IMPACT_LIMIT ? 1 : 0;
  out.detected = out.level > 0;
  return out;
}
