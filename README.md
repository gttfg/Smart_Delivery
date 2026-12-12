# 📦 Smart Delivery Box

> **배달 중 기울기와 충격을 감지하고, 내용물의 쏠림을 줄이면서 운행 기록을 확인하는 것을 목표로 하는 스마트 배달 박스**

Smart Delivery Box는 배달 중 급정거·급커브·충격으로 음식물이 쏠리거나 쏟아지는 문제에서 시작한 프로젝트입니다.

관성 센서로 박스의 움직임을 측정하고, 2축 짐벌로 받침대의 자세를 제어하며, 웹 대시보드에서 운행 중 발생한 이벤트를 확인하는 흐름을 목표로 합니다. 현재는 웹 대시보드 화면 시안과 1차 센서 프로토타입용 코드 초안을 작성한 단계입니다.

<p align="left">
  <img src="./images/dashboard/main.png" width="85%" alt="Smart Delivery Box 운행 대시보드 화면">
  <br>
  <sub>운행 대시보드 · 실제 센서와 연결되기 전 화면</sub>
</p>

---

## 🔍 Project Overview

`운전 시작`
→ `기울기와 충격 측정`
→ `받침대 자세 보정`
→ `운전 종료`
→ `운행 타임라인에서 이벤트 확인`

위 흐름은 최종 목표이며, 각 단계의 구현 범위는 [Validation Status](#-validation-status)에 구분해 두었습니다.

---

## 🛠 Current Prototype

1차 프로토타입은 모터 없이 기울기와 충격을 측정하고 상태를 표시하는 구성입니다.

- ESP32-WROOM-32 개발보드
- MPU-6050 관성 센서 1개
- 상태 표시 LED
- USB 시리얼 모니터

`MPU-6050` → `ESP32-WROOM-32` → `LED 경고 / 시리얼 로그`

코드는 [Phase1Sensor.ino](./hardware-control/Phase1Sensor/Phase1Sensor.ino), 배선과 실험 절차는 [1차 프로토타입 가이드](./docs/research/phase1-prototype.md)에서 확인할 수 있습니다. 가이드의 배선은 Arduino Uno 기준이므로, 현재 배선은 [rules.md](./docs/rules.md) 6절을 따릅니다.

> 📷 장비 제작과 사진 촬영을 진행하고 있습니다. 실물 사진은 촬영 후 추가할 예정입니다.

<!-- 촬영 후 images/hardware/에 아래 이름으로 사진을 넣고 이 주석을 해제하세요.
<p align="left">
  <img src="./images/hardware/current-prototype.jpg" width="75%" alt="Smart Delivery Box 1차 프로토타입">
  <br>
  <sub>ESP32-WROOM-32와 MPU-6050으로 제작한 1차 프로토타입</sub>
</p>

<p align="left">
  <img src="./images/hardware/demo.jpg" width="75%" alt="Smart Delivery Box 시연">
  <br>
  <sub>Smart Delivery Box 시연</sub>
</p>
-->

---

## 📱 Key Features

### 웹 대시보드 · 화면 구성

- 장치 연결, 배터리, 오늘의 운행 요약
- 운행 시간과 운전 시작·종료 버튼
- 기울기와 충격 강도 표시 영역
- 운행 기록 화면의 충돌·급정거·급커브 타임라인, 이전 운행 목록, 기울기 그래프
- 안전 점수와 주의 운전 구간 안내
- 데스크톱·모바일 반응형 레이아웃

### 센서 프로토타입 · 코드 초안

- 상보 필터 기반 Roll/Pitch 계산
- 합성 가속도 기반 충격 및 저중력 후보 감지
- 기울기와 충격 상태에 따른 LED 점멸
- 겉보기 수직 방향 기준 목표 보정각 계산
- 10Hz CSV 형식 시리얼 출력

기준값과 시리얼 데이터 형식은 [rules.md](./docs/rules.md)에 정리했습니다. 실험용 초기값이며 실제 충돌 판정 기준이 아닙니다.

---

## 🖥 Web Dashboard

운전 시작·끝 버튼, 운행 타이머, 오늘 날짜, 운행 건수, 이전 운행 목록은 동작하며 기록은 사용 중인 브라우저에 저장됩니다. 목록에서 고른 운행의 타임라인과 기울기 그래프를 볼 수 있고, 저장된 운행은 확인을 거쳐 삭제할 수 있습니다. 능동 제어 스케치를 올린 보드에 연결하면 능동 제어 카드에서 모드를 바꾸고 서보를 끌 수 있습니다. 대시보드의 실시간 상태는 BLE로 받은 값을 표시하고, 운행 중 받은 값은 브라우저에 저장해 운행 기록의 타임라인과 그래프로 보여 줍니다. 급정거·급커브 판정과 안전 점수는 아직 없으며, 아래 캡처의 운행 기록은 **화면 예시 데이터**입니다.

<p align="left">
  <img src="./images/dashboard/timeline.png" width="75%" alt="충돌, 급정거, 급커브를 표시하는 운행 타임라인">
  <br>
  <sub>운행 타임라인 · 예시 데이터</sub>
</p>

<p align="left">
  <img src="./images/dashboard/tilt.png" width="75%" alt="시간에 따른 Roll과 Pitch 기울기, 15도 경고선, 이벤트를 표시하는 그래프">
  <br>
  <sub>기울기 그래프 · 예시 데이터</sub>
</p>

<p align="left">
  <img src="./images/dashboard/mobile.png" width="36%" alt="Smart Delivery Box 모바일 화면">
  <br>
  <sub>모바일 화면</sub>
</p>

실제 보드에 연결해 대시보드를 쓰는 화면 녹화: [demo.mp4](./images/dashboard/demo.mp4)

### 실행

1. 저장소를 내려받습니다.
2. `python tools/serve.py`
3. 브라우저에서 `http://127.0.0.1:8000`을 엽니다.

`sensor-web/index.html`을 브라우저에서 직접 열어도 됩니다.

### 모드 비교 실험 기록

능동 제어 스케치를 올린 보드를 USB로 연결하고, 시험 하나마다 기록한 뒤 한 번에 분석합니다. 기록에는 `pyserial`이 필요합니다 (`python -m pip install pyserial`).

```bash
# 같은 동작을 모드별로 기록한다 (0 고정식, 1 수평 유지, 2 관성 보상).
# 박스를 들고 가만히 있으면 받침대 수평을 맞춘 뒤 '지금 시작'과 소리가 나고 15초 기록한다
python -u tools/record_run.py --port COM5 --mode 0 --motion push-side --trial 1
python -u tools/record_run.py --port COM5 --mode 1 --motion push-side --trial 1

# experiments/runs/의 기록으로 결과표(results.md)와 그래프(svg)를 만든다
python tools/analyze_runs.py
```

결과는 `experiments/report/`에 생깁니다. 지표는 박스·받침대 최대 기울기, 받침대 평균 기울기, 감쇠율(받침대 최대 ÷ 박스 최대), 복귀 시간, 받침대 면 가속도(RMS와 최대)입니다.

### 실험 결과 (2026-12-13, 실측)

| 동작 | 모드 | 횟수 | 받침대 최대 기울기 | 면 가속도 RMS | 면 가속도 최대 |
| --- | --- | --- | --- | --- | --- |
| 좌우 기울이기 | 고정식 | 2 | 38.3° | - | - |
| 좌우 기울이기 | 수평 유지 | 1 | 7.0° | - | - |
| 좌우 밀기 | 고정식 | 3 | 7.4° | 0.219 g | 0.654 g |
| 좌우 밀기 | 수평 유지 | 3 | 7.2° | 0.189 g | 0.590 g |
| 좌우 밀기 | 관성 보상 | 3 | 10.3° | 0.189 g | 0.640 g |

박스를 크게 기울이면 수평 유지가 받침대 기울기를 크게 줄입니다. 좌우로 밀 때는 두 능동 모드의 면 가속도 RMS가 고정식보다 약 14% 작지만, 회차마다 차이가 커서 확실한 차이라고 보기는 어렵습니다. 관성 보상은 지금 설정으로 수평 유지보다 나은 점이 보이지 않았습니다. 횟수와 조건의 한계는 [plan.md](./docs/plan.md)의 실험 결과에 있습니다. 관성 보상 시험 영상은 [inertial-test-1.mp4](./images/experiments/inertial-test-1.mp4), [inertial-test-2.mp4](./images/experiments/inertial-test-2.mp4)입니다. 전체 표와 그래프는 [results.md](./experiments/report/results.md)에 있습니다.

---

## 🧩 System Design

`센서 처리` → `충격 감지` → `목표 자세 계산` → `모터 제어`

본체와 받침대의 MPU-6050 2개, MG996R 서보모터 2개를 사용하는 2축 짐벌을 목표로 합니다. 모듈 구성과 데이터 흐름은 [architecture.md](./docs/architecture.md)에서 확인할 수 있습니다.

---

## 🔄 Challenges & Iteration

### Gravity and Linear Acceleration

가속도 센서만으로는 기울기와 이동 가속도를 완전히 분리할 수 없습니다. 합성 가속도가 1g에서 크게 벗어나면 가속도 보정을 중단하고 자이로 적분만 사용하도록 코드 초안을 작성했습니다.

### Short Impact Detection

센서 읽기 목표는 100Hz이고 시리얼 출력은 10Hz이므로 짧은 충격의 피크를 놓칠 수 있습니다. 정량 실험에서는 이벤트 피크를 별도로 저장하거나 출력할 필요가 있습니다.

### Dashboard and Board Configuration

센서 프로토타입은 Arduino Uno를 기준으로 시작했지만 ESP32-WROOM-32로 바꾸었습니다. 대시보드는 PC 웹에서 BLE로 연결하고 USB 시리얼은 실험 기록용으로 유지하기로 했습니다. 대시보드는 BLE로 센서 값을 받아 표시합니다.

---

## 🚀 Development Plan

센서 프로토타입, 모터 구성, 수평 제어, 관성 보상, 비교 실험 순서로 진행할 계획입니다. 단계별 완료 기준과 선행 관계는 [plan.md](./docs/plan.md)에서 확인할 수 있습니다.

---

## 🧪 Validation Status

### 현재까지 작성한 내용

- 데스크톱·모바일 웹 대시보드 화면 시안과 운행 시간 기록
- 1차 센서 프로토타입 배선과 실험 절차
- Arduino 센서 처리·충격 감지·목표각 출력 코드 초안
- 4개 모듈 기반 전체 시스템 구조 설계
- ESP32와 PC 사이 BLE 양방향 통신 확인용 [시험 코드](./hardware-control/BleTest/BleTest.ino) (센서 연동 아님)
- ESP32에서 PC로 센서 값 BLE 전송과 대시보드 실시간 표시(실제 보드로 확인)
- 두 센서와 서보 2개로 수평 유지·관성 보상을 하는 [능동 제어 스케치](./hardware-control/SmartDeliveryBox/SmartDeliveryBox.ino). 시제품에서 서보 가운데·방향, 센서 장착 각도와 영점을 맞췄고, 손으로 들고 수평 유지 모드를 시험했다 (2026-12-12). 시리얼 명령과 기준값은 [rules.md](./docs/rules.md) 9절에 있다. 각도 한계에 걸리는 경우, 센서 순간 오류 같은 남은 문제가 있다
- 대시보드의 능동 제어 카드: 모드 바꾸기(고정식·수평 유지·관성 보상), 서보 끄기, 기준 다시 잡기와 받침대 기울기·서보 각도·목표각 표시. BLE 형식은 [rules.md](./docs/rules.md) 7절. 실제 보드에 연결해 모드 바꾸기, 기준 잡기, 관성 보상, 서보 끄기가 동작함을 확인했다 (2026-12-12)
- 고정식·수평 유지·관성 보상 비교 실험 기록과 결과표 (위 실험 결과, 2026-12-13)
- 박스 기울기 표시 LED: WS2812 4개를 한 줄로 달아, 기운 쪽 바깥부터 켠다. 앞뒤는 빨강, 좌우는 노랑, 둘 다는 보라이다. 배선과 기준은 [rules.md](./docs/rules.md) 6절과 9절. 실제 보드에서 동작을 확인했다 (2026-12-13)

### 추가 개발과 검증이 필요한 내용

- 실제 장비에서의 기울기·충격 시험과 LED 동작
- 기울기 정확도와 충격 감지 임계값
- BLE 연결 거리와 장시간 안정성, 장시간 운행의 센서 값 저장, 급정거·급커브 판정
- 관성 보상의 반응 속도와 바깥 프레임 처짐
- 액체 쏠림, 넘친 양, 응답 시간 비교
- 전원 안정성과 통신 오류 대응

이 시스템은 충돌의 사전 예측이나 수직 충격 흡수를 보장하지 않습니다.

---

## 📂 Documents

| 알고 싶은 것 | 문서 |
| --- | --- |
| 무엇을 누구를 위해 만드는지 | [product.md](./docs/product.md) |
| 데이터 형식과 공통 규칙 | [rules.md](./docs/rules.md) |
| 시스템 구조 | [architecture.md](./docs/architecture.md) |
| 단계와 업무 분담 | [plan.md](./docs/plan.md) |
| 결정한 이유 | [decisions.md](./docs/decisions.md) |
| 1차 프로토타입 배선과 실험 | [phase1-prototype.md](./docs/research/phase1-prototype.md) |
| AI 작업 규칙 | [AGENTS.md](./AGENTS.md) |

- `docs/screens.md` 없음: 현재 화면이 두 개이며 구성은 product.md 5절에 있음
- `docs/meetings/` 없음: 저장소에 옮길 회의 기록이 아직 없음

### 저장소 검사

`python tools/check_repo.py`

필수 파일과 문서 링크, 기준값·CSV 형식·시리얼 속도의 문서와 코드 일치를 확인합니다. 펌웨어 컴파일과 실제 장치 동작은 확인하지 않습니다.

---

## 🛠 Tech Stack

**Web**  
`HTML` `CSS` `JavaScript`

**Embedded & Hardware**  
`ESP32-WROOM-32` `Arduino C++` `MPU-6050` `LED`

**Planned**  
`MG996R` `2-Axis Gimbal` `BLE`

---

이 문서는 구현한 내용과 향후 계획을 구분해 기록하며, 장비 제작 진행에 따라 갱신합니다.
