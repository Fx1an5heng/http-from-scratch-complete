# 架构与运行边界

~~~mermaid
flowchart LR
  UI["原创 Web 界面"] --> TLS["可选 Caddy HTTPS"]
  UI -->|原生 HTTPS| A
  TLS --> A["主 EventLoop · accept 与停机信号"]
  A --> IO["I/O EventLoop 池 · 每条连接固定归属"]
  IO --> W["有界业务线程池"]
  W --> IO
  W --> R["Redis Session 与限流"]
  W --> DB["MySQL 用户、对话、消息与 Outbox"]
  W --> AI["libcurl 模型、知识库、工具与 TTS"]
  W --> V["OpenCV · MobileNetV2"]
  DB --> MQ["RabbitMQ 后台发布与消费"]
  MQ --> DB
~~~

`src/main.cpp` 解析可选命令行参数（`-p` / `-t` / `-w` / `-h`）、加载 `Settings::fromEnvironment()`，构造并驱动 `app::StudyServer`（`initialize()` -> `start()`）。`StudyServer` 按领域分为 `initializeMiddleware()`、`initializeSession()`、`initializeRouter()` 三个初始化阶段，严格按成员声明顺序完成逆序析构，确保 `HttpServer` 先排空工作线程与 I/O 线程，再释放 Outbox、MySQL 连接池与 Redis/媒体依赖。

`HttpTcpListener` 用 Muduo 的 `Acceptor` 接收 socket，用 `EventLoopThreadPool::getNextLoop()` 轮询选择连接所属 I/O 线程。该线程建立 `TcpConnection`，独占 Channel、输入和输出 Buffer、HTTP Context 与接收定时器。共享的连接表只做准入、计数和停机关联，访问时加锁。完整 `HttpRequest` 移交给业务线程，经中间件和 Router 执行业务。回包用 `queueInLoop` 投递回这条连接的线程。一个连接同时最多执行一个请求，流水请求暂存在有上限的输入 Buffer 中。

`SIGTERM` 或 `SIGINT` 经 eventfd 唤醒主循环。停机先关闭业务准入，已接收的业务任务结束后停止监听，再给各 I/O 线程最多两秒处理已排队的回包和写缓冲。连接在所属线程关闭并移除 Channel，主循环确认连接表清空才退出。监听器随后 join I/O 线程，业务对象和外部依赖按原有对象生命周期释放。

对话创建把所有者和首条用户消息写进同一事务。回复流程读历史、释放 Lease、调用模型，然后重借连接。在事务中锁定对话并比较最后消息序号。模型失败或并发冲突时当前轮没有半条数据写入。启用 RabbitMQ 后 Outbox 行提交即可从统一视图读到，后台发布持久消息并等待确认，消费时按事件 ID 搬迁数据并在提交后确认。无法解析的消息仅以长度、队列名、原因归档到 MySQL，写完才确认。消费写库失败时保留 Outbox 行和未确认消息，由后台重连重试。

用户口令使用 Argon2id。登录轮换 ID，登出删除会话，Redis GETEX 原子续期。聊天和 TTS 记录检查用户归属。可配置同源请求校验、限流和 Secure Cookie。Caddy 终止 TLS 并覆盖来源 IP，后端保持回环监听。Compose 中 Caddy 和应用共享网络命名空间，依赖服务使用内部网络。API 的 Origin 和 OPTIONS 先由 `ApiPolicy` 检查，预检在 Redis 限流和业务之前返回。默认只允许自己配置的 Origin，指定其他 Origin 时逐个匹配。

HTTP 支持 GET、HEAD、POST、PATCH、DELETE 与 HTTP/1.0 和 1.1。HEAD 优先使用显式 HEAD 路由，再复用 GET 路由，序列化时保留 Content-Length 并省略正文。请求体按 Content-Length 或 HTTP/1.1 的 chunked 定界。chunked 解析逐块消费十六进制长度、正文和 CRLF，遇零块后处理 trailer，在空行结束时交付完整正文，并把下一条请求留在 Buffer。正文上限为 1 MiB，chunk 元数据另有 32 KiB 上限。

对话管理路由提供 `GET /api/conversations`（按 `updated_at DESC, conversation_id DESC` 活跃时间复合游标分页）、`POST /api/conversations`、`GET /api/conversations/:id`、`PATCH /api/conversations/:id`（重命名）、`DELETE /api/conversations/:id`（级联删除）、`POST /api/conversations/:id/reply`、`POST /api/conversations/:id/stream` 与 `POST /api/conversations/:id/regenerate`（锁定 Outbox/消息表原地替换末条回复，支持 JSON 与 SSE）。

原生 TLS 在 `HttpServer` 层自动补充 `Strict-Transport-Security`、`X-Content-Type-Options`、`Referrer-Policy` 响应头，并在收到对端 TLS `close_notify` 时立即标记连接断开，及时取消在途模型流。监听地址可通过 `HTTP_BIND` 配置（默认 `127.0.0.1`）。前端工程位于 `frontend/`（React 19 + TypeScript + Vite 6 + Tailwind CSS v4），生产构建直接输出单一 `index.html`、`app.js`、`app.css` 并由 `CMakeLists.txt` 与 `Dockerfile` 直接安装至运行镜像。

浏览器调用 `POST /api/conversations/:id/stream` 时，`ChatRoutes` 验证归属并读取最近的对话。模型客户端加上系统 Prompt，经 libcurl 调 DeepSeek，取 SSE 的 `delta.content`。业务线程把事件投递到所属 I/O 线程，由后者通过 HTTP/1.1 chunked 输出。收到完整模型响应并完成 MySQL 写事务后发 `done`。断开或错误路径通过相应的流事件和数据库回归验证。知识库接口返回完整答案后以单个片段发送。I/O 线程标记连接断开，libcurl 的传输进度回调读取该状态，终止没有即时数据返回的上游请求。待投递到 I/O 的流分片和套接字缓冲各有限额。工具模式先用已注册工具的规格组织选择提示，再用校验过的工具结果组织第二次问答。HTTP 生成请求 ID，模型、工具和 TTS 的出站调用沿用它。

| 目录 | 职责 |
|---|---|
| include/ 和 src/ 下的 http、router、middleware、session、db | 按领域对应公开头文件与框架实现 |
| src/main.cpp 和 src/app | 进程入口、应用装配、配置、路由、停机 |
| src/ai、src/media | 模型传输、工具注册、图像和语音 |
| src/queue、src/redis | Outbox、Redis 存储和限流 |
| sql/、tests/、frontend/、web/、deploy/ | 数据库迁移、测试、React 生产前端、旧版静态页与部署配置 |

标准 MCP 与 ASR 属于后续扩展，当前验收覆盖受控工具调用、托管知识库、图片分类与长文本 TTS。

## 原生 HTTPS 与依赖复用

原生 HTTPS 在启动时加载证书链和匹配的私钥，最低 TLS 1.2。每条连接在所属 I/O 线程维护一个 SSL 与两个内存 BIO，读入密文、完成握手并把明文交给已有 HTTP 解析器。HTTP、HEAD、SSE 和关闭通知由同一个发送入口加密，Muduo 仍负责 fd 与背压。工作线程只接触明文请求和响应。Caddy 仍作为可单独选用的部署入口。

Redis Client 的空闲连接由 mutex 管理，申请、归还持锁，建连、AUTH 和命令 I/O 在锁外。断线淘汰连接，后续请求重新建立。Redis 写命令遇到丢失回复时直接报错，避免不确定结果下重放。ModelFactory 保存注册的构造器，启动时建立 AIStrategy 实例，路由通过统一接口调用。OpenCV 负责图像预处理，ONNX Runtime Session 执行 MobileNetV2。

请求事务仍写入 MySQL Outbox。RabbitMQ 将投递确认和消费后的数据库搬迁移到后台线程，不能据此宣称请求不写库或写入削峰。
