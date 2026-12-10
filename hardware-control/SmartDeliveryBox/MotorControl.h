// 모터 제어: 서보 명령은 이 모듈만 내린다 (docs/rules.md 5절)
#pragma once
#include "Common.h"

bool motorBegin();   // 서보 PWM을 켜고 가운데로 보낸다
// 목표각(지면 기준)과 본체·받침대 자세로 서보를 움직인다. 각도·속도를 제한한다.
void controlMotor(const SensorData& body, const SensorData& tray, const TargetAngle& target);
void motorNeutral(); // 고정식: 천천히 가운데로 간다
void motorStop();    // 오류: 지금 위치에서 멈추고 적분을 비운다
float servoPitchDeg(); // 가운데 기준 현재 명령 (deg)
float servoRollDeg();

// 시험용 조정 (시리얼 명령)
void motorFlipDir(bool pitch);
void motorTrimCenter(bool pitch, int us);
void motorSetFeedback(bool on);
void motorPrintSettings();
uint32_t motorTakeWriteMaxUs(); // 진단: 직전 호출 이후 ledcWrite 최대 시간 (us)
