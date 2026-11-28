# 前后端接口契约（API_CONTRACT.md）

本文档严格依据 C++ 后端真实源码核对编写（`src/app/AccountRoutes.cpp`、`src/app/ChatRoutes.cpp`、`src/app/MediaRoutes.cpp`、`src/app/ApiPolicy.cpp`、`src/app/OperationsRoutes.cpp`、`src/app/WebRoutes.cpp`、`src/http/HttpServer.cpp`），所有列出接口均已与前端 `RealApiClient` 完成真实对接。

---

## 1. 通用传输与安全约定

- **认证方式**：`HttpOnly` Cookie（`sessionId=<64位十六进制>; Path=/; Max-Age=<ttl>; HttpOnly; SameSite=Lax[; Secure]`）。前端所有 `fetch` 均携带 `credentials: 'include'`。
- **JSON 要求**：`ApiPolicy.cpp` 强制要求所有 `/api/*` 的 `POST` 与 `PATCH` 请求携带 `Content-Type: application/json`，否则返回 `415 Unsupported Media Type`；`DELETE` 不强制 `Content-Type`。即使是空请求体（如 `/api/logout`、待取回轮次的 `/stream` 或 `/regenerate`），也必须发送 `{}`。
- **跨域与来源校验**：后端允许 `HTTP_ORIGIN` 及 `HTTP_CORS_ORIGINS` 中的来源，预检允许 `GET, HEAD, POST, PATCH, DELETE`，暴露 `Retry-After` 与 `X-Request-ID` 响应头。Vite 开发/预览服务器通过 `server.proxy` / `preview.proxy` 转发并改写 `Origin`。
- **统一错误体**：`{ "error": "<英文错误说明>" }`，SSE 流式报错额外附带 `"status": <http_status>`，由 `src/lib/errors.ts` 与 `RealApiClient` 精确映射为中文提示并保留 `X-Request-ID` 与 `Retry-After`。
- **安全响应头**：Caddy HTTPS 与 C++ 原生 OpenSSL TLS 均统一输出 `Strict-Transport-Security: max-age=31536000`、`X-Content-Type-Options: nosniff`、`Referrer-Policy: same-origin`；静态入口页输出严格 CSP `default-src 'self'; img-src 'self' blob:; media-src 'self' https:; object-src 'none'; base-uri 'none'; frame-ancestors 'none'`。

---

## 2. 真实已实现接口（已全量对接 `RealApiClient`）

### 2.1 运维探测

| 方法与路径 | 请求 | 成功响应 | 说明 |
| --- | --- | --- | --- |
| `GET /healthz` | 无 | `200 text/plain`：`ok\n` | 启动时及设置页用于探测后端是否在线 |
| `GET /readyz` | 无 | `200`：`ready\n` / `503` | MySQL 与 Redis 就绪探针（Caddy 对公网隐藏） |

### 2.2 账号与会话（`AccountRoutes.cpp`）

| 方法与路径 | 请求体 | 成功响应 | 典型错误 |
| --- | --- | --- | --- |
| `GET /api/auth-config` | 无 | `200`：`{ "invite_required": boolean }` | 公开接口，指示前端注册页是否展示邀请码输入框 |
| `POST /api/register` | `{ "username": "alice_01", "password": "password123", "invite_code?": "..." }` | `201`：`{ "username": "alice_01" }` | `400` 校验失败；`403` 邀请码无效（启用 `REGISTER_INVITE_CODE` 时）；`409` 用户名已存在；`429` 限流 |
| `POST /api/login` | `{ "username": "alice_01", "password": "password123" }` | `200`：`{ "username": "alice_01" }` + `Set-Cookie` | `401` 账号或密码错误；`429` 限流 |
| `GET /api/me` | 无（Cookie） | `200`：`{ "username": "alice_01" }` + 续期 Cookie | `401` 未登录或 Session 过期；`503` Redis 不可用 |
| `POST /api/logout` | `{}` | `200`：`{ "signed_out": true }` + 清除 Cookie | `429` 限流 |

### 2.3 模型与对话管理（`ChatRoutes.cpp`）

| 方法与路径 | 参数 / 请求体 | 成功响应 | 关键约束与错误 |
| --- | --- | --- | --- |
| `GET /api/models` | 无 | `200`：`{ "model_options": ["bailian","deepseek","rag","tools"], "default": "bailian" }` | 需登录；按实际已配置云端策略动态返回 |
| `GET /api/conversations` | Query：`after`（复合游标 `<20位微秒时间戳>_<uuid>`）、`limit`（1..100，默认 30） | `200`：`{ "conversations": [{ "conversation_id", "title" }], "next_after": string \| null }` | 仅返回本人会话，按 `updated_at DESC, conversation_id DESC` 最近活跃置顶排序 |
| `POST /api/conversations` | `{ "title": "1..200B", "question": "1..4096B", "model?": "1..32B" }` | `201`：`{ "conversation_id": "<uuid>", "message_count": 1 }` | 原子事务写入会话与 `seq_no=1` 首条用户消息 |
| `GET /api/conversations/:id` | Query：`after`（起始 `seq_no`）、`limit`（1..100，默认 100） | `200`：`{ "conversation_id", "title", "model", "messages": [{ "seq_no", "role", "content" }], "next_after": number \| null }` | 非本人会话返回 `404`；前端自动循环翻页拉全历史 |
| `PATCH /api/conversations/:id` | `{ "title": "新标题（1..200B）" }` | `200`：`{ "conversation_id": "<uuid>", "title": "新标题" }` | 校验归属并保持 `updated_at` 不被无故置顶；空标题返回 `400`，非本人返回 `404` |
| `DELETE /api/conversations/:id` | 无 | `200`：`{ "deleted": true }` | 校验归属后级联删除 `chat_messages` 与 `chat_outbox`；非本人或不存在返回 `404` |
| `POST /api/conversations/:id/reply` | `{ "question?": "1..4096B", "model?": "1..32B" }` | `200`：`{ "answer": "..." }` | 非流式回退接口；支持续答待取回轮次或直接发送新问题 |
| `POST /api/conversations/:id/stream` | Headers：`Accept: text/event-stream`<br>Body：`{ "question?": "1..4096B", "model?": "1..32B" }` | `200 text/event-stream`（HTTP/1.1 chunked） | 若末条为 `user`（待取回）可省略 `question` 续答，也可直接传入新 `question` 覆盖继续；若末条为 `assistant` 则需传入新 `question` |
| `POST /api/conversations/:id/regenerate` | 可选 `Accept: text/event-stream`<br>Body：`{ "model?": "1..32B" }` | JSON `200` 或 SSE 事件流 | 事务锁定 `chat_outbox` / `chat_messages` 末条助手消息原地替换 `content`，不增加 `seq_no`，并同步更新 `updated_at` |

#### SSE 事件格式（`HttpResponse.cpp` & `ChatRoutes.cpp`）

```text
event: ready
data: {"model":"bailian"}

event: delta
data: {"text":"分段内容"}

event: done
data: {"answer":"完整回答文本"}
```

异常时服务端发送结构化状态码与错误消息：

```text
event: error
data: {"error":"Upstream request timed out","status":504}
```

客户端主动取消（`AbortController.abort()`）会断开连接（或发送 TLS `close_notify`），后端在 `HttpServer` 与 `libcurl` 进度回调中即时检测断连并中止上游请求，**不会将残缺回复写入 MySQL**。

### 2.4 多模态媒体（`MediaRoutes.cpp`）

| 方法与路径 | 请求 | 成功响应 | 错误 |
| --- | --- | --- | --- |
| `GET /api/media` | 无 | `200`：`{ "image": boolean, "speech": boolean }` | 前端据此动态显示图片分类与语音朗读入口 |
| `POST /api/classify` | `{ "base64": "<纯 Base64，4..1000000字符>" }` | `200`：`{ "label": "n02111889 Samoyed...", "confidence": 0.91 }` | `400` 坏图或尺寸超 4096 / 8MP；`413` 超 1 MiB；`503` 未配置模型 |
| `POST /api/tts` | `{ "text": "1..16384B" }` | `202`：`{ "task_id": "<48位hex>", "status": "pending" }` | `503` 未配置百度 TTS |
| `GET /api/tts/:id` | 无 | `200`：`{ "status": "pending" \| "failed" }` 或 `{ "status": "done", "speech_url": "https://*.bcebos.com/..." }` | `404` 非本人或已超 3 天；`502/504` 上游异常；自动将百度 `http://*.bcebos.com/` 音频链接升级为 HTTPS 兼容严格 CSP |

---

## 3. 生产构建与部署整合

- `frontend/vite.config.ts` 将生产产物收口为 `frontend/dist/index.html`、`frontend/dist/app.js`、`frontend/dist/app.css`，无内联脚本、无内联样式，完全满足 `WebRoutes.cpp` 严格 CSP。
- 生产构建（`import.meta.env.DEV === false` 且未开启 `VITE_ENABLE_MOCK=true`）自动隐藏本地开发 Mock 切换器和故障模拟器，默认仅连接真实 C++ 后端；本地 `pnpm dev` 仍保留完整 Mock 演示与故障注入能力用于离线开发调试。
- 根目录 `CMakeLists.txt` 与 `Dockerfile` 优先自动安装 `frontend/dist/` 到 `/opt/http-study/share/http-study/web`，单命令 `docker compose up -d --build --wait` 即直接对外提供完整 HTTPS 产品界面。
