// 능동 제어 카드: 웹에서 모드를 바꾸고 서보 상태를 본다. 형식과 명령은 docs/rules.md 7절, 동작은 9절
(() => {
  "use strict";

  const STALE_MS = 2000; // 이 시간 동안 제어 상태가 없으면 값을 표시하지 않는다
  const MODE_NAMES = ["고정식", "수평 유지", "관성 보상", "저크 보상"];

  const $ = (id) => document.getElementById(id);
  const card = $("control-card");
  if (!card) return;

  const modeButtons = [...card.querySelectorAll("[data-mode]")];
  const commandButtons = [...card.querySelectorAll("[data-command]")];

  let state = null;
  let stateAt = 0;
  let sending = false;
  let notice = ""; // 명령을 보내지 못했을 때 잠깐 보여 준다
  let noticeAt = 0;

  function setText(el, text) {
    if (el.textContent !== text) el.textContent = text;
  }

  function angle(value) {
    const rounded = Math.round(value * 10) / 10;
    return `${rounded < 0 ? "−" : ""}${Math.abs(rounded).toFixed(1)}°`;
  }

  function pair(roll, pitch) {
    return `${angle(roll)} / ${angle(pitch)}`;
  }

  function render() {
    const control = window.bleControl;
    const available = Boolean(control?.available());
    const live = available && state !== null && Date.now() - stateAt <= STALE_MS;

    let label = "연결 필요";
    if (window.getSensorState?.() !== "off") label = available ? (live ? "수신 중" : "수신 대기") : "제어 미지원";
    setText($("control-live"), label);
    card.dataset.state = live ? "live" : available ? "waiting" : "off";

    for (const button of commandButtons) button.disabled = !live || sending;
    for (const button of modeButtons) {
      const active = live && state.servosOn && String(state.mode) === button.dataset.mode;
      button.classList.toggle("is-active", active);
      button.setAttribute("aria-pressed", String(active));
    }

    const v = live ? state : null;
    setText($("control-mode"), v ? (v.servosOn ? MODE_NAMES[v.mode] ?? `모드 ${v.mode}` : "서보 꺼짐") : "--");
    setText($("control-tray"), v ? (v.tray ? pair(v.trayRoll, v.trayPitch) : "센서 없음") : "--°");
    setText($("control-servo"), v ? pair(v.servoRoll, v.servoPitch) : "--°");
    setText($("control-target"), v ? pair(v.targetRoll, v.targetPitch) : "--°");

    let note;
    if (Date.now() - noticeAt < 4000) note = notice;
    else if (!available) {
      note = label === "제어 미지원"
        ? "이 장치의 스케치는 웹 제어를 지원하지 않습니다. 능동 제어 스케치를 올리세요."
        : "ESP32에 연결하면 조작할 수 있습니다.";
    } else if (!live) note = "장치에서 제어 상태를 기다리고 있습니다.";
    else if (!v.servosOn) note = "모드를 누르면 서보가 켜집니다. 수평 유지와 관성 보상은 박스를 들고 시작하세요.";
    else if (v.reference) note = "박스를 들고 가만히 계세요. 받침대가 수평이 되면 기준을 잡습니다 (보드 LED가 꺼지면 완료).";
    else if (v.mode === 2) note = "급출발·급정거·급커브 때 받침대를 미리 기울여 쏠림을 줄입니다.";
    else if (v.mode === 1) note = "받침대를 수평으로 유지합니다. 들고 있는 자세를 바꾸면 기준 다시 잡기를 누르세요.";
    else note = "받침대를 처음 맞춘 수평 위치에 고정하고, 움직임은 보정하지 않습니다.";
    setText($("control-note"), note);
    $("control-note").classList.toggle("is-warn", Boolean(v?.reference));
  }

  async function send(command) {
    if (sending) return;
    sending = true;
    render();
    try {
      await window.bleControl.send(command);
    } catch {
      notice = "명령을 보내지 못했습니다. 연결을 확인하세요.";
      noticeAt = Date.now();
    } finally {
      sending = false;
      render();
    }
  }

  for (const button of commandButtons) {
    button.addEventListener("click", () => send(button.dataset.command));
  }

  window.addEventListener("ble-control", (event) => {
    state = event.detail.state;
    stateAt = event.detail.at;
    render();
  });

  render();
  setInterval(render, 250);
})();
