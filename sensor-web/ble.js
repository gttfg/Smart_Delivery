// 대시보드와 ESP32의 BLE 연결과 실시간 센서 표시. 전송 형식은 docs/rules.md 7절
(() => {
  "use strict";

  // hardware-control/Phase1Sensor/BleLink.h, hardware-control/SmartDeliveryBox/BleLink.h와 같아야 한다.
  const SERVICE_UUID = "7a2e0101-5c1d-4b8e-9f3a-2d6c8b1e4f70";
  const TX_UUID = "7a2e0102-5c1d-4b8e-9f3a-2d6c8b1e4f70";
  // 능동 제어 스케치에만 있다. 없으면 제어 카드가 '제어 미지원'을 표시한다.
  const STATE_UUID = "7a2e0103-5c1d-4b8e-9f3a-2d6c8b1e4f70";
  const CMD_UUID = "7a2e0104-5c1d-4b8e-9f3a-2d6c8b1e4f70";
  const STATE_VERSION = 1;
  const STATE_BYTES = 16;
  const COMMANDS = new Set(["0", "1", "2", "3", "x", "z"]);

  const PACKET_VERSION = 1;
  const PACKET_BYTES = 12;
  const FLAG_IMPACT = 0x01;
  const FLAG_LOW_G = 0x02;
  const FLAG_SENSOR_ERROR = 0x04;
  const TILT_LIMIT = 15; // docs/rules.md의 TILT_LIMIT와 같아야 한다 (deg)
  const ALERT_MS = 1000; // docs/rules.md의 ALERT_MS와 같아야 한다

  const CONNECT_TIMEOUT_MS = 15000;
  const STALE_MS = 5000; // 이 시간 동안 수신이 없으면 응답 없음으로 표시
  const RETRY_DELAYS_MS = [1000, 2000, 4000, 8000];

  const $ = (id) => document.getElementById(id);
  const button = $("ble-button");
  if (!button) return;

  // phase: idle(연결 안 됨) | connecting | connected | retrying
  let phase = "idle";
  let device = null;
  let tx = null;
  let stateChar = null; // 제어 상태 알림. 없으면 null
  let cmdChar = null;   // 명령 쓰기. 없으면 null
  let lastMessageAt = null;
  let linkedAt = 0;
  let message = "";
  let reading = null; // 마지막으로 해석한 값. null이면 표시할 값이 없다.
  let badFormat = false;
  let alertAt = { impact: 0, lowG: 0 };
  let attempt = 0; // 취소되거나 오래된 연결 시도의 결과를 버리기 위한 번호

  const VIEWS = {
    idle: { label: "연결 안 됨", button: "ESP32 연결" },
    connecting: { label: "연결 중", button: "취소" },
    retrying: { label: "재연결 중", button: "취소" },
    connected: { label: "연결됨", button: "연결 끊기" },
  };

  function setText(el, text) {
    if (el.textContent !== text) el.textContent = text;
  }

  function render() {
    const stale = phase === "connected" && Date.now() - Math.max(linkedAt, lastMessageAt ?? 0) > STALE_MS;
    const label = stale ? "응답 없음" : VIEWS[phase].label;
    const view = stale ? "stale" : phase;
    for (const el of [$("ble-status"), $("ble-foot")]) setText(el, label);
    $("ble-status-item").dataset.state = view;
    $("ble-foot-dot").dataset.state = view;
    button.dataset.state = view;
    setText(button, VIEWS[phase].button);
    renderSensor(phase === "connected" && !stale);
    setText(
      $("ble-sync"),
      lastMessageAt === null ? "기록 없음" : new Date(lastMessageAt).toTimeString().slice(0, 8)
    );
    setText($("ble-message"), stale
      ? "연결되어 있지만 장치에서 오는 데이터가 없습니다."
      : badFormat && phase === "connected"
        ? "장치가 보내는 형식을 읽을 수 없습니다. 스케치 버전을 확인하세요."
        : message);
  }

  // 오래된 값을 실시간 값처럼 보이지 않게, 수신 중일 때만 숫자를 표시한다.
  function renderSensor(live) {
    const now = Date.now();
    let status = "대기";
    if (live) status = badFormat ? "형식 오류" : !reading ? "수신 대기" : reading.sensorError ? "센서 오류" : "수신 중";
    setText($("ble-live"), status);

    const value = live && !badFormat && reading && !reading.sensorError ? reading : null;
    setText($("tilt-value"), value ? `${formatAngle(value.roll)} / ${formatAngle(value.pitch)}` : "--°");
    setText($("accel-value"), value ? `${value.accel.toFixed(2)} g` : "-- g");

    const empty = status === "센서 오류" ? "센서 오류" : "데이터 없음";
    const tilted = value && (Math.abs(value.roll) >= TILT_LIMIT || Math.abs(value.pitch) >= TILT_LIMIT);
    const impact = value && now - alertAt.impact < ALERT_MS;
    const lowG = value && now - alertAt.lowG < ALERT_MS;
    setState($("tilt-state"), !value ? empty : tilted ? "경고" : "안정", tilted);
    setState($("accel-state"), !value ? empty : impact ? "충격 후보" : lowG ? "저중력 후보" : "정상", impact || lowG);
  }

  // 운행 중 안내에 쓴다. off: 연결 안 됨, waiting: 연결됐지만 값 없음, live: 값 수신 중
  window.getSensorState = () => {
    if (phase !== "connected") return "off";
    const live = !badFormat && reading !== null && !reading.sensorError && Date.now() - lastMessageAt <= STALE_MS;
    return live ? "live" : "waiting";
  };

  function setState(el, text, warn) {
    setText(el, text);
    el.classList.toggle("is-warn", Boolean(warn));
  }

  // −0.0°로 보이지 않게 반올림한 뒤 부호를 붙인다.
  function formatAngle(value) {
    const rounded = Math.round(value * 10) / 10;
    return `${rounded < 0 ? "−" : ""}${Math.abs(rounded).toFixed(1)}°`;
  }

  function parse(view) {
    if (!view || view.byteLength !== PACKET_BYTES || view.getUint8(0) !== PACKET_VERSION) return null;
    const flags = view.getUint8(1);
    return {
      flags,
      impact: (flags & FLAG_IMPACT) !== 0,
      lowG: (flags & FLAG_LOW_G) !== 0,
      sensorError: (flags & FLAG_SENSOR_ERROR) !== 0,
      roll: view.getInt16(2, true) / 100,
      pitch: view.getInt16(4, true) / 100,
      accel: view.getUint16(6, true) / 1000,
      ms: view.getUint32(8, true),
    };
  }

  function setPhase(next, text = "") {
    phase = next;
    message = text;
    render();
  }

  function onMessage(event) {
    lastMessageAt = Date.now();
    const parsed = parse(event.target.value);
    badFormat = parsed === null;
    if (parsed) {
      reading = parsed;
      if (parsed.impact) alertAt.impact = lastMessageAt;
      if (parsed.lowG) alertAt.lowG = lastMessageAt;
      window.dispatchEvent(new CustomEvent("ble-reading", { detail: parsed }));
    }
    render();
  }

  // 제어 상태 16바이트 (docs/rules.md 7절). 버전이나 길이가 다르면 null.
  function parseState(view) {
    if (!view || view.byteLength !== STATE_BYTES || view.getUint8(0) !== STATE_VERSION) return null;
    const flags = view.getUint8(2);
    const deg = (offset) => view.getInt16(offset, true) / 100;
    return {
      mode: view.getUint8(1),
      servosOn: (flags & 0x01) !== 0,
      reference: (flags & 0x02) !== 0,
      feedback: (flags & 0x04) !== 0,
      tray: (flags & 0x08) !== 0,
      trayRoll: deg(4),
      trayPitch: deg(6),
      servoRoll: deg(8),
      servoPitch: deg(10),
      targetRoll: deg(12),
      targetPitch: deg(14),
    };
  }

  function onState(event) {
    window.dispatchEvent(new CustomEvent("ble-control", { detail: { state: parseState(event.target.value), at: Date.now() } }));
  }

  // 제어 카드가 쓴다. available: 연결됐고 능동 제어 스케치인지. send: 명령 한 글자를 보낸다.
  window.bleControl = {
    available: () => phase === "connected" && cmdChar !== null && stateChar !== null,
    async send(command) {
      if (!COMMANDS.has(command) || !this.available()) throw new Error("unavailable");
      await cmdChar.writeValueWithResponse(new TextEncoder().encode(command));
    },
  };

  function detach() {
    if (tx) tx.removeEventListener("characteristicvaluechanged", onMessage);
    if (stateChar) stateChar.removeEventListener("characteristicvaluechanged", onState);
    tx = null;
    stateChar = null;
    cmdChar = null;
    window.dispatchEvent(new CustomEvent("ble-control", { detail: { state: null, at: Date.now() } }));
    reading = null;
    badFormat = false;
    alertAt = { impact: 0, lowG: 0 };
  }

  function withTimeout(promise) {
    let timer;
    const timeout = new Promise((_, reject) => {
      timer = setTimeout(() => reject(new DOMException("timeout", "TimeoutError")), CONNECT_TIMEOUT_MS);
    });
    return Promise.race([promise, timeout]).finally(() => clearTimeout(timer));
  }

  async function open(target) {
    const server = await target.gatt.connect();
    const service = await server.getPrimaryService(SERVICE_UUID);
    const characteristic = await service.getCharacteristic(TX_UUID);
    await characteristic.startNotifications();
    // 능동 제어 특성은 있으면 쓴다. 1차 스케치에는 없다.
    let control = null;
    try {
      const state = await service.getCharacteristic(STATE_UUID);
      const cmd = await service.getCharacteristic(CMD_UUID);
      await state.startNotifications();
      control = { state, cmd };
    } catch {
      control = null;
    }
    return { characteristic, control };
  }

  function closeGatt(target) {
    // 연결이 진행 중일 때 호출해도 시도를 멈춘다.
    target?.gatt.disconnect();
  }

  // 연결에 성공하면 true. 그사이 취소되었으면 결과를 버린다.
  async function link(target, id) {
    try {
      const { characteristic, control } = await withTimeout(open(target));
      if (id !== attempt) {
        if (phase === "idle") closeGatt(target);
        return false;
      }
      if (!target.gatt.connected) throw new DOMException("disconnected", "NetworkError");
      detach();
      tx = characteristic;
      tx.addEventListener("characteristicvaluechanged", onMessage);
      if (control) {
        stateChar = control.state;
        cmdChar = control.cmd;
        stateChar.addEventListener("characteristicvaluechanged", onState);
      }
      linkedAt = Date.now();
      setPhase("connected", `${target.name || "ESP32"}에 연결했습니다. 새로고침하거나 창을 닫으면 끊깁니다.`);
      return true;
    } catch (error) {
      if (id === attempt) closeGatt(target);
      throw error;
    }
  }

  function describe(error) {
    switch (error.name) {
      case "NotFoundError":
        return "장치를 선택하지 않았거나 찾지 못했습니다. ESP32 전원을 확인하세요.";
      case "TimeoutError":
        return "연결 시간이 초과되었습니다. 장치와 가까운 곳에서 다시 시도하세요.";
      case "SecurityError":
      case "NotAllowedError":
        return "브라우저가 블루투스 사용을 허용하지 않았습니다.";
      default:
        return "연결하지 못했습니다. ESP32 전원과 다른 연결을 확인하세요.";
    }
  }

  async function connect() {
    const id = ++attempt;
    setPhase("connecting", "장치 선택 창에서 ESP32를 고르세요.");
    try {
      const chosen = await navigator.bluetooth.requestDevice({ filters: [{ services: [SERVICE_UUID] }] });
      if (id !== attempt) return;
      if (device !== chosen) {
        device?.removeEventListener("gattserverdisconnected", onDisconnected);
        device = chosen;
        device.addEventListener("gattserverdisconnected", onDisconnected);
      }
      setPhase("connecting", "ESP32에 연결하고 있습니다.");
      await link(device, id);
    } catch (error) {
      if (id === attempt) setPhase("idle", describe(error));
    }
  }

  async function reconnect() {
    const id = ++attempt;
    for (const [i, delay] of RETRY_DELAYS_MS.entries()) {
      setPhase("retrying", `연결이 끊겨 다시 연결하고 있습니다. (${i + 1}/${RETRY_DELAYS_MS.length})`);
      await new Promise((resolve) => setTimeout(resolve, delay));
      if (id !== attempt) return;
      try {
        await link(device, id);
        return;
      } catch {
        if (id !== attempt) return;
      }
    }
    setPhase("idle", "다시 연결하지 못했습니다. ESP32 전원을 확인하고 연결을 눌러 주세요.");
  }

  function onDisconnected() {
    detach();
    // 연결된 상태에서 예기치 않게 끊긴 경우에만 다시 연결한다.
    if (phase === "connected") reconnect();
  }

  function stop(text) {
    attempt += 1;
    detach();
    setPhase("idle", text);
    closeGatt(device);
  }

  button.addEventListener("click", () => {
    if (phase === "idle") connect();
    else stop(phase === "connected" ? "연결을 끊었습니다." : "연결을 취소했습니다.");
  });

  window.addEventListener("pagehide", () => {
    if (phase !== "idle") stop("");
  });

  if (!navigator.bluetooth) {
    button.disabled = true;
    message = "이 브라우저나 주소에서는 BLE를 쓸 수 없습니다. PC Chrome이나 Edge에서 127.0.0.1로 여세요.";
  } else {
    navigator.bluetooth.getAvailability?.().then((available) => {
      if (!available && phase === "idle") setPhase("idle", "PC의 블루투스를 켜 주세요.");
    }, () => {});
  }

  render();
  setInterval(render, 250);
})();
