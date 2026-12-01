import contextlib
import http.client
import json
import os
import pathlib
import secrets
import shutil
import ssl
import subprocess
import sys
import tempfile

from test_features import mock_provider, until
from test_study_app import free_port, run_server


def main():
    native = sys.argv[2:] == ["native"]
    executable = os.environ.get("STUDY_CADDY_BIN") or shutil.which("caddy")
    if (not native and not executable) or not os.environ.get("MYSQL_TEST_USER") or not os.environ.get("MYSQL_TEST_PASSWORD"):
        return 77

    port, upstream = free_port(), free_port()
    origin = f"https://127.0.0.1:{port}"
    config = pathlib.Path(__file__).resolve().parents[2] / "deploy" / "Caddyfile"
    with tempfile.TemporaryDirectory(prefix="study-tls-") as dirname:
        # 生成临时自签名 EC 证书，分别覆盖 Caddy 反代 HTTPS 与原生 OpenSSL HTTPS 两种模式
        root = pathlib.Path(dirname)
        cert, key = root / "cert.pem", root / "key.pem"
        subprocess.run(["openssl", "req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:P-256",
            "-nodes", "-days", "1", "-subj", "/CN=127.0.0.1", "-addext", "subjectAltName=IP:127.0.0.1",
            "-out", cert, "-keyout", key], check=True, capture_output=True)
        env = dict(os.environ, STUDY_SITE=origin, STUDY_BIND="127.0.0.1",
                   STUDY_TLS_DIRECTIVE=f"tls {cert} {key}", STUDY_UPSTREAM=f"127.0.0.1:{upstream}",
                   XDG_DATA_HOME=str(root / "data"), XDG_CONFIG_HOME=str(root / "config"))

        def request(method, path, data=None, cookie=None, trusted=True):
            trust = ssl.create_default_context(cafile=str(cert)) if trusted else ssl.create_default_context()
            conn = http.client.HTTPSConnection("127.0.0.1", port, context=trust, timeout=2)
            try:
                headers = {"Origin": origin, "Content-Type": "application/json", "Accept": "text/event-stream"}
                if cookie:
                    headers["Cookie"] = cookie
                conn.request(method, path, json.dumps(data) if data is not None else None, headers)
                with conn.getresponse() as response:
                    payload = response.read()
                    return response.status, response.getheader("Set-Cookie", ""), response.getheader(
                        "Strict-Transport-Security", ""), payload
            finally:
                conn.close()

        def ready():
            try:
                return request("GET", "/healthz")[0] == 200
            except OSError:
                return False

        def proxy(log):
            if native:
                return contextlib.nullcontext()
            return subprocess.Popen([executable, "run", "--config", config, "--adapter", "caddyfile"],
                                    stdout=log, stderr=subprocess.STDOUT, env=env)

        settings = ({"HTTP_TLS_CERT": str(cert), "HTTP_TLS_KEY": str(key), "HTTP_TRUST_PROXY": "0"}
                    if native else {"HTTP_TRUST_PROXY": "1"})
        with mock_provider() as (model_url, _), run_server(sys.argv[1], port if native else upstream,
                dict(settings, HTTP_ORIGIN=origin, AI_DEEPSEEK_URL=model_url + "/deepseek",
                     AI_DEEPSEEK_API_KEY="fixture-only", AI_DEEPSEEK_MODEL="deepseek-flash"),
                ready=(lambda: request("GET", "/healthz")[0] == 200) if native else None):
            log = root / "proxy.log"
            with log.open("wb") as output, proxy(output) as caddy:
                try:
                    until(ready)
                    if native:
                        # 复用同一条已校验的 TLS 连接连续发送 HEAD 与 GET 请求
                        trust = ssl.create_default_context(cafile=str(cert))
                        with contextlib.closing(http.client.HTTPSConnection("127.0.0.1", port,
                                                                           context=trust, timeout=2)) as conn:
                            conn.request("HEAD", "/healthz")
                            response = conn.getresponse()
                            assert response.status == 200 and response.read() == b""
                            assert response.getheader("Content-Length") == "3"
                            socket = conn.sock
                            assert socket.version() in ("TLSv1.2", "TLSv1.3")
                            conn.request("GET", "/healthz")
                            response = conn.getresponse()
                            assert response.status == 200 and response.read() == b"ok\n" and conn.sock is socket
                    else:
                        assert request("GET", "/metrics")[0] == 404
                    # 验证未信任证书被拒，以及 HTTPS 下注册/登录（Secure+HttpOnly Cookie、HSTS）
                    try:
                        request("GET", "/healthz", trusted=False)
                        raise AssertionError("An untrusted certificate was accepted")
                    except ssl.SSLCertVerificationError:
                        pass
                    identity = {"username": "tls_" + secrets.token_hex(6), "password": secrets.token_hex(16)}
                    assert request("POST", "/api/register", identity)[0] == 201
                    code, cookie, hsts, _ = request("POST", "/api/login", identity)
                    assert code == 200 and "; Secure" in cookie and "; HttpOnly" in cookie
                    assert hsts == "max-age=31536000"
                    name_value = cookie.split(";", 1)[0]
                    assert request("GET", "/api/me", cookie=name_value)[0] == 200
                    # 覆盖 HTTPS 分块（chunked）创建会话、SSE 流式问答与退出注销
                    first = {"title": "TLS", "question": "TLS stream", "model": "deepseek"}
                    if native:
                        trust = ssl.create_default_context(cafile=str(cert))
                        body = json.dumps(first).encode()
                        with contextlib.closing(http.client.HTTPSConnection("127.0.0.1", port,
                                                                           context=trust, timeout=2)) as conn:
                            conn.request("POST", "/api/conversations", [body[:13], body[13:]],
                                         {"Origin": origin, "Cookie": name_value, "Content-Type": "application/json"},
                                         encode_chunked=True)
                            response = conn.getresponse()
                            code, payload = response.status, response.read()
                    else:
                        code, _, _, payload = request("POST", "/api/conversations", first, name_value)
                    assert code == 201
                    path = "/api/conversations/" + json.loads(payload)["conversation_id"]
                    code, _, _, streamed = request("POST", path + "/stream", {}, name_value)
                    assert code == 200 and b"event: delta" in streamed and b"event: done" in streamed
                    recovered = request("GET", path, cookie=name_value)[3]
                    assert json.loads(recovered)["messages"][-1]["content"] == "DeepSeek answer"
                    assert "; Secure" in request("POST", "/api/logout", {}, cookie=name_value)[1]
                    assert request("GET", "/api/me", cookie=name_value)[0] == 401
                except Exception:
                    print(log.read_text(errors="replace")[-6500:])
                    raise
                finally:
                    if caddy is not None:
                        caddy.terminate()
                        caddy.wait(8)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
