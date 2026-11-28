# 前端工程架构与核心调用链（FRONTEND_ARCHITECTURE.md）

---

## 1. 目录组织

```text
frontend/
├── index.html                   # 零内联脚本入口，挂载 #root
├── vite.config.ts               # 开发反向代理 (/api, /healthz) + C++ 兼容单包输出 (app.js + app.css)
├── vitest.config.ts             # Vitest + jsdom 单元测试配置
└── src/
    ├── main.tsx                 # 挂载前同步应用 theme/fontScale，渲染 <App />
    ├── App.tsx                  # 顶层组合：偏好、模式探测、Auth、Chat、Media、Settings 与 Toast
    ├── styles/globals.css       # Tailwind v4 语义令牌（浅色/深色）、Markdown 排版、highlight.js 主题
    ├── types/
    │   ├── api.ts               # 严格对齐 C++ 后端的请求/响应/SSE 类型定义
    │   └── preferences.ts       # 主题、字号、快捷键、数据源与 Mock 故障配置类型
    ├── lib/
    │   ├── validation.ts        # 与 C++ Api.h 一致的 UTF-8 字节长度及表单校验
    │   ├── sse.ts               # 增量分块 SSE 解析器（兼容任意 TCP 拆包与 CRLF）
    │   └── errors.ts            # 统一 ApiClientError，处理 401/403/408/409/413/429/5xx 与中文提示
    ├── api/
    │   ├── client.ts            # StudyApiClient 统一抽象接口
    │   ├── realClient.ts        # 真实 fetch() 实现（Cookie、超时、取消、SSE 流读取）
    │   ├── mockClient.ts        # 本地可持久化 Mock 引擎 + 异常注入模拟器
    │   └── index.ts             # 集中切换 Real / Mock 及 /healthz 自动探测
    ├── hooks/
    │   ├── usePreferences.ts    # 外观与交互偏好持久化 + 系统暗色监听
    │   ├── useAuth.ts           # 会话引导 (/api/me)、登录、注册、注销与 401 过期回收
    │   ├── useChat.ts           # 会话分页、详情拉取、流式发送/停止/重试/重问与乐观状态
    │   ├── useImageClassify.ts  # 独立并行的图片预览、Base64 编码、分类请求与取消重试
    │   └── useTts.ts            # TTS 任务创建 + 有限轮询 + Audio 生命周期与 Blob 释放
    ├── components/
    │   ├── ui/                  # BrandMark, Button, Badge, Modal, Toast
    │   ├── auth/                # AuthScreen（分栏登录/注册、表单校验、数据源切换）
    │   ├── layout/              # Sidebar（桌面可收起 + 移动抽屉）, TopBar
    │   ├── chat/                # ModelSelector, WelcomeScreen, MarkdownContent, MessageItem, MessageList, ImageClassifyBar, Composer
    │   └── settings/            # SettingsModal（账号、外观、连接探测、Mock 故障注入、接口对照表）
    └── __tests__/               # SSE、校验、错误映射与 Mock 契约单元测试
```

---

## 2. 分层数据流与职责边界

```text
[ UI Components ]  ── 仅关心展示与事件回调，不直接调用 fetch()
        │
        ▼
[ Domain Hooks ]   ── useAuth / useChat / useImageClassify / useTts / usePreferences
        │             统一管理加载态、乐观 UI、AbortController、401 过期联动
        ▼
[ StudyApiClient ] ── 抽象接口，由 api/index.ts 集中切换
   ├── RealApiClient  ── fetch + credentials:'include' + SseParser + 超时控制
   └── MockApiClient  ── localStorage + 分片模拟流 + 异常模拟器
        │
        ▼
[ C++ HTTP Server ]── Muduo I/O → ApiPolicy → Redis限流 → Worker → MySQL / LLM / ONNX / TTS
```

---

## 3. 五条核心端到端调用链（教学参考）

### 调用链 1：用户点击登录 → 收到服务端响应 → 进入工作台

1. **表单提交与前端预校验**：用户在 `AuthScreen.tsx` 点击「登录并进入工作台」→ 触发 `handleSubmit()` → 调用 `validateUsername()`（匹配 `[a-z0-9_]{3,32}`）与 `validatePassword()`（UTF-8 `8..128` 字节）。
2. **调用鉴权 Hook**：校验通过后置 `submitting = true`，调用 `auth.login(username, password)`（`src/hooks/useAuth.ts`）。
3. **API 层发起 HTTP 请求**：`RealApiClient.login()` 调用 `requestJson('/login', { method: 'POST', body: { username, password } })`：
   - 携带 `Content-Type: application/json` 与 `credentials: 'include'`；
   - 组合 `AbortController` 与 15 秒超时定时器。
4. **C++ 后端处理**：`HttpServer::onMessage` 解析报文 → 投递至业务线程池 → `ApiPolicy::before` 校验 `Origin` 与 JSON 头 → Redis `RateLimit::before` 执行 Lua 限流 → `AccountRoutes` 查询 `ai_study.users` 并执行 Argon2id 校验 → `SessionManager::createSession` 生成 256-bit 随机 ID 存入 Redis 并附加 `Set-Cookie: sessionId=...; HttpOnly; SameSite=Lax`。
5. **前端状态切换与工作区初始化**：浏览器自动保存 `HttpOnly` Cookie → `useAuth` 将 `user` 置为 `{ username }`、`phase` 切为 `'authenticated'` → `App.tsx` 激活 `useChat` → `useChat.bootstrap()` 并发请求 `GET /api/conversations`、`GET /api/models`、`GET /api/media`，渲染完整对话工作台。

---

### 调用链 2：用户发送 AI 消息 → 界面展示模型回复

1. **输入与字节校验**：用户在 `Composer.tsx` 输入问题，实时通过 `utf8ByteLength()` 校验不超过 `4096` 字节，按下 `Enter`（或 `Ctrl/⌘+Enter`）触发 `onSend(text)`。
2. **新建对话或续聊分支**（`src/hooks/useChat.ts` 的 `sendMessage()`）：
   - **若是新建对话（`activeId === null`）**：先调用 `POST /api/conversations`（传 `title`、`question`、`model`），C++ 后端在单个 MySQL 事务中写入 `conversations` 与 `seq_no=1` 的用户消息。前端拿到 `conversation_id` 后立刻插入左侧列表并渲染首条用户气泡，随后调用 `runStreamTurn(id, undefined, model)`（**省略 `question`**，遵循后端待取回轮次协议）。
   - **若是已有对话续聊**：乐观渲染用户气泡（`optimisticUserText`），直接调用 `runStreamTurn(id, question, model)`。
3. **流式推理与状态回写**：`runStreamTurn()` 创建 `AbortController` 并调用 `client.streamReply()` → 逐步追加 `streamContent` 实时渲染 Markdown。
4. **持久化回读对齐**：收到 `done` 事件后，前端调用 `fetchAllMessages(convId)`（`GET /api/conversations/:id`）从服务端同步权威消息序列，附加本次观察到的 `X-Request-ID` 与耗时，清空乐观态与流式预览，完成该轮闭环。

---

### 调用链 3：用户切换历史会话 → 页面状态更新

1. **点击会话项**：用户在 `Sidebar.tsx` 点击某条历史记录 → 调用 `chat.selectConversation(id)`（移动端同步关闭抽屉）。
2. **并发保护**：若当前 `isStreaming === true`，阻止切换并弹出温和 Toast 提示先停止当前生成，避免旧流与新会话状态错乱。
3. **按游标拉取完整历史**：置 `loadingMessages = true`，清空旧错误与乐观气泡 → `fetchAllMessages(id)` 调用 `GET /api/conversations/:id?limit=100`，若 `next_after !== null` 则按 `after=<seq_no>` 循环拉取后续分页。
4. **视图同步**：后端返回 `{ conversation_id, title, model, messages, next_after }` → 更新 `activeId`、`activeTitle`、`messages` 及顶部模型选择器的 `selectedModel` → `MessageList.tsx` 侦测 `activeId` 变化，重置滚动吸附并滚至最新一条消息。

---

### 调用链 4：请求失败 → 错误分类与恢复提示

1. **错误捕获与标准化**：无论失败源自 HTTP 4xx/5xx、SSE `event: error`、客户端 15s/90s 超时、还是离线 `TypeError`，均在 `RealApiClient` 中统一转换为 `ApiClientError`（含 `kind`、`status`、`message`、`requestId`、`retryAfterSeconds`、`retryable`）。
2. **错误分级响应**：
   - **`401 unauthorized`**：`useChat.handleError()` 触发 `auth.expireSession()`，自动切回登录页并在顶部展示「登录已过期」横幅，保护用户隐私且清理媒体状态。
   - **`409 conflict`**：`MessageList.tsx` 渲染冲突提示卡片，提供「刷新最新历史」按钮，一键重新同步服务端 `seq_no`。
   - **`429 rate_limited`**：解析服务端 `Retry-After` 响应头，启动每秒倒计时，倒计时期间禁用重试按钮，归零后允许一键重试。
   - **`502/503/504/timeout/network`**：显示带 `X-Request-ID` 的结构化错误卡片与「重试本次请求」按钮；若为新建会话首句失败，保留 `seq_no=1` 用户消息并在输入区上方显示「继续获取回复」横幅。
   - **主动停止（`aborted`）**：不显示红框错误，仅弹出中性 Toast「已停止本次生成，未写入残缺回复」。

---

### 调用链 5：流式响应（SSE）接收、增量解析与渲染

1. **建立流式 HTTP POST**：`RealApiClient.streamReply()` 发送 `POST /api/conversations/:id/stream`，携带 `Accept: text/event-stream` 与 `Content-Type: application/json`。
2. **读取字节流**：通过 `response.body.getReader()` 循环 `await reader.read()`，每次获取 `Uint8Array` 后使用 `TextDecoder.decode(value, { stream: true })` 安全解码跨分片的 UTF-8 中文多字节字符（避免汉字被截断成乱码）。
3. **增量帧解析（`src/lib/sse.ts`）**：`SseParser.push(chunk)` 维护内部残余缓冲 `buffer`，按 `\n\n` 或 `\r\n\r\n` 切分完整帧：
   - 提取 `event:` 与 `data:` 行并 `JSON.parse()`；
   - `event: ready` → 更新阶段为 `'streaming'` 并显示后端实际选用的模型策略；
   - `event: delta` → 追加 `data.text` 到 `streamContent`，`MarkdownContent` 增量渲染正文与闪烁光标；
   - `event: done` → 标记流完整结束，避免把断流误判为成功；
   - `event: error` → 立即抛出 `ApiClientError` 进入错误恢复链路。
4. **智能滚动与主动取消**：`MessageList.tsx` 仅在用户位于底部 72px 内时跟随新 token 滚动；一旦用户向上翻阅历史，立即暂停自动拉扯并浮出「回到底部」按钮。点击「停止」按钮时 `AbortController.abort()` 中断 `fetch` 并调用 `reader.cancel()`，C++ 服务端随即感知断开并释放 worker。
