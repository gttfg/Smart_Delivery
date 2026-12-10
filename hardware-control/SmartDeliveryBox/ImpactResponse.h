// 충격 대응: 모드에 따라 지면 기준 받침대 목표각을 정한다. 서보를 직접 움직이지 않는다.
#pragma once
#include "Common.h"

void setControlMode(ControlMode mode);
ControlMode controlMode();
const char *modeName(ControlMode mode);
TargetAngle calculateTarget(const SensorData& body, const ImpactData& impact);
