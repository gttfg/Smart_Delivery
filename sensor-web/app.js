// 모든 화면: 날짜. 대시보드: 운행 시작·종료, 타이머, 운행 기록 저장. 센서 데이터는 다루지 않는다.
(() => {
  "use strict";

  const STORAGE_KEY = "smart-delivery.drives.v1";
  const WEEKDAYS = ["일", "월", "화", "수", "목", "금", "토"];
  const $ = (id) => document.getElementById(id);
  const els = {
    date: $("today"),
    count: $("today-count"),
    title: $("drive-title"),
    badge: $("drive-state"),
    badgeText: $("drive-state-text"),
    timer: $("drive-timer"),
    message: $("drive-message"),
    start: $("drive-start"),
    stop: $("drive-stop"),
  };

  // 버튼 효과: 그림자를 잠시 보인 뒤(PRESS) 사라지면(FADE) 버튼 색을 바꾼다.
  // FADE_MS는 styles.css의 --press-fade와 같아야 한다.
  const PRESS_MS = 160;
  const FADE_MS = 280;
  let pressing = false;

  // 저장 실패 시에도 현재 탭에서는 동작하도록 메모리에 함께 둔다.
  let state = { activeSince: null, drives: [] };
  let storageOk = true;

  const isTime = (value) => Number.isFinite(value) && value > 0;

  function load() {
    if (!storageOk) return;
    try {
      const saved = JSON.parse(localStorage.getItem(STORAGE_KEY)) || {};
      state = {
        activeSince: isTime(saved.activeSince) ? saved.activeSince : null,
        drives: (Array.isArray(saved.drives) ? saved.drives : []).filter(
          (d) => d && isTime(d.start) && isTime(d.end) && d.end >= d.start
        ),
      };
    } catch {
      // 읽을 수 없는 기록은 화면에 쓰지 않는다.
    }
  }

  function save() {
    try {
      localStorage.setItem(STORAGE_KEY, JSON.stringify(state));
      storageOk = true;
    } catch {
      storageOk = false;
    }
  }

  function formatDuration(ms) {
    const total = Math.max(0, Math.floor(ms / 1000));
    return [Math.floor(total / 3600), Math.floor(total / 60) % 60, total % 60]
      .map((n) => String(n).padStart(2, "0"))
      .join(":");
  }

  const isSameDay = (a, b) =>
    new Date(a).toDateString() === new Date(b).toDateString();

  function setText(el, text) {
    if (el.textContent !== text) el.textContent = text;
  }

  function render() {
    const now = Date.now();
    const today = new Date(now);
    const active = state.activeSince !== null;

    setText(els.date, `${today.getMonth() + 1}월 ${today.getDate()}일 · ${WEEKDAYS[today.getDay()]}요일`);
    if (!els.start) return;

    setText(els.count, `${state.drives.filter((d) => isSameDay(d.start, now)).length}건`);
    setText(els.timer, formatDuration(active ? now - state.activeSince : 0));
    setText(els.title, active ? "운행 기록 중" : "새 운행 기록");
    setText(els.badgeText, active ? "기록 중" : "기록 대기");
    els.badge.classList.toggle("is-active", active);
    if (!pressing) {
      els.start.disabled = active;
      els.stop.disabled = !active;
    }
  }

  function playPress(button, next) {
    pressing = true;
    button.classList.add("is-pressed");
    setTimeout(() => {
      button.classList.remove("is-pressed");
      setTimeout(() => {
        const hadFocus = document.activeElement === button;
        pressing = false;
        render();
        if (hadFocus && !next.disabled) next.focus();
      }, FADE_MS);
    }, PRESS_MS);
  }

  function showActiveMessage() {
    setText(
      els.message,
      "운행 시간을 기록하고 있습니다. 센서는 연결되지 않았습니다." +
        (storageOk ? "" : " 브라우저에 저장하지 못해 새로고침하면 사라집니다.")
    );
  }

  // 운행 기록 페이지(history.js)에서 사용한다.
  window.getSavedDrives = () => {
    load();
    return state.drives.map((drive) => ({ ...drive }));
  };

  render();
  setInterval(render, 250);
  if (!els.start) return; // 운행 기록 페이지

  els.start.addEventListener("click", () => {
    if (pressing) return;
    playPress(els.start, els.stop);
    load();
    if (state.activeSince === null) {
      state.activeSince = Date.now();
      save();
    }
    showActiveMessage();
    render();
  });

  els.stop.addEventListener("click", () => {
    if (pressing) return;
    playPress(els.stop, els.start);
    load();
    if (state.activeSince !== null) {
      const start = state.activeSince;
      const end = Math.max(start, Date.now());
      state.drives.push({ start, end });
      state.activeSince = null;
      save();
      setText(
        els.message,
        `운행 시간 ${formatDuration(end - start)}을 ` +
          (storageOk ? "저장했습니다." : "기록했지만 브라우저에 저장하지 못했습니다.")
      );
    }
    render();
  });

  // 다른 탭에서 시작하거나 끝낸 운행을 반영한다.
  window.addEventListener("storage", (event) => {
    if (event.key !== null && event.key !== STORAGE_KEY) return;
    load();
    if (state.activeSince !== null) showActiveMessage();
    else setText(els.message, "운전 시작을 누르면 운행 시간을 기록합니다.");
    render();
  });

  load();
  if (state.activeSince !== null) showActiveMessage();
  render();
})();
