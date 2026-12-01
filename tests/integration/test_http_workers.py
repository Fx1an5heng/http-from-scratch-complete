import http.client
import pathlib
import signal
import socket
import subprocess
import sys
import tempfile
import time


def free_port():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


def send(port, name):
    conn = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
    conn.request("GET", "/work/" + name, headers={"Connection": "close"})
    return conn


def reply(conn):
    with conn.getresponse() as response:
        return response.status, response.read()


def wait_for(path):
    until = time.monotonic() + 4
    while not path.exists():
        if time.monotonic() >= until:
            raise AssertionError(f"Handler did not reach gate {path.name}")
        time.sleep(0.01)


def main():
    with tempfile.TemporaryDirectory(prefix="study-http-") as tmp:
        gates = pathlib.Path(tmp)
        port = free_port()
        with subprocess.Popen([sys.argv[1], str(port), tmp], stdout=subprocess.PIPE, text=True) as server:
            try:
                assert server.stdout.readline().strip() == "ready"
                # 1. 验证 Worker 异常返回 500；同时打满在途上限（2）后超额请求直接 503 拒收
                assert reply(send(port, "throw")) == (500, b"Internal Server Error\n")
                holding = send(port, "hold")
                wait_for(gates / "entered-hold")
                disconnected = send(port, "abandoned")
                time.sleep(0.08)
                assert reply(send(port, "overloaded"))[0] == 503
                # 2. 提前断开排队请求并释放占位，确认已断连任务被跳过且名额恢复
                disconnected.close()
                holding.close()
                time.sleep(0.08)
                (gates / "release").touch()
                until = time.monotonic() + 3
                while True:
                    received = reply(send(port, "after"))
                    if received != (503, b"Service Unavailable\n"):
                        break
                    assert time.monotonic() < until
                    time.sleep(0.02)
                assert received == (200, b"after")
                assert not (gates / "entered-abandoned").exists()

                # 3. 优雅停机测试：收到 SIGTERM 后拒收新请求（503），等在途请求处理完再退出 0
                (gates / "entered-hold").unlink()
                (gates / "release").unlink()
                holding = send(port, "hold")
                wait_for(gates / "entered-hold")
                waiting = send(port, "queued")
                time.sleep(0.08)
                server.send_signal(signal.SIGTERM)
                time.sleep(0.08)
                assert server.poll() is None
                assert reply(send(port, "late"))[0] == 503
                (gates / "release").touch()
                assert reply(holding) == (200, b"hold")
                assert reply(waiting) == (200, b"queued")
                assert server.wait(timeout=5) == 0
            finally:
                if server.poll() is None:
                    server.kill()


if __name__ == "__main__":
    main()
