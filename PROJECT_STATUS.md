# 工程状态

日常工作树位于常用 WSL Ubuntu 的 /home/lenovo/projects_ai/http-from-scratch-complete，和原仓库同级。迁移经过 ext4 检查及 159 个文件的内容与权限对照，随后在此写入交付文档。原始 WSL 工作树的 88 个文件完整继承，另外保留 7 份 Windows 学习资料。原项目起点是 184776aa0f565a7d4334db320da39d539795dd76，包含两个 HttpServer 未提交文件。交付仓库无提交和远程，继承备份位于 .git/inherited-worktree.tar。

## 最终成品收口与全链路云端验收 · 2026-11-27

本轮完成了前后端、原生 TLS、数据库迁移、Docker/Compose 部署与全链路真实云端服务的最终收口，彻底消除了「停止生成无限重启」「百炼空骨架卡死」「仅 Mock / 只读归档」及部署配置割裂问题：

| 维度 | 本轮落地改动与实测证据 |
|---|---|
| 后端协议与对话完整 CRUD | 扩展 `HttpRequest` 与 `ApiPolicy` 支持 `PATCH` / `DELETE` 及 CORS 预检；新增 [sql/007_conversation_activity.sql](sql/007_conversation_activity.sql) 为 `conversations` 增加 `updated_at TIMESTAMP(6)` 与复合索引；`ChatRoutes` 实现 `GET /api/conversations` 按最近活跃时间倒序复合游标分页、`PATCH /api/conversations/:id` 重命名、`DELETE /api/conversations/:id` 级联删除及 `POST /api/conversations/:id/regenerate`（锁定 `chat_outbox` / `chat_messages` 原地替换末条回复，支持 JSON/SSE，并修复同文更新返回 0 行的边界）。 |
| 模型、工具与原生 TLS | `ModelClient` 对百炼与工具策略显式下发 `enable_thinking: false` 并对流式传输启用 `CURLOPT_LOW_SPEED_LIMIT / TIME` 闲置超时保护（首字延迟降至 ~1.4s）；`ToolRegistry` 透传 `current_units`；`SpeechClient` 升级 `http://*.bcebos.com/` 音频地址为 HTTPS；`SslConnection` / `HttpServer` 在对端 TLS `close_notify` 时立即置断连标记并自动输出 HSTS / `nosniff` / `Referrer-Policy`；`Settings` 支持可配置 `HTTP_BIND` 与默认 30s 模型超时。 |
| 产品级前端与交互修复 | 修复 `Composer` 点击「停止」因未区分 `key` 被原地复用为 `type="submit"` 导致无限重连的根因；解除停流后输入框 `readOnly` 锁定；`useChat` 补齐建会话阶段 `AbortController`、切换会话竞态守卫、设置默认模型不重刷工作区、断流历史对账与非流式回退；`RealApiClient` 全量对接 10/10 真实接口并透传 SSE 结构化 `status`；生产构建自动隐藏 Mock 演示面板与故障模拟器。 |
| 构建与 Compose 统一部署 | `.dockerignore`、`Dockerfile`、`CMakeLists.txt` 直接打包并安装 `frontend/dist/` 到 `/opt/http-study/share/http-study/web`；`compose.yaml` 挂载 `007_conversation_activity.sql`、移除覆写 `config/study.env` 的空字符串环境变量并将默认资产目录对齐至 `build/final-media`；实库 `study-finish-audit-mysql-1` 已原地平滑迁移并保留既有全部历史会话。 |
| 自动化测试 | 前端 `tsc -b --noEmit` 0 错误，Vitest **15/15** 通过（含停止按钮回归与 SSE 状态码单测）；C++ Debug 构建 `-Wall -Wextra -Wpedantic` 0 告警，CTest **20/20** 执行项全部通过（`study_mq` 与 `study_https` 因宿主机无本地 broker/caddy 跳过，已由 Compose 线上栈实测覆盖）。 |
| 线上 HTTPS 云端实测（`https://localhost:18443/`） | 镜像 `http-study:final` 实测通过：**百炼 `qwen3.7-plus` SSE**（首字 ~1.4s）、**中断不写残缺回复**、**DeepSeek SSE**（首字 ~0.4s）、**重命名 / 原地 SSE 重新生成 / 活跃排序 / 级联删除**、**百炼托管 RAG**（命中 `银杏-4726` 并返回来源链接 `[CppAIService_V2_RAG_验收资料]`）、**百炼 + `get_time` 两段式工具调用**（返回准确北京时间；Open-Meteo 气象公网节点本次实测超时并按契约优雅返回 `504`，此前与本地 Mock 回归均已验通）、**ONNX Runtime MobileNetV2**（`Samoyed`，置信度 `0.826`）与**百度长文本 TTS**（返回 `https://*.bcebos.com/` 可播放 14,157 字节 MP3）。 |
| 真机浏览器交互验收 | 生产单包产物直连实库实云完成全流程浏览器 QA：无任何 Mock 演示残留；百炼流式点击「停止」后静待 >3s 不再重启且输入框可直接编辑；跟进流式、侧栏重命名、`重新生成` 原地替换、设置页 10/10 `已启用` + `/healthz`（11ms）、深色模式、F5 刷新持久化恢复、删除清理与 `390×844` 移动端零横向溢出全部通过，**0 Console 错误、0 页面异常**。 |

| 公网发布、防刷保护与产品体验收口 | 新增 `GET /api/auth-config` 与 `REGISTER_INVITE_CODE`（`CRYPTO_memcmp` 常量时间校验）、Redis 原子 24h 按账号 AI/TTS 日限额（`REDIS_DAILY_CHAT_LIMIT=30` / `REDIS_DAILY_TTS_LIMIT=10`）、天气工具 `wttr.in` 自动备用源（实测北京实时天气 8°C 晴朗通过）；前端支持 10 MB 大图 `<canvas>` 本地缩放压缩上传、极速本地秒读（Web Speech API）与云端百度语音双引擎及「回答完自动朗读」、登录/注册独立表单与提示语分离、正常界面隐藏内部 Request ID 并将 Mock/诊断面板收拢至设置页；通过 `scripts/start_public_tunnel.sh` 接入 Cloudflare Tunnel 提供受信任公网 HTTPS 入口。 |

## 百炼普通模型与天气工具实测 · 2026-11-27

WSL 独立工作树的 `tcp_server` 以 Debug 构建并连接临时 MySQL。用百炼北京 `qwen3.7-plus` 调用普通模型，收到约定的回复，随后通过历史接口读取到相同文本。天气模式使用同一个真实模型决策和复述，链路为百炼决策、Open-Meteo 地理编码、Open-Meteo 当前天气、百炼二次回答。相同请求 ID 的四条出站记录均为 HTTP 200，回复已落库。天气数据包含数值和观测时间，当前工具回包未显式传单位。

百炼模型配额页已验证 `qwen3.7-plus` 的「免费额度用完即停」开启。项目自查 `config/study.env` 权限为 `600`，且被 Git 忽略。测试只使用隔离服务和临时数据。`study_models` 与 `study_media` 本地集成用例均通过，媒体用例的百度上游使用夹具。知识库仍是控制台草稿，免费额度用尽或到期后会自动转按量计费。百度长文本 TTS 待实际账号开通和播放验收。

## 聊天回复恢复 · 2026-11-27

旧版对普通 JSON 和 SSE 共用 256 KiB 的传输预算。SSE 的逐片元数据能在正文仍合规时用完预算，产生 `Upstream transfer failed`。现在普通 JSON 保留原上限，SSE 单独使用 4 MiB，单事件与答案长度继续受限。新增回归用 1,200 个 SSE 增量越过旧阈值并核对最终落库。

页面收到 `done` 就显示已提交的答案。断流后先读历史，若同一条回答已入库就直接显示，否则对可恢复的传输错误用普通请求自动重试一次。失败后输入框仍可编辑、发送新问题，首次未答的问题旁可按需重试。并发写入继续用事务和序号校验。Chrome 分别模拟了自动恢复、已有回复不重复写入、恢复失败后继续发问，以及已显示回复在历史暂时不可读时保留。

本地 Caddy HTTPS 已更新。用独立账号通过默认 DeepSeek 线路发送“比较 epoll 和 poll 的工作方式”，观察到流式内容、完整回复和刷新后读回相同文字。该对话有一问一答，实际回复请求只有一次。 Ubuntu 24.04 使用干净目录完成 Debug 构建，含 MySQL、Redis、RabbitMQ 和 TLS 的 CTest 22/22 通过，总耗时 48.83 秒。

## 最终目标对齐复验 · 2026-11-27

| 缺口 | 最新源码与证据 |
|---|---|
| C++ 进程内 TLS | [SslConfig](include/http/SslConfig.h)、[SslContext](src/http/SslContext.cpp)、[SslConnection](src/http/SslConnection.cpp) 接入 HttpServer 的 I/O 线程。直接 TLS test 测证书信任、同连接 HEAD/GET、chunked 请求、Secure Cookie、SSE 与持久化。Caddy 反代仍单独回归。已启动原生 HTTPS 本地 Mock 演示，18543 的证书验证返回 0、HTTP 200。 |
| OpenCV 和 ONNX Runtime | [ImageClassifier](src/media/ImageClassifier.cpp) 用 OpenCV 解码、缩放和归一化。MobileNetV2 由 ONNX Runtime 1.23.2 执行，真实狗图通过 Samoyed 分类。镜像包含可加载的 libonnxruntime.so.1、许可证和第三方说明。 |
| 策略和注册式工厂 | [AIStrategy / ModelFactory](src/ai/ModelClient.h) 将实例的调用契约与构造器注册分开。百炼普通、DeepSeek、RAG 和工具分别构造策略。现有模型切换、SSE、结构化工具、错误和旧会话兼容都通过。 |
| Redis 连接生命周期 | [Redis Client](src/redis/Redis.cpp) 按命令独占借还连接，默认最多 8 条，AUTH 随新连接执行，损坏连接会淘汰。用 Redis 自身的连接计数确认重复鉴权请求复用连接，断开时返回 503。 |
| 并发业务 | [压测脚本](scripts/benchmark_chat.py) 走隔离的真实 MySQL 和 Redis。16 个客户端、1,280 次对话读写，0 失败，1,032.5 请求/秒。POST 回复 p50/p95/p99 为 14.72/22.94/27.72 ms，单次最大 1,012.89 ms。GET 历史为 7.44/11.68/14.76 ms。测量期间 Redis 新建 2 条连接，另测超限 429 与 Retry-After。模型出口使用固定响应，数据只代表这次本机样本。 |
| 云端证据 | 已有真实 DeepSeek 验收。本轮项目程序实测 Open-Meteo 公网地理编码与天气查询，并将天气结果交给第二轮模型，模型本身用本地夹具。百炼普通、百炼知识库导入发布与真实引用、百度 TTS 真实合成和播放仍缺对应账号凭据。 |
| 构建与 Git | Ubuntu 24.04 从干净目录构建，CTest 22/22（44.70 秒）。Release 镜像已构建，应用容器可加载 OpenSSL 和 ONNX Runtime。更新原有 HTTPS 应用时保留其 DeepSeek 配置、MySQL 与 Redis 数据。GitHub Actions 配置覆盖 media、mq 及两种 tls 并检查跳过项；独立仓库依旧没有提交和远程，远端工作流未运行。 |

Outbox 的请求路径同步在 MySQL 事务中登记事件。后台单线程等待 RabbitMQ 发布确认，消费时幂等搬迁并在数据库提交后 ACK。已有回归验证重投、故障恢复和重复处理。简历可按此描述异步消费与可靠投递，吞吐数字使用上面的具体压测范围。原简历 HTML 在原仓库，保持原件。

## 本轮收尾 · 2026-11-27

> 此节保留该轮历史记录。本版原生 TLS、模型和压测结果见上节。

独立副本的本地完整交付已通过复验。真实 DeepSeek 已通过本地 HTTPS 入口验收。其余云服务及公网证书按实际环境验收。

| 本轮事项 | 实际交付和证据 |
|---|---|
| A01/P01 工程排版 | `src/main.cpp` 从 106 行缩至 18 行。装配移至 `src/app/Application.cpp`，运维路由独立。按 `http/`、`router/`、`middleware/`、`session/`、`db/` 分组头文件和源码。CMake 继续显式列出源码和依赖。 |
| 协议与 Redis | API 中间件覆盖可配置的 Origin、OPTIONS、允许方法和请求头、凭据和 JSON 写入。资源上限和 N02 多线程回包保持原路径。用真实 Redis 检测两进程的限流、登录态共享、续期及登出。续期验证直接读 PTTL 并控制专用测试 key，到期用例等待 Redis 返回失效。新的 Redis 专项连续 8 次通过。此前出现的间歇 401 没有足够证据确定当时原因。 |
| AI、RAG、图像和 TTS | 工具注册单独维护，按城市查询天气可配置服务，普通文本回退到普通回答。Mock 验证非法参数、超时、知识库来源和无命中。真实 ONNX 测试包含坏图、尺寸和体积限制。TTS Mock 验证超时、Token 续取和权限边界。浏览器验收了两会话切换、SSE、刷新回读和图片上传。 |
| RabbitMQ、SSE 和日志 | 重复投递幂等、临时写库失败后重投、无效事件隔离归档及积压指标均经真实 broker 验收。SSE 慢读触发上限保护，libcurl 在上游等待时也能检测下游断开。请求 ID 贯穿 HTTP、模型/工具/TTS 的出站日志。 |
| 容器、构建和 HTTPS | Compose 已由空卷启动，验证 MySQL 初始化、Redis 会话、RabbitMQ 排空、证书信任/主机名和外置 ONNX。依赖重启后会话和对话可恢复。两个镜像标签来回切换通过，有真实卷数据佐证。Caddy 终止 TLS，HTTP 服务监听回环口。本轮 HTTPS CTest 同时验证流式回复与落库。 |
| 自动化与并发 | Ubuntu 24.04 干净 Debug 构建后 CTest 21/21（44.79 秒）。Ubuntu 26.04 原生 18 通过、3 跳过、0 失败。独立用 8 条持久连接请求 /healthz 共 400 次，全部成功，本机回环 p95 为 2.35 ms。GitHub Actions 配置已提供，独立仓库没有远程，尚无远程运行记录。 |

本轮用已配置的真实官方 DeepSeek 接口和 deepseek-flash 发出一条请求，确认 SSE 有 ready、多个 delta 和 done。浏览器刷新后通过历史接口读回原文，MySQL 有且仅有一条用户消息与一条助手回复。百炼、知识库、百度 TTS 和公网域名尚待实接。HTTPS 使用 Caddy，Carl 的进程内 TLS 保留作源码设计对照。此轮只改独立副本，原仓库未写入，Git 无提交和远程。

### 图片分类界面复验

原界面清空本地文件控件后仍把控件展示给用户，结果只显示内部类别编号、标签和百分比。上传还复用了聊天忙状态，聊天进行时选择的文件会被丢下。现在显示文件名、预览、读图和识别状态，分类卡片给出类别、置信度及低置信度提示，支持取消和对可恢复错误重试。文件限制仍为 750 KB 的 JPG 或 PNG。选择、重试、替换和退出都会正确处理正在进行的上传。

- Ubuntu 24.04 从干净目录构建，CTest 21/21 通过（43.73 秒）。独立副本 26.04 已通过语法检查以及 HTTP 页面、媒体、SSE 三组针对性测试。
- Chrome 在普通 HTTP Mock 和实际 Compose HTTPS 两个入口覆盖选文件、图像预览、真实 ONNX 推理、坏文件、超限、服务失败重试、取消和移动宽度。Mock 还覆盖进行中的聊天与图片分类并行、结束后刷新读回历史。
- HTTPS 已升级到本版，原容器环境与服务数据保留。升级后重新登录读回了既有的真实 DeepSeek 对话。

## 2026-11-27 全量对齐审查

> 以下是收尾前的审查快照。上方记录修复结果，保留这里的差异和 PDF 页码，以便继续学习。

**结论：核心应用能运行，完整交付尚未验收。** 本轮重新从 GitHub 核对两个默认分支的 HEAD，并逐文件核验固定提交的完整快照。CppAIService 有 100 个文件，Kama-HTTPServer 有 70 个文件，两者共有的 39 个 `HttpServer/` 文件内容一致。Kama 的五子棋应用和参考图片计入文件树核验。工程实现范围沿用已约定的 AI 学习助手。[CppAIService 5c818c4](https://github.com/youngyangyang04/CppAIService/tree/5c818c42824cfff42969b4c63fdc7355a5bbd0fc) · [Kama-HTTPServer a441c11](https://github.com/youngyangyang04/Kama-HTTPServer/tree/a441c11a9a2c9dc149508a9cbe6c1bb20c5a7a18)

本轮重新读取 `article-only-raw.pdf` 原件，核实 70 页与已归档 SHA-256 一致，复核 V2 更新图、主流程和语音取舍。页码沿用 PDF 阅读器物理页码。对应源码与页码的索引见[参考全量索引](docs/reference/cppaiservice-v2/pdf-coverage.md)，原先明确约定见[八模块路线](docs/reference/cppaiservice-v2/roadmap.md#模块验收要点)。

### 参考功能与项目交付

| PDF 和 GitHub 依据 | 独立副本证据 | 验收判断 |
|---|---|---|
| 第 1–3、8–11、48–49 页，V2 职责分层。Carl `AIApps/ChatServer/src/main.cpp` 54 行，应用初始化、路由与历史加载放在 `ChatServer.cpp`，业务放在 `handlers/`。框架按 http/router/middleware/session/ssl/db 分目录。 | [本项目入口](src/main.cpp) 106 行，第 21–41 行是运维路由，第 43–95 行是启动装配，HTTP、路由、Session、DB 源码仍混放在 src 根目录。 | **未收口。** 配置读取已独立，main 仍同时负责业务注册和资源装配。P01 不能报完成。 |
| 第 4–14、35–37、60–64 页，账号、权限、多会话、有序历史，`ChatServer` 与各 Handler。 | [AccountRoutes](src/app/AccountRoutes.cpp)、[ChatRoutes](src/app/ChatRoutes.cpp)、sql/001–003。真实 MySQL 验证隔离、回滚、重启读回、同一对话并发冲突。 | **核心已验证。** 分页和按需查历史，由数据库记录维持顺序及归属。 |
| 第 2–3、8–10、12–14、35–37 页，登录注册、导航、历史、图片和语音页面。 | [Web](web/app.js) 有登录、消息、会话、图片和播放控件。上轮浏览器验证注册、Mock 流、刷新和历史取回。 | **部分验收。** 页面已覆盖功能入口，尚缺图片上传、真实 TTS 播放及多会话切换和失败反馈的一次完整浏览器回归。 |
| 第 8、20–23、37–42、48–49、61–62、68–69 页，`AIFactory/AIStrategy/AIHelper` 注册式多模型。 | [ModelCatalog 和 ModelClient](src/ai/ModelClient.cpp)、[配置](src/app/Settings.cpp)。Mock 验证普通、SSE、模型切换、超时与旧豆包会话兼容。 | **本地验证。** 四种参考模式在项目中对应百炼、DeepSeek、百炼 RAG 与工具。DeepSeek 替换原豆包槽位。真实供应商凭据尚待验收。 |
| 第 14–16、26–30、62、69 页，百炼知识库导入、绑定应用、发布、调用和来源。公开 `AliyunRAGStrategy` 使用托管接口。 | [ModelClient::rag](src/ai/ModelClient.cpp#L287) 已发请求并解析来源，`study_models` 验证 Mock 来源字段。 | **部分验收。** 缺用真实已发布知识库验证导入、命中、库外问题、可核对引用和服务故障。自行嵌入、向量库、百兆文档摄取是扩展。 |
| 第 16–18、49–58、63、70 页，`AIConfig` 描述工具与参数，`AIToolRegistry` 注册时间和按城市查询天气。公开实现对非 JSON 可作为普通文本返回。 | [ModelClient::toolResult 和 chat](src/ai/ModelClient.cpp#L316) 有白名单、坐标/时区参数校验和两段式调用，测试覆盖天气、时间、未知工具。 | **部分实现。** 工具定义、注册、调用都写在 ModelClient，天气接受经纬度，缺可配置注册、按城市可复现查询、非 JSON 兜底及工具超时回归。标准 MCP 传输是扩展。 |
| 第 4–12、49、59、63 页，`AIHelper` 发布、RabbitMQ 消费与写库。死信和补偿在问答章。 | [ChatOutbox](src/queue/ChatOutbox.cpp) 用事件 ID、发布确认、消费事务和提交后 ACK。真实 broker 验证离线可读、重启补投、顺序读回。 | **部分验收。** 现有测试没有主动重复投递和消费写库失败用例。非法消息 reject 后直接丢弃，缺明确的死信或隔离归档策略。现有 README 给出 SQL 积压观察路径。 |
| 第 4–10、59 页，`AIUploadSendHandler/ImageRecognizer` 分类。 | [ImageClassifier](src/media/ImageClassifier.cpp) 与 [MediaRoutes](src/app/MediaRoutes.cpp)。真实 MobileNetV2 ONNX、标签和样图在 24.04 推理出 Samoyed。 | **核心已验证。** 用 OpenCV DNN 加载 ONNX。需补交付环境的资源准备与坏图、尺寸/体积上限的完整边界验收。OCR、检测和图片 MQ 是扩展。 |
| 第 19、24–25、42–47、64 页，`ChatSpeechHandler/AISpeechProcessor` 创建、有限查询、播放。第 43 页说明参考成品未启用 ASR。 | [SpeechClient](src/media/SpeechClient.cpp)、[MediaRoutes](src/app/MediaRoutes.cpp) 和网页播放器。Mock 验证任务进行中、完成、失败与跨用户隔离。 | **本地验证。** 缺百度真实凭据、音频回放、轮询超时和 Token 刷新专项。参考有 ASR 封装，现有副本没有，八模块路线将语音输入列为可选。 |
| 第 1–3、19–35、59 页，容器部署。参考 PDF 演示镜像，固定源码快照无 Dockerfile、Compose、迁移脚本和 ONNX 权重。 | [Dockerfile](Dockerfile)、sql/001–005、[安装部署说明](README.md#部署)。既有 24.04 Release 构建、安装和单镜像验证。 | **约定缺口。** 缺 Compose、依赖编排、健康检查、卷、冷启动和版本回滚实测。 |
| Kama 与 CppAIService 的 `HttpServer`，HTTP/1.x、Router、多 I/O、Session 与 CORS。 | [HttpContext](src/http/HttpContext.cpp)、[HttpServer](src/http/HttpServer.cpp)、[Router](src/router/Router.cpp)。单独的单测、同一 socket、线程归属和停机回归。 | **部分对齐。** HTTP 核心与 N02 已验证。八模块路线明确要求对照 CORS/OPTIONS。当前只做同源校验，OPTIONS 实测返回 400，缺可配置的跨域预检及回归。 |
| 自定 Redis Session 和 Redis 限流，配合第 65–68 页的工程讨论。 | [Redis](src/redis/Redis.cpp) 通过 `SET NX EX`、`GETEX`、`DEL` 存储会话，Lua 原子限流。本轮用真实 Redis 和同配置双进程验证了共享登录态、跨进程 429、登出撤销。 | **功能已实现并专项验证。** 26.04 全量测试曾出现一次续期 401，缺稳定的续期回归及把双进程场景正式纳入 CTest。 |
| 第 44、64–65 页 SSE/WS 演进讨论和本项目 SSE 约定。 | [HTTP SSE](src/http/HttpServer.cpp#L493)、[模型流](src/ai/ModelClient.cpp#L196)。CTest 验证分片、完成、异常结束、断连后不写入。本轮补验证 Caddy HTTPS 流与落库。 | **部分验收。** 队列和套接字输出有上限，缺慢读客户端打满 SSE 缓冲的专项。模型长期无数据时未见 libcurl 进度回调，断连时 worker 仍可能等到上游来数据或超时。 |
| 第 65–68 页 Trace Context、监控和成本讨论，以及项目额外运行观测约定。 | [HttpServer 指标](src/http/HttpServer.cpp#L443) 和 [运维路由](src/app/OperationsRoutes.cpp) 提供健康、就绪、计数和耗时日志。 | **部分实现。** 缺可关联请求与上游日志的 ID、并发基准和持久化的自动运行流程。分布式追踪平台、计费和组织租户是扩展。 |
| 两仓库 `SslConfig/SslContext/SslConnection` 提供进程内 HTTPS。参考 ChatServer 入口自身使用默认 HTTP 启动。 | [Caddy](deploy/Caddyfile) 终止 TLS，应用只监听回环 HTTP。[study_https](tests/integration/test_tls.py) 验证证书认可/拒绝、Secure/HttpOnly、登录和登出。本轮额外跑通 HTTPS SSE 和 MySQL 落库。 | **HTTPS 外部入口已验证。** Carl 式 C++ 进程内 TLS 未实现。公网证书和域名尚无实测，当前结果仅覆盖本地证书和代理架构。 |
| 第 59–70 页的面试问答和扩展。 | 资料与源码可对照已交付的 Router、SSE、Outbox、工具分支及隔离。 | WebSocket、识别语音入口、自建长文档摄取、跨组织多租户、成本控制和标准 MCP 都未交付。目前路线把它们列为延伸问题。 |

保留的差异有参数化 SQL、事务 Outbox、N02 业务线程隔离、默认同源访问与原创页面。参考 `AIHelper::addMessage` 会发布 SQL 字符串，我们投递事件 ID。Carl 的 CORS 普通响应会取允许列表的第一项，补齐时应按当前请求 Origin 匹配，保持现有路由和默认同源配置。

### 历史技术债审查

逐项检查 35 个原编号，来自 [LEARNING_LOG 第 8 节](LEARNING_LOG.md#8-技术债与延期承诺台账2026-11-26-更新)。这里以独立副本的源码与当前验收为准，保留原仓库教学记录。

| 原编号 | 核对结果 |
|---|---|
| A01 / P01 | 演示路由已移出入口，应用装配和运维路由仍在 main，核心 src 仍平铺。两项按成品目录和薄入口收尾。 |
| A02–A04、T02 | 启动检查注册结果，SessionManager 拒绝空值和重复安装，HTTP/Router/Session/数据库测试纳入 CTest。 |
| A05 | Router 先匹配，自定义回调作为未命中处理，start 后配置冻结，网络回归覆盖。 |
| H01、H02、H04、H10 | Keep-Alive、有序流水、HEAD/chunked、安全定界、收包时限及连接上限通过；CORS/OPTIONS 是另外的参考差异。 |
| H03、H05–H09 | 多 Set-Cookie、Host 和字段校验、重复字段规则、Reason Phrase 与回应字段规则均有单测或既有验收证据。 |
| R01 | 静态优先和动态参数通过。路径百分号解码与更复杂路由规范按接口需要扩展。 |
| R02、R03、M01 | 重复/同形动态路由拒绝，Handler 和 after 共享参数。中间件异常保持 500/错误响应，相关 C++ 和真实网络回归通过。 |
| S01、S02 | 内存回收、原子加入、真实口令和 Cookie 安全标志已接入。教学演示默认关闭，Caddy 对外隐藏。 |
| S03、S06 | 登录时先写字段，再保存 Redis 快照。续期与撤销用 Redis TTL，跨进程已验。修改已加载快照后的通用写回接口未提供，当前认证路径只读取身份属性。 |
| S04、S05 | 登出后旧 ID 对后续请求失效。已获得授权的在途请求按原契约完成。歧义 Cookie 拒绝鉴权，登出清客户端 Cookie。 |
| S07 | 通用原子读改写、一次性消费字段与 clear 未实现。当前业务无此调用场景。 |
| N01、N02、N03 | 多 I/O、工作线程隔离、准入/停机、连接归属均通过真实网络测试。N02 保持已完成。 |
| N04 | SSE 主链通过。慢读背压专项与无数据时主动取消仍在待办。 |
| F01 | 静态路由读固定白名单，URL 无法指定磁盘文件。 |
| T01、B01 | CTest 和 Debug 断言、Muduo 路径覆盖、核心告警选项已接入。后续纳入跨进程、CI 和并发基准。 |

### 本轮验证

- Ubuntu 24.04.5，复跑完整 CTest **21/21**，耗时 40.90 秒。所测快照与日常副本的源码、构建文件和测试等共 85 个文件逐一校验一致。真实 MySQL、Redis、RabbitMQ、本地测试证书和 ONNX 提供了对应运行证据。模型与 TTS 的网络响应使用 Mock。
- Ubuntu 26.04，全量复跑 **17 项通过、1 项失败、3 项跳过**。失败是 `study_redis` 的第二次续期读取返回 401。该用例的 TTL 为 3 秒，读前固定等待 2.1 秒。隔离后连续 3 次通过，再跑全量为 18 项通过、0 项失败、3 项跳过（27.10 秒）。间歇失败原因仍需定位。跳过项为图片、RabbitMQ 和 HTTPS，24.04 覆盖这三项。
- 另用真实 MySQL、Redis 与 Caddy 做两应用进程联调，覆盖共享 Cookie、全局 429、登出撤销，以及 HTTPS SSE 和持久化。这个临时 run 已通过，联合场景尚未纳入 CTest。
- 当前阶段仅做审查、复跑测试和更正记录。工程改动按 [收尾顺序](PROJECT_PLAN.md#严格审查后的收尾顺序) 排列。独立仓库依然未提交、未设置远程。
