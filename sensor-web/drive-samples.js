// 운행 기록의 화면 예시 데이터. 실측값이 아니다.
// 실제 데이터로 바꿀 때 같은 형식을 쓴다.
//   start: 출발 시각(ms), durationSec: 운행 시간(초), score: 안전 점수
//   events: { t: 초, type: collision | brake | curve }
//   caution: { from: 초, to: 초, title, text } 또는 null
//   samples: { t: 초, roll: deg, pitch: deg }, 측정값이 없으면 null
window.DRIVE_SAMPLES = (() => {
  "use strict";

  const at = (day, hour, minute) => new Date(2026, 10, day, hour, minute).getTime();
  const sec = (minutes, seconds = 0) => minutes * 60 + seconds;
  const sum = (bumps, t) =>
    bumps.reduce((total, [center, width, size]) => total + size * Math.exp(-(((t - center) / width) ** 2)), 0);
  const round = (value) => Math.round(value * 10) / 10;

  // bumps: [중심 시각(초), 폭(초), 크기(deg)]. phase는 운행마다 잔떨림 모양을 다르게 한다.
  function makeSamples(durationSec, events, rollBumps, pitchBumps, phase) {
    const times = [];
    for (let t = 0; t < durationSec; t += 8) times.push(t);
    times.push(...events.map((event) => event.t), durationSec);
    return [...new Set(times)]
      .sort((a, b) => a - b)
      .map((t) => ({
        t,
        roll: round(1.1 * Math.sin(t / 23 + phase) + 0.8 * Math.sin(t / 7.3 + 1 + phase) + sum(rollBumps, t)),
        pitch: round(0.9 * Math.sin(t / 31 + 2 + phase) + 0.7 * Math.sin(t / 9.1 + phase) + sum(pitchBumps, t)),
      }));
  }

  function drive({ start, durationSec, score, events, caution = null, roll = [], pitch = [], phase = 0 }) {
    return {
      id: `sample-${start}`,
      sample: true,
      start,
      durationSec,
      score,
      events,
      caution,
      samples: makeSamples(durationSec, events, roll, pitch, phase),
    };
  }

  return [
    drive({
      start: at(24, 14, 32),
      durationSec: sec(38, 24),
      score: 78,
      events: [
        { t: sec(8, 12), type: "brake" },
        { t: sec(19, 40), type: "curve" },
        { t: sec(31, 8), type: "collision" },
      ],
      caution: {
        from: sec(18),
        to: sec(22),
        title: "18분~22분 구간에서 미리 감속하세요.",
        text: "좌우 기울기 변화가 큰 커브 구간입니다. 진입 전에 속도를 줄이면 배송물 흔들림을 줄일 수 있어요.",
      },
      roll: [[1120, 28, 9], [1180, 22, -18.5], [1250, 30, 11], [1868, 9, 8], [640, 40, -4]],
      pitch: [[492, 16, 12.5], [512, 14, -4], [1868, 8, -19.5], [1890, 14, 6], [1500, 60, 4]],
    }),
    drive({
      start: at(23, 18, 5),
      durationSec: sec(25, 10),
      score: 91,
      events: [{ t: sec(14, 30), type: "brake" }],
      roll: [[420, 45, 5], [1180, 50, -4]],
      pitch: [[870, 15, 13.5], [890, 14, -5]],
      phase: 1.7,
    }),
    drive({
      start: at(21, 12, 40),
      durationSec: sec(42, 3),
      score: 84,
      events: [
        { t: sec(6, 20), type: "brake" },
        { t: sec(22, 15), type: "curve" },
        { t: sec(35, 50), type: "brake" },
      ],
      caution: {
        from: sec(21),
        to: sec(24),
        title: "21분~24분 구간에서 미리 감속하세요.",
        text: "좌우 기울기가 크게 바뀐 커브 구간입니다. 진입 전에 속도를 줄이면 배송물 흔들림을 줄일 수 있어요.",
      },
      roll: [[1335, 24, 17], [1400, 30, -8], [1900, 60, 4]],
      pitch: [[380, 15, 11], [400, 12, -4], [2150, 16, 13], [2172, 14, -5]],
      phase: 3.1,
    }),
    drive({
      start: at(20, 17, 18),
      durationSec: sec(19, 47),
      score: 100,
      events: [],
      roll: [[500, 60, 3]],
      pitch: [[800, 70, -3]],
      phase: 4.6,
    }),
  ];
})();
