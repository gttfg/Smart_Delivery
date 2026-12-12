"""모드 비교 실험 분석: record_run.py가 저장한 CSV로 결과표와 그래프를 만든다. 추가 설치 없음.

사용 예
    python tools/analyze_runs.py
    python tools/analyze_runs.py --runs experiments/runs --out experiments/report

기울기는 지면 기준 Roll·Pitch를 합친 크기 sqrt(roll² + pitch²) (deg)로 본다.
- 박스 최대: 외곽 센서(roll, pitch)의 최대 기울기
- 받침대 최대 / 평균: 받침대 센서(trayRoll, trayPitch)의 최대 / 평균 기울기
- 감쇠율: 받침대 최대 ÷ 박스 최대. 고정식은 1 근처, 작을수록 수평을 잘 유지한다
- 복귀 시간: 받침대 최대 기울기 뒤 받침대가 RECOVER_DEG 안으로 들어와 RECOVER_HOLD_S 동안 머물기까지 (s)

결과: <out>/results.md, 시험마다 <out>/<파일 이름>.svg, 동작마다 <out>/compare_<동작>.svg
"""
import argparse
import csv
import math
import pathlib
import re
import statistics
import sys

RECOVER_DEG = 2.0
RECOVER_HOLD_S = 0.5
NAME = re.compile(r"^(?P<date>\d{4}-\d{2}-\d{2})_(?P<motion>.+)_m(?P<mode>\d)_t(?P<trial>\d+)$")
MODE_NAMES = {0: "고정식", 1: "수평 유지", 2: "관성 보상", 3: "저크 보상"}


def tilt(roll, pitch):
    return math.hypot(roll, pitch)


def load(path):
    t, body, tray = [], [], []
    with path.open(encoding="utf-8") as f:
        for row in csv.DictReader(f):
            if not row.get("trayRoll"):
                continue  # 받침대 센서가 없는 줄
            t.append(int(row["ms"]) / 1000.0)
            body.append(tilt(float(row["roll"]), float(row["pitch"])))
            tray.append(tilt(float(row["trayRoll"]), float(row["trayPitch"])))
    if not t:
        return None
    t0 = t[0]
    return [x - t0 for x in t], body, tray


def recovery_time(t, tray):
    peak = max(range(len(tray)), key=lambda i: tray[i])
    if tray[peak] <= RECOVER_DEG:
        return 0.0
    start = None
    for i in range(peak, len(tray)):
        if tray[i] <= RECOVER_DEG:
            if start is None:
                start = i
            if t[i] - t[start] >= RECOVER_HOLD_S:
                return t[start] - t[peak]
        else:
            start = None
    return None  # 기록이 끝날 때까지 돌아오지 않았다


def metrics(t, body, tray):
    body_max = max(body)
    tray_max = max(tray)
    return {
        "body_max": body_max,
        "tray_max": tray_max,
        "tray_mean": statistics.fmean(tray),
        "ratio": tray_max / body_max if body_max > 0 else None,
        "recover": recovery_time(t, tray),
        "seconds": t[-1],
    }


def fmt(v, digits=2):
    return "-" if v is None else f"{v:.{digits}f}"


def svg_panel(t, body, tray, x0, y0, w, h, ymax, title):
    """박스(회색)와 받침대(파랑) 기울기를 시간축으로 그린다."""
    tmax = max(t[-1], 1e-6)

    def pts(values):
        return " ".join(f"{x0 + ti / tmax * w:.1f},{y0 + h - min(v, ymax) / ymax * h:.1f}"
                        for ti, v in zip(t, values))

    parts = [f'<rect x="{x0}" y="{y0}" width="{w}" height="{h}" fill="none" stroke="#ccc"/>',
             f'<text x="{x0}" y="{y0 - 6}" font-size="13">{title}</text>']
    for deg in range(0, int(ymax) + 1, 5):
        y = y0 + h - deg / ymax * h
        parts.append(f'<line x1="{x0}" y1="{y:.1f}" x2="{x0 + w}" y2="{y:.1f}" stroke="#eee"/>')
        parts.append(f'<text x="{x0 - 6}" y="{y + 4:.1f}" font-size="10" text-anchor="end">{deg}°</text>')
    parts.append(f'<text x="{x0 + w}" y="{y0 + h + 14}" font-size="10" text-anchor="end">{tmax:.0f} s</text>')
    parts.append(f'<polyline points="{pts(body)}" fill="none" stroke="#999" stroke-width="1.5"/>')
    parts.append(f'<polyline points="{pts(tray)}" fill="none" stroke="#1f6fd1" stroke-width="1.8"/>')
    return parts


def svg_doc(panels, height):
    legend = ('<text x="60" y="18" font-size="12"><tspan fill="#999">— 박스 기울기</tspan>'
              '  <tspan fill="#1f6fd1">— 받침대 기울기</tspan>  (deg)</text>')
    body = "\n".join(p for panel in panels for p in panel)
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="720" height="{height}" '
            f'font-family="sans-serif">\n<rect width="100%" height="100%" fill="white"/>\n{legend}\n{body}\n</svg>\n')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--runs", default="experiments/runs")
    ap.add_argument("--out", default="experiments/report")
    args = ap.parse_args()

    runs = []
    for path in sorted(pathlib.Path(args.runs).glob("*.csv")):
        m = NAME.match(path.stem)
        if not m:
            print(f"이름 형식이 달라 건너뜀: {path.name}")
            continue
        data = load(path)
        if data is None:
            print(f"받침대 데이터가 없어 건너뜀: {path.name}")
            continue
        runs.append({"path": path, "motion": m["motion"], "mode": int(m["mode"]),
                     "trial": int(m["trial"]), "data": data, **metrics(*data)})
    if not runs:
        sys.exit(f"분석할 파일이 없습니다: {args.runs}")

    out = pathlib.Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    ymax = max(5.0, math.ceil(max(max(r["body_max"], r["tray_max"]) for r in runs) / 5) * 5)

    for r in runs:
        t, body, tray = r["data"]
        title = f'{r["motion"]} · {MODE_NAMES.get(r["mode"], r["mode"])} · {r["trial"]}회'
        (out / f'{r["path"].stem}.svg').write_text(
            svg_doc([svg_panel(t, body, tray, 60, 50, 620, 200, ymax, title)], 290), encoding="utf-8")

    motions = sorted({r["motion"] for r in runs})
    lines = ["# 모드 비교 결과", "",
             "기울기는 지면 기준 Roll·Pitch를 합친 크기 (deg). 감쇠율 = 받침대 최대 ÷ 박스 최대. "
             f"복귀 시간은 받침대가 {RECOVER_DEG:.0f}° 안으로 돌아와 {RECOVER_HOLD_S}초 머물기까지 (s), "
             "'-'는 기록 안에 돌아오지 않음.", "",
             "## 동작별 평균", "",
             "| 동작 | 모드 | 횟수 | 박스 최대 | 받침대 최대 | 받침대 평균 | 감쇠율 | 복귀 시간 |",
             "| --- | --- | --- | --- | --- | --- | --- | --- |"]
    for motion in motions:
        for mode in sorted({r["mode"] for r in runs if r["motion"] == motion}):
            group = [r for r in runs if r["motion"] == motion and r["mode"] == mode]

            def avg(key):
                vals = [r[key] for r in group if r[key] is not None]
                return statistics.fmean(vals) if vals else None
            lines.append(f'| {motion} | {MODE_NAMES.get(mode, mode)} | {len(group)} | {fmt(avg("body_max"))} | '
                         f'{fmt(avg("tray_max"))} | {fmt(avg("tray_mean"))} | {fmt(avg("ratio"))} | {fmt(avg("recover"))} |')

        # 동작마다 모드별 첫 시험을 위아래로 나란히 그린다.
        firsts = [min((r for r in runs if r["motion"] == motion and r["mode"] == mode), key=lambda r: r["trial"])
                  for mode in sorted({r["mode"] for r in runs if r["motion"] == motion})]
        panels = [svg_panel(*r["data"], 60, 50 + i * 250, 620, 200, ymax,
                            f'{motion} · {MODE_NAMES.get(r["mode"], r["mode"])} · {r["trial"]}회')
                  for i, r in enumerate(firsts)]
        (out / f"compare_{motion}.svg").write_text(svg_doc(panels, 40 + 250 * len(panels)), encoding="utf-8")

    lines += ["", "## 시험별", "",
              "| 파일 | 길이 (s) | 박스 최대 | 받침대 최대 | 받침대 평균 | 감쇠율 | 복귀 시간 | 그래프 |",
              "| --- | --- | --- | --- | --- | --- | --- | --- |"]
    for r in runs:
        stem = r["path"].stem
        lines.append(f'| {stem} | {r["seconds"]:.1f} | {fmt(r["body_max"])} | {fmt(r["tray_max"])} | '
                     f'{fmt(r["tray_mean"])} | {fmt(r["ratio"])} | {fmt(r["recover"])} | [svg](./{stem}.svg) |')
    lines += ["", "## 비교 그래프", ""]
    lines += [f"- {m}: [compare_{m}.svg](./compare_{m}.svg)" for m in motions]
    (out / "results.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"결과: {out / 'results.md'} (시험 {len(runs)}개, 동작 {len(motions)}개)")


if __name__ == "__main__":
    main()
