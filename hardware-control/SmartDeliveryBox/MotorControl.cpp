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
const float SERVO_LIMIT_DEG = 20.0f;   // 가운데 기준 각도 한계
const float SERVO_RATE_DPS = 180.0f;   // 제어 중 속도 한계
const float NEUTRAL_RATE_DPS = 30.0f;  // 가운데로 돌아가는 속도
const float KP = 0.5f;                 // 받침대 자세 오차 피드백. P부터 시작한다
const float KI = 0.0f;                 // 필요하면 키운다
const float KD = 0.0f;                 // 받침대 각속도로 감쇠
const float I_LIMIT_DEG = 5.0f;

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
bool feedback = false; // 받침대 센서 방향을 확인하기 전에는 끈다
// 기준 자세: 서보가 가운데(받침대 수평)일 때의 본체 자세. 이 자세에서 달라진 만큼만 보정한다.
float refRoll = 0, refPitch = 0;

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
float axisCommand(Axis &a, float target, float body, float ref, float tray, float trayRate, float dt) {
  float err = target - tray;
  float ff = target - (body - ref);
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
    // 다시 켤 때는 가운데에서 시작해 속도 제한을 지키며 움직인다.
    pitchAxis.cmd = rollAxis.cmd = 0;
    pitchAxis.duty = rollAxis.duty = UINT32_MAX;
    lastUs = micros();
    flush(true);
  } else {
    ledcWrite(PITCH_PIN, 0);
    ledcWrite(ROLL_PIN, 0);
  }
}

bool motorEnabled() { return enabled; }

void controlMotor(const SensorData& body, const SensorData& tray, const TargetAngle& target) {
  float dt = stepDt();
  float p = axisCommand(pitchAxis, target.pitch, body.pitch, refPitch, tray.pitch, tray.gy, dt);
  float r = axisCommand(rollAxis, target.roll, body.roll, refRoll, tray.roll, tray.gx, dt);
  moveTo(pitchAxis, p, SERVO_RATE_DPS, dt);
  moveTo(rollAxis, r, SERVO_RATE_DPS, dt);
  flush(false);
}

void motorNeutral() {
  float dt = stepDt();
  pitchAxis.integ = rollAxis.integ = 0;
  moveTo(pitchAxis, 0, NEUTRAL_RATE_DPS, dt);
  moveTo(rollAxis, 0, NEUTRAL_RATE_DPS, dt);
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
void motorSetReference(float roll, float pitch) { refRoll = roll; refPitch = pitch; }
void motorSetFeedback(bool on) { feedback = on; pitchAxis.integ = rollAxis.integ = 0; }
void motorPrintSettings() {
  Serial.print(F("# servos ")); Serial.print(enabled ? F("on") : F("off"));
  Serial.print(F(", pitch dir ")); Serial.print(pitchAxis.dir);
  Serial.print(F(" center ")); Serial.print(pitchAxis.centerUs);
  Serial.print(F("us, roll dir ")); Serial.print(rollAxis.dir);
  Serial.print(F(" center ")); Serial.print(rollAxis.centerUs);
  Serial.print(F("us, tray feedback ")); Serial.print(feedback ? F("on") : F("off"));
  Serial.print(F(", reference roll ")); Serial.print(refRoll, 2);
  Serial.print(F(" pitch ")); Serial.println(refPitch, 2);
}

uint32_t motorTakeWriteMaxUs() { uint32_t v = writeMaxUs; writeMaxUs = 0; return v; }
