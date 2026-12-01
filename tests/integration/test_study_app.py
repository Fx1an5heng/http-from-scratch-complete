import contextlib
import http.client
import json
import os
import pathlib
import secrets
import socket
import subprocess
import sys
import tempfile
import time


def free_port():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


class Client:
    def __init__(self, port):
        self.port = port
        self.cookie = ""

    def request(self, method, path, data=None, expected=200, extra_headers=None, response_headers=None):
        headers = {"Connection": "close"}
        body = None
        if data is not None:
            headers["Content-Type"] = "application/json"
            body = json.dumps(data).encode()
        if self.cookie:
            headers["Cookie"] = self.cookie
        headers.update(extra_headers or {})
        conn = http.client.HTTPConnection("127.0.0.1", self.port, timeout=10)
        try:
            conn.request(method, path, body=body, headers=headers)
            with conn.getresponse() as response:
                payload = response.read()
                assert response.status == expected, (method, path, response.status, payload)
                if response_headers is not None:
                    response_headers.update((key.lower(), value) for key, value in response.getheaders())
                cookie = response.getheader("Set-Cookie")
                if cookie:
                    self.cookie = cookie.split(";", 1)[0]
                if response.getheader("Content-Type", "").startswith("application/json"):
                    return json.loads(payload)
                return payload
        finally:
            conn.close()


# 启动被测服务端并轮询 /healthz，退出时校验进程返回码为 0
@contextlib.contextmanager
def run_server(executable, port, env_updates=None, ready=None):
    env = dict(os.environ, HTTP_PORT=str(port), HTTP_ORIGIN=f"http://127.0.0.1:{port}",
               MYSQL_HOST=os.environ.get("MYSQL_TEST_HOST", "tcp://127.0.0.1:3306"),
               MYSQL_USER=os.environ["MYSQL_TEST_USER"], MYSQL_PASSWORD=os.environ["MYSQL_TEST_PASSWORD"])
    env.update(env_updates or {})
    with tempfile.TemporaryDirectory(prefix="study-app-") as tmp:
        path = pathlib.Path(tmp) / "service.log"
        with path.open("wb") as log, subprocess.Popen(
                [executable], stdout=log, stderr=subprocess.STDOUT, env=env) as process:
            try:
                until = time.monotonic() + 8
                while True:
                    try:
                        if ready is not None:
                            assert ready()
                        else:
                            assert Client(port).request("GET", "/healthz") == b"ok\n"
                        break
                    except (OSError, http.client.HTTPException):
                        if process.poll() is not None or time.monotonic() >= until:
                            raise RuntimeError("Application startup failed")
                        time.sleep(0.04)
                yield
            except Exception:
                print(path.read_text(errors="replace")[-7000:])
                raise
            finally:
                if process.poll() is None:
                    process.terminate()
                    try:
                        status = process.wait(8)
                        if status != 0:
                            print(path.read_text(errors="replace")[-7000:])
                            raise AssertionError(f"Application exited with status {status}")
                    except subprocess.TimeoutExpired:
                        process.kill()
                        raise


def login(port, name):
    client = Client(port)
    client.request("POST", "/api/login", name)
    return client


def main():
    if not os.environ.get("MYSQL_TEST_USER") or not os.environ.get("MYSQL_TEST_PASSWORD"):
        return 77
    executable = sys.argv[1]
    port = free_port()
    nonce = secrets.token_hex(6)
    first = {"username": f"alice_{nonce}", "password": secrets.token_hex(12)}
    second = {"username": f"bob_{nonce}", "password": secrets.token_hex(12)}
    allowed = "https://office.example:8443"
    with run_server(executable, port, {"HTTP_CORS_ORIGINS": allowed}):
        # 1. 静态首页与 CSP / Cache-Control 安全响应头校验
        page_headers = {}
        page = Client(port).request("GET", "/", response_headers=page_headers)
        assert (b'id="root"' in page or b'id="image-preview"' in page) and b"/app.js" in page
        assert "img-src 'self' blob:" in page_headers["content-security-policy"]
        assert page_headers["cache-control"] == "no-cache"
        # 2. CORS 预检放行与非法 Origin / Method / Header 拦截
        preflight = {"Origin": allowed, "Access-Control-Request-Method": "POST",
                     "Access-Control-Request-Headers": "Accept, Content-Type"}
        headers = {}
        assert Client(port).request("OPTIONS", "/api/login", expected=204, extra_headers=preflight,
                                    response_headers=headers) == b""
        assert headers["access-control-allow-origin"] == allowed
        assert headers["access-control-allow-credentials"] == "true"
        for method in ("POST", "PATCH", "DELETE"):
            assert method in headers["access-control-allow-methods"]
        assert "Access-Control-Request-Headers" in headers["vary"]
        for allowed_method in ("PATCH", "DELETE"):
            Client(port).request("OPTIONS", "/api/conversations/test", expected=204,
                                 extra_headers=dict(preflight, **{"Access-Control-Request-Method": allowed_method}))
        for bad in (dict(preflight, Origin="https://other.invalid"),
                    dict(preflight, **{"Access-Control-Request-Method": "PUT"}),
                    dict(preflight, **{"Access-Control-Request-Headers": "X-Unsupported"})):
            Client(port).request("OPTIONS", "/api/login", expected=403, extra_headers=bad)

        # 3. 注册登录、Cookie 重复校验、重新登录轮换 Session 以及越权 404 隔离
        cors_user = Client(port)
        cors_user.request("POST", "/api/register", first, expected=201, extra_headers={"Origin": allowed})
        headers = {}
        cors_user.request("POST", "/api/login", first, extra_headers={"Origin": allowed}, response_headers=headers)
        assert headers["access-control-allow-origin"] == allowed
        assert headers["access-control-allow-credentials"] == "true"
        assert cors_user.request("GET", "/api/me", extra_headers={"Origin": allowed})["username"] == first["username"]
        anonymous = Client(port)
        anonymous.request("GET", "/api/conversations", expected=401)
        anonymous.request("POST", "/api/register", first, expected=403,
                          extra_headers={"Origin": "https://other.invalid"})
        anonymous.request("POST", "/api/register", first, expected=415,
                          extra_headers={"Content-Type": "text/plain"})
        anonymous.request("POST", "/api/register", first, expected=409)
        anonymous.request("POST", "/api/register", second, expected=201)
        anonymous.request("POST", "/api/login", dict(first, password="invalid_fixture_credential"),
                          expected=401)
        client = login(port, first)
        old_cookie = client.cookie
        client.request("GET", "/api/me", expected=401,
                       extra_headers={"Cookie": old_cookie + "; " + old_cookie})
        client.request("POST", "/api/login", first)
        assert client.cookie != old_cookie
        prior = Client(port)
        prior.cookie = old_cookie
        prior.request("GET", "/api/me", expected=401)
        assert client.request("GET", "/api/me") == {"username": first["username"]}
        created = client.request("POST", "/api/conversations", {"title": "TCP", "question": "什么是粘包？"},
                                 expected=201)
        path = "/api/conversations/" + created["conversation_id"]
        assert client.request("GET", path)["messages"][0]["content"] == "什么是粘包？"
        assert client.request("GET", path + "?after=1")["messages"] == []
        other = login(port, second)
        other.request("GET", path, expected=404)
        other.request("PATCH", path, {"title": "Hijack"}, expected=404)
        other.request("DELETE", path, expected=404)
        assert other.request("GET", "/api/conversations")["conversations"] == []

        client.request("PATCH", path, {"title": "   "}, expected=400)
        renamed = client.request("PATCH", path, {"title": "TCP 粘包与拆包"})
        assert renamed == {"conversation_id": created["conversation_id"], "title": "TCP 粘包与拆包"}
        assert client.request("GET", path)["title"] == "TCP 粘包与拆包"

        disposable = client.request("POST", "/api/conversations", {"title": "Temp", "question": "待删除"},
                                    expected=201)
        disposable_path = "/api/conversations/" + disposable["conversation_id"]
        assert client.request("DELETE", disposable_path) == {"deleted": True}
        client.request("GET", disposable_path, expected=404)
        client.request("DELETE", disposable_path, expected=404)

        old_cookie = client.cookie
        client.request("POST", "/api/logout", {})
        client.cookie = old_cookie
        client.request("GET", path, expected=401)

    # 4. 邀请码注册校验及服务重启后的 MySQL 数据持久化
    with run_server(executable, port, {"REGISTER_INVITE_CODE": "study-invite-2026"}):
        assert Client(port).request("GET", "/api/auth-config") == {"invite_required": True}
        guest = {"username": f"carol_{nonce}", "password": secrets.token_hex(12)}
        Client(port).request("POST", "/api/register", guest, expected=403)
        Client(port).request("POST", "/api/register", dict(guest, invite_code="wrong"), expected=403)
        Client(port).request("POST", "/api/register", dict(guest, invite_code="study-invite-2026"), expected=201)
        client = login(port, first)
        listed = client.request("GET", "/api/conversations")["conversations"]
        assert listed == [{"title": "TCP 粘包与拆包", "conversation_id": created["conversation_id"]}]
        assert client.request("GET", path)["messages"][0]["role"] == "user"
        login(port, second).request("GET", path, expected=404)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
