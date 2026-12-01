// 운행별 기울기 그래프. 데이터 형식은 drive-samples.js를 따른다.
(() => {
  "use strict";

  const TILT_LIMIT = 15; // docs/rules.md의 TILT_LIMIT와 같아야 한다 (deg)
  const SERIES = [
    { key: "roll", name: "Roll (좌우)" },
    { key: "pitch", name: "Pitch (앞뒤)" },
  ];
  const SVG_NS = "http://www.w3.org/2000/svg";
  const LABEL_GAP_PX = 64; // 이벤트 이름이 겹치지 않게 하는 최소 간격

  function svg(tag, attrs, parent, text) {
    const el = document.createElementNS(SVG_NS, tag);
    for (const [name, value] of Object.entries(attrs)) el.setAttribute(name, value);
    if (text !== undefined) el.textContent = text;
    if (parent) parent.append(el);
    return el;
  }

  function html(tag, className, parent, text) {
    const el = document.createElement(tag);
    if (className) el.className = className;
    if (text !== undefined) el.textContent = text;
    if (parent) parent.append(el);
    return el;
  }

  const formatTime = (sec) =>
    `${String(Math.floor(sec / 60)).padStart(2, "0")}:${String(Math.floor(sec % 60)).padStart(2, "0")}`;
  const formatAngle = (value) =>
    Number.isFinite(value) ? `${value < 0 ? "−" : ""}${Math.abs(value).toFixed(1)}°` : "측정값 없음";

  // 눈금이 5칸을 넘지 않는 간격(초)
  function timeStep(durationSec) {
    const steps = [5, 10, 30, 60, 120, 300, 600, 1200, 1800, 3600];
    return steps.find((step) => durationSec / step <= 5) ?? Math.ceil(durationSec / 18000) * 3600;
  }

  function peakOf(samples, key) {
    return samples.reduce(
      (best, s) => (Number.isFinite(s[key]) && (!best || Math.abs(s[key]) > Math.abs(best[key])) ? s : best),
      null
    );
  }

  function renderTiltChart(root, data) {
    const { durationSec, events } = data;
    const samples = data.samples.filter((s) => Number.isFinite(s.t)).sort((a, b) => a.t - b.t);
    root.replaceChildren();
    if (!samples.length || !(durationSec > 0)) {
      html("p", "tilt-empty", root, "표시할 기울기 데이터가 없습니다.");
      return;
    }

    const legend = html("div", "tilt-legend", root);
    for (const { key, name } of SERIES) {
      html("i", `tilt-key ${key}`, html("span", "", legend)).after(name);
    }
    html("i", "tilt-key limit", html("span", "", legend)).after(`경고 ±${TILT_LIMIT}°`);

    const plot = html("div", "tilt-plot", root);
    const peaks = SERIES.map(({ key, name }) => ({ key, name, sample: peakOf(samples, key) })).filter((p) => p.sample);
    plot.tabIndex = 0;
    plot.setAttribute("role", "group");
    plot.setAttribute(
      "aria-label",
      "시간에 따른 기울기 그래프. " +
        peaks.map((p) => `${p.name} 최대 ${formatAngle(p.sample[p.key])}, ${formatTime(p.sample.t)}`).join(". ") +
        ". 좌우 화살표 키로 값을 확인할 수 있습니다."
    );
    const tooltip = html("div", "tilt-tooltip", plot);
    tooltip.setAttribute("role", "status");
    tooltip.hidden = true;

    // 값을 모두 볼 수 있는 표
    const details = html("details", "tilt-table", root);
    html("summary", "", details, "표로 보기");
    const scroll = html("div", "tilt-table-scroll", details);
    scroll.tabIndex = 0;
    scroll.setAttribute("role", "region");
    scroll.setAttribute("aria-label", "기울기 데이터 표");
    const table = html("table", "", scroll);
    const headRow = html("tr", "", html("thead", "", table));
    for (const title of ["시각", ...SERIES.map((s) => s.name), "이벤트"]) {
      html("th", "", headRow, title).scope = "col";
    }
    const body = html("tbody", "", table);
    const nearestRow = new Map();
    for (const e of events) {
      const i = samples.reduce((best, s, k) => (Math.abs(s.t - e.t) < Math.abs(samples[best].t - e.t) ? k : best), 0);
      nearestRow.set(i, [...(nearestRow.get(i) ?? []), e.label]);
    }
    for (const [i, s] of samples.entries()) {
      const row = html("tr", "", body);
      html("td", "", row, formatTime(s.t));
      for (const { key } of SERIES) html("td", "", row, formatAngle(s[key]));
      html("td", "", row, (nearestRow.get(i) ?? []).join(", "));
    }

    const largest = Math.max(...peaks.map((p) => Math.abs(p.sample[p.key])), 0);
    const yMax = Math.max(30, Math.ceil(largest / TILT_LIMIT) * TILT_LIMIT);
    // 값이 크면 눈금을 성기게 하되 경고선은 항상 표시한다.
    const yStep = yMax <= 45 ? TILT_LIMIT : yMax <= 90 ? 30 : 60;
    const eventWindow = Math.min(4, Math.max(0.5, durationSec / 200));
    let chart = null;
    let selected = null;

    function draw() {
      const width = Math.floor(plot.clientWidth);
      if (width < 120) return;
      plot.querySelector("svg")?.remove();
      const height = Math.max(150, Math.floor(plot.clientHeight)); // 높이는 styles.css의 .tilt-plot이 정한다.
      const m = { top: 34, right: 12, bottom: 28, left: 38 };
      const x = (t) => m.left + (t / durationSec) * (width - m.left - m.right);
      const y = (v) => m.top + ((yMax - v) / (2 * yMax)) * (height - m.top - m.bottom);
      const root = svg("svg", { width, height, viewBox: `0 0 ${width} ${height}`, "aria-hidden": "true" });

      for (let v = -yMax; v <= yMax; v += TILT_LIMIT) {
        const isLimit = Math.abs(v) === TILT_LIMIT;
        if (!isLimit && v % yStep !== 0) continue;
        svg("line", { class: isLimit ? "limit" : "grid", x1: m.left, x2: width - m.right, y1: y(v), y2: y(v) }, root);
        svg("text", { class: "axis", x: m.left - 8, y: y(v) + 4, "text-anchor": "end" }, root, `${v < 0 ? "−" : ""}${Math.abs(v)}°`);
      }

      const step = timeStep(durationSec);
      const ticks = [];
      for (let t = 0; t < durationSec; t += step) ticks.push(t);
      const last = ticks[ticks.length - 1];
      if (ticks.length > 1 && x(durationSec) - x(last) < 70) ticks.pop();
      ticks.push(durationSec);
      ticks.forEach((t, i) => {
        const anchor = i === 0 ? "start" : i === ticks.length - 1 ? "end" : "middle";
        svg("text", { class: "axis", x: x(t), y: height - 8, "text-anchor": anchor }, root, formatTime(t));
      });

      let labelEnd = -Infinity;
      for (const e of [...events].sort((p, q) => p.t - q.t)) {
        svg("line", { class: "event-line", x1: x(e.t), x2: x(e.t), y1: m.top - 8, y2: height - m.bottom }, root);
        svg("circle", { class: `event-mark ${e.type}`, cx: x(e.t), cy: m.top - 8, r: 5 }, root);
        if (x(e.t) - labelEnd < LABEL_GAP_PX) continue; // 이름은 툴팁과 표에 있다
        labelEnd = x(e.t);
        const px = Math.min(width - 30, Math.max(30, x(e.t)));
        svg("text", { class: "event-label", x: px, y: m.top - 19, "text-anchor": "middle" }, root, e.label);
      }

      for (const { key } of SERIES) {
        let path = "";
        let pen = false;
        for (const s of samples) {
          if (!Number.isFinite(s[key])) {
            pen = false;
            continue;
          }
          path += `${pen ? "L" : "M"}${x(s.t).toFixed(1)} ${y(s[key]).toFixed(1)}`;
          pen = true;
        }
        svg("path", { class: `series ${key}`, d: path }, root);
      }

      const peakLabels = [...peaks]
        .sort((p, q) => p.sample.t - q.sample.t)
        .map(({ key, sample }, i) => {
          const value = sample[key];
          const px = x(sample.t);
          svg("circle", { class: `dot ${key}`, cx: px, cy: y(value), r: 4 }, root);
          const label = svg(
            "text",
            { class: "peak", y: y(value) + (value < 0 ? 15 : -7) },
            root,
            `${key === "roll" ? "Roll" : "Pitch"} ${formatAngle(value)}`
          );
          return { label, px, preferLeft: i === 0 && peaks.length > 1 };
        });

      const cursor = svg("g", { class: "cursor", visibility: "hidden" }, root);
      const line = svg("line", { y1: m.top, y2: height - m.bottom }, cursor);
      const dots = SERIES.map(({ key }) => ({ key, el: svg("circle", { class: `dot ${key}`, r: 4 }, cursor) }));
      plot.prepend(root);
      placePeakLabels(peakLabels, m.left, width - m.right);
      chart = { x, y, m, width, height: plot.clientHeight, cursor, line, dots };
      if (selected !== null) select(selected);
    }

    // 서로 다른 쪽으로 놓고, 자리가 없거나 겹치면 생략한다(값은 툴팁과 표에 있다).
    function placePeakLabels(items, min, max) {
      const placed = [];
      for (const { label, px, preferLeft } of items) {
        const spot = (preferLeft ? [-1, 1] : [1, -1]).some((side) => {
          label.setAttribute("x", px + side * 9);
          label.setAttribute("text-anchor", side < 0 ? "end" : "start");
          const box = label.getBBox();
          const fits = box.x >= min && box.x + box.width <= max;
          const free = placed.every(
            (p) =>
              box.x > p.x + p.width || p.x > box.x + box.width || box.y > p.y + p.height || p.y > box.y + box.height
          );
          if (fits && free) placed.push(box);
          return fits && free;
        });
        if (!spot) label.remove();
      }
    }

    function nearest(t) {
      return samples.reduce((best, s, i) => (Math.abs(s.t - t) < Math.abs(samples[best].t - t) ? i : best), 0);
    }

    function select(index) {
      if (!chart) return;
      selected = Math.min(samples.length - 1, Math.max(0, index));
      const s = samples[selected];
      const px = chart.x(s.t);
      chart.line.setAttribute("x1", px);
      chart.line.setAttribute("x2", px);
      for (const { key, el } of chart.dots) {
        const valid = Number.isFinite(s[key]);
        el.setAttribute("visibility", valid ? "inherit" : "hidden");
        if (valid) {
          el.setAttribute("cx", px);
          el.setAttribute("cy", chart.y(s[key]));
        }
      }
      chart.cursor.setAttribute("visibility", "visible");

      tooltip.replaceChildren();
      const near = events.find((e) => Math.abs(e.t - s.t) <= eventWindow);
      html("div", "tilt-tooltip-time", tooltip, formatTime(s.t) + (near ? ` · ${near.label}` : ""));
      for (const { key, name } of SERIES) {
        const row = html("div", "tilt-tooltip-row", tooltip);
        html("i", `tilt-key ${key}`, row);
        html("strong", "", row, formatAngle(s[key]));
        html("span", "", row, name);
        if (Math.abs(s[key]) >= TILT_LIMIT) html("em", "", row, "경고");
      }
      tooltip.hidden = false;
      const w = tooltip.offsetWidth;
      const left = px + 14 + w <= chart.width ? px + 14 : px - 14 - w;
      tooltip.style.left = `${Math.max(0, Math.min(chart.width - w, left))}px`;
    }

    function clear() {
      selected = null;
      tooltip.hidden = true;
      chart?.cursor.setAttribute("visibility", "hidden");
    }

    function selectAt(event) {
      if (!chart) return;
      const px = event.clientX - plot.getBoundingClientRect().left;
      const inner = chart.width - chart.m.left - chart.m.right;
      select(nearest(((px - chart.m.left) / inner) * durationSec));
    }

    plot.addEventListener("pointermove", selectAt);
    plot.addEventListener("pointerdown", selectAt);
    plot.addEventListener("pointerleave", (event) => {
      if (event.pointerType === "mouse") clear();
    });
    plot.addEventListener("blur", clear);
    plot.addEventListener("keydown", (event) => {
      const moves = { ArrowLeft: -1, ArrowRight: 1, PageUp: -10, PageDown: 10 };
      if (event.key in moves) select(selected === null ? 0 : selected + moves[event.key]);
      else if (event.key === "Home") select(0);
      else if (event.key === "End") select(samples.length - 1);
      else if (event.key === "Escape") clear();
      else return;
      event.preventDefault();
    });

    draw();
    new ResizeObserver(() => {
      requestAnimationFrame(() => {
        if (!chart || Math.floor(plot.clientWidth) !== chart.width || plot.clientHeight !== chart.height) draw();
      });
    }).observe(plot);
  }

  window.renderTiltChart = renderTiltChart;
  window.timeStep = timeStep; // history.js의 타임라인도 같은 눈금을 쓴다
})();
