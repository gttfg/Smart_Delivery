#include "TiltLed.h"
#include <Adafruit_NeoPixel.h>

// LED 한 줄. 박스 앞에서 볼 때 왼쪽부터 0(왼쪽 바깥), 1(왼쪽 안), 2(오른쪽 안), 3(오른쪽 바깥) 순서로 잇는다.
static const int TILT_LED_PIN = 17; // D17
static const int TILT_LED_COUNT = 4;
static const uint8_t TILT_LED_BRIGHTNESS = 40;   // 0~255. 전류와 눈부심을 줄인다
static const float TILT_LED_ON_DEG = 5.0f;       // 이 기울기부터 바깥 LED를 켠다
static const float TILT_LED_FULL_DEG = 15.0f;    // 이 기울기부터 안쪽 LED까지 켠다
static const float TILT_LED_HYST_DEG = 1.0f;     // 경계에서 깜빡이지 않게 끌 때는 이만큼 낮춘다

static Adafruit_NeoPixel strip(TILT_LED_COUNT, TILT_LED_PIN, NEO_GRB + NEO_KHZ800);
static bool rollOn = false, pitchOn = false, full = false;
static uint32_t shown[TILT_LED_COUNT];
static bool started = false;

// 켜져 있으면 낮춘 기준, 꺼져 있으면 원래 기준으로 판단한다.
static bool over(float value, float limit, bool wasOn) {
  return fabsf(value) >= (wasOn ? limit - TILT_LED_HYST_DEG : limit);
}

static void show(const uint32_t colors[TILT_LED_COUNT]) {
  bool changed = false;
  for (int i = 0; i < TILT_LED_COUNT; i++) {
    if (colors[i] != shown[i]) { shown[i] = colors[i]; strip.setPixelColor(i, colors[i]); changed = true; }
  }
  if (changed) strip.show();
}

bool tiltLedBegin() {
  strip.begin();
  strip.setBrightness(TILT_LED_BRIGHTNESS);
  strip.clear();
  strip.show();
  for (int i = 0; i < TILT_LED_COUNT; i++) shown[i] = 0;
  started = true;
  return true;
}

void tiltLedOff() {
  if (!started) return;
  static const uint32_t off[TILT_LED_COUNT] = {0, 0, 0, 0};
  rollOn = pitchOn = full = false;
  show(off);
}

void tiltLedUpdate(float roll, float pitch) {
  if (!started) return;
  rollOn = over(roll, TILT_LED_ON_DEG, rollOn);
  pitchOn = over(pitch, TILT_LED_ON_DEG, pitchOn);
  float tilt = max(fabsf(roll), fabsf(pitch));
  full = (rollOn || pitchOn) && tilt >= (full ? TILT_LED_FULL_DEG - TILT_LED_HYST_DEG : TILT_LED_FULL_DEG);

  uint32_t colors[TILT_LED_COUNT] = {0, 0, 0, 0};
  if (rollOn || pitchOn) {
    // 앞뒤만 빨강, 좌우만 노랑, 둘 다 보라
    uint32_t c = (rollOn && pitchOn) ? strip.Color(160, 0, 255)
               : pitchOn            ? strip.Color(255, 0, 0)
                                    : strip.Color(255, 150, 0);
    // 좌우로 기울면 내려간 쪽만 켠다. 앞뒤로만 기울면 양쪽을 켠다 (Roll +: 오른쪽이 내려감)
    bool left = !rollOn || roll < 0;
    bool right = !rollOn || roll > 0;
    if (left)  { colors[0] = c; if (full) colors[1] = c; }
    if (right) { colors[3] = c; if (full) colors[2] = c; }
  }
  show(colors);
}
