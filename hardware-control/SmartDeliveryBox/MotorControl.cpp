#include "MotorControl.h"

namespace {
// 모두 예상값이다. 서보를 단 뒤 가운데, 방향, 기계적 한계를 확인하고 고친다.
// 바깥 서보(D19)가 앞뒤, 안쪽 서보(D18)가 좌우를 기울인다 (2026-12-10 확인)
const int PITCH_PIN = 19;              // 바깥 서보
const int ROLL_PIN = 18;               // 안쪽 서보
// 받침대가 수평인 펄스. 외곽 프레임을 잡고 눈으로 맞췄다 (2026-12-10). 혼을 다시 끼우면 다시 맞춘다
const int PITCH_CENTER_US = 1690;      // 바깥 서보 D19
const int ROLL_CENTER_US = 870;        // 안쪽 서보 D18
const int PITCH_DIR = 1;               // 명령 +가 받침대 Pitch +(앞쪽 내려감)이면 1, 반대면 -1. 펄스를 늘리면 들린 앞쪽이 내려갔다 (2026-12-10)
const int ROLL_DIR = 1;                // 명령 +가 받침대 Roll +(오른쪽 내려감)이면 1, 반대면 -1. -1일 때 반대로 움직였다 (2026-12-10)
const float US_PER_DEG = 2000.0f / 180.0f; // MG996R 500~2500us = 180도 가정
const int PULSE_MIN_US = 500;          // 펄스 한계: MG996R 180도 전체 범위. 각도 제한은 아래 SERVO_LIMIT_DEG가 맡는다
const int PULSE_MAX_US = 2500;
const float SERVO_LIMIT_DEG = 35.0f;   // 가운데 기준 각도 한계. 서보 대비 받침대가 덜 기울어 20에서 넓혔다 (2026-12-10 팀장 결정)
const float SERVO_RATE_DPS = 180.0f;   // 제어 중 속도 한계
const float NEUTRAL_RATE_DPS = 30.0f;  // 가운데로 돌아가는 속도
const float KP = 0.5f;                 // 받침대 자세 오차 피드백. P부터 시작한다
const float KI = 0.0f;                 // 필요하면 키운다
const float KD = 0.0f;                 // 받침대 각속도로 감쇠
const float I_LIMIT_DEG = 5.0f;
// 기준을 잡는 동안 받침대 센서로 받침대를 수평에 맞춘다. 들면 프레임이 처져 받침대가 앞뒤로 약 15° 기운다 (2026-12-10)
const float LEVEL_GAIN = 2.0f;        // 받침대 오차 1도당 서보 속도 (deg/s per deg)
const float LEVEL_RATE_DPS = 30.0f;   // 이때 서보 속도 한계
const float LEVEL_ABORT_DEG = 30.0f;  // 받침대 오차가 이보다 크면 맞출 수 없다고 본다. 들면 앞뒤로 약 15° 처지므로 그보다 크게 둔다

const uint32_t PWM_HZ = 50;
// 서보는 20ms마다 한 펄스만 받으므로 그보다 자주 쓰지 않는다. ledcWrite가 다음 주기까지
// 기다릴 수 있어(미확인) 매 샘플(10ms)마다 쓰면 제어 주기가 늘어진다.
const uint32_t WRITE_US = 1000000UL / PWM_HZ;
const uint8_t PWM_BITS = 16;
const float PERIOD_US = 1000000.0f / PWM_HZ;

struct Axis {
  int pin, centerUs, dir;
  float cmd;   // 가운데 기준 명령각 (deg)
  float integ; // 적분 항 (deg)
  uint32_t duty; // 마지막으로 쓴 값. 같으면 다시 쓰지 않는다
};
Axis pitchAxis = {PITCH_PIN, PITCH_CENTER_US, PITCH_DIR, 0, 0, UINT32_MAX};
Axis rollAxis = {ROLL_PIN, ROLL_CENTER_US, ROLL_DIR, 0, 0, UINT32_MAX};
uint32_t lastUs = 0;
uint32_t lastWriteUs = 0;
uint32_t writeMaxUs = 0; // 진단: ledcWrite 한 번에 걸린 가장 긴 시간
// 펄스를 내보내는지. 꺼져 있으면 서보는 신호를 받지 않아 움직이지 않는다 (힘도 주지 않는다).
// 전원을 켜면 꺼진 상태로 시작한다.
bool enabled = false;
bool feedback = true; // 받침대 센서 피드백. 들면 처짐이 서보 각에 따라 변해 켜야 맞는다 (2026-12-12 확인). 받침대 센서가 없으면 setup에서 끈다
// 기준 자세: 서보가 가운데(받침대 수평)일 때의 본체 자세. 이 자세에서 달라진 만큼만 보정한다.
float refRoll = 0, refPitch = 0;
float refCmdRoll = 0, refCmdPitch = 0; // 기준을 잡을 때의 서보 명령각

float stepDt() {
  uint32_t now = micros();
  float dt = (uint32_t)(now - lastUs) / 1000000.0f;
  lastUs = now;
  return dt > 0.05f ? 0.05f : dt;
}

void writeAxis(Axis &a) {
  float us = a.centerUs + a.dir * a.cmd * US_PER_DEG;
  us = constrain(us, (float)PULSE_MIN_US, (float)PULSE_MAX_US);
  uint32_t duty = (uint32_t)(us / PERIOD_US * ((1UL << PWM_BITS) - 1));
  if (duty == a.duty) return;
  uint32_t start = micros();
  ledcWrite(a.pin, duty);
  uint32_t took = micros() - start;
  if (took > writeMaxUs) writeMaxUs = took;
  a.duty = duty;
}

// 명령각은 매 샘플 계산하고, 서보에는 50Hz로 쓴다.
void flush(bool force) {
  if (!enabled) return;
  uint32_t now = micros();
  if (!force && now - lastWriteUs < WRITE_US) return;
  lastWriteUs = now;
  writeAxis(pitchAxis);
  writeAxis(rollAxis);
}

void moveTo(Axis &a, float want, float rate, float dt) {
  want = constrain(want, -SERVO_LIMIT_DEG, SERVO_LIMIT_DEG);
  a.cmd = approach(a.cmd, want, rate * dt);
}

// 피드포워드(목표 - 기준에서 달라진 본체 자세)에 받침대 자세 오차 피드백을 더한다.
// 작은 각에서 받침대 지면 자세 ≈ 본체 자세 + 서보 각으로 본다. 축 사이 간섭은 무시한다.
float axisCommand(Axis &a, float target, float body, float ref, float refCmd, float tray, float trayRate, float dt) {
  float err = target - tray;
  float ff = refCmd + target - (body - ref);
  if (!feedback) { a.integ = 0; return ff; }
  a.integ = constrain(a.integ + KI * err * dt, -I_LIMIT_DEG, I_LIMIT_DEG);
  return ff + KP * err + a.integ - KD * trayRate;
}
} // namespace

bool motorBegin() {
  bool ok = ledcAttach(PITCH_PIN, PWM_HZ, PWM_BITS) && ledcAttach(ROLL_PIN, PWM_HZ, PWM_BITS);
  // 펄스 폭 0: 신호선을 LOW로 두어 서보가 움직이지 않게 한다.
  ledcWrite(PITCH_PIN, 0);
  ledcWrite(ROLL_PIN, 0);
  enabled = false;
  lastUs = micros();
  return ok;
}

void motorEnable(bool on) {
  if (on == enabled) return;
  enabled = on;
  pitchAxis.integ = rollAxis.integ = 0;
  if (on) {
    // 다시 켤 때는 마지막 명령 위치에서 시작한다. 서보는 꺼질 때 그 자리에 있으므로 튀지 않는다.
    // 가운데로는 호출하는 쪽이 motorNeutral로 천천히 보낸다. 전원을 켠 직후에는 명령이 0(가운데)이다.
    pitchAxis.duty = rollAxis.duty = UINT32_MAX;
    lastUs = micros();
    flush(true);
  } else {
    ledcWrite(PITCH_PIN, 0);
    ledcWrite(ROLL_PIN, 0);
  }
}

bool motorEnabled() { return enabled; }
bool motorAtCenter() { return pitchAxis.cmd == 0 && rollAxis.cmd == 0; }

// 피드포워드와 피드백으로 서보를 움직인다. 각도·속도 한계를 지킨다.
static void drive(const SensorData& body, const SensorData& tray, const TargetAngle& target, float dt) {
  float p = axisCommand(pitchAxis, target.pitch, body.pitch, refPitch, refCmdPitch, tray.pitch, tray.gy, dt);
  float r = axisCommand(rollAxis, target.roll, body.roll, refRoll, refCmdRoll, tray.roll, tray.gx, dt);
  moveTo(pitchAxis, p, SERVO_RATE_DPS, dt);
  moveTo(rollAxis, r, SERVO_RATE_DPS, dt);
  flush(false);
}

void controlMotor(const SensorData& body, const SensorData& tray, const TargetAngle& target) {
  drive(body, tray, target, stepDt());
}

void motorNeutral() {
  float dt = stepDt();
  pitchAxis.integ = rollAxis.integ = 0;
  moveTo(pitchAxis, 0, NEUTRAL_RATE_DPS, dt);
  moveTo(rollAxis, 0, NEUTRAL_RATE_DPS, dt);
  flush(false);
}

// 고정식: 기준을 잡을 때의 서보 위치로 천천히 가서 머문다. 박스 움직임은 보정하지 않는다.
void motorHoldReference() {
  float dt = stepDt();
  pitchAxis.integ = rollAxis.integ = 0;
  moveTo(pitchAxis, refCmdPitch, NEUTRAL_RATE_DPS, dt);
  moveTo(rollAxis, refCmdRoll, NEUTRAL_RATE_DPS, dt);
  flush(false);
}

void motorStop() {
  stepDt(); // 다시 시작할 때 큰 dt로 한 번에 움직이지 않게 시각만 갱신한다
  pitchAxis.integ = rollAxis.integ = 0;
}

float servoPitchDeg() { return pitchAxis.cmd; }
float servoRollDeg() { return rollAxis.cmd; }

// 시험 중 시리얼로 맞추는 값. 전원을 끄면 위의 상수로 돌아간다.
void motorFlipDir(bool pitch) { Axis &a = pitch ? pitchAxis : rollAxis; a.dir = -a.dir; }
void motorTrimCenter(bool pitch, int us) {
  Axis &a = pitch ? pitchAxis : rollAxis;
  a.centerUs = constrain(a.centerUs + us, PULSE_MIN_US, PULSE_MAX_US);
}
// 기준을 지금 본체 자세로 옮긴다. 피드포워드가 끊기지 않게 그만큼 기준 서보각에 더한다.
void motorSetReference(float roll, float pitch) {
  refCmdRoll += refRoll - roll; refCmdPitch += refPitch - pitch;
  refRoll = roll; refPitch = pitch;
}

// 기준 잡기 시작: 지금 본체 자세와 서보각을 임시 기준으로 둔다. 이때부터 박스 기울기는 바로 상쇄한다.
void motorBeginLeveling(float roll, float pitch) {
  refRoll = roll; refPitch = pitch;
  refCmdRoll = rollAxis.cmd; refCmdPitch = pitchAxis.cmd;
  pitchAxis.integ = rollAxis.integ = 0;
}

// 기준을 잡는 동안: 박스 기울기는 평소처럼 바로 상쇄하고(피드포워드), 받침대 센서가 0(처음 맞춘 수평)이
// 되도록 기준 서보각만 천천히 옮긴다. 그래서 기다리는 중에 박스를 기울여도 서보가 한계까지 쫓아가지 않는다.
// 각도·속도 한계는 그대로 지킨다. 돌려주는 값: 두 축 중 큰 받침대 오차 (deg).
// 오차가 너무 크거나 기준 서보각이 한계에 닿으면(처짐을 맞출 수 없음) LEVEL_ABORT_DEG보다 큰 값을 돌려준다.
// 받침대 센서가 없으면 기준 서보각을 옮기지 않는다.
float motorLevelTray(const SensorData& body, const SensorData& tray, const TargetAngle& target, bool useTray) {
  float dt = stepDt();
  float err = 0;
  if (useTray) {
    err = fmaxf(fabsf(tray.roll), fabsf(tray.pitch));
    if (err > LEVEL_ABORT_DEG || fabsf(refCmdRoll) >= SERVO_LIMIT_DEG || fabsf(refCmdPitch) >= SERVO_LIMIT_DEG)
      return LEVEL_ABORT_DEG + 1;
    refCmdRoll += constrain(-LEVEL_GAIN * tray.roll, -LEVEL_RATE_DPS, LEVEL_RATE_DPS) * dt;
    refCmdPitch += constrain(-LEVEL_GAIN * tray.pitch, -LEVEL_RATE_DPS, LEVEL_RATE_DPS) * dt;
    refCmdRoll = constrain(refCmdRoll, -SERVO_LIMIT_DEG, SERVO_LIMIT_DEG);
    refCmdPitch = constrain(refCmdPitch, -SERVO_LIMIT_DEG, SERVO_LIMIT_DEG);
  }
  drive(body, tray, target, dt);
  return err;
}

bool motorFeedbackOn() { return feedback; }
void motorSetFeedback(bool on) { feedback = on; pitchAxis.integ = rollAxis.integ = 0; }
void motorPrintSettings() {
  Serial.print(F("# servos ")); Serial.print(enabled ? F("on") : F("off"));
  Serial.print(F(", pitch dir ")); Serial.print(pitchAxis.dir);
  Serial.print(F(" center ")); Serial.print(pitchAxis.centerUs);
  Serial.print(F("us, roll dir ")); Serial.print(rollAxis.dir);
  Serial.print(F(" center ")); Serial.print(rollAxis.centerUs);
  Serial.print(F("us, tray feedback ")); Serial.print(feedback ? F("on") : F("off"));
  Serial.print(F(", reference roll ")); Serial.print(refRoll, 2);
  Serial.print(F(" pitch ")); Serial.print(refPitch, 2);
  Serial.print(F(", servo at reference roll ")); Serial.print(refCmdRoll, 2);
  Serial.print(F(" pitch ")); Serial.println(refCmdPitch, 2);
}

uint32_t motorTakeWriteMaxUs() { uint32_t v = writeMaxUs; writeMaxUs = 0; return v; }
