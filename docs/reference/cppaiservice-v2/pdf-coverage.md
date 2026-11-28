# CppAIService V2 完整对齐表

依据为用户提供的 70 页 PDF，SHA-256 `e7cd9bac52824269ef66ad87389b31555e08c067fc10cd1e017fefdf9b11d89c`。页码为 PDF 阅读器的物理页码。两张用户截图对应**第 3 页的主要更新**和**第 8–9 页的总体架构**，第 1 页图表也列出了 V1 与 V2 的差异。逐页读取 PDF 并核对档案，复看了第 1、4、8 页的图与纯图页第 22 页。[PDF 全文与配图](article.md)

公开代码用于核对**已出现的类、路由、配置和调用链**，文章补齐架构、DDL、部署、设计推导与面试演进。参考代码固定为 Kama `a441c11`、CppAIService `5c818c4`，公开仓库缺少的内容继续依据原文核对。公开代码、镜像以及外部云接口在本次审计中均未实际运行。本表的初次审计以 `5b9b2aa` 为当时的学习基线，后续源码与运行证据见[工程状态](../../../PROJECT_STATE.md)。[Kama 框架源码](https://github.com/youngyangyang04/Kama-HTTPServer/tree/a441c11a9a2c9dc149508a9cbe6c1bb20c5a7a18/HttpServer) · [CppAIService 应用源码](https://github.com/youngyangyang04/CppAIService/tree/5c818c42824cfff42969b4c63fdc7355a5bbd0fc/AIApps/ChatServer)

## 截图里的内容逐项落到最终版

| PDF 里的项目或主张 | PDF 和源码能核对到什么 | 我们的最终验收位置 |
|---|---|---|
| 自研 HTTP 框架与 `ChatServer` 主控 · 第 4–5、8–14 页 | Muduo 提供 TCP 和 I/O，HTTP 框架负责解析、路由、响应与会话。`ChatServer` 集中初始化依赖和业务路由，由 Handler 分到账号、聊天、图像与语音，然后回 JSON 或页面。参考把 I/O 线程数配为 4，MQ 另有消费者；模型调用仍在 HTTP 业务链路等待。[架构图](article.md#pdf-04) · [流程图](article.md#pdf-08) · [路由注册](https://github.com/youngyangyang04/CppAIService/blob/5c818c42824cfff42969b4c63fdc7355a5bbd0fc/AIApps/ChatServer/src/ChatServer.cpp#L117) | **模块 1、3、6、7。** 复用我们的 HTTP 和 N02 worker。组装层统一挂载业务路由，Handler 管协议与授权，应用服务管对话、模型、图像、语音和持久化协作。讲 `main → HTTP → Router → Handler → 服务 → 响应` 的真实调用链。 |
| 后端重构与 `AIHelper` 聚合 · 第 1、3、47–49 页 | V1 Handler 先手工调用 `addMessage` 再调用 `chat`。V2 把模型选择、上下文及用户/AI 消息写入交给 `AIHelper::chat`。非工具模式走请求构造、curl、解析和存储。[PDF 47–49 页](article.md#pdf-47) · [AIHelper.cpp](https://github.com/youngyangyang04/CppAIService/blob/5c818c42824cfff42969b4c63fdc7355a5bbd0fc/AIApps/ChatServer/src/AIUtil/AIHelper.cpp) | **模块 3、4、5。** 同一个聊天服务入口编排查上下文、选模型、推理和持久化。使用实际角色字段，避免依数组奇偶推断角色。Handler 不再各写一套模型和保存逻辑。模型等待期间不持有数据库事务或 Lease。 |
| 全部前端 HTML 更新 · 第 2–3、9–10、33–35 页 | 公开仓库有 `entry.html`、`menu.html`、`AI.html`、`upload.html`、`NotFound.html`。`AI.html` 实现模型选择、会话列表、首次打开回读历史、已有会话发送、TTS 播放。PDF 将 `NotFound.html` 列为鉴权失败页，已确认资源存在，实际失败时返回该文件的路径尚未由公开路由证实。[PDF 2–3 页](article.md#pdf-02) · [前端资源](https://github.com/youngyangyang04/CppAIService/tree/5c818c42824cfff42969b4c63fdc7355a5bbd0fc/AIApps/ChatServer/resource) | **模块 2、3、4、6。** 用自己的网页实现登录/注册入口、导航与退出、聊天和会话侧栏、图片上传、语音播放及未登录/找不到时的反馈。用浏览器实际操作验收，包括首次加载、切换、刷新、加载中和失败。 |
| Docker 更新与 V1/V2 分离 · 第 1、3、19–35 页 | 第 31–34 页展示 V2 镜像、运行时注入配置、端口映射、容器内启动 MySQL/RabbitMQ、运行 `http_server`、浏览器进入登录页与 MySQL 访问。文档镜像与 V1 分开。公开快照未找到 Dockerfile/Compose、SQL 脚本或 ONNX 权重，实际镜像构建来源与运行未实测。[PDF 31–35 页](article.md#pdf-31) | **模块 7。** 交付我们自己的可构建镜像、Compose、迁移、模型资料说明、数据卷、配置注入与健康检查。按独立版本标识验证安装和回滚，V1/V2 分镜像是参考的发布做法，我们维护同一个最终项目。模块 7 先在回环或受控环境跑通 HTTP 部署，服务端 HTTPS 在模块 8 最后补。 |
| 语音识别与合成 · 第 1、3、8、19、24–25、42–47 页 | PDF 概览写 ASR/TTS。第 1 页对比表写 TTS 落地、ASR 封装预留，第 43 页解释因识别不够准确暂停浏览器语音输入。源码有 `recognize()`，实接 `/chat/tts → ChatSpeechHandler → 百度创建任务 → 有限轮询 → speech_url → 浏览器播放`。[PDF 42–47 页](article.md#pdf-42) · [语音源码](https://github.com/youngyangyang04/CppAIService/blob/5c818c42824cfff42969b4c63fdc7355a5bbd0fc/AIApps/ChatServer/src/AIUtil/AISpeechProcessor.cpp) | **模块 6。** 交付选中文字或回复进行发声，讲清鉴权、任务 ID、轮询间隔/上限、超时及音频 URL 的寿命。ASR 的数据流与原计划讲清，真实语音输入作为可选增强，保留来源和原因。 |
| 内部函数调用与轻量 MCP · 第 3、8、16–18、49–58 页 | `resource/config.json → AIConfig → 工具描述与 prompt → 第一轮推理 → 解析 tool/args → AIToolRegistry`，工具样例为天气和时间，工具结果进入第二轮回答。内部提示和工具结果属于临时推理上下文，文章要求持久化真实问答。公开 `parseAIResponse` 直接尝试 JSON，出错退出工具分支；第 63/70 页提到的片段提取与容错属于讨论点，不能直接记作代码已具备。标准 MCP 的 transport、初始化、工具发现未查到。[PDF 49–58 页](article.md#pdf-49) | **模块 4。** 两个工具可通过配置和代码扩展，验证不用工具、合法调用后再问模型、未知工具、非法参数、非结构化输出与工具超时。区分真实对话、工具推理和持久化，前端可获得可解释结果。标准 MCP 接线作为独立扩展议题。 |
| RAG 与带引用回答 · 第 1、3、14–16、26–30、62、69 页 | PDF 介绍文档解析、切块、嵌入、检索、可选重排和引用，并演示百炼创建知识库、导入文档、绑定智能体、发布和配置应用 ID。公开 `AliyunRAGStrategy` 使用 `Knowledge_Base_ID` 调百炼应用，`parseResponse` 读取 `output.text`。公开代码未见自建向量库、重排或单独引用结构解析。[PDF 14–16 页](article.md#pdf-14) · [PDF 26–30 页](article.md#pdf-26) · [AIStrategy.cpp](https://github.com/youngyangyang04/CppAIService/blob/5c818c42824cfff42969b4c63fdc7355a5bbd0fc/AIApps/ChatServer/src/AIUtil/AIStrategy.cpp) | **模块 4。** 完成托管知识库的导入、索引、绑定、发布与可配置接入。用发布的学习资料验证命中问题、库外问题和可核对的引用或来源片段。讲清管线各阶段和托管边界，引用能力按实际可取得的数据验收。自主索引和百兆文档入库归扩展。 |
| 单用户多会话 · 第 1、3、8–9、35–37、60–64 页 | `chatInformation[userId][sessionId]` 管独立的 `AIHelper`，`sessionsIdsMap` 管会话列表，会话 ID 由 `AISessionIdGenerator` 生成。浏览器先拉列表，再按需同步历史，新建和续聊各走独立路由。启动从 MySQL 按 `ts ASC, id ASC` 恢复。第 60 页问答的 `vector` 写法与第 36 页和源码的两层映射不同，参考 DDL 中自增 id 的语义也不能直接套用源码的用户 ID。[PDF 35–37 页](article.md#pdf-35) · [ChatServer.cpp](https://github.com/youngyangyang04/CppAIService/blob/5c818c42824cfff42969b4c63fdc7355a5bbd0fc/AIApps/ChatServer/src/ChatServer.cpp) | **模块 2、3。** 沿用我们已有 `conversation_id` 与 `(conversation_id, seq_no)`，补对话归属、列表和上下文恢复。验证两个账号和两个会话隔离，重复发送不产生错误顺序，重启后续聊。分清登录 Session、聊天会话、TCP 连接 Context。 |
| 多模型接入与选择 · 第 1、3、8、20–23、37–42、61–62、68–69 页 | 第 8 页列 GPT、通义、豆包、百炼、百川。第 8 页流程图和公开代码实际对应四种模式，`1` 阿里百炼普通，`2` 豆包，`3` 百炼 RAG，`4` 百炼 MCP/工具模式，前端选择与注册值一致。通义示例可作为百炼应用选用的模型，GPT、百川及本地 LLaMA 在该快照未确认单独可用适配器。源码 `StrategyRegister` 静态注册，Factory 运行时选策略。[PDF 8 页](article.md#pdf-08) · [PDF 37–42 页](article.md#pdf-37) · [注册与策略](https://github.com/youngyangyang04/CppAIService/blob/5c818c42824cfff42969b4c63fdc7355a5bbd0fc/AIApps/ChatServer/src/AIUtil/AIStrategy.cpp#L175) | **模块 3、4。** 验收这四种同等能力，网页每段会话可选模型。策略负责请求体、响应格式和能力差异，工厂负责按配置选择。分别测试默认、切换、不支持的模型/工具、超时。概览列出的其他厂商用于扩展对照。 |
| 图像识别 · 第 4–10、59 页 | `/upload/send` 鉴权后 Base64 解码，经 OpenCV `imdecode`、预处理、ONNX Runtime 运行外部 MobileNetV2 分类模型，输出 JSON。`ImageRecognizerMap` 缓存识别器。第 5/59 页还提到 OCR、目标检测与图像任务异步化，公开路径核实到同步分类。模型文件和样例精度未得到实测证据。[PDF 4–10 页](article.md#pdf-04) · [图像 Handler](https://github.com/youngyangyang04/CppAIService/blob/5c818c42824cfff42969b4c63fdc7355a5bbd0fc/AIApps/ChatServer/src/handlers/AIUploadSendHandler.cpp) | **模块 6。** 用本地模型、标签和样例完成上传、解码、预处理、推理、分类结果四步。明确模型生命周期和并发，验证坏图、长度/像素上限和模型缺失。OCR、检测和图像 MQ 留为扩展，性能以实测为准。 |
| RabbitMQ、消息入库与恢复 · 第 1、4–6、8–12、49、59、63 页 | `AIHelper::addMessage` 写内存并发布，`MQManager/RabbitMQThreadPool` 使用 SimpleAmqpClient/AMQP 消费，通过 `MysqlUtil` 入库，回调后 `BasicAck`。图上明确聊天 SQL 消息流向 MySQL。第 63 页持久投递、死信和补偿是可靠性方案，不能用现成 ACK 证明持久性；参考 HTTP 请求里仍同步等待模型。[PDF 8–11 页](article.md#pdf-08) · [PDF 63 页](article.md#pdf-63) | **模块 5。** 复用已有事务，结构化消息 ID 与序号，确认发布、成功提交后 ACK、明确重试/死信和积压监控。重投、消费者重启与临时入库失败后，历史一致且无重复。说明 IO worker、MQ 消费者与数据库事务各自负责什么。 |
| 用户、数据表和第三方依赖 · 第 4–7、9–14、19–35 页 | 原文给 `users` 与 `chat_message` 建表语句、DbException、MySQL/RabbitMQ 角色。平台对接百炼、火山豆包和百度语音，构建图和 CMake 涉及 JSON、cURL、Muduo、MySQL Connector/C++、OpenSSL、OpenCV、ONNX Runtime、SimpleAmqpClient、Base64。参考 ONNX 版本标注为 1.20.0，本文档保留其参考环境信息。[PDF 4–7 页](article.md#pdf-04) · [CMakeLists.txt](https://github.com/youngyangyang04/CppAIService/blob/5c818c42824cfff42969b4c63fdc7355a5bbd0fc/CMakeLists.txt) | **模块 2、3、6、7。** 示例用变量名或占位符，通过运行时配置和脱敏日志使用外部服务。账号采用密码哈希及 SQL 参数化，真实授权绑定对话归属。迁移、依赖、模型资产、无云凭据的假服务测试和真实云联调均可追溯。 |
| HTTPS 与 SSL | PDF 应用篇未单列完整 TLS 教程，两个公开仓库共享的 HTTP 框架均能看到 `SslConfig`、`SslContext`、`SslConnection` 和 `HttpServer` 的 TLS 路径。可核对 OpenSSL/证书配置、握手读写、HTTP 报文进入解析器及断连。源码存在不代表该配置已实测可运行。[Kama SSL 源码](https://github.com/youngyangyang04/Kama-HTTPServer/tree/a441c11a9a2c9dc149508a9cbe6c1bb20c5a7a18/HttpServer/src/ssl) | **模块 8 最后一项。** Redis、SSE 和工程收尾完成后接入服务端 HTTPS，再验证证书可信与主机名、握手失败、HTTPS 登录及 Secure Cookie、业务回归。此前的登录与 Docker 联调使用回环或受控环境。百炼、豆包、百度等出站云调用的 HTTPS 属各模块的客户端路径。 |
| 本项目额外约定 | Redis Session、Redis 限流来自用户指定范围。PDF 第 65 页讨论 SSE/WS 作为演进方向，第 65–68 页讨论追踪与成本。[PDF 65–68 页](article.md#pdf-65) | **模块 8。** 验收多实例 Redis 登录态与续期/撤销、超额 429，SSE 分片/断连/背压和运行观测、CTest/CI。最终用 HTTPS 再跑完整演示。 |

## 70 页查阅索引

| 物理页 | 查什么 | 用在什么地方 |
|---|---|---|
| [1](article.md#pdf-01) | V1/V2 对比图、应用目录起点 | 核对注册式策略、两段工具、带引用 RAG、多会话、TTS/ASR、MQ、镜像和 AIHelper 重构 |
| [2–3](article.md#pdf-02) | 目录续页与七项主要更新 | 核对五个 HTML 资源、配置、重构、Docker、语音、MCP、RAG、多会话、多模型 |
| [4–7](article.md#pdf-04) | 架构图、业务/数据/推理/平台、DDL、依赖 | 用户数据、图像分类、AMQP、外部云和可复现构建 |
| [8–11](article.md#pdf-08) | 主流程图、ChatServer、Handler 与 AIUtil 清单 | 请求分发、三个服务分支、四种模型模式、消息入库 |
| [12–14](article.md#pdf-12) | 启动、历史恢复、`/chat/send` 示例 | 按用户与会话读历史，验证登录、JSON、模型和回包 |
| [15–18](article.md#pdf-15) | RAG、MCP 概念和差异 | 讲清检索管线、工具上下文和标准协议边界 |
| [19](article.md#pdf-19) | TTS/ASR、演示标题和 Docker 前置 | 语音作用区分和最终运行入口，演示视频未嵌在附件 |
| [20–25](article.md#pdf-20) | 百炼、火山豆包、百度云配置；第 22 页为纯图 | 配置来源、外部服务和运行时变量 |
| [26–30](article.md#pdf-26) | 百炼知识库、导入文档、创建应用、绑定、发布 | 验证来源与应用 ID 链路 |
| [31–34](article.md#pdf-31) | Docker 镜像/环境、端口、MySQL/RabbitMQ、浏览器登录 | 可复现启动、配置注入和发布检查 |
| [35–37](article.md#pdf-35) | V2 多会话重构及历史恢复 | 会话列表、首次取历史、新建/续聊、隔离和有序读回 |
| [38–42](article.md#pdf-38) | 模型请求示例、策略接口、注册式工厂 | 四种可用模式、模型选择、统一接口与扩展 |
| [43–47](article.md#pdf-43) | 百度 TTS 轮询、ASR 封装未接入、语音 Handler | 后端任务及浏览器播放验收 |
| [48–49](article.md#pdf-48) | V1/V2 ChatSendHandler 对比和 AIHelper 普通分支 | 重构职责、上下文及历史保存 |
| [50–58](article.md#pdf-50) | 工具注册、配置、解析和两段式执行 | 两个工具示例、提示词、临时消息与回退 |
| [59](article.md#pdf-59) | 简历示例与面试题开头 | 项目展示取实测证据，ASR/图像 MQ/精度参照实现章节和源码 |
| [60–62](article.md#pdf-60) | 路由注册、会话索引、有序恢复、策略/工厂、工具 JSON | 课程讲解重点与接口边界验收 |
| [63–64](article.md#pdf-63) | MQ 可靠性、TTS 轮询、会话锁和消息顺序 | 失败处理、超时、同会话并发与重投回归 |
| [65–68](article.md#pdf-65) | SSE/WS、追踪、多租户、上传隔离、成本、模型能力 | SSE 和观测按我们既定范围，多租户等扩展在面试对照 |
| [69–70](article.md#pdf-69) | 百兆长文档、批量嵌入、断点续传、工具输出兜底 | RAG 扩展题和工具分支验收 |

## 面试问题与最终验证

| PDF 题号 | 我们要能讲清或验证什么 |
|---|---|
| 1 | 方法 + 路径注册、匹配优先级、动态参数和启动冻结。公开 `registerHandler` 直接赋值，PDF 面试示例里的重复注册防护要跟真实实现分开。 |
| 2、3、9 | 用户/会话两级索引、恢复顺序、映射锁与同一会话的并发写入。拿到 `shared_ptr` 只保证生命期，还要规定上下文、序号和消息一致性。 |
| 4、5、14、15 | 策略管行为，注册工厂管创建，分别解释模型格式、上下文窗口、工具能力与流式差异。 |
| 6、17 | prompt 诱导结构化输出后仍做 JSON 校验，异常格式与执行失败各有回退。 |
| 7 | 发布确认、消费 ACK、重投/幂等、死信及补偿各解决什么，分别用故障用例验证。 |
| 8、10 | TTS 任务轮询的时限与并发，SSE 分片、回包线程、断连和背压。WS 为演进讨论。 |
| 11、13 | 以请求 ID 串起模型、工具、TTS 及 MQ 记录，按实际观测讲延迟、调用成本和降级；全分布式追踪栈属于扩展。 |
| 12 | 最终验证账号和对话/知识库数据域隔离、上传与页面安全；跨组织租户、每租户独立密钥是更广的设计题。 |
| 16 | 讲得出托管知识库和自建长文档摄取的职责差异、流式解析、切块、批量嵌入、幂等和断点，百兆摄取作为演进。 |

## 使用这份表

每课先按[八个模块](roadmap.md#从当前断点继续的课程)找进度，再回上表查 PDF 和参考类。实现用项目自己的接口、事务和生命周期设计，验收时记实际证据和 Git 检查点。当前仍在 **C++ HTTP 服务框架 · 请求接收与工作线程收口 · 2/3–3/3**。本次校对只更新课程与参考文档，HTTPS 是最后一项。
