"""모드 비교 실험 기록: SmartDeliveryBox 스케치의 시리얼 CSV를 시험 하나마다 파일로 저장한다.

사용 예
    python tools/record_run.py --port COM5 --mode 0 --motion tilt-roll --trial 1
    python tools/record_run.py --port COM5 --mode 1 --motion tilt-roll --trial 1

- 모드 숫자를 보내 서보를 켠다. 보드가 기준을 잡을 때까지 기다린 뒤 기록을 시작한다
  (박스를 들고 가만히 있는다. 보드 LED가 꺼지면 기준이 잡힌 것이다).
- --no-command를 주면 명령을 보내지 않고 지금 상태를 기록만 한다.
- 포트를 열 때 보드가 다시 켜지지 않도록 DTR/RTS를 끈다.
- 저장: experiments/runs/<날짜>_<동작>_m<모드>_t<번호>.csv (CSV 형식은 docs/rules.md 9절)

pyserial이 필요하다: python -m pip install pyserial
"""
import argparse
import datetime
import pathlib
import sys
import time

HEADER = ("ms,mode,roll,pitch,trayRoll,trayPitch,linX_g,linY_g,A_g,"
          "targetRoll,targetPitch,servoRoll,servoPitch,impact,sim,trayAx_g,trayAy_g")
COLUMNS = len(HEADER.split(","))
REFERENCE_TIMEOUT_S = 40


def beep(freq, ms):
    """기록 시작과 끝을 소리로 알린다. 소리를 낼 수 없으면 넘어간다."""
    try:
        import winsound
        winsound.Beep(freq, ms)
    except Exception:
        print("\a", end="", flush=True)


def open_port(name):
    try:
        import serial
    except ImportError:
        sys.exit("pyserial이 없습니다: python -m pip install pyserial")
    port = serial.Serial()
    port.port = name
    port.baudrate = 115200
    port.timeout = 0.2
    port.dtr = False  # 열 때 보드가 리셋되지 않게 한다
    port.rts = False
    port.open()
    return port


def lines(port):
    """시리얼에서 한 줄씩 읽는다. 읽을 것이 없으면 None."""
    raw = port.readline()
    if not raw:
        return None
    return raw.decode("utf-8", errors="replace").strip()


def wait_reference(port):
    print("기준을 기다립니다. 박스를 들고 가만히 계세요. 화면에 '지금 시작'이 뜨면 기준이 잡힌 것입니다.")
    end = time.time() + REFERENCE_TIMEOUT_S
    while time.time() < end:
        line = lines(port)
        if not line or not line.startswith("#"):
            continue
        if "level reference set" in line:
            print(line)
            return True
        if "cannot level" in line or "not ready" in line or "error" in line:
            print(line)
            return False
    print("기준이 잡히지 않았습니다 (시간 초과).")
    return False


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", required=True, help="예: COM5")
    ap.add_argument("--mode", type=int, choices=[0, 1, 2, 3], required=True, help="0 고정식, 1 수평 유지")
    ap.add_argument("--motion", required=True, help="동작 이름, 예: tilt-roll, sway, quick, lift")
    ap.add_argument("--trial", type=int, default=1)
    ap.add_argument("--seconds", type=float, default=15.0, help="기록 시간 (s)")
    ap.add_argument("--out", default="experiments/runs")
    ap.add_argument("--no-command", action="store_true", help="모드 명령을 보내지 않고 기록만 한다")
    args = ap.parse_args()

    out_dir = pathlib.Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)
    stamp = datetime.date.today().isoformat()
    path = out_dir / f"{stamp}_{args.motion}_m{args.mode}_t{args.trial}.csv"
    if path.exists():
        sys.exit(f"이미 있습니다: {path} (--trial 번호를 바꾸세요)")

    port = open_port(args.port)
    try:
        time.sleep(0.3)
        port.reset_input_buffer()
        if not args.no_command:
            port.write(str(args.mode).encode())
            if not wait_reference(port):  # 고정식도 받침대를 수평에 맞춘 뒤 고정한다
                sys.exit("기록하지 않았습니다.")
        port.reset_input_buffer()
        print("=" * 40)
        print(f">>> 지금 시작! {args.seconds:.0f}초 동안 '{args.motion}' 동작을 하세요 <<<")
        print("=" * 40, flush=True)
        beep(1200, 400)
        rows, notes = [], []
        end = time.time() + args.seconds
        left = int(args.seconds)
        while time.time() < end:
            remain = int(end - time.time()) + 1
            if remain < left:
                left = remain
                print(f"  남은 시간 {left}초", flush=True)
            line = lines(port)
            if not line:
                continue
            if line.startswith("#"):
                if not line.startswith("# rate"):
                    notes.append(line)
                continue
            fields = line.split(",")
            if len(fields) == COLUMNS and fields[0].isdigit() and fields[1] == str(args.mode):
                rows.append(line)
    finally:
        port.close()

    beep(600, 600)
    print(">>> 기록 끝. 멈춰도 됩니다. <<<", flush=True)

    if not rows:
        sys.exit("받은 데이터가 없습니다. 보드 상태와 모드를 확인하세요.")
    path.write_text(HEADER + "\n" + "\n".join(rows) + "\n", encoding="utf-8")
    print(f"저장: {path} ({len(rows)}줄)")
    for note in notes:
        print("  보드 알림:", note)
    if any("error" in n or "cannot" in n or "servos off" in n for n in notes):
        print("  기록 중 오류나 서보 정지가 있었습니다. 이 시험은 다시 하는 것이 좋습니다.")


if __name__ == "__main__":
    main()
