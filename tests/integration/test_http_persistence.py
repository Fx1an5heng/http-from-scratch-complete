import pathlib
import socket
import subprocess
import sys
import tempfile
import time

from test_http_workers import free_port


def request(name, protocol="1.1", connection=None):
    path = name if name.startswith("/") else "/work/" + name
    fields = [f"GET {path} HTTP/{protocol}", "Host: localhost"]
    if connection:
        fields.append("Connection: " + connection)
    return ("\r\n".join(fields) + "\r\n\r\n").encode()


def read(stream, headers_only=False):
    version, status, _ = stream.readline().split(b" ", 2)
    headers = {}
    while (line := stream.readline()) != b"\r\n":
        key, value = line.split(b":", 1)
        headers[key.lower()] = value.strip()
    if headers_only:
        return version, int(status), int(headers[b"content-length"])
    return version, int(status), headers[b"connection"].lower(), stream.read(int(headers[b"content-length"]))


# 验证 Keep-Alive、管线化请求、HTTP/1.0 兼容及请求头接收超时（408）
def run(server, port, folder):
    with subprocess.Popen([server, str(port), folder], stdout=subprocess.PIPE, text=True) as app:
        try:
            assert app.stdout.readline().strip() == "ready"
            with socket.create_connection(("127.0.0.1", port), timeout=12) as sock, sock.makefile("rb") as stream:
                sock.sendall(request("first"))
                assert read(stream) == (b"HTTP/1.1", 200, b"keep-alive", b"first")
                sock.sendall(request("/fallback"))
                assert read(stream) == (b"HTTP/1.1", 200, b"keep-alive", b"fallback")
                payload = request("hold") + request("pipelined", connection="close")
                sock.sendall(payload[:23])
                sock.sendall(payload[23:])
                (pathlib.Path(folder) / "release").touch()
                assert read(stream) == (b"HTTP/1.1", 200, b"keep-alive", b"hold")
                assert read(stream) == (b"HTTP/1.1", 200, b"close", b"pipelined")
                assert stream.read(1) == b""
            with socket.create_connection(("127.0.0.1", port), timeout=3) as sock, sock.makefile("rb") as stream:
                sock.sendall(request("http10", protocol="1.0", connection="Keep-Alive"))
                assert read(stream) == (b"HTTP/1.0", 200, b"keep-alive", b"http10")
                sock.sendall(request("last", protocol="1.0"))
                assert read(stream) == (b"HTTP/1.0", 200, b"close", b"last")
            with socket.create_connection(("127.0.0.1", port), timeout=12) as sock, sock.makefile("rb") as stream:
                sock.sendall(b"GET /work/slow HTTP/1.1\r\nHost:")
                assert read(stream)[1:] == (408, b"close", b"Request Timeout\n")
            app.terminate()
            assert app.wait(timeout=5) == 0
        finally:
            if app.poll() is None:
                app.kill()


# 验证 chunked 分块传输、100-continue 握手与 HEAD 只发头行为
def verify_framing(server, port, folder):
    with subprocess.Popen([server, str(port), folder], stdout=subprocess.PIPE, text=True) as app:
        try:
            assert app.stdout.readline().strip() == "ready"
            with socket.create_connection(("127.0.0.1", port), timeout=4) as sock, sock.makefile("rb") as stream:
                sock.sendall(b"POST /echo HTTP/1.1\r\nHost: localhost\r\n"
                             b"Transfer-Encoding: chunked\r\nExpect: 100-continue\r\n\r\n")
                assert stream.readline() == b"HTTP/1.1 100 Continue\r\n"
                assert stream.readline() == b"\r\n"
                sock.sendall(b"5\r\nhello\r")
                sock.sendall(b"\n0\r\nChecksum: ok\r\n\r\n"
                             b"HEAD /work/shape HTTP/1.1\r\nHost: localhost\r\n\r\n"
                             b"GET /work/final HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n")
                assert read(stream) == (b"HTTP/1.1", 200, b"keep-alive", b"hello")
                assert read(stream, headers_only=True) == (b"HTTP/1.1", 200, 5)
                assert read(stream) == (b"HTTP/1.1", 200, b"close", b"final")
                assert stream.read(1) == b""
            with socket.create_connection(("127.0.0.1", port), timeout=4) as sock, sock.makefile("rb") as stream:
                sock.sendall(b"HEAD /work/throw HTTP/1.0\r\n\r\n")
                assert read(stream, headers_only=True) == (b"HTTP/1.0", 500, len(b"Internal Server Error\n"))
                assert stream.read(1) == b""
            app.terminate()
            assert app.wait(timeout=5) == 0
        finally:
            if app.poll() is None:
                app.kill()


# 验证最大并发连接数上限：超出上限的新建 TCP 连接直接关闭
def verify_connection_limit(server, port, folder):
    with subprocess.Popen([server, str(port), folder, "limit"],
                          stdout=subprocess.PIPE, text=True) as app:
        try:
            assert app.stdout.readline().strip() == "ready"
            addresses = ("127.0.0.1", port)
            with socket.create_connection(addresses, timeout=4) as first, \
                    socket.create_connection(addresses, timeout=4) as second, \
                    first.makefile("rb") as a, second.makefile("rb") as b:
                first.sendall(request("a"))
                second.sendall(request("b"))
                assert read(a)[1:] == (200, b"keep-alive", b"a")
                assert read(b)[1:] == (200, b"keep-alive", b"b")
                with socket.create_connection(addresses, timeout=4) as excess:
                    assert excess.recv(1) == b""
            app.terminate()
            assert app.wait(timeout=5) == 0
        finally:
            if app.poll() is None:
                app.kill()


# 验证多 I/O 线程绑定：不同连接分摊到不同 I/O 线程，同连接始终由固定线程处理
def verify_io_owners(server, port, folder):
    args = [server, str(port), folder, "topology"]
    with subprocess.Popen(args, stdout=subprocess.PIPE, text=True) as app:
        try:
            assert app.stdout.readline().strip() == "ready"
            address = ("127.0.0.1", port)
            with socket.create_connection(address, timeout=4) as first, socket.create_connection(address, timeout=4) as second:
                with first.makefile("rb") as a, second.makefile("rb") as b:
                    first.sendall(b"first\n")
                    second.sendall(b"second\n")
                    first_owner, second_owner = int(a.readline()), int(b.readline())
                    assert first_owner != second_owner
                    first.sendall(b"again\n")
                    assert int(a.readline()) == first_owner
                    # 监听器析构时仍有两条活跃连接需要安全排空并关闭
                    first.sendall(b"stop\n")
                    assert app.wait(timeout=5) == 0
                    assert a.read(1) == b"" and b.read(1) == b""
        finally:
            if app.poll() is None:
                app.kill()


# 验证慢客户端大包响应时的停机排空等待（至少等待刷写截止窗口）
def verify_shutdown_with_slow_writes(server, port, folder):
    args = [server, str(port), folder, "slow-writes"]
    with subprocess.Popen(args, stdout=subprocess.PIPE, text=True) as app:
        try:
            assert app.stdout.readline().strip() == "ready"
            address = ("127.0.0.1", port)
            with socket.socket() as first, socket.socket() as second:
                for client in (first, second):
                    client.settimeout(4)
                    client.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4096)
                    client.connect(address)
                    client.sendall(request("/bulk"))
                with first.makefile("rb") as a, second.makefile("rb") as b:
                    for stream in (a, b):
                        assert read(stream, headers_only=True) == (b"HTTP/1.1", 200, 8 * 1024 * 1024)
                    started = time.monotonic()
                    app.terminate()
                    assert app.wait(timeout=5) == 0
                    assert time.monotonic() - started >= 1.5
        finally:
            if app.poll() is None:
                app.kill()


# 验证客户端不消费 SSE 数据触发发送缓冲区背压熔断，且不拖垮其他连接
def verify_sse_backpressure(server, port, folder):
    args = [server, str(port), folder, "sse-backpressure"]
    with subprocess.Popen(args, stdout=subprocess.PIPE, text=True) as app:
        try:
            assert app.stdout.readline().strip() == "ready"
            address = ("127.0.0.1", port)
            with socket.socket() as silent:
                silent.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4096)
                silent.settimeout(4)
                silent.connect(address)
                silent.sendall(b"GET /flood HTTP/1.1\r\nHost: localhost\r\nAccept: text/event-stream\r\n\r\n")
                path = pathlib.Path(folder)
                deadline = time.monotonic() + 4
                while not (path / "sse-stopped").exists():
                    assert time.monotonic() < deadline and not (path / "sse-unbounded").exists()
                    time.sleep(0.02)
                with socket.create_connection(address, timeout=4) as other, other.makefile("rb") as stream:
                    other.sendall(request("available", connection="close"))
                    assert read(stream)[1:] == (200, b"close", b"available")
            app.terminate()
            assert app.wait(timeout=5) == 0
        finally:
            if app.poll() is None:
                app.kill()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="study-keepalive-") as folder:
        run(sys.argv[1], free_port(), folder)
        verify_connection_limit(sys.argv[1], free_port(), folder)
        verify_framing(sys.argv[1], free_port(), folder)
        verify_io_owners(sys.argv[1], free_port(), folder)
        verify_shutdown_with_slow_writes(sys.argv[1], free_port(), folder)
        verify_sse_backpressure(sys.argv[1], free_port(), folder)
