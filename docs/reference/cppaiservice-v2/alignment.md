# Carl CppAIService V2 参考对照

[PDF 全文与页码](article.md) · [70 页逐项对齐](pdf-coverage.md) · [课程与验收](roadmap.md) · [学习仓库当前状态](../../../PROJECT_STATE.md)

- 公开源码核对：Kama-HTTPServer `a441c11` 和 CppAIService `5c818c4` 的 `HttpServer/` 子树均为 `2ab3d2529d1be34fb9b20ffc841b91ade1d9d665`。[Kama 框架](https://github.com/youngyangyang04/Kama-HTTPServer/tree/a441c11a9a2c9dc149508a9cbe6c1bb20c5a7a18/HttpServer) · [CppAIService](https://github.com/youngyangyang04/CppAIService/tree/5c818c42824cfff42969b4c63fdc7355a5bbd0fc)
- PDF 的表结构、流程图、部署步骤和扩展讨论与源码结合使用。公开快照有应用代码和 HTML 页面，未找到 Dockerfile/Compose、建表 SQL、ONNX 模型和证书。参考源码只做静态核对，镜像、外部服务和端到端行为未实测。
- 归档保留 70 个页标、34 幅图和 39 个编号代码片段。转录出处、遮盖与页码说明见[参考导航](README.md)及[文章](article.md)。

## 从实际入口读源码

1. `main → ChatServer` 初始化 MySQL、Session、CORS、路由，按用户与会话恢复 `AIHelper`，配置 Muduo I/O 线程，启动 MQ 消费和监听。[PDF 11–14、35–37 页](article.md#pdf-11) · [main.cpp](https://github.com/youngyangyang04/CppAIService/blob/5c818c42824cfff42969b4c63fdc7355a5bbd0fc/AIApps/ChatServer/src/main.cpp)
2. 浏览器发 `POST /chat/send-new-session`，经 HTTP 解析和 Router 命中创建 Handler。Handler 查 Session、解析 JSON、创建聊天 ID 和 AIHelper，调用 `chat`，用 JSON 回答。旧对话发送、会话列表、历史分别走 `/chat/send`、`/chat/sessions`、`/chat/history`。[PDF 8–14 页](article.md#pdf-08) · [路由注册](https://github.com/youngyangyang04/CppAIService/blob/5c818c42824cfff42969b4c63fdc7355a5bbd0fc/AIApps/ChatServer/src/ChatServer.cpp#L117)
3. `AIHelper::chat → StrategyFactory → buildRequest → executeCurl → parseResponse`。工具模式多一轮解析与 `AIToolRegistry::invoke`，再将结果送入第二次推理。历史追加后由 `MQManager` 发布，消费者写 MySQL 后确认。[PDF 37–42 页](article.md#pdf-37) · [PDF 47–58 页](article.md#pdf-47) · [AIUtil 源码](https://github.com/youngyangyang04/CppAIService/tree/5c818c42824cfff42969b4c63fdc7355a5bbd0fc/AIApps/ChatServer/src/AIUtil)

## 按模块查参考和差异

| 范围 | 参考证据 | 学习项目要点 |
|---|---|---|
| HTTP | `HttpServer/src/http`、Router、CORS 和 SSL。请求后 reset，按版本与 Connection 管理连接。一次回调只见一次 gotAll 检查，流水输入需进一步验证。[PDF 8–14 页](article.md#pdf-08) | 自研短连接底座直接复用，连接复用和预检在模块 7 验收，服务端 TLS 放模块 8 最后一项。 |
| HTTPS | `SslConfig`、`SslContext`、`SslConnection` 接入 HttpServer 的握手、读写与解析路径。[Kama SSL 源码](https://github.com/youngyangyang04/Kama-HTTPServer/tree/a441c11a9a2c9dc149508a9cbe6c1bb20c5a7a18/HttpServer/src/ssl) | Redis、SSE 和工程整理后最后接入，覆盖证书、握手、Secure Cookie 和完整业务回归。 |
| 线程 | `setThreadNum(4)` 调 Muduo I/O 线程数。模型调用仍由 HTTP 业务同步等待，MQ 使用自己的消费者线程。[PDF 11–14、63–65 页](article.md#pdf-11) | 自研 N02 是额外的业务线程隔离，和增加 I/O 线程的职责不同。满载、断连、回包和停机按模块 1 验收。 |
| 账号与 Session | ChatLogin/Register/Logout Handler 与内存 Session。[PDF 5–6、9–13 页](article.md#pdf-05) | 现有 Cookie Demo 接真实账号、授权和对话归属。身份 Session 对应登录态，聊天 sessionId 对应我们的 conversation_id，HttpContext 对应 TCP 解析状态。 |
| MySQL 和历史 | `MysqlUtil` 与连接池，文章提供 `users`、`chat_message` DDL；恢复历史按 `ts ASC, id ASC`。第 36 页代码为两层 `unordered_map`，会话列表另有映射。第 60 页面试题的类型和 DDL 中 id 的用途与源码有差异，以对应场景与部署证据为准。[PDF 5–6 页](article.md#pdf-05) · [PDF 35–37 页](article.md#pdf-35) | 用已有 `conversations/chat_messages`、`seq_no`、事务和 Lease，补用户归属、列表与上下文恢复。ChatRoutes 已入库。 |
| 模型与 RAG | 4 个策略包括百炼普通、豆包、托管百炼 RAG 和工具模式；RAG 由知识库配置与百炼应用 ID 接入。[PDF 26–30 页](article.md#pdf-26) · [PDF 37–42 页](article.md#pdf-37) | 先跑真模型与上下文，再加策略和知识库。仓库未核实自主向量检索管线。 |
| 工具 | `AIConfig` + `AIToolRegistry` 注册天气、时间，解析第一次推理并调本地工具后二次回答。[PDF 49–58 页](article.md#pdf-49) | 对齐两段式工具调用。标准 MCP JSON-RPC、传输和发现属于另一层能力。 |
| 异步入库 | `MQManager → RabbitMQThreadPool → MysqlUtil`，写库回调后 BasicAck。故障后的投递、重试和幂等未实测。[PDF 63 页](article.md#pdf-63) | 现有同步事务稳定后接结构化事件、提交后确认、重试和重复消费验收。 |
| 图像与语音 | `/upload/send` 解码并用 OpenCV/ONNX 做 MobileNetV2 分类。`/chat/tts` 创建任务、轮询、返回 speech_url。第 43 页说明 ASR 有封装但成品未用。[PDF 5–10 页](article.md#pdf-05) · [PDF 42–47 页](article.md#pdf-42) | 对齐分类与 TTS。ASR 保持可选，OCR/检测与图像 MQ 未核实端到端路径。 |
| 部署与增强 | HTML 资源、CMake，PDF 说明外部服务配置与 Docker 启动。第 63–70 页讨论流式、多租户、观测等演进。[PDF 19–35 页](article.md#pdf-19) · [PDF 63–70 页](article.md#pdf-63) | Docker 可复现发布为 V2 交付，Redis Session、限流和 SSE 按我们的最终交付路线验收。 |

章节状态到 [课程路线](roadmap.md) 查，测试结果到 [工程状态](../../../PROJECT_STATE.md) 查。


## 独立交付副本的参考核对

两套 GitHub 源码按固定提交取完整快照。CppAIService 100 个文件，Kama-HTTPServer 70 个文件，逐文件比较两个 HttpServer 子树内容相同。Linux 侧 Muduo 基线为 f1fc77e0c13b80e5086ff457362c8a86d1b609d4。[CppAIService 5c818c4](https://github.com/youngyangyang04/CppAIService/tree/5c818c42824cfff42969b4c63fdc7355a5bbd0fc) · [Kama-HTTPServer a441c11](https://github.com/youngyangyang04/Kama-HTTPServer/tree/a441c11a9a2c9dc149508a9cbe6c1bb20c5a7a18)

PDF 原件 article-only-raw.pdf，70 页，SHA-256 为 e7cd9bac52824269ef66ad87389b31555e08c067fc10cd1e017fefdf9b11d89c。Poppler 提取 69 个有文本页，第 22 页只有图。保留已归档的脱敏转录和 34 幅配图。[PDF 索引](README.md) · [PDF 逐页对照](pdf-coverage.md)

| 范围 | 参考代码与 PDF | 本项目基线及模块 |
|---|---|---|
| HTTP | HttpServer、HttpContext、Router、CORS、SSL；PDF 8–14 页 | Request/Context/Response、静态和动态路由、中间件、400/408/413/414/431/500、业务池已存在。仍为单请求短连接。M01、M07、M08 |
| 线程 | ChatServer main 配置 Muduo I/O；业务回调直接调用模型；MQ 消费线程独立 | N02 已交付，完整请求进入 worker，回包回到所属 EventLoop。未提交基线新增总在途上限与 503。补断连、排空和配置冻结，保留传输线程与业务线程边界。M01 |
| 账号及历史 | 登录/注册/登出 Handler，内存 Session，启动时恢复用户与会话两层历史；PDF 5–6、11–14、35–37 页 | Session、MySQL RAII/Lease、首句事务和历史已实现。加 Argon2id、旧数据迁移与按所有者过滤。M02 |
| AI | AIHelper、策略工厂、百炼与豆包请求、托管知识库、工具注册与两阶段推理；PDF 26–30、37–42、47–58 页 | 加模型抽象、HTTP 超时、历史编排和原创前端。工具只执行服务端允许的能力。知识库采用托管接口。M03、M04 |
| 异步入库 | MQManager 和 RabbitMQThreadPool，发布、消费、数据库回调及确认；PDF 63 页 | 同步 MySQL 事务已存在。用结构化事件、绑定参数、提交后确认与幂等替代传输任意 SQL。M05 |
| 图片与语音 | ImageRecognizer 调 OpenCV DNN 读取 ONNX，图片上传 Handler；AISpeechProcessor 创建和轮询语音任务；PDF 5–10、42–47 页 | 加有界解码与分类、TTS。参考未提供 ONNX 模型资产，真实分类验收需明确的模型及标签。M06 |
| 延伸功能 | PDF 63–70 页涵盖重试、观测、SSE 和租户讨论 | Redis Session/限流、SSE、观测、部署为本工程交付。标准 MCP 与自主向量检索不属于参考运行主链。M08、M09 |

原项目自己的 N02 独立业务池、参数化数据库事务及 HTTP 上限优先沿用。参考源码用于比对能力和调用链。源码档案没有提供完整的 Compose、DDL、ONNX、证书和生产配置，具体联调证据在项目状态中逐项记录。
