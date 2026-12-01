"""대시보드 로컬 서버. 브라우저가 옛 파일을 섞어 쓰지 않게 캐시를 끈다."""
import functools
import http.server
import sys
from pathlib import Path

HOST = "127.0.0.1"
PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8000
ROOT = Path(__file__).resolve().parent.parent / "sensor-web"


class Handler(http.server.SimpleHTTPRequestHandler):
    def send_head(self):
        # 조건부 요청(304)도 쓰지 않고 항상 현재 파일을 보낸다.
        del self.headers["If-Modified-Since"]
        return super().send_head()

    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()


if __name__ == "__main__":
    handler = functools.partial(Handler, directory=str(ROOT))
    with http.server.ThreadingHTTPServer((HOST, PORT), handler) as server:
        print(f"http://{HOST}:{PORT}", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass
