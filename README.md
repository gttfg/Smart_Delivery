# 📦 Smart Delivery Box

> **배달 중 기울기와 충격을 감지하고, 내용물의 쏠림을 줄이면서 운행 기록을 확인하는 것을 목표로 하는 스마트 배달 박스**

Smart Delivery Box는 배달 중 급정거·급커브·충격으로 음식물이 쏠리거나 쏟아지는 문제에서 시작한 프로젝트입니다.

관성 센서로 박스의 움직임을 측정하고, 2축 짐벌로 받침대의 자세를 제어하며, 웹 대시보드에서 운행 중 발생한 이벤트를 확인하는 흐름을 목표로 합니다. 현재는 웹 대시보드 화면 시안과 1차 센서 프로토타입용 코드 초안을 작성한 단계입니다.

<p align="left">
  <img src="./images/dashboard/main.png" width="85%" alt="Smart Delivery Box 운행 대시보드 화면">
  <br>
  <sub>운행 대시보드 화면 시안 · 실제 센서와 연결되기 전 화면</sub>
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

- Arduino Uno
- MPU-6050 관성 센서 1개
- 상태 표시 LED
- USB 시리얼 모니터

`MPU-6050` → `Arduino Uno` → `LED 경고 / 시리얼 로그`

배선, 알고리즘, Arduino 코드는 [1차 프로토타입 개발 가이드](./docs/Smart_Delivery_Box_Phase1.md)에서 확인할 수 있습니다.

> 📷 장비 제작과 사진 촬영을 진행하고 있습니다. 실물 사진은 촬영 후 추가할 예정입니다.

<!-- 촬영 후 images/hardware/에 아래 이름으로 사진을 넣고 이 주석을 해제하세요.
<p align="left">
  <img src="./images/hardware/current-prototype.jpg" width="75%" alt="Smart Delivery Box 1차 프로토타입">
  <br>
  <sub>Arduino Uno와 MPU-6050으로 제작한 1차 프로토타입</sub>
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
- 충돌·급정거·급커브 운행 타임라인
- 안전 점수와 주의 운전 구간 안내
- 데스크톱·모바일 반응형 레이아웃

### 센서 프로토타입 · 코드 초안

- 상보 필터 기반 Roll/Pitch 계산
- 합성 가속도 기반 충격 및 저중력 후보 감지
- 기울기와 충격 상태에 따른 LED 점멸
- 겉보기 수직 방향 기준 목표 보정각 계산
- 10Hz CSV 형식 시리얼 출력

| 상태 | 초기 기준 | LED |
| --- | --- | --- |
| 정지 | 합성 가속도 약 1g | 꺼짐 |
| 기울기 경고 | Roll 또는 Pitch 절댓값 15° 이상 | 느린 점멸 |
| 충격 후보 | 합성 가속도 2.5g 이상 | 빠른 점멸 1초 유지 |
| 저중력 후보 | 합성 가속도 0.3g 이하 | 빠른 점멸 1초 유지 |

기준값은 실험용 초기값이며 실제 충돌 판정 기준이 아닙니다.

---

## 🖥 Web Dashboard

HTML과 CSS로 제작한 화면 시안입니다. 버튼 동작과 센서 연동은 아직 구현하지 않았으며, 타임라인의 운행 시간·이벤트·안전 점수는 **화면 예시 데이터**입니다.

<p align="left">
  <img src="./images/dashboard/timeline.png" width="75%" alt="충돌, 급정거, 급커브를 표시하는 운행 타임라인">
  <br>
  <sub>운행 타임라인 · 예시 데이터</sub>
</p>

<p align="left">
  <img src="./images/dashboard/mobile.png" width="36%" alt="Smart Delivery Box 모바일 화면">
  <br>
  <sub>모바일 화면 시안</sub>
</p>

### 실행

1. 저장소를 내려받습니다.
2. `python -m http.server 8000 --bind 127.0.0.1 --directory sensor-web`
3. 브라우저에서 `http://127.0.0.1:8000`을 엽니다.

`sensor-web/index.html`을 브라우저에서 직접 열어도 됩니다.

---

## 🧩 System Design

최종 시스템은 본체와 받침대에 각각 MPU-6050을 부착하고, MG996R 서보모터 2개로 Pitch/Roll 2축을 제어하는 구조로 설계하고 있습니다.

```mermaid
flowchart TD
    A[MPU-6050 본체 / 받침대] --> B[센서 처리]
    B --> C[충격 감지]
    B --> D[목표 자세 계산]
    C --> D
    B --> E[모터 제어]
    D --> E
    E --> F[MG996R Pitch / Roll]
    F --> A
    C --> G[LED / 시리얼 로그]
```

| 모듈 | 역할 | 상태 |
| --- | --- | --- |
| IMU Sensor | 센서 보정, 자세 계산 | 센서 1개 기준 코드 초안 |
| Impact Detection | 충격 후보와 강도 판단 | 합성 가속도 기준 코드 초안 |
| Impact Response | 수평 유지와 관성 보상 목표각 결정 | 목표각 계산·출력 코드 초안 |
| Motor Control | 서보 구동, 각도와 속도 제한 | 설계 단계 |

---

## 🔄 Challenges & Iteration

### Gravity and Linear Acceleration

가속도 센서만으로는 기울기와 이동 가속도를 완전히 분리할 수 없습니다. 합성 가속도가 1g에서 크게 벗어나면 가속도 보정을 중단하고 자이로 적분만 사용하도록 코드 초안을 작성했습니다.

### Short Impact Detection

센서 읽기 목표는 100Hz이고 시리얼 출력은 10Hz이므로 짧은 충격의 피크를 놓칠 수 있습니다. 정량 실험에서는 이벤트 피크를 별도로 저장하거나 출력할 필요가 있습니다.

### Dashboard and Board Configuration

대시보드 시안은 ESP32-WROOM과 Wi-Fi 연결을 가정하지만, 현재 센서 프로토타입은 Arduino Uno와 USB 시리얼을 기준으로 합니다. 두 구성을 연결할 통신 구조는 후속 개발 범위입니다.

---

## 🚀 Development Plan

- MG996R 2개와 별도 전원 구성, 축 방향과 기계적 한계 확인
- 두 번째 MPU-6050을 이용한 받침대 자세 피드백과 기본 수평 제어
- 겉보기 수직 정렬 기반 관성 보상과 제어 속도 제한
- 저크 기반 단기 예측 검토
- 고정식·수평 유지·관성 보상 모드 비교 실험
- 센서 데이터와 웹 대시보드 연동

---

## 🧪 Validation Status

### 현재까지 작성한 내용

- 데스크톱·모바일 웹 대시보드 화면 시안
- 1차 센서 프로토타입 배선과 실험 절차
- Arduino 센서 처리·충격 감지·목표각 출력 코드 초안
- 4개 모듈 기반 전체 시스템 구조 설계

### 추가 개발과 검증이 필요한 내용

- 실제 장비에서의 센서 값과 LED 동작
- 기울기 정확도와 충격 감지 임계값
- 대시보드 버튼 동작과 실시간 센서 연동
- 서보모터 구동과 2축 짐벌 제어
- 액체 쏠림, 넘친 양, 응답 시간 비교
- 전원 안정성과 통신 오류 대응

이 시스템은 충돌의 사전 예측이나 수직 충격 흡수를 보장하지 않습니다.

---

## 📂 Repository Structure

```text
Smart_Delivery/
├── docs/
│   └── Smart_Delivery_Box_Phase1.md   # 1차 프로토타입 가이드와 Arduino 코드
├── images/
│   ├── dashboard/                     # 대시보드 화면
│   └── hardware/                      # 장비 사진 추가 예정
├── sensor-web/
│   ├── index.html                     # 대시보드 화면
│   └── styles.css                     # 대시보드 스타일
└── README.md
```

---

## 🛠 Tech Stack

**Web**  
`HTML` `CSS`

**Embedded & Hardware**  
`Arduino Uno` `Arduino C++` `MPU-6050` `LED`

**Planned**  
`MG996R` `2-Axis Gimbal` `ESP32-WROOM` `Wi-Fi`

---

이 문서는 구현한 내용과 향후 계획을 구분해 기록하며, 장비 제작 진행에 따라 갱신합니다.
