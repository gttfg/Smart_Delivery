"""저장소 검사: 문서 링크, 필수 파일, rules.md와 스케치의 계약 일치."""
import re
import sys
from pathlib import Path
from urllib.parse import unquote

ROOT = Path(__file__).resolve().parent.parent
RULES = "docs/rules.md"
SKETCH = "hardware-control/Phase1Sensor/Phase1Sensor.ino"
BLE_LINK = "hardware-control/Phase1Sensor/BleLink.h"
CONTROL_LINK = "hardware-control/SmartDeliveryBox/BleLink.h"
REQUIRED = [
    "README.md", "AGENTS.md", "CLAUDE.md", "docs/product.md", RULES,
    "docs/architecture.md", "docs/plan.md", "docs/decisions.md", SKETCH, BLE_LINK,
    "sensor-web/index.html", "sensor-web/history.html",
    "sensor-web/styles.css", "sensor-web/app.js", "sensor-web/ble.js",
    "sensor-web/view.js", "sensor-web/recorder.js",
    "sensor-web/history.js", "sensor-web/slider.js",
    "sensor-web/drive-samples.js", "sensor-web/tilt-chart.js",
]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def check_links():
    errors = []
    for md in sorted(ROOT.rglob("*.md")):
        if ".git" in md.relative_to(ROOT).parts:
            continue
        text = md.read_text(encoding="utf-8")
        text = re.sub(r"```.*?```|<!--.*?-->", "", text, flags=re.S)
        links = re.findall(r"\]\(([^)\s]+)\)", text)
        links += re.findall(r'src="([^"]+)"', text)
        for link in links:
            if re.match(r"[a-z]+:|#", link):
                continue
            target = md.parent / unquote(link.split("#")[0])
            if not target.exists():
                errors.append(f"{md.relative_to(ROOT).as_posix()}: 없는 링크 {link}")
    return errors


def check_contract():
    errors = []
    rules, sketch = read(RULES), read(SKETCH)
    documented = dict(re.findall(r"^\| `([A-Z_]+)` \| ([\d.]+) \|", rules, re.M))
    coded = dict(re.findall(
        r"^const (?:float|unsigned long) ([A-Z_]+) = ([\d.]+)(?:f|UL)?;", sketch, re.M))
    if not documented or not coded:
        errors.append("기준값을 읽지 못함")
    for name in sorted(documented.keys() | coded.keys()):
        doc, code = documented.get(name), coded.get(name)
        if doc is None or code is None or float(doc) != float(code):
            errors.append(f"기준값 불일치 {name}: 문서 {doc}, 코드 {code}")
    chart = re.search(r"const TILT_LIMIT = ([\d.]+);", read("sensor-web/tilt-chart.js"))
    if not chart or float(chart.group(1)) != float(documented.get("TILT_LIMIT", "nan")):
        errors.append("TILT_LIMIT가 문서와 기울기 그래프에서 다름")
    ble, link = read("sensor-web/ble.js"), read(BLE_LINK)
    for name in ("SERVICE_UUID", "TX_UUID"):
        board = re.search(rf'{name}\[\] = "([^"]+)"', link)
        web = re.search(rf'{name} = "([^"]+)"', ble)
        if not board or not web or board.group(1) != web.group(1) or board.group(1) not in rules:
            errors.append(f"{name}가 스케치, 대시보드, 문서에서 다름")
    for name in ("PACKET_VERSION", "FLAG_IMPACT", "FLAG_LOW_G", "FLAG_SENSOR_ERROR"):
        board = re.search(rf"{name} = (\w+);", link)
        web = re.search(rf"{name} = (\w+);", ble)
        if not board or not web or int(board.group(1), 0) != int(web.group(1), 0):
            errors.append(f"{name}가 스케치와 대시보드에서 다름")
    # 능동 제어 스케치: 센서 묶음은 1차와 같고, 제어 상태·명령 특성이 더 있다.
    control = read(CONTROL_LINK)
    for name in ("SERVICE_UUID", "TX_UUID", "STATE_UUID", "CMD_UUID"):
        board = re.search(rf'{name}\[\] = "([^"]+)"', control)
        web = re.search(rf'{name} = "([^"]+)"', ble)
        if not board or not web or board.group(1) != web.group(1) or board.group(1) not in rules:
            errors.append(f"{name}가 능동 제어 스케치, 대시보드, 문서에서 다름")
    board = re.search(r"STATE_VERSION = (\w+);", control)
    web = re.search(r"STATE_VERSION = (\w+);", ble)
    if not board or not web or int(board.group(1), 0) != int(web.group(1), 0):
        errors.append("STATE_VERSION이 능동 제어 스케치와 대시보드에서 다름")
    size = re.search(r"sizeof\(BleState\) == (\d+)", control)
    if not size or f"STATE_BYTES = {size.group(1)};" not in ble:
        errors.append("제어 상태 크기가 능동 제어 스케치와 대시보드에서 다름")
    size = re.search(r"sizeof\(BlePacket\) == (\d+)", link)
    if not size or f"PACKET_BYTES = {size.group(1)};" not in ble:
        errors.append("BLE 묶음 크기가 스케치와 대시보드에서 다름")
    recorder = read("sensor-web/recorder.js")
    for file, text in (("ble.js", ble), ("recorder.js", recorder)):
        for name in ("TILT_LIMIT", "ALERT_MS"):
            web = re.search(rf"{name} = ([\d.]+);", text)
            if not web or float(web.group(1)) != float(documented.get(name, "nan")):
                errors.append(f"{name}가 문서와 {file}에서 다름")
    for name in ("FLAG_IMPACT", "FLAG_LOW_G", "FLAG_SENSOR_ERROR"):
        if re.search(rf"{name} = \w+;", recorder).group() != re.search(rf"{name} = \w+;", ble).group():
            errors.append(f"{name}가 ble.js와 recorder.js에서 다름")
    csv = re.search(r"```csv\n(.+)\n```", rules)
    header = re.search(r'F\("(ms,[^"]+)"\)', sketch)
    if not csv or not header or csv.group(1) != header.group(1):
        errors.append("CSV 헤더가 문서와 코드에서 다름")
    # 능동 제어 스케치의 CSV 헤더: 문서 9절, 스케치, 기록 스크립트가 같아야 한다.
    control_csv = re.search(r"```text\n(ms,mode,roll,pitch,trayRoll[^\n]+)\n```", rules)
    control_header = re.search(r'F\("(ms,mode,roll,pitch,trayRoll[^"]+)"\)', read("hardware-control/SmartDeliveryBox/SmartDeliveryBox.ino"))
    recorder_header = re.search(r'HEADER = \(([^)]+)\)', read("tools/record_run.py"))
    recorder_text = "".join(re.findall(r'"([^"]*)"', recorder_header.group(1))) if recorder_header else None
    if not control_csv or not control_header or control_csv.group(1) != control_header.group(1) \
            or control_csv.group(1) != recorder_text:
        errors.append("능동 제어 CSV 헤더가 문서, 스케치, 기록 스크립트에서 다름")
    baud = re.search(r"(\d+) baud", rules)
    begin = re.search(r"Serial\.begin\((\d+)\)", sketch)
    if not baud or not begin or baud.group(1) != begin.group(1):
        errors.append("시리얼 속도가 문서와 코드에서 다름")
    return errors


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    errors = [f"필수 파일 없음: {p}" for p in REQUIRED if not (ROOT / p).is_file()]
    if not errors:
        if len(read("AGENTS.md").splitlines()) > 200:
            errors.append("AGENTS.md가 200줄을 넘음")
        if read("CLAUDE.md").strip() != "@AGENTS.md":
            errors.append("CLAUDE.md는 @AGENTS.md 한 줄이어야 함")
        errors += check_links() + check_contract()
    for error in errors:
        print(f"실패: {error}")
    if errors:
        return 1
    print("통과: 필수 파일, 문서 링크, 데이터 계약")
    return 0


if __name__ == "__main__":
    sys.exit(main())
