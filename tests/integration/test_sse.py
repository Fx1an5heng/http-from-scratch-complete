import contextlib
import http.client
import http.server
import json
import os
import sys
import threading
import time

from test_features import register, until
from test_study_app import free_port, login, run_server


LONG_EVENT_COUNT = 1200


@contextlib.contextmanager
def upstream():
    gate = threading.Event()

    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def do_POST(self):
            body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
            assert body["stream"] is True
            question = body["messages"][-1]["content"]
            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream")
            self.end_headers()
            if question == "long":
                # 模拟上游每个 token 都携带冗余元数据，原始 SSE 报文超过 256 KiB 但最终答案很短
                delta = {"id": "fixture-" + "1" * 36, "object": "chat.completion.chunk",
                         "created": 1234567890, "model": "fixture-model",
                         "system_fingerprint": "fixture-fingerprint",
                         "choices": [{"index": 0, "delta": {"content": "x"},
                                      "logprobs": None, "finish_reason": None}]}
                line = ("data: " + json.dumps(delta) + "\n\n").encode()
                assert len(line) * LONG_EVENT_COUNT > 256 * 1024
                self.wfile.write(line * LONG_EVENT_COUNT + b"data: [DONE]\n\n")
                return
            first = json.dumps({"choices": [{"delta": {"content": "第一段 "}}]}).encode()
            try:
                self.wfile.write(b"data: " + first[:16])
                self.wfile.flush()
                time.sleep(0.03)
                self.wfile.write(first[16:] + b"\r\n\r\n")
                self.wfile.flush()
                assert gate.wait(8)
                if question != "incomplete":
                    second = json.dumps({"choices": [{"delta": {"content": "next"}}]}).encode()
                    self.wfile.write(b"data: " + second + b"\n\ndata: [DONE]\n\n")
                    self.wfile.flush()
            except (BrokenPipeError, ConnectionResetError):
                pass

    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        thread = threading.Thread(target=server.serve_forever)
        thread.start()
        try:
            yield f"http://127.0.0.1:{server.server_port}/model", gate
        finally:
            gate.set()
            server.shutdown()
            thread.join()


def event(response):
    name = response.readline().decode().strip()
    line = response.readline().decode().strip()
    assert response.readline() == b"\n"
    return name.removeprefix("event: "), json.loads(line.removeprefix("data: "))


@contextlib.contextmanager
def stream(client, path, question=None):
    with contextlib.closing(http.client.HTTPConnection("127.0.0.1", client.port, timeout=8)) as conn:
        data = {"question": question} if question else {}
        conn.request("POST", path + "/stream", json.dumps(data), headers={
            "Accept": "text/event-stream", "Content-Type": "application/json", "Cookie": client.cookie})
        with conn.getresponse() as response:
            assert response.status == 200 and response.chunked
            assert response.getheader("Content-Type") == "text/event-stream"
            yield response


def main():
    if not os.environ.get("MYSQL_TEST_USER") or not os.environ.get("MYSQL_TEST_PASSWORD"):
        return 77
    port = free_port()
    with upstream() as (url, gate), run_server(sys.argv[1], port, {"AI_URL": url, "AI_MODEL": "fixture", "HTTP_WORKERS": "2"}):
        user = login(port, register(port))
        ident = user.request("POST", "/api/conversations", {"title": "SSE", "question": "hi"},
                             expected=201)["conversation_id"]
        path = "/api/conversations/" + ident
        # 1. 正常流式分段推送与落库：结束前数据库不保存半截回复，收到 [DONE] 后落库
        with stream(user, path) as response:
            assert event(response) == ("ready", {"model": "bailian"})
            assert event(response) == ("delta", {"text": "第一段 "})
            assert len(user.request("GET", path)["messages"]) == 1
            gate.set()
            assert event(response) == ("delta", {"text": "next"})
            assert event(response) == ("done", {"answer": "第一段 next"})
            assert response.read() == b""
        assert len(user.request("GET", path)["messages"]) == 2

        # 2. 上游未发 [DONE] 提前断流：推送 error 事件，且不把不完整回复写入数据库
        with stream(user, path, "incomplete") as response:
            assert event(response)[0] == "ready"
            assert event(response)[0] == "delta"
            assert event(response)[0] == "error"
            assert response.read() == b""
        assert len(user.request("GET", path)["messages"]) == 2

        gate.clear()
        with stream(user, path, "disconnect") as response:
            assert event(response)[0] == "ready"
            assert event(response)[0] == "delta"
        # 3. 客户端中途断连：仅靠 /metrics 请求占 1 个 worker，证明阻塞上游已被取消并归还了名额
        until(lambda: b"study_http_inflight 1\n" in user.request("GET", "/metrics"), seconds=4)
        gate.set()
        assert len(user.request("GET", path)["messages"]) == 2

        unanswered = user.request("POST", "/api/conversations", {"title": "New question after failure",
                                  "question": "incomplete"}, expected=201)["conversation_id"]
        path = "/api/conversations/" + unanswered
        # 4. 首轮流式失败返回 502 error 后，后续新问题长流式（>256 KiB）仍可正常落库，并验证最后已回复时 /reply 返回 409
        with stream(user, path) as response:
            assert event(response)[0] == "ready"
            assert event(response)[0] == "delta"
            name, payload = event(response)
            assert name == "error" and payload["status"] == 502
        with stream(user, path, "long") as response:
            assert event(response)[0] == "ready"
            for _ in range(LONG_EVENT_COUNT):
                assert event(response) == ("delta", {"text": "x"})
            assert event(response) == ("done", {"answer": "x" * LONG_EVENT_COUNT})
        saved = user.request("GET", path)["messages"]
        assert [(m["role"], m["content"]) for m in saved] == [
            ("user", "incomplete"), ("user", "long"), ("assistant", "x" * LONG_EVENT_COUNT)]
        user.request("POST", path + "/reply", {}, expected=409)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
