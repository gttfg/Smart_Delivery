// 통합 스케치: 본체 센서로 2축 짐벌을 능동 제어한다. 받침대 센서(0x69)는 부팅 때 있으면 쓴다.
// 서보 관련 상수는 모두 예상값이다. 실측 전이므로 받침대에 아무것도 올리지 않고 처음 시험한다.
// 시리얼 모니터 115200 baud, 한 글자씩 보낸다.
//   0 고정식  1 수평 유지  2 관성 보상  3 저크 보상. 서보가 꺼져 있으면 이때 켠다
//          고정식은 받침대를 수평에 맞춰 기준을 잡은 뒤 서보를 그 위치에 고정하고 보정하지 않는다
//   x      서보 끄기 (펄스를 멈춰 움직이지 않게 한다)
//   a      진단: 두 센서 가속도(박스 축, g)를 한 줄 출력
//   z      기준 다시 잡기: 받침대 센서로 받침대를 수평에 맞춘 채,
//          박스가 3초 가만히 있으면 그때 자세와 서보 위치를 기준으로 삼는다
// 1~3 모드를 켤 때도 먼저 기준을 잡는다.
// 전원을 켜면 서보는 꺼진 상태로 시작한다. 모드 숫자를 보내야 움직인다.
//   P / R  Pitch / Roll 서보 방향 뒤집기
//   [ / ]  Pitch 가운데 -10 / +10us    < / >  Roll 가운데 -10 / +10us
//   f / F  받침대 센서 피드백 끄기 / 켜기 (받침대 센서가 있으면 처음부터 켜짐)
//   c      영점 다시 잡기 (박스를 멈춘 채)
//   s      가상 데이터 모드 켜기 / 끄기. 센서 없이 서보와 제어를 시험한다. 이때 BLE는 보내지 않는다
//   ?      현재 설정과 실제 주기
// '#'으로 시작하는 줄은 안내이다. 5초마다 실제 샘플 주기와 처리 시간을 '# rate'로 출력한다.
#include <Wire.h>
#include "Common.h"
#include "IMUSensor.h"
#include "ImpactDetection.h"
#include "ImpactResponse.h"
#include "MotorControl.h"
#include "BleLink.h"
#include "TiltLed.h"

const int LED = 25;
const int RETRY_MS = 500;
const int READ_FAIL_MAX = 50; // 연속 읽기 실패가 이만큼이면 버스를 다시 연다
const float TILT_LIMIT = 15.0f;
const float LOW_G_LIMIT = 0.3f;
const unsigned long SAMPLE_US = 10000UL;
const unsigned long PRINT_MS = 100;
const unsigned long ALERT_MS = 1000;
const unsigned long RATE_MS = 5000; // 실제 주기 출력 간격
// 서보를 켤 때까지의 모드. 전원을 켜도 서보는 움직이지 않는다.
const ControlMode START_MODE = MODE_FIXED;
const unsigned long REF_HOLD_MS = 3000; // 이만큼 가만히 있으면 기준을 잡는다
const float REF_STILL_DPS = 8.0f;       // 본체 각속도가 축마다 이보다 작으면 가만히 있다고 본다. 손으로 들 때 떨림을 넘도록 3에서 올렸다
const unsigned long REF_SETTLE_MS = 2000; // 기준 잡기를 시작한 뒤 이 시간 동안은 받침대 센서 값이 안정되기를 기다린다
const float REF_LEVEL_DEG = 1.0f;       // 받침대 오차가 두 축 모두 이보다 작아야 기준을 잡는다
const float REF_ABORT_DEG = 30.0f;      // MotorControl의 LEVEL_ABORT_DEG와 같다

unsigned long nextSample, lastPrint = 0, alertStart = 0;
// 진단: 실제 샘플 수와 한 번 처리에 걸린 가장 긴 시간
unsigned long rateStart = 0, rateTicks = 0, workMaxUs = 0;
bool alert = false;
bool calibrated = false;
bool ready = false; // 센서 설정과 영점이 끝나기 전에는 서보를 켜지 않는다 // 가상 모드로 시작했다면 실제 센서 영점을 아직 잡지 않았다
int readFails = 0;
bool printAccel = false; // 진단: 다음 샘플의 두 센서 가속도를 한 번 출력한다
bool refPending = false; // 기준을 잡는 중. 서보는 가운데에 둔다
unsigned long refStillStart = 0, refStart = 0;
bool refCentered = false; // 기준을 잡기 전에 서보가 가운데에 닿았는지
uint8_t sendFlags = 0;
float sendAccel = 1.0f;

// 센서를 기다리는 동안에도 BLE 연결을 유지하고 오류를 알린다. 서보는 멈춰 있다.
// 기다리는 중에도 명령을 받으며, 가상 데이터 모드로 바뀌면 바로 돌아간다.
void waitWithError(unsigned long ms) {
  unsigned long start = millis();
  while (millis() - start < ms) {
    bleTick();
    readCommand();
    if (imuSim()) return;
    digitalWrite(LED, (millis() / 250) % 2);
    unsigned long now = millis();
    if (now - lastPrint >= PRINT_MS) {
      lastPrint = now;
      bleSend(FLAG_SENSOR_ERROR, 0, 0, 0);
    }
    delay(5);
  }
}

// 영점 실패 이유를 알린다.
void printCalibrationError() {
  if (imuCalibrationMoved()) Serial.println(F("# calibration: box moved, keep it still"));
  else printSensorError(F("calibration"));
}

void printSensorError(const __FlashStringHelper *what) {
  Serial.print(F("# "));
  Serial.print(what);
  Serial.print(F(" error (I2C code "));
  Serial.print(imuLastError());
  Serial.println(F("), retrying"));
}

// 시리얼과 웹(BLE) 명령을 같은 경로로 처리한다. 웹 명령은 BleLink.h에서 0~3, x, z만 받는다.
void readCommand() {
  for (;;) {
    char c;
    if (Serial.available()) c = Serial.read();
    else if (!bleTakeCommand(c)) break;
    if (c >= '0' && c <= '3') {
      if (!ready) { Serial.println(F("# not ready, wait for calibration")); continue; }
      setControlMode((ControlMode)(c - '0'));
      motorEnable(true);
      startReference(); // 고정식도 받침대를 수평에 맞춘 뒤 그 위치에 고정한다
    }
    else if (c == 'a') printAccel = true;
    else if (c == 'z') {
      if (!ready) { Serial.println(F("# not ready, wait for calibration")); continue; }
      startReference();
    }
    else if (c == 'x') motorEnable(false);
    else if (c == 'P') motorFlipDir(true);
    else if (c == 'R') motorFlipDir(false);
    else if (c == '[') motorTrimCenter(true, -10);
    else if (c == ']') motorTrimCenter(true, 10);
    else if (c == '<') motorTrimCenter(false, -10);
    else if (c == '>') motorTrimCenter(false, 10);
    else if (c == 'f') motorSetFeedback(false);
    else if (c == 'F') {
      if (imuHasTray()) motorSetFeedback(true);
      else Serial.println(F("# no tray sensor, feedback stays off"));
    }
    else if (c == 's') {
      imuSetSim(!imuSim());
      motorSetFeedback(false);
      Serial.println(imuSim() ? F("# simulation on: body data is generated, BLE paused")
                              : F("# simulation off: real sensors"));
      if (!imuSim() && !calibrated) Serial.println(F("# sensors not calibrated yet, send c"));
    }
    else if (c == 'c') {
      if (imuSim()) { Serial.println(F("# simulation on, no calibration needed")); continue; }
      motorStop(); // 영점을 잡는 동안 서보는 멈춘다
      Serial.println(F("# keep box still for calibration"));
      if (imuCalibrate()) { calibrated = true; Serial.println(F("# calibration done")); }
      else printCalibrationError();
      nextSample = micros();
      continue;
    }
    else if (c != '?') continue;
    Serial.print(F("# mode "));
    Serial.println(modeName(controlMode()));
    motorPrintSettings();
    if (c == '?') printRate(millis());
  }
}

void startReference() {
  refPending = true;
  refStillStart = refStart = millis();
  refCentered = false;
  Serial.println(F("# hold box still 3 s to set level reference"));
}

// 가운데에 닿은 뒤로는 박스 기울기를 바로 상쇄하면서, 받침대 센서가 있으면 받침대를 수평에 맞춘다.
// 받침대가 맞춰진 채 박스가 REF_HOLD_MS 동안 가만히 있으면 지금 자세를 기준으로 잡는다. 그동안 LED가 켜져 있다.
void updateReference(const SensorData& body, const SensorData& tray, const TargetAngle& target, unsigned long now) {
  // 먼저 서보를 가운데로 천천히 보낸다. 가운데에 닿은 뒤부터 받침대를 맞추고 시간을 센다.
  if (!motorAtCenter() && !refCentered) { motorNeutral(); refStillStart = refStart = now; return; }
  if (!refCentered) { refCentered = true; motorBeginLeveling(body.roll, body.pitch); }
  float trayErr = motorLevelTray(body, tray, target, imuHasTray());
  if (trayErr > REF_ABORT_DEG) {
    motorEnable(false); // 오류 시 정지
    refPending = false;
    Serial.println(F("# cannot level tray (too far or servo at limit), servos off. send 1 to retry"));
    return;
  }
  bool still = trayErr < REF_LEVEL_DEG && fabsf(body.gx) < REF_STILL_DPS && fabsf(body.gy) < REF_STILL_DPS && fabsf(body.gz) < REF_STILL_DPS;
  if (!still || now - refStart < REF_SETTLE_MS) { refStillStart = now; return; }
  if (now - refStillStart < REF_HOLD_MS) return;
  motorSetReference(body.roll, body.pitch);
  refPending = false;
  Serial.print(F("# level reference set: roll ")); Serial.print(body.roll, 2);
  Serial.print(F(" pitch ")); Serial.print(body.pitch, 2);
  Serial.print(F(", servo roll ")); Serial.print(servoRollDeg(), 2);
  Serial.print(F(" pitch ")); Serial.println(servoPitchDeg(), 2);
}

void printRate(unsigned long now) {
  unsigned long span = now - rateStart;
  Serial.print(F("# rate "));
  Serial.print(span ? rateTicks * 1000.0f / span : 0, 1);
  Serial.print(F(" Hz, work max "));
  Serial.print(workMaxUs);
  Serial.print(F(" us, servo write max "));
  Serial.print(motorTakeWriteMaxUs());
  Serial.println(F(" us"));
  rateStart = now;
  rateTicks = 0;
  workMaxUs = 0;
}

// 다음 샘플 시각을 주기만큼 미룬다. 늦어도 밀리지 않고, 한 주기 넘게 늦으면 지금부터 다시 센다.
bool sampleDue(unsigned long nowUs) {
  if ((long)(nowUs - nextSample) < 0) return false;
  nextSample += SAMPLE_US;
  if ((long)(nowUs - nextSample) >= 0) nextSample = nowUs + SAMPLE_US;
  return true;
}

// 출력도 같은 방식으로 PRINT_MS 간격을 지킨다.
bool printDue(unsigned long now) {
  if (now - lastPrint < PRINT_MS) return false;
  lastPrint += PRINT_MS;
  if (now - lastPrint >= PRINT_MS) lastPrint = now;
  return true;
}

void setup() {
  Serial.setTxBufferSize(1024); // 출력이 하드웨어 FIFO(128바이트)를 넘어도 기다리지 않게 한다
  Serial.begin(115200);
  pinMode(LED, OUTPUT);
  tiltLedBegin();
  if (!motorBegin()) Serial.println(F("# servo PWM error"));
  bleBegin();
  delay(100); // 센서 전원이 안정될 시간
  Serial.println(F("# keep box still for calibration"));
  Serial.println(F("# send s to run without sensors (simulation)"));
  while (!imuSim()) {
    if (!imuBegin()) { printSensorError(F("MPU6050 init")); waitWithError(RETRY_MS); continue; }
    if (!imuCalibrate()) { printCalibrationError(); waitWithError(RETRY_MS); continue; }
    calibrated = true;
    break;
  }
  digitalWrite(LED, LOW);
  Serial.println(imuHasTray() ? F("# tray sensor 0x69 found") : F("# tray sensor 0x69 absent, body sensor only"));
  if (!imuHasTray()) motorSetFeedback(false); // 받침대 센서가 없으면 피드백을 쓸 수 없다
  setControlMode(START_MODE);
  Serial.println(F("# servos off. send 0-3 to start, x to stop"));
  Serial.println(F("# keys: 0-3 mode (starts servos), x servos off, z level reference, P/R flip dir, [ ] pitch center, < > roll center, f/F tray feedback, c calibrate, s simulation, ? settings"));
  Serial.print(F("# mode "));
  Serial.println(modeName(controlMode()));
  motorPrintSettings();
  Serial.println(F("ms,mode,roll,pitch,trayRoll,trayPitch,linX_g,linY_g,A_g,targetRoll,targetPitch,servoRoll,servoPitch,impact,sim,trayAx_g,trayAy_g"));
  nextSample = micros();
  lastPrint = rateStart = millis();
  ready = true;
}

void loop() {
  bleTick();
  readCommand();
  unsigned long nowUs = micros();
  if (!sampleDue(nowUs)) return;
  rateTicks++;

  SensorData body = readSensor(ADDR_BODY);
  SensorData tray = imuHasTray() ? readSensor(ADDR_TRAY) : SensorData{};
  unsigned long now = millis();
  if (!body.valid || (imuHasTray() && !tray.valid)) {
    // 오래된 값으로 제어하지 않는다. 서보는 지금 위치에서 멈춘다.
    motorStop();
    digitalWrite(LED, HIGH);
    tiltLedOff(); // 오래된 기울기를 보여 주지 않는다
    if (printDue(now) && !imuSim()) bleSend(FLAG_SENSOR_ERROR, 0, 0, 0);
    if (++readFails >= READ_FAIL_MAX) {
      printSensorError(F("MPU6050 read")); // 코드 240(0xF0)이면 센서가 꺼졌다 켜져 절전 상태였다
      while (!imuSim() && !imuRecover()) { printSensorError(F("MPU6050 read")); waitWithError(RETRY_MS); }
      readFails = 0;
      alert = false;
      sendFlags = 0;
      sendAccel = 1.0f;
      nextSample = micros();
      lastPrint = millis();
    }
    return;
  }
  readFails = 0;

  if (printAccel) {
    printAccel = false;
    Serial.print(F("# acc body ")); Serial.print(body.ax, 3); Serial.print(' '); Serial.print(body.ay, 3); Serial.print(' '); Serial.print(body.az, 3);
    Serial.print(F(" tray ")); Serial.print(tray.ax, 3); Serial.print(' '); Serial.print(tray.ay, 3); Serial.print(' '); Serial.println(tray.az, 3);
  }
  ImpactData impact = detectImpact(body);
  TargetAngle target = calculateTarget(body, impact);
  bool leveling = refPending && motorEnabled();
  if (leveling) updateReference(body, tray, target, now); // 기준을 잡는 동안 받침대를 수평에 맞춘다
  else if (!motorEnabled()) motorStop(); // 꺼져 있으면 명령각도 가운데(0)에 둔다
  else if (controlMode() == MODE_FIXED) motorHoldReference(); // 고정식: 기준 위치에 두고 보정하지 않는다
  else controlMotor(body, tray, target);

  bool lowG = impact.magnitude <= LOW_G_LIMIT;
  if (impact.detected || lowG) { alert = true; alertStart = now; }
  if (impact.detected) sendFlags |= FLAG_IMPACT;
  if (lowG) sendFlags |= FLAG_LOW_G;
  if (fabsf(impact.magnitude - 1.0f) >= fabsf(sendAccel - 1.0f)) sendAccel = impact.magnitude;
  if (alert && now - alertStart >= ALERT_MS) alert = false;
  if (alert) digitalWrite(LED, (now / 100) % 2);
  else if (fabsf(body.roll) >= TILT_LIMIT || fabsf(body.pitch) >= TILT_LIMIT)
    digitalWrite(LED, (now / 300) % 2);
  else digitalWrite(LED, LOW);
  if (leveling) digitalWrite(LED, HIGH); // 기준을 잡는 동안 켜 둔다. 꺼지면 기준이 잡힌 것이다
  tiltLedUpdate(body.roll, body.pitch); // 박스 기울기를 LED 4개의 색으로 보여 준다

  if (printDue(now)) {
    // 대시보드에는 1차와 같은 형식으로 본체 자세를 보낸다 (docs/rules.md 7절)
    // 가상 데이터는 실측과 구분할 수 없으므로 대시보드에 보내지 않는다.
    if (!imuSim()) {
      bleSend(sendFlags, body.roll, body.pitch, sendAccel);
      uint8_t state = (motorEnabled() ? STATE_SERVOS_ON : 0) | (refPending && motorEnabled() ? STATE_REFERENCE : 0)
                    | (motorFeedbackOn() ? STATE_FEEDBACK : 0) | (imuHasTray() ? STATE_TRAY : 0);
      bleSendState((uint8_t)controlMode(), state, tray.roll, tray.pitch,
                   servoRollDeg(), servoPitchDeg(), target.roll, target.pitch);
    }
    sendFlags = 0;
    sendAccel = impact.magnitude;
    Serial.print(now); Serial.print(',');
    Serial.print((int)controlMode()); Serial.print(',');
    Serial.print(body.roll, 2); Serial.print(','); Serial.print(body.pitch, 2); Serial.print(',');
    if (tray.valid) { Serial.print(tray.roll, 2); Serial.print(','); Serial.print(tray.pitch, 2); }
    else Serial.print(','); // 받침대 센서가 없으면 두 칸을 비운다
    Serial.print(',');
    Serial.print(body.linearAx, 3); Serial.print(','); Serial.print(body.linearAy, 3); Serial.print(',');
    Serial.print(impact.magnitude, 3); Serial.print(',');
    Serial.print(target.roll, 2); Serial.print(','); Serial.print(target.pitch, 2); Serial.print(',');
    Serial.print(servoRollDeg(), 2); Serial.print(','); Serial.print(servoPitchDeg(), 2); Serial.print(',');
    Serial.print(impact.level); Serial.print(',');
    Serial.print(imuSim() ? 1 : 0); Serial.print(',');
    // 받침대 면을 따라 내용물을 미는 가속도 (중력 성분 포함, 받침대 축). 받침대 센서가 없으면 비운다
    if (tray.valid) { Serial.print(tray.ax, 3); Serial.print(','); Serial.println(tray.ay, 3); }
    else Serial.println(',');
  }
  if (now - rateStart >= RATE_MS) printRate(now);

  unsigned long work = micros() - nowUs;
  if (work > workMaxUs) workMaxUs = work;
}
