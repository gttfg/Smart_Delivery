# 시스템 구조

> 종류: 현재 정답. 데이터 형식과 기준값은 [rules.md](./rules.md)에만 적는다.

## 현재

`MPU-6050 1개` → `ESP32-WROOM-32` → `LED / 시리얼 CSV`

대시보드는 운행 시간을 브라우저 `localStorage`에 기록한다. BLE 시험 스케치에 연결해 수신 여부를 확인할 수 있지만 센서 값은 받지 않는다.

| 영역 | 위치 | 상태 |
| --- | --- | --- |
| 1차 센서 스케치 | `hardware-control/Phase1Sensor/` | 코드 초안, 컴파일·실측 미확인 |
| BLE 통신 확인 | `hardware-control/BleTest/` | 실제 보드와 PC Chrome에서 양방향 통신 확인 (2026-12-01). 거리·장시간 안정성 미확인 |
| 대시보드 | `sensor-web/` | 운행 시작·종료와 시간 기록, BLE 연결·끊김·재연결 구현(모의 시험, 실제 보드 미확인). 센서 연동 없음 |

## 목표

장치와 대시보드는 BLE로 연결하고 USB 시리얼 CSV를 함께 유지한다 (D-05). 대시보드는 시험 스케치의 UUID를 임시로 사용하며 센서 값 연동은 아직 구현하지 않았다.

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
    B -->|BLE| H[PC 웹 대시보드]
    C -->|BLE| H
```

| 모듈 | 역할 | 예정 파일 |
| --- | --- | --- |
| 센서 처리 | 보정, 자세 계산 | `IMUSensor.h/.cpp` |
| 충격 감지 | 충격 후보와 강도 판단 | `ImpactDetection.h/.cpp` |
| 충격 대응 | 수평 유지와 관성 보상 목표각 | `ImpactResponse.h/.cpp` |
| 모터 제어 | 서보 구동, 각도·속도 제한 | `MotorControl.h/.cpp` |
| 공통 | 인터페이스, 통합 실행 | `Common.h`, `SmartDeliveryBox.ino` |

## 알려진 한계

- 가속도 센서만으로 기울기와 이동 가속도를 완전히 분리할 수 없다.
- 짧은 충격은 샘플링 사이에 놓칠 수 있고 시리얼 출력에는 피크가 빠질 수 있다.
- BLE 전송 형식과 센서 데이터 저장 형식은 미확인이다 (Q-08).
- 대시보드와 운행 기록이 별도 페이지라 화면을 이동하면 BLE 연결이 끊긴다.
- Web Bluetooth는 지원 브라우저(PC Chrome, Edge 등)와 HTTPS 또는 `127.0.0.1` 주소가 필요하다.
