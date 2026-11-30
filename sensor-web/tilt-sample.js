// 기울기 그래프의 화면 예시 데이터. 실측값이 아니다.
// 실제 데이터로 바꿀 때 같은 형식을 넘긴다: t는 초, roll·pitch는 deg, 측정값이 없으면 null.
window.TILT_SAMPLE = (() => {
  "use strict";

  const durationSec = 38 * 60 + 24;
  const events = [
    { t: 8 * 60 + 12, label: "급정거", type: "brake" },
    { t: 19 * 60 + 40, label: "급커브", type: "curve" },
    { t: 31 * 60 + 8, label: "충돌", type: "collision" },
  ];

  // 중심 시각(초), 폭(초), 크기(deg)
  const rollBumps = [[1120, 28, 9], [1180, 22, -18.5], [1250, 30, 11], [1868, 9, 8], [640, 40, -4]];
  const pitchBumps = [[492, 16, 12.5], [512, 14, -4], [1868, 8, -19.5], [1890, 14, 6], [1500, 60, 4]];

  const sum = (bumps, t) =>
    bumps.reduce((total, [center, width, size]) => total + size * Math.exp(-(((t - center) / width) ** 2)), 0);
  const round = (value) => Math.round(value * 10) / 10;

  const times = [];
  for (let t = 0; t < durationSec; t += 8) times.push(t);
  times.push(...events.map((event) => event.t), durationSec);

  const samples = [...new Set(times)]
    .sort((a, b) => a - b)
    .map((t) => ({
      t,
      roll: round(1.1 * Math.sin(t / 23) + 0.8 * Math.sin(t / 7.3 + 1) + sum(rollBumps, t)),
      pitch: round(0.9 * Math.sin(t / 31 + 2) + 0.7 * Math.sin(t / 9.1) + sum(pitchBumps, t)),
    }));

  return { durationSec, events, samples };
})();
