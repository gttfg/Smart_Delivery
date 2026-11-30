// 운행 기록 페이지의 이전 운행 목록. 저장된 운행(app.js)과 화면 예시를 구분해 보여 준다.
(() => {
  "use strict";

  const at = (day, hour, minute) => new Date(2026, 10, day, hour, minute).getTime();
  const sample = (start, minutes, seconds, events, score, current = false) => ({
    start,
    end: start + (minutes * 60 + seconds) * 1000,
    events,
    score,
    current,
    sample: true,
  });

  // 화면 예시 데이터. 실측값이 아니다. 첫 항목은 화면에 표시 중인 운행과 같다.
  const SAMPLES = [
    sample(at(24, 14, 32), 38, 24, "충돌 1 · 급정거 1 · 급커브 1", 78, true),
    sample(at(23, 18, 5), 25, 10, "급정거 1", 91),
    sample(at(21, 12, 40), 42, 3, "급정거 2 · 급커브 1", 84),
    sample(at(20, 17, 18), 19, 47, "없음", 100),
  ];

  const toggle = document.getElementById("drive-list-toggle");
  const panel = document.getElementById("drive-list");
  const body = document.getElementById("drive-list-body");
  const count = document.getElementById("drive-list-count");
  if (!toggle || !panel || !body || !count) return;

  function cell(row, text, className) {
    const td = document.createElement("td");
    if (className) td.className = className;
    td.textContent = text;
    row.append(td);
    return td;
  }

  function tag(parent, text, className) {
    const el = document.createElement("span");
    el.className = `drive-tag ${className}`;
    el.textContent = text;
    parent.append(el);
  }

  function formatStart(ms) {
    const d = new Date(ms);
    const year = d.getFullYear() === new Date().getFullYear() ? "" : `${d.getFullYear()}년 `;
    const time = [d.getHours(), d.getMinutes()].map((n) => String(n).padStart(2, "0")).join(":");
    return `${year}${d.getMonth() + 1}월 ${d.getDate()}일 ${time}`;
  }

  function formatLength(ms) {
    const total = Math.floor(ms / 1000);
    const hours = Math.floor(total / 3600);
    const minutes = Math.floor(total / 60) % 60;
    return [hours && `${hours}시간`, (hours || minutes) && `${minutes}분`, `${total % 60}초`].filter(Boolean).join(" ");
  }

  function render() {
    const saved = window.getSavedDrives();
    const drives = [...saved, ...SAMPLES].sort((a, b) => b.start - a.start);
    count.textContent = `저장된 운행 ${saved.length}건 · 화면 예시 ${SAMPLES.length}건`;
    body.replaceChildren();
    for (const drive of drives) {
      const row = document.createElement("tr");
      const start = cell(row, "", "drive-start-cell");
      const time = document.createElement("span");
      time.textContent = formatStart(drive.start);
      start.append(time);
      tag(start, drive.sample ? "예시" : "저장됨", drive.sample ? "is-sample" : "is-saved");
      if (drive.current) {
        row.className = "is-current";
        row.setAttribute("aria-current", "true");
        tag(start, "표시 중", "is-viewing");
      }
      cell(row, formatLength(drive.end - drive.start));
      cell(row, drive.sample ? drive.events : "센서 미연결", drive.sample ? "" : "is-empty");
      cell(row, drive.sample ? `${drive.score}점` : "–", drive.sample ? "" : "is-empty");
      body.append(row);
    }
  }

  toggle.addEventListener("click", () => {
    const open = panel.hidden;
    if (open) render();
    panel.hidden = !open;
    toggle.setAttribute("aria-expanded", String(open));
    toggle.querySelector("span").textContent = open ? "이전 운행 닫기" : "이전 운행 보기";
  });

  // 다른 탭에서 끝낸 운행을 반영한다.
  window.addEventListener("storage", () => {
    if (!panel.hidden) render();
  });
})();
