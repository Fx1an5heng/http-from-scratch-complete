import concurrent.futures
import contextlib
import http.client
import http.server
import json
import os
import secrets
import sys
import threading
import time

from test_study_app import Client, free_port, login, run_server


@contextlib.contextmanager
def mock_model():
    received = []
    seen_counts = {}
    barrier = threading.Barrier(2, timeout=5)

    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def do_POST(self):
            body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
            assert self.path == "/v1/chat/completions"
            assert body["model"] == "test-model"
            assert body["messages"][0]["role"] == "system"
            messages = body["messages"][1:]
            received.append(messages)
            question = messages[-1]["content"]
            if question.startswith("race"):
                barrier.wait()
            if question == "timeout":
                time.sleep(1.0)
            if question == "invalid":
                result = {}
            elif question == "overload":
                self.send_error(429)
                return
            else:
                seen_counts[question] = seen_counts.get(question, 0) + 1
                suffix = "" if seen_counts[question] == 1 else f" v{seen_counts[question]}"
                answer = f"Mock answer{suffix}: {question}"
                if body.get("stream"):
                    self.send_response(200)
                    self.send_header("Content-Type", "text/event-stream")
                    self.end_headers()
                    for chunk in (answer[:12], answer[12:]):
                        event = json.dumps({"choices": [{"delta": {"content": chunk}}]})
                        self.wfile.write(("data: " + event + "\n\n").encode())
                    self.wfile.write(b"data: [DONE]\n\n")
                    return
                result = {"choices": [{"message": {"content": answer}}]}
            response = json.dumps(result).encode()
            self.send_response(200)
            self.send_header("Content-Length", str(len(response)))
            self.end_headers()
            try:
                self.wfile.write(response)
            except (BrokenPipeError, ConnectionResetError):
                pass

    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        worker = threading.Thread(target=server.serve_forever)
        worker.start()
        try:
            yield f"http://127.0.0.1:{server.server_port}/v1/chat/completions", received
        finally:
            server.shutdown()
            worker.join()


def main():
    if not os.environ.get("MYSQL_TEST_USER") or not os.environ.get("MYSQL_TEST_PASSWORD"):
        return 77
    port = free_port()
    executable = sys.argv[1]
    account = {"username": "model_" + secrets.token_hex(6), "password": secrets.token_hex(16)}
    with mock_model() as (url, calls):
        config = {"AI_URL": url, "AI_MODEL": "test-model", "AI_TIMEOUT_MS": "750"}
        with run_server(executable, port, config):
            Client(port).request("POST", "/api/register", account, expected=201)
            client = login(port, account)
            created = client.request("POST", "/api/conversations", {"title": "学习", "question": "第一轮"},
                                     expected=201)
            path = "/api/conversations/" + created["conversation_id"]
            assert client.request("POST", path + "/reply", {})["answer"] == "Mock answer: 第一轮"
            assert client.request("POST", path + "/reply", {"question": "followup"})["answer"] == "Mock answer: followup"
            assert [x["role"] for x in calls[-1]] == ["user", "assistant", "user"]

            for question, expected in [("invalid", 502), ("overload", 503), ("timeout", 504)]:
                client.request("POST", path + "/reply", {"question": question}, expected=expected)
                assert len(client.request("GET", path)["messages"]) == 4

            cookie = client.cookie
            def post_race(question):
                other = Client(port)
                other.cookie = cookie
                try:
                    other.request("POST", path + "/reply", {"question": question})
                    return 200
                except AssertionError as error:
                    return error.args[0][2]

            with concurrent.futures.ThreadPoolExecutor(2) as workers:
                outcomes = list(workers.map(post_race, ["race one", "race two"]))
            assert sorted(outcomes) == [200, 409], outcomes
            assert len(client.request("GET", path)["messages"]) == 6
            first_page = client.request("GET", path + "?limit=2")
            assert first_page["next_after"] == 2 and len(first_page["messages"]) == 2
            assert len(client.request("GET", path + "?after=2")["messages"]) == 4

        with run_server(executable, port, config):
            client = login(port, account)
            assert len(client.request("GET", path)["messages"]) == 6
            assert client.request("POST", path + "/reply", {"question": "restart"})["answer"] == "Mock answer: restart"
            assert len(calls[-1]) == 7

            # In-place regenerate (JSON & SSE) replaces last assistant reply without adding seq_no rows.
            assert client.request("POST", path + "/regenerate", {})["answer"] == "Mock answer v2: restart"
            after_regen = client.request("GET", path)["messages"]
            assert len(after_regen) == 8 and after_regen[-1]["content"] == "Mock answer v2: restart"

            with contextlib.closing(http.client.HTTPConnection("127.0.0.1", port, timeout=5)) as conn:
                conn.request("POST", path + "/regenerate", json.dumps({}),
                             headers={"Accept": "text/event-stream", "Content-Type": "application/json",
                                      "Cookie": client.cookie})
                with conn.getresponse() as response:
                    streamed = response.read()
                    assert response.status == 200 and response.chunked
                    assert b"event: ready" in streamed and b"event: delta" in streamed
                    assert b"Mock answer v3: restart" in streamed
            after_sse_regen = client.request("GET", path)["messages"]
            assert len(after_sse_regen) == 8 and after_sse_regen[-1]["content"] == "Mock answer v3: restart"

            # Recent-activity ordering + cursor pagination.
            time.sleep(0.02)
            newer = client.request("POST", "/api/conversations", {"title": "更新会话", "question": "第二条会话"},
                                   expected=201)
            listed = client.request("GET", "/api/conversations")["conversations"]
            assert [c["conversation_id"] for c in listed] == [newer["conversation_id"], created["conversation_id"]]

            time.sleep(0.02)
            assert client.request("POST", path + "/reply", {"question": "bump-order"})["answer"] == "Mock answer: bump-order"
            page1 = client.request("GET", "/api/conversations?limit=1")
            assert [c["conversation_id"] for c in page1["conversations"]] == [created["conversation_id"]]
            assert page1["next_after"] is not None
            page2 = client.request("GET", "/api/conversations?limit=1&after=" + page1["next_after"])
            assert [c["conversation_id"] for c in page2["conversations"]] == [newer["conversation_id"]]
            assert page2["next_after"] is None
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
