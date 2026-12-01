import base64
import contextlib
import http.client
import http.server
import json
import os
import pathlib
import secrets
import shutil
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import uuid
from urllib.parse import parse_qs, urlparse

from test_study_app import Client, free_port, login, run_server


def register(port):
    info = {"username": "study_" + secrets.token_hex(6), "password": secrets.token_hex(16)}
    Client(port).request("POST", "/api/register", info, expected=201)
    return info


def until(condition, seconds=10):
    deadline = time.monotonic() + seconds
    while not condition():
        if time.monotonic() >= deadline:
            raise AssertionError("Timed out waiting for fixture condition")
        time.sleep(0.1)


def listening(port):
    try:
        with socket.create_connection(("127.0.0.1", port), timeout=0.2):
            return True
    except OSError:
        return False


# 统一模拟多模型（DeepSeek/RAG/Tools）、天气地理编码与百度 TTS 接口
@contextlib.contextmanager
def mock_provider():
    observed = []
    counts = {}

    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def respond(self, data):
            raw = json.dumps(data).encode()
            self.send_response(200)
            self.send_header("Content-Length", str(len(raw)))
            self.end_headers()
            with contextlib.suppress(BrokenPipeError, ConnectionResetError):
                self.wfile.write(raw)

        def do_GET(self):
            if self.path.startswith("/geocoding?"):
                city = parse_qs(urlparse(self.path).query)["name"]
                if city == ["Slow City"]:
                    time.sleep(0.6)
                else:
                    assert city == ["上海"]
                self.respond({"results": [{"name": city[0], "latitude": 31.23, "longitude": 121.47}]})
            elif self.path.startswith("/weather?"):
                assert "latitude=31.230000" in self.path and "longitude=121.470000" in self.path
                self.respond({"current": {"temperature_2m": 19, "weather_code": 0},
                              "current_units": {"temperature_2m": "°C"}})
            else:
                assert self.path.startswith("/oauth?")
                observed.append(("/oauth", {}, self.headers.get("X-Request-ID")))
                self.respond({"access_token": "fixture-only", "expires_in": 1})

        def do_POST(self):
            body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
            observed.append((self.path.split("?")[0], body, self.headers.get("X-Request-ID")))
            if self.path == "/deepseek":
                assert self.headers["Authorization"] == "Bearer fixture-only"
                assert body["thinking"] == {"type": "disabled"}
                assert body["max_tokens"] == 2048
                assert body["model"] == "deepseek-flash"
                if body["stream"]:
                    self.send_response(200)
                    self.send_header("Content-Type", "text/event-stream")
                    self.end_headers()
                    for delta in ({"reasoning_content": "ignore this"}, {"content": "DeepSeek answer"}):
                        event = json.dumps({"choices": [{"delta": delta}]})
                        self.wfile.write(("data: " + event + "\n\n").encode())
                    self.wfile.write(b"data: [DONE]\n\n")
                else:
                    self.respond({"choices": [{"message": {"content": "DeepSeek answer"}}]})
                return
            if self.path == "/rag":
                assert body["parameters"]["rag_options"]["pipeline_ids"] == ["fixture-index"]
                prompt = body["input"]["prompt"]
                if "rag-bad-upstream" in prompt:
                    self.send_error(503)
                elif "off-topic" in prompt:
                    self.respond({"output": {"text": "No matching document"}})
                else:
                    self.respond({"output": {"text": "RAG answer", "doc_references": [{"title": "TCP guide"}]}})
                return
            if self.path.startswith("/create?"):
                assert "access_token=fixture-only" in self.path
                assert body["text"] and body["lang"] == "zh"
                self.respond({"task_id": "test-" + body["text"][0], "task_status": "Running"})
                return
            if self.path.startswith("/query?"):
                assert "access_token=fixture-only" in self.path
                task = body["task_ids"][0]
                if task == "test-timeout":
                    time.sleep(0.6)
                counts[task] = counts.get(task, 0) + 1
                status = "Failure" if task == "test-fail" else ("Running" if counts[task] == 1 else "Success")
                self.respond({"tasks_info": [{"task_status": status,
                    "task_result": {"speech_url": "http://aipe-speech.bj.bcebos.com/test.mp3"}}]})
                return

            messages = body["messages"]
            question = messages[-1]["content"]
            if "选择工具" in messages[0]["content"]:
                actions = {
                    "weather": {"tool": "get_weather", "args": {"city": "上海"}},
                    "weather-timeout": {"tool": "get_weather", "args": {"city": "Slow City"}},
                    "time": {"tool": "get_time", "args": {"utc_offset_minutes": 480}},
                    "illegal": {"tool": "shell", "args": {}},
                }
                answer = "这是普通文本" if question == "plain" else json.dumps(actions.get(question, {"tool": "none"}))
            else:
                if question == "weather":
                    assert '"temperature_2m":19' in messages[0]["content"] and "上海" in messages[0]["content"]
                if question == "time":
                    assert '"utc_offset_minutes":480' in messages[0]["content"]
                answer = "Answer from " + body["model"]
            self.respond({"choices": [{"message": {"content": answer}}]})

    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        worker = threading.Thread(target=server.serve_forever)
        worker.start()
        try:
            yield f"http://127.0.0.1:{server.server_port}", observed
        finally:
            server.shutdown()
            worker.join()


# 场景 1：多模型路由、旧 model_key 兼容、RAG 与工具调用（时间/天气）
def model_options(executable):
    port = free_port()
    with mock_provider() as (base, observed):
        env = {"AI_URL": base + "/bailian", "AI_MODEL": "qwen-fixture",
               "AI_DEEPSEEK_URL": base + "/deepseek", "AI_DEEPSEEK_API_KEY": "fixture-only",
               "AI_RAG_URL": base + "/rag", "AI_RAG_MODEL": "fixture-index",
               "AI_TOOLS_URL": base + "/tools", "AI_TOOLS_MODEL": "tool-fixture",
               "AI_WEATHER_URL": base + "/weather", "AI_GEOCODING_URL": base + "/geocoding",
               "AI_TOOL_TIMEOUT_MS": "250"}
        with run_server(executable, port, env):
            user = login(port, register(port))
            # 1. 验证多模型目录、非法 model_key 兜底与实际切换回库
            assert set(user.request("GET", "/api/models")["model_options"]) == {"bailian", "deepseek", "rag", "tools"}
            created = user.request("POST", "/api/conversations",
                                   {"title": "Models", "question": "first", "model": "deepseek"}, expected=201)
            ident = created["conversation_id"]
            path = "/api/conversations/" + ident
            assert str(uuid.UUID(ident)) == ident
            mysql(f"UPDATE ai_study.conversations SET model_key = 'doubao' WHERE conversation_id = '{ident}'")
            assert user.request("GET", path)["model"] == "deepseek"
            headers = {}
            assert user.request("POST", path + "/reply", {}, response_headers=headers)["answer"] == "DeepSeek answer"
            assert observed[-1][0] == "/deepseek" and observed[-1][2] == headers["x-request-id"]
            assert mysql(f"SELECT model_key FROM ai_study.conversations WHERE conversation_id = '{ident}'") == "deepseek"
            # 2. 验证 RAG 检索问答、时间/天气工具调用及超时/异常状态码
            assert user.request("POST", path + "/reply", {"question": "knowledge", "model": "rag"})["answer"] == "RAG answer\n来源：TCP guide"
            assert user.request("POST", path + "/reply", {"question": "weather", "model": "tools"})["answer"] == "Answer from tool-fixture"
            assert user.request("POST", path + "/reply", {"question": "time"})["answer"] == "Answer from tool-fixture"
            user.request("POST", path + "/reply", {"question": "illegal"}, expected=502)
            user.request("POST", path + "/reply", {"question": "invalid", "model": "evil"}, expected=400)
            user.request("POST", path + "/reply", {"question": "weather-timeout"}, expected=504)
            user.request("POST", path + "/reply", {"question": "rag-bad-upstream", "model": "rag"}, expected=503)
            history = user.request("GET", path)
            assert history["model"] == "tools" and len(history["messages"]) == 8
            assert user.request("POST", path + "/reply", {"question": "plain"})["answer"] == "Answer from tool-fixture"
            assert user.request("POST", path + "/reply", {"question": "off-topic", "model": "rag"})["answer"] == "No matching document"

            # 3. 验证 DeepSeek SSE 流式输出（过滤 reasoning_content）与持久化
            with contextlib.closing(http.client.HTTPConnection("127.0.0.1", port, timeout=5)) as conn:
                conn.request("POST", path + "/stream", json.dumps({"question": "stream", "model": "deepseek"}),
                             headers={"Accept": "text/event-stream", "Content-Type": "application/json",
                                      "Cookie": user.cookie})
                with conn.getresponse() as response:
                    assert response.status == 200 and response.chunked
                    assert response.read().splitlines() == [
                        b'event: ready', b'data: {"model":"deepseek"}', b'',
                        b'event: delta', b'data: {"text":"DeepSeek answer"}', b'',
                        b'event: done', b'data: {"answer":"DeepSeek answer"}', b'',
                    ]
            history = user.request("GET", path)
            assert history["model"] == "deepseek" and history["messages"][-1]["content"] == "DeepSeek answer"


# 场景 2：图像分类（ONNX）前置尺寸校验与百度 TTS 异步任务轮询
def media(executable):
    asset_root = os.environ.get("STUDY_TEST_ASSET_DIR")
    if not asset_root:
        return 77
    assets = pathlib.Path(asset_root)
    port = free_port()
    with mock_provider() as (base, observed):
        env = {"IMAGE_MODEL_PATH": str(assets / "mobilenetv2-7.onnx"),
               "IMAGE_LABELS_PATH": str(assets / "synset.txt"),
               "TTS_CLIENT_ID": "fixture-id", "TTS_CLIENT_SECRET": "fixture-only",
               "TTS_AUTH_URL": base + "/oauth", "TTS_CREATE_URL": base + "/create",
               "TTS_QUERY_URL": base + "/query", "TTS_TIMEOUT_MS": "250"}
        with run_server(executable, port, env):
            user = login(port, register(port))
            # 1. 验证静态资源、非法格式拦截与 ONNX 图像分类
            assert user.request("GET", "/api/media") == {"image": True, "speech": True}
            user.request("POST", "/api/classify", {"base64": "eHh4eA=="}, expected=400)
            # 在 OpenCV 解码前先拒绝超限尺寸的图片头
            header = b"\x89PNG\r\n\x1a\n" + struct.pack("!I4sII", 13, b"IHDR", 5000, 4000)
            user.request("POST", "/api/classify", {"base64": base64.b64encode(header).decode()}, expected=400)
            user.request("POST", "/api/classify", {"base64": "a" * 1_000_004}, expected=400)
            data = base64.b64encode((assets / "dog.jpg").read_bytes()).decode()
            result = user.request("POST", "/api/classify", {"base64": data})
            assert "Samoyed" in result["label"] and 0.0 < result["confidence"] <= 1.0, result
            # 2. 验证百度 TTS 异步任务创建、越权 404 隔离、结果轮询、Token 过期刷新与超时/失败状态
            started = user.request("POST", "/api/tts", {"text": "你好"}, expected=202)
            path = "/api/tts/" + started["task_id"]
            assert user.request("GET", path) == {"status": "pending"}
            login(port, register(port)).request("GET", path, expected=404)
            assert user.request("GET", path) == {"status": "done", "speech_url": "https://aipe-speech.bj.bcebos.com/test.mp3"}
            time.sleep(1.2)
            assert user.request("GET", path)["status"] == "done"
            assert sum(method == "/oauth" for method, _, _ in observed) >= 2
            delayed = user.request("POST", "/api/tts", {"text": "timeout"}, expected=202)
            user.request("GET", "/api/tts/" + delayed["task_id"], expected=504)
            failed = user.request("POST", "/api/tts", {"text": "fail"}, expected=202)
            assert user.request("GET", "/api/tts/" + failed["task_id"]) == {"status": "failed"}


# 场景 3：双实例共享 Redis Session、连接复用、限流 Retry-After、过期及 Redis 断连降级 503
def redis(executable):
    redis_server = shutil.which("redis-server")
    redis_cli = shutil.which("redis-cli")
    if not redis_server or not redis_cli:
        return 77
    first_port, second_port, store_port = free_port(), free_port(), free_port()
    with tempfile.TemporaryDirectory(prefix="study-redis-") as work:
        with subprocess.Popen([redis_server, "--bind", "127.0.0.1", "--port", str(store_port),
                               "--save", "", "--appendonly", "no", "--dir", work],
                              stdout=subprocess.DEVNULL) as store:
            def redis_command(*args):
                return subprocess.check_output([redis_cli, "--raw", "-p", str(store_port), *args],
                                               text=True, timeout=2).strip()

            try:
                until(lambda: listening(store_port))
                env = {"REDIS_HOST": "127.0.0.1", "REDIS_PORT": str(store_port), "REDIS_PREFIX": "study-fixture",
                       "REDIS_AUTH_LIMIT": "2", "REDIS_RATE_WINDOW_SECONDS": "10",
                       "HTTP_SESSION_TTL_SECONDS": "60"}
                with run_server(executable, first_port, env), run_server(executable, second_port, env):
                    # 1. 双实例跨节点共享 Redis Session，并验证登录限流返回 429 与 Retry-After
                    account = register(first_port)
                    user = login(first_port, account)
                    other = Client(second_port)
                    other.cookie = original_cookie = user.cookie
                    headers = {}
                    other.request("POST", "/api/login", account, expected=429, response_headers=headers)
                    assert 0 < int(headers["retry-after"]) <= 10
                    assert other.request("GET", "/api/me")["username"] == account["username"]

                    def connections_received():
                        info = redis_command("INFO", "stats")
                        return int(next(line for line in info.splitlines()
                                        if line.startswith("total_connections_received:")).partition(":")[2])

                    before = connections_received()
                    for _ in range(12):
                        assert other.request("GET", "/api/me")["username"] == account["username"]
                    # 仅 redis-cli 自己需要新建一条连接，服务端应复用连接池
                    assert connections_received() - before == 1

                    # 按 Redis 服务端时钟缩短临时 Key 的 TTL，再请求验证续期生效
                    session_key = "study-fixture:session:" + original_cookie.partition("=")[2]
                    assert redis_command("PEXPIRE", session_key, "30000") == "1"
                    assert 0 < int(redis_command("PTTL", session_key)) <= 30000
                    other.request("GET", "/api/me")
                    assert int(redis_command("PTTL", session_key)) > 40000

                    user.request("POST", "/api/logout", {})
                    assert redis_command("PTTL", session_key) == "-2"
                    other.cookie = original_cookie
                    other.request("GET", "/api/me", expected=401)

                    # 仅清理当前隔离测试的限流桶，使后续过期检查相互独立
                    redis_command("DEL", "study-fixture:rate:auth:127.0.0.1")
                    user = login(first_port, account)
                    session_key = "study-fixture:session:" + user.cookie.partition("=")[2]
                    assert redis_command("PEXPIRE", session_key, "1") == "1"
                    until(lambda: redis_command("PTTL", session_key) == "-2")
                    user.request("GET", "/api/me", expected=401)
                    # 关闭 Redis 后，依赖会话的业务接口降级返回 503，进程存活探针 /healthz 仍返回 200
                    store.terminate()
                    store.wait(5)
                    user.request("GET", "/api/me", expected=503)
                    assert user.request("GET", "/healthz") == b"ok\n"
            finally:
                if store.poll() is None:
                    store.terminate()
                    store.wait(5)


def mysql(query):
    where = urlparse(os.environ["MYSQL_TEST_HOST"])
    return subprocess.check_output(["mysql", "--no-defaults", "--protocol=tcp",
        "--host", where.hostname, "--port", str(where.port), "--user", os.environ["MYSQL_TEST_USER"],
        "-NB", "-e", query], env=dict(os.environ, MYSQL_PWD=os.environ["MYSQL_TEST_PASSWORD"]),
        text=True, timeout=5).strip()


@contextlib.contextmanager
def broker(script, port):
    work = tempfile.TemporaryDirectory(prefix="study-rabbit-")
    root = pathlib.Path(work.name)
    (root / "config" / "erlang").mkdir(parents=True)
    node = "study" + secrets.token_hex(5) + "@localhost"
    config = root / "rabbitmq.conf"
    management_port = free_port()
    config.write_text(f"listeners.tcp.1 = 127.0.0.1:{port}\n"
                      f"management.tcp.ip = 127.0.0.1\nmanagement.tcp.port = {management_port}\n")
    plugins = root / "enabled_plugins"
    plugins.write_text("[rabbitmq_management].\n")
    env = dict(os.environ, RABBITMQ_NODENAME=node,
               RABBITMQ_DIST_PORT=str(free_port()), RABBITMQ_CONFIG_FILE=str(config),
               RABBITMQ_ENABLED_PLUGINS_FILE=str(plugins),
               RABBITMQ_LOG_BASE=str(root / "log"), RABBITMQ_MNESIA_BASE=str(root / "db"),
               RABBITMQ_PID_FILE=str(root / "rabbit.pid"),
               XDG_CONFIG_HOME=str(root / "config"), ERL_FLAGS="+S 2:2 +A 2", ERL_CRASH_DUMP_SECONDS="0")
    with (root / "console").open("wb") as logs, subprocess.Popen(
            [script], cwd=root, stdout=logs, stderr=subprocess.STDOUT, env=env,
            start_new_session=True) as process:
        try:
            def ready():
                if process.poll() is not None:
                    raise RuntimeError("RabbitMQ stopped during startup")
                return listening(port) and listening(management_port)
            until(ready, seconds=30)

            def publish(payload):
                data = {"properties": {}, "routing_key": "http-study.chat.v1",
                        "payload": payload, "payload_encoding": "string"}
                headers = {"Content-Type": "application/json",
                           "Authorization": "Basic " + base64.b64encode(b"guest:guest").decode()}
                with contextlib.closing(http.client.HTTPConnection("127.0.0.1", management_port, timeout=4)) as conn:
                    conn.request("POST", "/api/exchanges/%2F/amq.default/publish", json.dumps(data), headers)
                    with conn.getresponse() as reply:
                        assert reply.status == 200 and json.loads(reply.read())["routed"]
            yield publish
        except Exception:
            print((root / "console").read_text(errors="replace")[-7000:])
            raise
        finally:
            if process.poll() is None:
                os.killpg(process.pid, signal.SIGTERM)
                try:
                    process.wait(10)
                except subprocess.TimeoutExpired:
                    os.killpg(process.pid, signal.SIGKILL)
    work.cleanup()


# 场景 4：RabbitMQ Outbox 暂存、消费失败保留重试、重复消费幂等与畸形消息隔离
def mq(executable):
    candidates = sorted(pathlib.Path("/usr/lib/rabbitmq/lib").glob("rabbitmq_server-*/sbin/rabbitmq-server"))
    if not candidates or not shutil.which("mysql"):
        return 77
    port = free_port()
    broker_port = free_port()
    env = {"MQ_HOST": "127.0.0.1", "MQ_PORT": str(broker_port), "MQ_USER": "guest", "MQ_PASSWORD": "guest"}
    with mock_provider() as (base, _):
        env.update(AI_URL=base + "/bailian", AI_MODEL="fixture")
        with run_server(executable, port, env):
            # 1. MQ 未启动时，问答数据先原子写入 chat_outbox 积压待投递，chat_messages 暂为空
            account = register(port)
            user = login(port, account)
            created = user.request("POST", "/api/conversations", {"title": "Recover", "question": "msg"}, expected=201)
            ident = created["conversation_id"]
            assert all(c in "0123456789abcdef-" for c in ident)
            where = " WHERE conversation_id = '" + ident + "'"
            path = "/api/conversations/" + ident
            user.request("POST", path + "/reply", {})
            assert len(user.request("GET", path)["messages"]) == 2
            assert mysql("SELECT COUNT(*) FROM ai_study.chat_outbox" + where) == "2"
            assert mysql("SELECT COUNT(*) FROM ai_study.chat_messages" + where) == "0"
            assert b"study_mq_outbox_backlog 2" in user.request("GET", "/metrics")
            first_event = mysql("SELECT MIN(event_id) FROM ai_study.chat_outbox" + where)

        # 预先往目标表插一条冲突主键，故意让消费者首次 INSERT 失败，验证 Outbox 记录不会被误删
        mysql("INSERT INTO ai_study.chat_messages (conversation_id, seq_no, role, content) "
              "SELECT conversation_id, seq_no, role, content FROM ai_study.chat_outbox"
              + where + " AND seq_no = 1")
        with broker(str(candidates[-1]), broker_port) as publish:
            with run_server(executable, port, env):
                user = login(port, account)
                until(lambda: b"study_mq_errors_total 0" not in user.request("GET", "/metrics"))
                assert mysql("SELECT COUNT(*) FROM ai_study.chat_outbox" + where + " AND seq_no = 1") == "1"
                mysql("DELETE FROM ai_study.chat_messages" + where + " AND seq_no = 1")
                until(lambda: mysql("SELECT COUNT(*) FROM ai_study.chat_outbox" + where) == "0")
                assert mysql("SELECT COUNT(*) FROM ai_study.chat_messages" + where) == "2"

                # 先投递一条已落库的重复事件（验证幂等），再投递非法格式事件；prefetch=1 保证按顺序处理
                publish(first_event)
                publish("invalid")
                until(lambda: b"study_mq_quarantined_total 1" in user.request("GET", "/metrics"))
                assert mysql("SELECT COUNT(*) FROM ai_study.chat_outbox_quarantine "
                             "WHERE reason = 'invalid-event-id' AND payload_bytes = 7") == "1"
                assert mysql("SELECT COUNT(*) FROM ai_study.chat_messages" + where) == "2"
                user.request("POST", path + "/reply", {"question": "again"})
                until(lambda: mysql("SELECT COUNT(*) FROM ai_study.chat_messages" + where) == "4")
                assert [m["seq_no"] for m in user.request("GET", path)["messages"]] == [1, 2, 3, 4]


if __name__ == "__main__":
    if not all(os.environ.get(name) for name in ("MYSQL_TEST_USER", "MYSQL_TEST_PASSWORD", "MYSQL_TEST_HOST")):
        raise SystemExit(77)
    scenarios = {"models": model_options, "media": media, "redis": redis, "mq": mq}
    raise SystemExit(scenarios[sys.argv[2]](sys.argv[1]))
