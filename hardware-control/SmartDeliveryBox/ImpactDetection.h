// 충격 감지: 결과만 반환하고 모터를 제어하지 않는다 (docs/rules.md 5절)
#pragma once
#include "Common.h"

ImpactData detectImpact(const SensorData& body);
