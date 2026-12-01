// 운행 중 BLE로 받은 센서 값을 IndexedDB에 저장하고 읽는다. 저장 형식은 docs/rules.md 8절
(() => {
  "use strict";

  const DB_NAME = "smart-delivery";
  const DB_VERSION = 1;
  const RECORD_BYTES = 12;
  const FLUSH_MS = 2000;
  const FLAG_IMPACT = 0x01;
  const FLAG_LOW_G = 0x02;
  const FLAG_SENSOR_ERROR = 0x04;
  const TILT_LIMIT = 15; // docs/rules.md와 같아야 한다 (deg)
  const ALERT_MS = 1000; // docs/rules.md와 같아야 한다
  const GAP_MS = 1000; // 이보다 오래 값이 없으면 그래프의 선을 끊는다
  const RESYNC_MS = 1000;

  let dbPromise = null;
  const pending = new Map(); // 아직 저장하지 않은 값: 운행 시작 시각 → 값 목록
  let chain = Promise.resolve(); // 저장을 순서대로 처리한다
  let failed = false;
  let clock = null; // 장치 시각(ms)을 PC 시각으로 바꾸는 기준

  function openDb() {
    dbPromise ??= new Promise((resolve, reject) => {
      const request = indexedDB.open(DB_NAME, DB_VERSION);
      request.onupgradeneeded = () => {
        const db = request.result;
        db.createObjectStore("chunks", { autoIncrement: true }).createIndex("drive", "drive");
        db.createObjectStore("meta", { keyPath: "drive" });
      };
      request.onsuccess = () => {
        request.result.onversionchange = () => request.result.close();
        resolve(request.result);
      };
      request.onerror = () => reject(request.error);
      request.onblocked = () => reject(new Error("blocked"));
    }).catch((error) => {
      dbPromise = null;
      throw error;
    });
    return dbPromise;
  }

  const asPromise = (request) =>
    new Promise((resolve, reject) => {
      request.onsuccess = () => resolve(request.result);
      request.onerror = () => reject(request.error);
    });

  function encode(samples) {
    const view = new DataView(new ArrayBuffer(samples.length * RECORD_BYTES));
    samples.forEach((s, i) => {
      const o = i * RECORD_BYTES;
      view.setUint32(o, s.t, true);
      view.setInt16(o + 4, Math.round(s.roll * 100), true);
      view.setInt16(o + 6, Math.round(s.pitch * 100), true);
      view.setUint16(o + 8, Math.round(s.accel * 1000), true);
      view.setUint8(o + 10, s.flags);
      view.setUint8(o + 11, 0);
    });
    return view.buffer;
  }

  function decode(buffer) {
    const view = new DataView(buffer);
    const out = [];
    for (let o = 0; o + RECORD_BYTES <= view.byteLength; o += RECORD_BYTES) {
      out.push({
        t: view.getUint32(o, true),
        roll: view.getInt16(o + 4, true) / 100,
        pitch: view.getInt16(o + 6, true) / 100,
        accel: view.getUint16(o + 8, true) / 1000,
        flags: view.getUint8(o + 10),
      });
    }
    return out;
  }

  // 같은 상태가 이어지면 한 이벤트이고, ALERT_MS 이상 멈췄다가 다시 나타나면 새 이벤트이다.
  function addEvents(meta, samples) {
    for (const s of samples) {
      if (s.flags & FLAG_SENSOR_ERROR) continue;
      const found = {
        impact: (s.flags & FLAG_IMPACT) !== 0,
        tilt: Math.abs(s.roll) >= TILT_LIMIT || Math.abs(s.pitch) >= TILT_LIMIT,
        lowg: (s.flags & FLAG_LOW_G) !== 0,
      };
      for (const type of Object.keys(found)) {
        if (!found[type]) continue;
        if (meta.last[type] === undefined || s.t - meta.last[type] >= ALERT_MS) meta.events.push({ t: s.t, type });
        meta.last[type] = s.t;
      }
    }
  }

  async function write(drive, samples) {
    const db = await openDb();
    await new Promise((resolve, reject) => {
      const tx = db.transaction(["chunks", "meta"], "readwrite");
      tx.oncomplete = () => resolve();
      tx.onerror = tx.onabort = () => reject(tx.error);
      tx.objectStore("chunks").add({ drive, data: encode(samples) });
      const metaStore = tx.objectStore("meta");
      const get = metaStore.get(drive);
      get.onsuccess = () => {
        const meta = get.result || { drive, count: 0, events: [], last: {} };
        meta.count += samples.length;
        addEvents(meta, samples);
        metaStore.put(meta);
      };
    });
  }

  // 저장하지 못한 값은 버리지 않고 다음에 다시 시도한다.
  function flush() {
    const batches = [...pending];
    pending.clear();
    for (const [drive, samples] of batches) {
      chain = chain.then(async () => {
        try {
          await write(drive, samples);
          setFailed(false);
        } catch {
          setFailed(true);
          pending.set(drive, samples.concat(pending.get(drive) ?? []));
        }
      });
    }
    return chain;
  }

  // 한 운행의 센서 값을 모두 지운다. 진행 중인 저장이 끝난 뒤에 지워 다시 생기지 않게 한다.
  function remove(drive) {
    pending.delete(drive);
    const done = chain.then(async () => {
      pending.delete(drive);
      const db = await openDb();
      await new Promise((resolve, reject) => {
        const tx = db.transaction(["chunks", "meta"], "readwrite");
        tx.oncomplete = () => resolve();
        tx.onerror = tx.onabort = () => reject(tx.error);
        tx.objectStore("meta").delete(drive);
        const chunks = tx.objectStore("chunks");
        const keys = chunks.index("drive").getAllKeys(drive);
        keys.onsuccess = () => keys.result.forEach((key) => chunks.delete(key));
      });
    });
    chain = done.catch(() => {});
    return done;
  }

  function setFailed(value) {
    failed = value;
  }

  // 받은 시각은 몰려서 들어올 수 있어 장치 시각의 간격을 쓴다. 장치가 재시작하면 다시 맞춘다.
  function toPcTime(deviceMs, now) {
    if (!clock || deviceMs < clock.last || Math.abs(clock.base + deviceMs - now) > RESYNC_MS) {
      clock = { base: now - deviceMs, last: deviceMs };
    }
    clock.last = deviceMs;
    return clock.base + deviceMs;
  }

  let lastDrive = null;
  let lastT = -1;
  window.addEventListener("ble-reading", ({ detail }) => {
    const at = toPcTime(detail.ms, Date.now());
    const drive = window.getActiveDrive();
    if (drive === null) return;
    if (drive !== lastDrive) {
      lastDrive = drive;
      lastT = -1;
    }
    const t = Math.round(at - drive);
    if (t < 0) return; // 시작을 누르기 전에 잰 값
    // 시각을 다시 맞춰도 순서가 뒤집히지 않게 한다.
    lastT = Math.max(lastT + 1, t);
    if (!pending.has(drive)) pending.set(drive, []);
    pending.get(drive).push({ ...detail, t: lastT });
  });

  setInterval(flush, FLUSH_MS);
  window.addEventListener("pagehide", flush);
  document.addEventListener("visibilitychange", () => {
    if (document.visibilityState === "hidden") flush();
  });
  navigator.storage?.persist?.().catch(() => {});

  async function getMeta() {
    try {
      const db = await openDb();
      const all = await asPromise(db.transaction("meta").objectStore("meta").getAll());
      return new Map(all.map((meta) => [meta.drive, meta]));
    } catch {
      return new Map();
    }
  }

  async function getSamples(drive) {
    await flush();
    const db = await openDb();
    const chunks = await asPromise(db.transaction("chunks").objectStore("chunks").index("drive").getAll(drive));
    return chunks.flatMap((chunk) => decode(chunk.data)).sort((a, b) => a.t - b.t);
  }

  // 구간마다 Roll과 Pitch의 최댓값·최솟값을 남겨 순간 변화가 사라지지 않게 줄인다.
  // 그래프 형식 { t: 초, roll, pitch }로 바꾸고, 값이 없던 곳에는 null을 넣어 선을 끊는다.
  function toChart(samples, buckets = 300) {
    const points = [];
    let previous = null;
    for (const s of samples) {
      const t = s.t / 1000;
      const error = (s.flags & FLAG_SENSOR_ERROR) !== 0;
      if (previous !== null && s.t - previous > GAP_MS) points.push({ t: (previous + 1) / 1000, roll: null, pitch: null });
      points.push(error ? { t, roll: null, pitch: null } : { t, roll: s.roll, pitch: s.pitch });
      previous = s.t;
    }
    if (points.length <= buckets * 4) return points;

    const first = points[0].t;
    const span = points[points.length - 1].t - first || 1;
    const out = [];
    let index = -1;
    let group = [];
    const close = () => {
      if (group.length === 0) return;
      const keep = new Set();
      const valid = group.filter((p) => p.roll !== null);
      for (const key of ["roll", "pitch"]) {
        if (valid.length === 0) break;
        keep.add(valid.reduce((a, b) => (b[key] > a[key] ? b : a)));
        keep.add(valid.reduce((a, b) => (b[key] < a[key] ? b : a)));
      }
      const gap = group.find((p) => p.roll === null);
      if (gap) keep.add(gap);
      out.push(...group.filter((p) => keep.has(p)));
      group = [];
    };
    for (const p of points) {
      const bucket = Math.min(buckets - 1, Math.floor(((p.t - first) / span) * buckets));
      if (bucket !== index) {
        close();
        index = bucket;
      }
      group.push(p);
    }
    close();
    return out;
  }

  window.recorder = { flush, remove, getMeta, getSamples, toChart, hasFailed: () => failed };
})();
