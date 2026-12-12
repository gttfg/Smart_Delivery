// 박스 기울기를 WS2812 LED 4개로 보여 준다. docs/rules.md 6절, 9절.
#pragma once
#include <Arduino.h>

bool tiltLedBegin();
// 본체 지면 기준 자세 (deg). 바뀐 때만 LED에 쓴다.
void tiltLedUpdate(float roll, float pitch);
void tiltLedOff();
