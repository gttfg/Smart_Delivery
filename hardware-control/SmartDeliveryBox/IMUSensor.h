// 센서 처리: MPU-6050 두 개의 초기화, 보정, 자세와 이동 가속도 계산
#pragma once
#include "Common.h"

const uint8_t ADDR_BODY = 0x68; // 본체 A (외부 프레임)
const uint8_t ADDR_TRAY = 0x69; // 받침대 B (짐벌 위)

bool imuBegin();      // I2C 버스를 풀고 센서를 설정한다. 본체가 응답해야 true, 받침대는 있으면 쓴다
bool imuHasTray();    // 부팅 때 받침대 센서가 응답했는지
bool imuCalibrate();  // 센서를 멈춘 채 자이로 영점을 잡는다. 움직이면 false, 이전 영점 유지
bool imuCalibrationMoved(); // 마지막 영점 실패가 움직임 때문인지
bool imuRecover();    // 버스를 다시 풀고 설정한다. 영점은 유지하고 자세는 새로 잡는다
uint8_t imuLastError(); // 마지막 I2C 오류 코드
// 가상 데이터 모드: 센서 없이 개발할 때 본체 값을 만들어 낸다. 받침대 센서는 없는 것으로 본다.
void imuSetSim(bool on);
bool imuSim();
SensorData readSensor(uint8_t address); // 없는 센서는 valid = false
