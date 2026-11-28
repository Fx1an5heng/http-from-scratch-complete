"""Start the app with temporary MySQL and either a mock model or DeepSeek."""

import argparse
import contextlib
import http.client
import http.server
import json
import os
import pathlib
import signal
import ssl
import sys
import threading
import time

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests" / "integration"))
from mysql_fixture import mysql_environment
from test_study_app import run_server
from unittest.mock import patch


class Model(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_POST(self):
        payload = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        segments = ["演示回复。", "这条消息经过了模型请求、HTTP 流式回包和 MySQL 持久化。\n",
                    "你的问题：" + payload["messages"][-1]["content"]]
        if not payload["stream"]:
            body = json.dumps({"choices": [{"message": {"content": "".join(segments)}}]}).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream")
        self.end_headers()
        try:
            for part in segments:
                packet = json.dumps({"choices": [{"delta": {"content": part}}]}, ensure_ascii=False)
                self.wfile.write(("data: " + packet + "\n\n").encode())
                self.wfile.flush()
                time.sleep(0.15)
            self.wfile.write(b"data: [DONE]\n\n")
        except (BrokenPipeError, ConnectionResetError):
            pass


@contextlib.contextmanager
def mock_model():
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Model) as model:
        worker = threading.Thread(target=model.serve_forever)
        worker.start()
        try:
            yield {"AI_DEEPSEEK_URL": f"http://127.0.0.1:{model.server_port}/chat",
                   "AI_DEEPSEEK_API_KEY": "fixture-only", "AI_DEEPSEEK_API_KEY_FILE": "",
                   "AI_DEEPSEEK_MODEL": "demo-fixture"}
        finally:
            model.shutdown()
            worker.join()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=pathlib.Path, default=ROOT / "build" / "debug")
    parser.add_argument("--port", type=int, default=8080)
    parser.add_argument("--deepseek", action="store_true", help="Call DeepSeek with your configured API key")
    parser.add_argument("--tls-cert", type=pathlib.Path, help="Serve native HTTPS with this certificate chain")
    parser.add_argument("--tls-key", type=pathlib.Path, help="PEM private key for the HTTPS certificate")
    parser.add_argument("--tls-ca", type=pathlib.Path, help="CA for the readiness probe (defaults to --tls-cert)")
    args = parser.parse_args()
    if bool(args.tls_cert) != bool(args.tls_key) or (args.tls_ca and not args.tls_cert):
        parser.error("Set both --tls-cert and --tls-key for HTTPS")
    if args.deepseek and not any(os.environ.get(name) for name in
                                 ("AI_DEEPSEEK_API_KEY", "AI_DEEPSEEK_API_KEY_FILE")):
        parser.error("Set AI_DEEPSEEK_API_KEY or AI_DEEPSEEK_API_KEY_FILE first")
    app = args.build.resolve() / "tcp_server"
    if not app.is_file():
        parser.error(f"Build tcp_server in {args.build} first")
    mode = "DeepSeek API" if args.deepseek else "local Mock model"
    model = contextlib.nullcontext({}) if args.deepseek else mock_model()
    origin = f"{'https' if args.tls_cert else 'http'}://127.0.0.1:{args.port}"
    tls_config = {}
    ready = None
    if args.tls_cert:
        trust = ssl.create_default_context(cafile=str(args.tls_ca or args.tls_cert))
        tls_config = {"HTTP_ORIGIN": origin, "HTTP_TRUST_PROXY": "0",
                      "HTTP_TLS_CERT": str(args.tls_cert.resolve()), "HTTP_TLS_KEY": str(args.tls_key.resolve())}

        def ready():
            with contextlib.closing(http.client.HTTPSConnection("127.0.0.1", args.port,
                                                               context=trust, timeout=1)) as conn:
                conn.request("GET", "/healthz")
                response = conn.getresponse()
                return response.status == 200 and response.read() == b"ok\n"

    with mysql_environment() as env, model as config:
        for name in ("AI_URL", "AI_RAG_URL", "AI_TOOLS_URL"):
            config[name] = config[name + "_FILE"] = ""
        if not args.deepseek:
            config["AI_DEEPSEEK_URL_FILE"] = config["AI_DEEPSEEK_MODEL_FILE"] = ""
        try:
            with patch.dict("os.environ", env), run_server(str(app), args.port, config | tls_config, ready=ready):
                print(f"Open {origin}/ ({mode}). Ctrl+C stops the demo.", flush=True)
                stop = threading.Event()
                previous = signal.signal(signal.SIGTERM, lambda *_: stop.set())
                try:
                    stop.wait()
                finally:
                    signal.signal(signal.SIGTERM, previous)
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
