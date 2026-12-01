// 운행 기록 화면: 이전 운행 목록과 선택한 운행의 타임라인·기울기 그래프.
// 저장된 운행(app.js)과 화면 예시(drive-samples.js)를 구분해 보여 준다.
(() => {
  "use strict";

  const $ = (id) => document.getElementById(id);
  const toggle = $("drive-list-toggle");
  const panel = $("drive-list");
  const body = $("drive-list-body");
  if (!toggle || !panel || !body) return;

  // 예시 운행과 실측 운행의 이벤트 종류. 순서는 화면의 세 칸(0, 1, 2)과 같다.
  // 급정거·급커브의 판정 기준은 정하지 않아 실측에는 rules.md에 있는 것만 쓴다 (Q-06).
  const SAMPLE_EVENTS = [["collision", "충돌"], ["brake", "급정거"], ["curve", "급커브"]];
  const SENSOR_EVENTS = [["impact", "충격 후보"], ["lowg", "저중력 후보"], ["tilt", "기울기 경고"]];
  const SAMPLES = window.DRIVE_SAMPLES;
  let selectedId = null;
  let saved = []; // 저장된 운행. refresh()가 채운다
  let confirmId = null; // 삭제를 확인하는 중인 운행
  let deleting = false;
  let request = 0; // 늦게 도착한 이전 선택의 데이터를 버리기 위한 번호

  const eventTypes = (drive) => (drive.sample ? SAMPLE_EVENTS : SENSOR_EVENTS);
  const eventName = (drive, type) => eventTypes(drive).find(([key]) => key === type)?.[1] ?? type;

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

  async function refresh() {
    const metas = await window.recorder.getMeta();
    saved = savedDrives().map((drive) => {
      const meta = metas.get(drive.start);
      if (!meta || meta.count === 0) return drive;
      return { ...drive, hasSensor: true, events: meta.events.map((e) => ({ ...e, t: e.t / 1000 })) };
    });
  }

  const allDrives = () => [...saved, ...SAMPLES].sort((a, b) => b.start - a.start);

  function eventSummary(drive) {
    if (!drive.events) return "센서 미연결";
    const parts = eventTypes(drive)
      .map(([type, name]) => [name, drive.events.filter((e) => e.type === type).length])
      .filter(([, count]) => count > 0)
      .map(([name, count]) => `${name} ${count}`);
    return parts.join(" · ") || "없음";
  }

  function renderList(drives) {
    const focused = body.contains(document.activeElement) ? document.activeElement : null;
    const focusedId = focused?.closest("tr").dataset.id;
    const focusedAction = focused?.dataset.action;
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
      if (drive.id === confirmId) addConfirm(row);
      else addCells(row, drive, button.textContent);
      if (drive.id === focusedId) (row.querySelector(`[data-action="${focusedAction}"]`) ?? button).focus();
    }
    markSelected();
  }

  function addAction(parent, action, text, label) {
    const button = add(parent, "button", `drive-action is-${action}`, text);
    button.type = "button";
    button.dataset.action = action;
    if (label) button.setAttribute("aria-label", label);
    return button;
  }

  function addCells(row, drive, name) {
    add(row, "td", "", formatLength(drive.durationSec));
    add(row, "td", drive.events ? "" : "is-empty", eventSummary(drive));
    add(row, "td", drive.score === null ? "is-empty" : "", drive.score === null ? "–" : `${drive.score}점`);
    const cell = add(row, "td", "drive-action-cell");
    if (!drive.sample) addAction(cell, "ask", "삭제", `${name} 운행 삭제`);
  }

  function addConfirm(row) {
    row.classList.add("is-confirming");
    const cell = add(row, "td", "drive-confirm");
    cell.colSpan = 4;
    const box = add(cell, "div");
    add(box, "span", "", "센서 기록까지 삭제할까요? 되돌릴 수 없습니다.").id = "drive-confirm-text";
    for (const button of [addAction(box, "delete", "삭제"), addAction(box, "cancel", "취소")]) {
      button.setAttribute("aria-describedby", "drive-confirm-text");
      button.disabled = deleting;
    }
  }

  function setStatus(text) {
    $("drive-list-status").textContent = text;
  }

  function setConfirm(id) {
    const previous = confirmId;
    confirmId = id;
    setStatus("");
    renderList(allDrives());
    // 잘못 눌러도 지워지지 않게 취소에 초점을 둔다.
    const row = [...body.rows].find((r) => r.dataset.id === (id ?? previous));
    row?.querySelector(id ? '[data-action="cancel"]' : '[data-action="ask"]')?.focus();
  }

  async function deleteDrive(drive) {
    deleting = true;
    renderList(allDrives());
    let text;
    try {
      const stored = await window.deleteSavedDrive(drive.start);
      text = stored ? "운행을 삭제했습니다." : "삭제했지만 브라우저에 저장하지 못해 새로고침하면 다시 나타날 수 있습니다.";
    } catch {
      text = "센서 기록을 지우지 못해 운행을 삭제하지 않았습니다. 다시 시도해 주세요.";
    }
    deleting = false;
    confirmId = null;
    await update();
    setStatus(text);
    if (!panel.hidden) panel.focus();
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
    let labelEnd = -Infinity;
    const labelGap = window.innerWidth <= 760 ? 18 : 8; // 이름이 겹치지 않게 하는 최소 간격(%)
    for (const event of [...events].sort((p, q) => p.t - q.t)) {
      const mark = add(track, "span", `timeline-event ${event.type}-event`);
      mark.style.left = `${percent(event.t)}%`;
      add(mark, "i");
      if (percent(event.t) - labelEnd < labelGap) continue;
      labelEnd = percent(event.t);
      add(mark, "b", "", formatOffset(event.t));
      add(mark, "em", "", eventName(drive, event.type));
    }

    const ticks = $("timeline-ticks");
    ticks.replaceChildren();
    const step = window.timeStep(durationSec);
    for (let t = 0; t === 0 || percent(t) < 86; t += step) {
      if (t >= durationSec && t > 0) break;
      add(ticks, "span", "", formatOffset(t)).style.left = `${percent(t)}%`;
    }
    add(ticks, "span", "", formatOffset(durationSec)).style.left = "100%";

    $("timeline").setAttribute(
      "aria-label",
      `${formatLength(durationSec)} 운행. ` +
        (drive.events
          ? events.map((e) => `${formatOffset(e.t)} ${eventName(drive, e.type)}`).join(", ") || "이벤트 없음"
          : "센서 데이터 없음")
    );
    const note = $("timeline-note");
    note.hidden = drive.events !== null && events.length > 0;
    note.textContent = drive.events
      ? "이 운행에서는 이벤트가 없었습니다."
      : "센서가 연결되지 않은 운행이라 이벤트를 표시할 수 없습니다.";
  }

  function whenText(events) {
    const minutes = [...new Set(events.map((e) => Math.floor(e.t / 60)))];
    const shown = minutes.slice(0, 4).join("·");
    return minutes.length > 4 ? `${shown}분 외` : `${shown}분 구간`;
  }

  async function renderChart(drive) {
    const id = ++request;
    let samples = drive.samples;
    if (drive.hasSensor) {
      try {
        samples = window.recorder.toChart(await window.recorder.getSamples(drive.start));
      } catch {
        samples = [];
      }
      if (id !== request) return;
    }
    window.renderTiltChart($("tilt-chart"), {
      durationSec: Math.max(drive.durationSec, samples.length ? samples[samples.length - 1].t : 0),
      events: (drive.events || []).map((e) => ({ ...e, label: eventName(drive, e.type) })),
      samples,
    });
  }

  function renderDetail(drive, drives) {
    $("drive-badge").textContent = drive.sample ? "화면 예시" : "저장된 운행";
    $("trip-label").textContent = drives[0].id === drive.id ? "최근 운행" : "선택한 운행";
    $("trip-start").textContent = `${formatDate(drive.start)} · ${formatClock(drive.start)} 출발`;
    $("trip-length").textContent = `총 운행 시간 ${formatLength(drive.durationSec)}`;
    $("trip-score").textContent = drive.score === null ? "–" : String(drive.score);
    $("trip-score-unit").hidden = drive.score === null;

    renderTimeline(drive);

    for (const [i, [type, name]] of eventTypes(drive).entries()) {
      document.querySelectorAll(`[data-event-name="${i}"]`).forEach((el) => (el.textContent = name));
      const found = (drive.events || []).filter((e) => e.type === type);
      $(`event${i}-count`).textContent = drive.events ? `${found.length}회` : "–";
      $(`event${i}-when`).textContent = !drive.events
        ? "센서 미연결"
        : found.length
          ? whenText(found)
          : "해당 없음";
    }

    $("caution").hidden = drive.caution === null;
    if (drive.caution) {
      $("caution-title").textContent = drive.caution.title;
      $("caution-text").textContent = drive.caution.text;
    }

    renderChart(drive);
  }

  // 센서 기록이 있는 가장 최근 운행. 없으면 예시
  function defaultDrive() {
    return saved.filter((d) => d.hasSensor).sort((a, b) => b.start - a.start)[0] ?? SAMPLES[0];
  }

  function select(id) {
    const drives = allDrives();
    const drive = drives.find((d) => d.id === id) || defaultDrive();
    selectedId = drive.id;
    markSelected();
    renderDetail(drive, drives);
  }

  function setOpen(open) {
    confirmId = null;
    setStatus("");
    if (open) renderList(allDrives());
    panel.hidden = !open;
    toggle.setAttribute("aria-expanded", String(open));
    toggle.querySelector("span").textContent = open ? "이전 운행 닫기" : "이전 운행 보기";
  }

  // 목록은 아래 박스 위에 겹쳐 열리므로 고르거나 바깥을 누르면 닫는다.
  function closeList() {
    if (panel.hidden || deleting) return;
    const hadFocus = panel.contains(document.activeElement);
    setOpen(false);
    if (hadFocus) toggle.focus();
  }

  toggle.addEventListener("click", () => {
    if (!deleting) setOpen(panel.hidden);
  });
  document.addEventListener("keydown", (event) => {
    if (event.key !== "Escape") return;
    if (confirmId && !deleting) setConfirm(null);
    else closeList();
  });
  document.addEventListener("pointerdown", (event) => {
    if (!event.target.closest(".trip")) closeList();
  });

  body.addEventListener("click", (event) => {
    const row = event.target.closest("tr");
    if (!row || deleting) return;
    const action = event.target.closest("[data-action]")?.dataset.action;
    const drive = saved.find((d) => d.id === row.dataset.id);
    if (action === "ask") setConfirm(row.dataset.id);
    else if (action === "cancel") setConfirm(null);
    else if (action === "delete" && drive) deleteDrive(drive);
    if (action || row.dataset.id === confirmId) return; // 확인 중인 행은 눌러도 바뀌지 않는다
    if (row.dataset.id !== selectedId) select(row.dataset.id);
    closeList();
  });

  // 운행 기록이 바뀌면 목록을 새로 읽는다. 보고 있던 운행이 사라졌을 때만 화면을 바꾼다.
  async function update() {
    await refresh();
    const drives = allDrives();
    const drive = drives.find((d) => d.id === selectedId);
    if (!drives.some((d) => d.id === confirmId)) confirmId = null;
    if (!panel.hidden) renderList(drives);
    if (!drive) select(selectedId);
    else $("trip-label").textContent = drives[0].id === drive.id ? "최근 운행" : "선택한 운행";
  }

  window.addEventListener("storage", update);

  // 방금 끝낸 운행에 센서 기록이 있으면 그 운행을 보여 준다.
  window.addEventListener("drive-ended", async ({ detail: start }) => {
    await update();
    const ended = saved.find((d) => d.start === start);
    if (ended?.hasSensor) select(ended.id);
  });

  update();
})();
