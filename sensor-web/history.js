// 운행 기록 페이지: 이전 운행 목록과 선택한 운행의 타임라인·기울기 그래프.
// 저장된 운행(app.js)과 화면 예시(drive-samples.js)를 구분해 보여 준다.
(() => {
  "use strict";

  const $ = (id) => document.getElementById(id);
  const toggle = $("drive-list-toggle");
  const panel = $("drive-list");
  const body = $("drive-list-body");
  if (!toggle || !panel || !body) return;

  const EVENT_NAMES = { collision: "충돌", brake: "급정거", curve: "급커브" };
  const TICK_SEC = 600;
  const SAMPLES = window.DRIVE_SAMPLES;
  let selectedId = SAMPLES[0].id;

  function add(parent, tagName, className, text) {
    const el = document.createElement(tagName);
    if (className) el.className = className;
    if (text !== undefined) el.textContent = text;
    parent.append(el);
    return el;
  }

  const pad = (n) => String(n).padStart(2, "0");
  const formatClock = (ms) => `${pad(new Date(ms).getHours())}:${pad(new Date(ms).getMinutes())}`;
  const formatOffset = (sec) => `${pad(Math.floor(sec / 60))}:${pad(Math.floor(sec % 60))}`;

  function formatDate(ms) {
    const d = new Date(ms);
    const year = d.getFullYear() === new Date().getFullYear() ? "" : `${d.getFullYear()}년 `;
    return `${year}${d.getMonth() + 1}월 ${d.getDate()}일`;
  }

  function formatLength(sec) {
    const hours = Math.floor(sec / 3600);
    const minutes = Math.floor(sec / 60) % 60;
    return [hours && `${hours}시간`, (hours || minutes) && `${minutes}분`, `${sec % 60}초`].filter(Boolean).join(" ");
  }

  // 저장된 운행에는 아직 센서 데이터가 없다.
  function savedDrives() {
    return window.getSavedDrives().map(({ start, end }) => ({
      id: `saved-${start}-${end}`,
      sample: false,
      start,
      durationSec: Math.floor((end - start) / 1000),
      score: null,
      events: null,
      caution: null,
      samples: [],
    }));
  }

  const allDrives = () => [...savedDrives(), ...SAMPLES].sort((a, b) => b.start - a.start);

  function eventSummary(drive) {
    if (!drive.events) return "센서 미연결";
    const parts = Object.entries(EVENT_NAMES)
      .map(([type, name]) => [name, drive.events.filter((e) => e.type === type).length])
      .filter(([, count]) => count > 0)
      .map(([name, count]) => `${name} ${count}`);
    return parts.join(" · ") || "없음";
  }

  function renderList(drives) {
    const focusedId = body.contains(document.activeElement) ? document.activeElement.closest("tr").dataset.id : null;
    const savedCount = drives.filter((d) => !d.sample).length;
    $("drive-list-count").textContent =
      `저장된 운행 ${savedCount}건 · 화면 예시 ${drives.length - savedCount}건 · 행을 누르면 해당 운행으로 바뀝니다.`;
    body.replaceChildren();
    for (const drive of drives) {
      const row = add(body, "tr");
      row.dataset.id = drive.id;
      const start = add(row, "td", "drive-start-cell");
      const button = add(start, "button", "drive-row-button", `${formatDate(drive.start)} ${formatClock(drive.start)}`);
      button.type = "button";
      add(start, "span", `drive-tag ${drive.sample ? "is-sample" : "is-saved"}`, drive.sample ? "예시" : "저장됨");
      add(start, "span", "drive-tag is-viewing", "표시 중");
      add(row, "td", "", formatLength(drive.durationSec));
      add(row, "td", drive.events ? "" : "is-empty", eventSummary(drive));
      add(row, "td", drive.score === null ? "is-empty" : "", drive.score === null ? "–" : `${drive.score}점`);
      if (drive.id === focusedId) button.focus();
    }
    markSelected();
  }

  function markSelected() {
    for (const row of body.rows) {
      const current = row.dataset.id === selectedId;
      row.classList.toggle("is-current", current);
      if (current) row.setAttribute("aria-current", "true");
      else row.removeAttribute("aria-current");
      row.querySelector(".is-viewing").hidden = !current;
    }
  }

  function renderTimeline(drive) {
    const { durationSec, caution } = drive;
    const events = drive.events || [];
    const percent = (sec) => (durationSec > 0 ? (sec / durationSec) * 100 : 0);
    const track = $("timeline-track");
    track.replaceChildren();
    track.classList.toggle("has-caution", caution !== null);
    if (caution) {
      track.style.setProperty("--caution-center", `${percent((caution.from + caution.to) / 2)}%`);
      track.style.setProperty("--caution-end", `${Math.min(100, percent(caution.to) + 5)}%`);
      const range = add(track, "div", "caution-range");
      range.style.left = `${percent(caution.from)}%`;
      range.style.width = `${percent(caution.to - caution.from)}%`;
      range.setAttribute("aria-hidden", "true");
    }
    for (const event of events) {
      const mark = add(track, "span", `timeline-event ${event.type}-event`);
      mark.style.left = `${percent(event.t)}%`;
      add(mark, "i");
      add(mark, "b", "", formatOffset(event.t));
      add(mark, "em", "", EVENT_NAMES[event.type]);
    }

    const ticks = $("timeline-ticks");
    ticks.replaceChildren();
    const step = Math.max(TICK_SEC, Math.ceil(durationSec / TICK_SEC / 5) * TICK_SEC);
    for (let t = 0; t === 0 || percent(t) < 86; t += step) {
      if (t >= durationSec && t > 0) break;
      add(ticks, "span", "", formatOffset(t)).style.left = `${percent(t)}%`;
    }
    add(ticks, "span", "", formatOffset(durationSec)).style.left = "100%";

    $("timeline").setAttribute(
      "aria-label",
      `${formatLength(durationSec)} 운행. ` +
        (drive.events
          ? events.map((e) => `${formatOffset(e.t)} ${EVENT_NAMES[e.type]}`).join(", ") || "이벤트 없음"
          : "센서 데이터 없음")
    );
    const note = $("timeline-note");
    note.hidden = drive.events !== null && events.length > 0;
    note.textContent = drive.events
      ? "이 운행에서는 이벤트가 없었습니다."
      : "센서가 연결되지 않은 운행이라 이벤트를 표시할 수 없습니다.";
  }

  function renderDetail(drive, drives) {
    $("drive-badge").textContent = drive.sample ? "화면 예시" : "저장된 운행";
    $("trip-label").textContent = drives[0].id === drive.id ? "최근 운행" : "선택한 운행";
    $("trip-start").textContent = `${formatDate(drive.start)} · ${formatClock(drive.start)} 출발`;
    $("trip-length").textContent = `총 운행 시간 ${formatLength(drive.durationSec)}`;
    $("trip-score").textContent = drive.score === null ? "–" : String(drive.score);
    $("trip-score-unit").hidden = drive.score === null;

    renderTimeline(drive);

    for (const type of Object.keys(EVENT_NAMES)) {
      const found = (drive.events || []).filter((e) => e.type === type);
      $(`${type}-count`).textContent = drive.events ? `${found.length}회` : "–";
      $(`${type}-when`).textContent = !drive.events
        ? "센서 미연결"
        : found.length
          ? `${found.map((e) => Math.floor(e.t / 60)).join("·")}분 구간`
          : "해당 없음";
    }

    $("caution").hidden = drive.caution === null;
    if (drive.caution) {
      $("caution-title").textContent = drive.caution.title;
      $("caution-text").textContent = drive.caution.text;
    }

    window.renderTiltChart($("tilt-chart"), {
      durationSec: drive.durationSec,
      events: (drive.events || []).map((e) => ({ ...e, label: EVENT_NAMES[e.type] })),
      samples: drive.samples,
    });
  }

  function select(id) {
    const drives = allDrives();
    const drive = drives.find((d) => d.id === id) || SAMPLES[0];
    selectedId = drive.id;
    markSelected();
    renderDetail(drive, drives);
  }

  function setOpen(open) {
    if (open) renderList(allDrives());
    panel.hidden = !open;
    toggle.setAttribute("aria-expanded", String(open));
    toggle.querySelector("span").textContent = open ? "이전 운행 닫기" : "이전 운행 보기";
  }

  // 목록은 아래 박스 위에 겹쳐 열리므로 고르거나 바깥을 누르면 닫는다.
  function closeList() {
    if (panel.hidden) return;
    const hadFocus = panel.contains(document.activeElement);
    setOpen(false);
    if (hadFocus) toggle.focus();
  }

  toggle.addEventListener("click", () => setOpen(panel.hidden));
  document.addEventListener("keydown", (event) => {
    if (event.key === "Escape") closeList();
  });
  document.addEventListener("pointerdown", (event) => {
    if (!event.target.closest(".trip")) closeList();
  });

  body.addEventListener("click", (event) => {
    const row = event.target.closest("tr");
    if (!row) return;
    if (row.dataset.id !== selectedId) select(row.dataset.id);
    closeList();
  });

  // 다른 탭에서 바뀐 운행 기록을 반영한다. 보고 있던 운행이 사라졌을 때만 화면을 바꾼다.
  window.addEventListener("storage", () => {
    const drives = allDrives();
    const drive = drives.find((d) => d.id === selectedId);
    if (!panel.hidden) renderList(drives);
    if (!drive) select(selectedId);
    else $("trip-label").textContent = drives[0].id === drive.id ? "최근 운행" : "선택한 운행";
  });

  select(selectedId);
})();
