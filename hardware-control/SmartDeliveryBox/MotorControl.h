// 모터 제어: 서보 명령은 이 모듈만 내린다 (docs/rules.md 5절)
#pragma once
#include "Common.h"

bool motorBegin();   // 서보 PWM을 준비한다. 펄스는 내보내지 않아 서보가 움직이지 않는다
void motorEnable(bool on); // 펄스 시작(마지막 명령 위치부터) / 멈춤(서보가 힘을 빼고 신호를 받지 않음)
bool motorEnabled();
bool motorAtCenter(); // 두 서보 명령이 가운데(0)인지
// 목표각(지면 기준)과 본체·받침대 자세로 서보를 움직인다. 각도·속도를 제한한다.
void controlMotor(const SensorData& body, const SensorData& tray, const TargetAngle& target);
void motorNeutral(); // 천천히 가운데로 간다
void motorHoldReference(); // 고정식: 기준을 잡을 때의 서보 위치에 머문다 (보정하지 않음)
void motorStop();    // 오류: 지금 위치에서 멈추고 적분을 비운다
float servoPitchDeg(); // 가운데 기준 현재 명령 (deg)
float servoRollDeg();

// 시험용 조정 (시리얼 명령)
void motorFlipDir(bool pitch);
void motorTrimCenter(bool pitch, int us);
void motorSetFeedback(bool on);
bool motorFeedbackOn();
// 기준 자세(deg): 서보가 가운데일 때의 본체 자세. 제어는 이 자세에서 달라진 만큼만 보정한다
void motorSetReference(float roll, float pitch); // 기준을 지금 본체 자세로 옮긴다 (서보 명령은 끊기지 않는다)
void motorBeginLeveling(float roll, float pitch); // 기준 잡기 시작: 지금 자세와 서보각을 임시 기준으로 둔다
// 기준을 잡는 동안: 박스 기울기는 바로 상쇄하고, 받침대 센서로 기준 서보각을 천천히 옮겨 받침대를 수평(0)에 맞춘다.
// 두 축 중 큰 받침대 오차(deg)를 돌려준다
float motorLevelTray(const SensorData& body, const SensorData& tray, const TargetAngle& target, bool useTray);
void motorPrintSettings();
uint32_t motorTakeWriteMaxUs(); // 진단: 직전 호출 이후 ledcWrite 최대 시간 (us)
