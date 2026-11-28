# 从零复现 Kama-HTTPServer → CppAIService：学习档案

**档案建立日期：** 2026-10-18

**当前状态（2026-11-26）：** 最终路线已调整为八个交付模块，当前处于模块 1「C++ HTTP 服务框架收尾」的 3/3：工作线程准入与停机收口。1/3 请求解析限额已由用户报告测试通过、commit、push，GitHub 记录 d26d382；2/3 接收绝对时限与报文边界已由用户报告全部测试通过、commit、push，GitHub main 已核实为 e5bc2a1。用户明确第二课已经学会，不需要补讲。N02 业务工作线程基础已完成并推送（a2f55b8），ChatRoutes 已入库且用户表示已理解，均不得重做。当前只推进 3/3，并在本模块收口后进入真实账号与对话权限。

**快速恢复：** 先读第 2 节教学协议和第 5 节精确断点；第 4 节看路线，第 8 节查未解决技术债；第 3 节历史只在需要追溯时阅读。

## 1. 最终目标

使用 C++17、Linux、Muduo 等技术，从零逐步实现 Carl 的 Kama-HTTPServer，并在此基础上继续实现 CppAIService V1/V2。

核心要求：

- **最终业务明确为 CppAIService 驱动的 AI 智能学习助手：登录、真实模型问答、多轮聊天、会话历史和后续工具能力。用户自 2026-10 起已反复明确完全不实现五子棋业务；Carl 的 GomokuServer 只可作为历史源码/架构对照材料，绝不能排进待开发业务路线。**
- 最终与 Carl 的 HTTP/AI 项目在相关主要功能、架构、类设计和调用关系上保持一致；不实现其五子棋应用。
- 每个模块先从需求出发，自己思考设计，再逐步编写代码。
- 使用 Muduo，不要求重新实现 Muduo 的底层网络库。
- 先实现原项目，再考虑 Redis 会话缓存、接口限流等工程优化。
- 不把直接复制源码或仅仅听懂讲解当成完成。

**参考项目：**

- Kama-HTTPServer：https://github.com/youngyangyang04/Kama-HTTPServer
- 早期参考版本：`a441c11`，后续对照时检查实际版本。
- CppAIService：https://github.com/youngyangyang04/CppAIService

**工作目录：**

- 我们的项目：`~/projects_ai/http-from-scratch`
- Carl 原项目：`~/projects_ai/Kama-HTTPServer`
- Muduo：`~/projects_ai/muduo`

禁止无意修改或覆盖 Carl 的参考源码。

## 2. 项目教学协议 V1.0（2026-10-20 冻结，优先级高）

**目标：** 从实际需求出发，用户亲自逐模块设计、编写、运行并理解 C++17 + Linux + Muduo HTTP 框架，最终逐步对齐 Carl 的 Kama-HTTPServer → CppAIService。**不能用抄写代码或测试成功替代理解。**

### A. 每个核心模块的强制顺序

1. **先定位需求与架构位置：** 当前要解决什么真实问题？为什么现有代码不够？这一层负责什么、与其他层边界在哪里？
2. **先讲清逻辑再给代码：** 不写代码时先推导解决办法、数据流、调用链、状态机、边界条件和可能失败的例子，尽量使用一个具体的请求或业务例子贯穿。
3. **逐函数、逐逻辑块实现：** 写出该函数输入、输出、修改的对象/状态、为什么这么设计、如何同前后模块协作。复杂关键段落可逐行解释。禁止“剩余类似”“显而易见”等跳过机制。
4. **陌生 API 首次出现必须解释：** 作用、所在头文件/依赖、关键参数、返回值、所有权/生命周期、调用前提、常见错误及选用它的原因。特别注意 Muduo、CMake/GCC、C++17、新 STL/API、指针区间和网络协议细节。
5. **用同一个例子实际走一遍：** 对 TCP 字节流、HttpContext 这种状态逻辑，需要标注每次回调前后 Buffer 还有什么、指针/状态如何变化、何时能消费数据、何时不可继续。
6. **最后给可运行代码与验收：** 明确文件路径、必要头文件、CMake/编译/链接变化、运行命令、预期结果、失败时怎么排查。代码不应在未经解释的情况下大段倾倒。
7. **收口与源码对齐：** 小结“为什么存在、核心机制、与原生 Socket/Muduo/Carl 关系、尚有哪些限制”；再结合 Carl 指定版本查看差异并按需补齐，不能提前把参考实现全量照搬。

**篇幅原则：** 难点详讲、简单 setter 合并快讲；前半段和后半段质量一致。不能为了赶进度、压缩对话或用户连续说“继续”，就略去底层推导。用户提问时先精确回答问题，不要自动跳下一关或额外刷题；提问检查理解要适度，不反复打断。

**测试呈现方式（2026-11-26）：** 默认逐条给出 Linux 命令，一次只安排一个测试动作；先解释它验证什么、为什么这样测、预期输出和失败代表什么，用户执行并反馈后再给下一条。不要一次性提供批量 Python 测试脚本。确实需要 Python 时，必须使用可直接粘贴的 python3 - <<'EOF' here-document 形式，并优先让用户逐步观察测试行为。

**教学反馈（2026-11-26）：** 用户指出上一课有些 API、生命周期和机制解释偏浅。后续必须深入讲清陌生 API 的真实作用、调用时机、线程归属、对象所有权、失败路径和具体状态变化；不能以代码量或图表数量代替推导。用户已明确第二课 2/3 学会，不得因为该反馈安排重讲。

**单轮推进量（2026-11-19 补充）：** 一轮尽量讲透多个紧密相关的小步骤（如接口→构造/析构→健康检查→测试），让用户一次能多学一些；这不允许减少任何难点的设计推导、陌生 API 说明、代码逐段分析和实例追踪。严禁为了拉长篇幅重复已掌握内容或注水；遇到必须本地验证的节点，明确停在可验收断点。

### B. 必须区分的六种状态

- **计划中**：讨论了设计，还没有文件。
- **本地已编码**：用户确认写完，但尚无实际测试结果。
- **本地已编译**：编译成功，不等于行为正确。
- **本地已测试**：用户报告成功或给出终端结果；注明具体用例，不能扩写为所有场景已通过。
- **Git 已提交/已推送**：必须根据用户告知的 Git 操作或明确核查的远程证据记录；不能凭代码讨论推断。
- **机制已讲透/已复盘**：说明关键设计为何需要、边界及数据流；与“能运行”分别看待，不擅自声称用户已完全掌握。

测试通过后要按本阶段真正的验收范围说话：例如 GET 增量解析通过，不代表 POST、HTTP 持久连接、任意异常输入均已支持。

### C. Git 工作协议（主动提醒，不替用户擅自操作）

- **一个可独立编译/测试的小功能完成后**，由助教主动判断并提醒 commit；尚在实验中、风险较大时提醒做 WIP 检查点；**稳定的小阶段结束时提醒 push**。禁止跨越多个已运行模块长期不提 Git。
- 提交前解释提交范围和合理的 commit message；不机械地每个 setter、每条消息都 Git。
- 用户负责本地修改、编译、测试、提交/推送；用户没说推送，默认**本地代码可能领先远程**。
- 用户明确表示已推送/要求核对/要求更新学习档案，或跨新对话确实需要恢复远程基线时，才检查相应 GitHub 文件；同一次学习中连续“继续”不等于要求每次查仓库。
- 不擅自修改远程代码。更新远程学习档案属于约定的档案维护动作，应有明确阶段性需要或用户要求；写入后告知 commit，并提醒用户本地可能与远程产生分叉。禁止覆盖用户未提交的本地修改。
- 遇到 pull/rebase 冲突，先 `git status` 分清未提交修改、分叉和真正合并冲突；优先保留本地工作，未经确认不使用 `reset --hard` 等破坏性命令。

### D. 上下文压缩、学习连贯性与纠偏

- 当前学习只关注**最近一个模块与必须的直接依赖**，不无故重讲早期章节；模块开始时简要确认已完成/正在做/下一动作。
- `LEARNING_LOG.md` 是长期可恢复记录：每次阶段收口记录设计原因、真实验收证据、代码所在文件、实际 Git 状态、遗留问题、下一次唯一工作。与用户最新的本地进度不一致时，以最新明确反馈为待核实事实，标注“仅本地”；不拿远程旧代码否定本地进展。
- 新对话恢复时，优先读取这份教学协议及最近断点，必要时才查看对应文件/远程提交；不要将整个历史上下文重复塞满新对话。
- 若用户说“讲水了”“逻辑没讲透”“回到教学协议”，**立即暂停新功能**，回到最近遗漏的“问题→机制→实例跟踪→代码”的环节，逐点修复后再继续。
- 不能控制产品的上下文压缩、也不能保证所有旧对话永远可回忆。因此持久档案 + 明确的恢复指令是保障，不可承诺绝对零遗漏。
- 每次回答前执行**静默自检**：是否讲清为什么？新 API 有否解释？有没有状态/指针/生命周期遗漏？后半段有无省略？是否给出测试与 Git 检查点？是否误把讨论/本地成功当成远程提交？

### E. 教材与实现范围

- Carl 原项目是架构对齐基准；C++ 机制与系统/网络知识按用户此前 Dragon/掘根等学习体系和自己的原笔记对齐。
- 不硬塞多余架构、设计模式或未学模块；遇新文件先解释其职责，再渐进深入。
- 保持技术准确和安全边界：简化版只标记它实际支持的 HTTP 场景，补充重要未支持的情况（如报文大小限制、字段大小写、POST Body、连接复用等）。
- 用户不要求的额外任务或提前源码检查不应打断眼前问题。

**执行解释：** 本节是项目教学中默认生效的规则；用户只需说“继续”。若未来计划调整，先说明理由与影响，再更新版本，不能静默降级。

## 3. 历史学习记录

### 2026-10-16～10-18：原项目宏观阅读

已接触：

- `WebApps/GomokuServer/src/main.cpp`
- `WebApps/GomokuServer/include/GomokuServer.h`
- `HttpServer/include/http/HttpServer.h`
- `HttpServer.cpp` 的构造函数、初始化与启动过程
- `Router` 的注册和匹配思想

已建立的认识：

- Muduo 负责 TCP 通信。
- HttpServer 负责 HTTP 协议及请求分发。
- GomokuServer 负责具体业务。
- 通过组合复用 HttpServer，而非业务层重新实现 HTTP。
- Muduo 的 4 个 IO 线程不代表只能连接 4 个客户端。
- 路由注册是保存请求方法、路径和 Handler 的对应关系，不是立即执行 Handler。
- 回调注册和回调执行是不同的阶段。

**注意：上述只是源码阅读和概念学习，并不代表已经具备独立实现能力。**

### 2026-10-19：Stage 1-A — 从零实现 Muduo TCP Server（已验收）

**需求：** 用 Muduo 监听 TCP 8080 端口，客户端发送文本后，服务器打印收到的内容并回复 `Hello Client!`。

**设计推演与学习：**

- 从原生 `socket() → bind() → listen() → epoll_wait() → accept()` 出发理解 Muduo，而不是先背 API。
- `InetAddress` 保存监听地址；`TcpServer` 内部利用 `Acceptor` 准备、监听和接收新连接；`TcpConnection` 管理已建立连接。
- `EventLoop` 管理事件循环；`Poller` 抽象 IO 多路复用；Linux 上 `EPollPoller` 封装 epoll 操作。创建 `EventLoop` 和调用 `loop.loop()` 不同：前者准备对象及资源，后者开始循环处理事件。
- 使用 `setMessageCallback(onMessage)` 注册收到数据后的处理函数；`Buffer` 保存已读入的数据，`conn->send()` 利用连接对象管理的 fd 回复客户端。
- 第一次接触 Muduo 时，先从源码和头文件搜索确定 `#include`，不要求凭空记住第三方库 API。
- 同步入门 CMake：理解 `add_executable`、头文件目录、库文件目录、`target_link_libraries`，通过实际编译学习链接。

**实际写入并已推送到 GitHub 的文件：**

- `src/main.cpp`：创建 EventLoop、InetAddress、TcpServer；注册 onMessage；启动服务并进入 loop。
- `CMakeLists.txt`：C++17、Muduo 头文件路径与静态库链接配置。

**实际出现并解决的问题：** 曾误写 `server.loop()`，编译器报 TcpServer 没有 loop 成员；修正为事件循环对象的 `loop.loop()`。

**实际编译与测试命令：**

```bash
cmake -S . -B build
cmake --build build -j
./build/tcp_server
# 在另一个终端
nc 127.0.0.1 8080
```

**实际验收证据（用户于 2026-10-19 提供终端截图）：**

- 客户端输入：`hello server`
- 服务端终端：`收到客户端消息：hello server`
- 客户端输出：`Hello Client!`
- Muduo 日志显示新连接成功建立。

**验收结论：** Stage 1-A 的 TCP 连接与文本收发成功，**已验收**；这不是完整 HTTP 服务，也没有通过 `curl` 验证 HTTP 响应。

**Git 记录：** TCP 源码和 CMake 已推送，提交 `dbbde41`（本条学习记录是之后补记）。

**与 Carl 源码的关系：** 当前实现的是最小网络入口，利用同一类 Muduo 能力；尚未复现 Carl 的 HTTP 框架模块，也不宣称已逐文件对齐。

**下一步唯一任务：** Stage 1-B：在 `onMessage()` 中构造固定、合法的 HTTP/1.1 响应，用 `curl -i` 验收，然后才考虑提取 `HttpResponse`。

### 2026-10-20：Stage 1-B — 固定 HTTP Hello 响应（已验收）

**需求：** 在已经跑通的 Muduo TCP Server 上，手动构造合法的 HTTP/1.1 响应，使 `curl -i http://127.0.0.1:8080/` 返回正文 `Hello`。

**为什么需要：** TCP 能传输字节不等于浏览器能识别 HTTP；HTTP/1.1 响应需包含状态行、用 `\r\n` 分隔的响应头、空行及响应体。使用 `body.size()` 动态填写 `Content-Length`。

**代码及设计（已推送）：**

- 在 `src/main.cpp` 的 `onMessage()` 中，先从 Muduo Buffer 获取收到的字节（目前仅打印、不解析请求），再手动拼装状态行 `HTTP/1.1 200 OK`、`Content-Type: text/plain`、`Content-Length: 5`、`Connection: close`、空行、`Hello`。
- `conn->send(response)` 交给 Muduo 发送，`conn->shutdown()` 请求在输出数据处理后关闭连接。
- 该最小实现可能在只收到一部分 TCP 请求数据时就回复；**没有实现 HTTP 请求解析、持久连接、路由或通用错误处理**，当前只用于响应格式实验。
- `CMakeLists.txt` 不需要改动，因为未添加新的编译目标或库。

**实际编译与测试（用户 2026-10-20 提供终端截图）：**

```bash
cmake --build build -j
./build/tcp_server
# 另一个终端：
curl -i http://127.0.0.1:8080/
```

客户端实际显示 `HTTP/1.1 200 OK`、`Content-Type: text/plain`、`Content-Length: 5`、`Connection: close` 和正文 `Hello`；服务端实际打印 HTTP 请求报文，Muduo 日志显示连接关闭。终端的 `[ble: EOF]` 是 shell 提示，不是 HTTP 正文的一部分。

**验收结论：** Stage 1-B 已通过；因此 **Stage 1 整体完成**。HTTP 框架仍未完成。

**Git 记录：** `src/main.cpp` 已推送，提交 `d17d297`；本条学习档案在之后补记。

**与 Carl 源码对照（下一阶段再深入）：** Carl 将响应状态、头部、正文和格式化逻辑放入 `HttpResponse` 对象，当前手工拼接只是为了通过实际痛点引出这个类，不能当作 Carl 的完整实现。

**下一步唯一任务：** Stage 2 先从硬编码字符串的问题出发设计并实现最小 `HttpResponse`，再逐步与 Carl 的 `HttpResponse.h/.cpp` 对齐；之后处理 `HttpRequest`。

### 2026-10-20：Stage 2-A — HttpResponse 类从零设计与实现（主体完成，最终响应头待补测）

**出发需求：** 直接在 `onMessage()` 手拼状态行、响应头、正文，扩展到不同状态码和业务时容易重复和出错，因此让 `HttpResponse` 保存协议数据并统一将其写入 Muduo Buffer；具体的 TCP 发送仍交给 `TcpConnection`。

**实际代码（已检查远程仓库）：**

- `src/HttpResponse.h`：新增 `http::HttpResponse`，包含状态码枚举 `HttpStatusCode`、状态描述、HTTP/1.1 版本、`map<string,string>` 的 `headers_`、`body_`、`closeConnection_`；提供 `setStatusCode()`、`setStatusMessage()`、`setContentType()`、`addHeader()`、`setBody()`、`setCloseConnection()` 与读取状态接口。
- `src/HttpResponse.cpp`：实现 `appendToBuffer()`，按状态行、通用响应头、动态 `Content-Length`、`Connection: close` 或 `Keep-Alive`、空行及正文顺序序列化。
- `src/main.cpp`：创建 HttpResponse、设置 200/OK/Hello、调用 `appendToBuffer()` 与 `conn->send(&output)`，并仅在 `response.closeConnection()` 为真时调用 `conn->shutdown()`。
- `CMakeLists.txt`：将 `src/HttpResponse.cpp` 纳入可执行文件编译。

**已修复问题：** 先前 `setContentType()` 曾错误写为 `addHeader("ContentType", "text/plain")`，忽略传入参数；最新远程源码已经修复为 `addHeader("Content-Type", type)`。

**学习与测试反馈：** 用户分阶段反馈了最小类、通用头部、404 枚举实验和 `closeConnection_=true` 短连接实验“成功”。说明用户已实际进行本地编码与测试；但本轮没有拿到最新最终版本的完整 `curl -i` 输出，不把响应头逐字段都已验收作为独立结论。

**Git 提交：** `b7ee091`（最小 HttpResponse）及 `777fb88`（枚举、连接控制等最新版）；代码已推送 GitHub。该档案单独由 ChatGPT 在远程更新。

**最新检查发现的收尾项（不能遗漏）：**

1. `main.cpp` 的最新版本尚未调用 `response.setContentType("text/plain")`，因此当前这个入口生成的 200 响应可能缺少 `Content-Type`，虽然响应体可以正常显示。请补调用并用 `curl -i` 核实。
2. `HttpResponse.h` 的 `statusCode_` 当前声明类型仍是 `int`，虽然 setter 接受枚举，程序可用；将来与 Carl 对齐时可以改成 `HttpStatusCode`。
3. `Content-Length` 和 `Connection` 已在序列化中统一输出，当前不要再通过 `addHeader()` 重复添加同名字段；未实现真正的 Keep-Alive 请求边界管理。

**与 Carl 参考版关系：** 已对齐响应类核心思路与 `appendToBuffer()`；完整 Carl 版本还有更多 HTTP 状态码、版本及状态行 setter、显式长度管理等接口。额外功能按真实需求再逐步对齐，避免只机械增加 setter。

**后续：** 修正并验证 `Content-Type` 后，开始设计 `HttpRequest` 保存请求方法、路径、版本、Header、Body；暂不把报文解析逻辑混进 `HttpRequest`，留给 `HttpContext`。

### 2026-10-20：Stage 2-B / Stage 3 当前本地学习进度（以用户当日反馈为依据）

**HttpRequest：** 用户在本地建立并填写 `HttpRequest.h`，实现请求方法枚举、路径、HTTP 版本、Header、Body、查询参数/路径参数与长度字段等；继续添加 `setMethod(const char*, const char*)` 及 `HttpRequest.cpp`，使用独立测试程序得到 `HttpRequest method test passed!`；之后用户反馈字段扩展及运行成功。**远程未确认包含这些新文件，勿自动记作已推送。**

**设计认识：** `HttpRequest` 是保存已解析字段的数据类；`HttpContext` 是解析状态机；`TcpConnection` 负责持续持有接收 Buffer，并可绑定独立 HttpContext，避免在每次 `onMessage()` 创建局部对象时丢掉解析进度。路径参数来自 Router 模板如 `/users/:id` 对 `/users/100` 的匹配，而查询参数来自 URL 问号后，两者都可通过键值容器保存。

**HttpContext GET：** 用户本地编写增量解析器，三批追加测试检查状态、请求行、请求头和剩余 Buffer，修正链接命令中漏写的 `-lmuduo_base` 后反馈 `HttpContext parse test passed!`。这只验证了**一个 GET 请求分批到达的基本路径**，未验证 POST 和复杂异常输入。

**当前正在推进：** 在状态机增加 `kExpectBody`，根据 `Content-Length` 等待完整 POST Body。重点复盘了 `std::from_chars(begin,end,length)` 将数字字符串转无符号长度、`ec` 表示错误、`ptr` 表示解析停止位置以及全字符串合法性检查。**用户尚未反馈 POST 测试成功，因此不得标记完成。**

**额外核对：** 前一段记录中的 `main.cpp` 未设置 Content-Type 是历史问题；随后用户已在推送代码中加入 `response.setContentType("text/plain")`，不再将“补这行代码”当成仍未编码的待办。最终完整 curl 输出复测可在模块收尾时处理。

**Git：** 自 `HttpResponse` 后，`HttpRequest` 与 `HttpContext` 的本地进度尚未确认已推送。应及时提醒做一个保留 GET 成果的 WIP commit，并在 POST 解析及 TCP 接入分别通过验收时继续提交，避免工作积压。

### 2026-10-21：Stage 2-B / Stage 3 — GET/POST 增量解析与 Muduo 联调（基础链路已验收并推送）

**需求与逻辑主线：** Muduo 的 TcpServer 只能保证字节流通信；首先需要 HttpRequest 保存方法、路径、Headers、Body，再用 HttpContext 按 CRLF 解析请求行/请求头、按 Content-Length 判断请求体是否完整。TCP 可能在多次 onMessage 回调中分批到达；如果 HttpContext 放在 onMessage 局部变量，回调结束状态就丢失。不能让所有客户端共用全局解析器，因此在每条 TcpConnection 建立时通过 setContext(HttpContext{}) 保存独立解析器，收到数据时用 getMutableContext() + boost::any_cast<HttpContext>() 取回原对象，继续更新解析状态。最后由 HttpResponse 生成 HTTP 响应，交给 conn->send() 发送，当前每条连接处理一个请求后 shutdown() 关闭写端。

**本次已检查到的远程实现：**

- `src/HttpRequest.h/.cpp`：保存 Method、Path、Version、Headers、Body、Path/Query 参数及 Content-Length；支持 GET/POST 方法识别、查询参数拆分。
- `src/HttpContext.h/.cpp`：`kExpectRequestLine → kExpectHeaders → kExpectBody → kGotAll`，逐行处理并消费完整请求行/头；POST 通过 `std::from_chars` 严格转换长度；正文不足时等待且保留 Buffer；正文足够后存入 HttpRequest 并仅消费本请求字节。
- `src/main.cpp`：`onConnection()` 为新连接设置 HttpContext；`onMessage()` 通过 `any_cast` 找回解析器，根据解析失败/未完整/已完整分别回复 400、等待或回复 200。当前已增加 `[onMessage]` 与 `[parse]` 调试日志；`sendHttpResponse()` 统一调用 appendToBuffer/send/shutdown。
- `src/HttpResponse.h`：增加 400 状态码；`CMakeLists.txt`：已将 HttpRequest.cpp、HttpContext.cpp 编入 tcp_server。
- `tests/test_http_request.cpp`、`tests/test_http_context.cpp`：存在并已推送；用户报告了方法/字段、GET 三批数据与 POST 两批数据的独立测试成功。

**实际测试证据：**

1. 用户先报告独立 GET 测试 `HttpContext parse test passed!`，后报告 POST 测试 `POST request parse test passed!`。
2. 用户反馈基本 GET/POST `curl` 请求成功。
3. 2026-10-21 用户展示一次客户端网络测试：用 `{ printf 'POST /login HTTP/1.1\r\nHost: localhost\r\nContent-Length: 14\r\n\r\n{"name":'; sleep 1; printf '"Tom"}'; } | nc 127.0.0.1 8080` 在同一连接上间隔输出正文两段，服务端回复 `HTTP/1.1 200 OK`、`Content-Type: text/plain`、`Content-Length: 44`、`Connection: close`；正文为 `method=POST`、`path=/login`、`body={"name":"Tom"}`。
4. **验收边界：** 证明客户端间隔发送的 POST 数据最终可正确解析、序列化与回复；由于未提供服务器两次 onMessage 的日志，尚不能把“必然触发了两次 onMessage”单独标为已证明。若要严格检查，观察打印的相同连接名和前后 `gotAll=0/1`。

**Git：** 已确认用户推送 `829d265`（feat(http): implement incremental GET and POST parsing）和 `59791fc`（feat(http): integrate incremental HTTP parsing with MUDUO）。助教只更新学习档案，不修改用户 C++ 代码。

**当前还不支持：** 同一连接多个 HTTP 请求连续处理（kGotAll 后解析循环退出）；Keep-Alive、完整 Header 大小写处理与歧义检查、请求大小/超时限制、分块传输等。GET/POST 基本链路通过不代表完整 RFC 兼容。

**后续唯一模块：Stage 4 — 从 main.cpp 同时负责建连、HTTP 解析、回复和示例业务这一痛点出发，自主设计 HttpServer 的职责及回调接口，再与 Carl 的 HttpServer 对照。先讲需求、数据/生命周期和模块边界，后改代码。**

### 2026-10-21～22：Stage 4 — 从 main.cpp 抽取 HttpServer（基础回归通过，已推送；Carl 对照完成）

**需求引出：** 原来 `main.cpp` 同时启动 TcpServer、注册连接/消息回调、维护 HttpContext、解析请求、生成示例业务响应和调用 conn->send；增加 /login、/users 等接口会不断扩大 onMessage。类比先前从手拼 HTTP 响应引出 HttpResponse，这次需要单独封装“网络事件 → HTTP 解析 → 调用业务 → 发出响应”的通用处理链。

**自主设计：** HttpServer 组合 Muduo TcpServer；onConnection 负责每条 TcpConnection 的 HttpContext 初始化；onMessage 继续按解析错误/未完整/已完整分支处理。用户提供的 `HttpCallback = std::function<void(const HttpRequest&,HttpResponse*)>` 负责真正的业务，HttpServer 负责消息序列化与网络发送；main.cpp 只需创建 EventLoop、HttpServer、注册业务回调并启动。对类成员函数通过 `std::bind(&HttpServer::onMessage,this,_1,_2,_3)` 注册：保存的 this 是裸指针，不拥有/延长 HttpServer 对象生命周期，因此 HttpServer 必须比回调执行期间活得久；当前 main 作用域和阻塞的 loop.loop() 满足正常运行流程。

**用户反馈与远程验收：** 用户报告重构后 GET、POST、TCP 间隔两批 POST、非法 Content-Length 返回 400 四项网络测试均通过；2026-10-21 GitHub `main` 分支已看到功能提交 `18daaa0`（refactor(http): encapsulate HTTP handling in HttpServer）。实际远程 `src/HttpServer.h/.cpp`、`src/main.cpp` 和 CMake 已核对：通过组合 TcpServer、setConnectionCallback/setMessageCallback、HttpCallback、setHttpCallback、onConnection 保存 Context、onMessage any_cast 获取状态、HttpResponse 发送。**未在独立环境重新运行编译/测试，测试通过结论以用户的本地验收反馈为准。**

**与 Carl 固定版本 a441c11 的源码对照（2026-10-22 完成）：**

- **共同主干：** HttpServer 组合 Muduo TcpServer；onConnection 创建 HttpContext；onMessage 解析数据并调用 HTTP 层业务回调；HttpResponse 负责序列化和发送。我们自行推导的层次是合理的。
- **封装范围差异：** 我们在 main 中持有 EventLoop，并在 main 调用 loop.loop()；Carl 将 mainLoop_ 放进 HttpServer，start() 内部调用 mainLoop_.loop()，额外支持 setThreadNum、SSL、Session、Router 与 Middleware。
- **请求层次差异：** Carl onMessage → onRequest → httpCallback_（默认绑定 handleRequest）→ middlewareChain_.processBefore → router_.route → middlewareChain_.processAfter；我们 onMessage 直接调用用户注册的 httpCallback_，尚无路由/中间件。这是下一阶段 Router 的动机，不必机械多加两层函数。
- **连接行为差异：** 我们固定一个请求后关闭；Carl 根据 Connection/HTTP 版本决定关闭，并在请求结束后 context->reset()。但 Carl 的 onMessage 并没有显式外层循环消费同一个 Buffer 内的多个完整请求，reset() 单独不足以证明完整支持 HTTP pipelining。
- **解析差异：** Carl parseRequest(buf, receiveTime) 可保存接收时间、接受 HTTP/1.0，POST 长度用 std::stoi；我们的 parseRequest(buf) 仅 HTTP/1.1，使用 from_chars 并检查 ptr 是否到达末尾，对诸如 `Content-Length: 14abc` 更严格；但 HTTP 头大小写、重复/冲突长度、最大请求体等仍未完善。
- **参考源码要审查，不盲从：** Carl 的头文件成员声明顺序为 listenAddr_、server_、mainLoop_，但构造 server_ 时传入 `&mainLoop_`，按 C++ 成员声明顺序，mainLoop_ 尚未构造完成，构成初始化顺序隐患，应当重新排列声明/初始化依赖。Carl GomokuServer 构造调用 `httpServer_(port, name, option)`，而第三形参实际为 `bool useSSL`、第四才是 TcpServer::Option；不带作用域枚举可隐式转换 bool，可能误打开 SSL、丢失原 option。这是之前用户追问的真实源码问题。Carl 在请求解析失败发送 400 后没有马上 return，也值得检查后续分支行为。

**尚未实现：** 真正根据 Method + Path 进行路由分发、动态参数匹配、中间件、Session、SSL、长连接/流水线；新功能不能因为 Carl 已经有就被记作我们的成果。

**下一步唯一任务：** Stage 5 Router，从“每个请求都落到同一 `handleHttp()`、无法按方法和路径分发”出发，先设计 `(Method, Path) → Handler` 的静态路由映射；讨论为何只用 Path 作 key 会混淆 GET/POST，然后逐步写路由注册、查找、404 及测试；随后再加动态路径与 Carl 的 RouterHandler 对照。

### 2026-10-22～23：Stage 5 — Router（实现并推送）

**需求：** 原来 HTTP 业务回调无法按不同 Method + Path 路由到多个独立 Handler，因此需要公共路由注册和分发机制。

**已实现的自主设计：** `Router` 采用 `(HttpRequest::Method, path)` 做静态路由键，拒绝重复注册；未静态命中时按注册顺序尝试动态路由（例如 `/users/:id`）。动态路径匹配后复制 `HttpRequest` 并填充 `pathParameters`，再调用 Handler；`RouterHandler` 提供多态处理接口。未命中时，由 `HttpServer::handleRequest()` 设置 HTTP 404。

**文件：** `include/Router.h`、`include/RouterHandler.h`、`src/Router.cpp`、`src/HttpServer.cpp`、`tests/test_router.cpp`。

**编译与测试：** 用户此前报告 Router 独立单测及 HTTP 全链路通过；本次档案更新不把此前成功扩写为全部路由边界已经覆盖。

**Git：** 远程已有 `1841c29`、`cf64bfe`、`ffd5c02` 等 Router 功能提交，且后续已完成 `include/`、`src/` 分离重构。

**Carl 对照：** 两者均有 Router/RouterHandler、静态与动态路由和动态参数；Carl 参考版 `a441c11` 的动态匹配依赖 `std::regex`，我们使用逐段匹配，不必逐行模仿。静态优先级与业务分发位置保持一致。

### 2026-11-01～04：Stage 6-A — Middleware（核心完成，正式收口）

**需求：** 日志、鉴权等横切逻辑不应复制到每个 Handler；需要请求前后统一执行，并能主动拦截请求。

**设计契约：**
- `Middleware` 是多态接口：`bool before(HttpRequest&, HttpResponse&)`、`void after(const HttpRequest&, HttpResponse&)`。
- `MiddlewareChain` 使用 `std::vector<std::shared_ptr<Middleware>>` 管理长期共享实例；`before` 正序执行，`after` 对已正常返回 `before` 的中间件逆序执行。
- `before` 返回 `false` 表示正常短路：保留中间件设置的 HTTP 响应、跳过 Handler，但仍执行已进入中间件的收尾。
- `before` 抛异常时该中间件自身未正常进入，不执行其 `after`；Handler 或 `after` 抛异常时尽可能完成剩余收尾。
- `firstError` 保存首次 C++ 异常；`reportError` 检查 `firstError`，每次请求对 `onError` 至多调用一次，不让后续异常覆盖首个异常；`onError` 自身异常被捕获以继续收尾。收尾后重新抛出首个异常。
- HTTP 状态码和响应体的错误映射由 `HttpServer` 提供的错误回调负责，异常时尝试构造干净的 HTTP 500；`errorResponseReady` 供外层 catch 判断是否需要兜底。
- 服务器在 `onMessage()` 完成 HTTP 解析后执行 MiddlewareChain，从而同时覆盖默认 Router 和通过 `setHttpCallback` 注册的自定义回调；本实现为同步执行。

**文件：** `include/Middleware.h`、`include/MiddlewareChain.h`、`src/MiddlewareChain.cpp`、`src/HttpServer.cpp`、`include/HttpResponse.h`、`tests/test_middleware.cpp`、`src/main.cpp`、`CMakeLists.txt`。

**验收证据：** 用户报告中间件单测（正常、短路、Handler/before/after 异常、错误处理器自身抛异常）通过；用户报告真实 HTTP 200/404/500 和 401 短路网络测试通过。以上为用户本地反馈，助教未独立在其 WSL 执行。2026-11-04 已核对 GitHub 中 `main.cpp` 临时 `/boom` 被移除、`test_middleware.cpp` 的重复调用被清理；整理后的单独编译/网络回归尚未收到新的用户反馈。

**Git 远程已核实：** `e3d768d`（中间件与短路）、`cc863e3`（异常收尾）、`a67464b`（HttpServer 集成）、`b5ef2ae`（错误处理器自身失败仍收尾）、`f5330af`（测试/演示代码收口）。这些均为已有提交，不应让用户重复提交。

**Carl `a441c11` 对照：** 参考项目同样使用 Middleware/MiddlewareChain，before 正序、after 逆序；参考版的中途终止方式含抛出 `HttpResponse`，after 整体循环由同一个 catch 保护；我们的 bool 短路和独立 after 异常保护为明确的自主设计差异。两者架构主干一致，不为逐行相同而回滚。

**已知边界：** 中间件实例共享不自动保证成员状态线程安全；未支持异步续接；`after` 仍可修改已有的响应（含 500）；错误响应构造本身失败不保证恢复；当前 HTTP 仍采用单请求短连接、未实现完整 Keep-Alive/Pipelining。异常安全承诺限于可捕获的普通 C++ 异常。

**下一模块：** Stage 6-B Session。先检查 Carl 的 Session/SessionManager/SessionStorage 实际职责，再从两次 HTTP 请求如何恢复同一登录状态出发独立推导 Session V1；不预先扩展 Redis、分布式会话、线程池或异步处理。

### 2026-11-04～11-17：Stage 6-B — Session 三层实现（独立单测已通过，已推送；HTTP 集成待做）

**真实需求：** 同一用户两次 HTTP 请求可能位于不同 TCP 连接，不能把登录状态保存在连接级的 HttpContext 中。第一请求创建会话，第二请求依据客户端 Cookie 提供的会话 ID 找回同一个有效 Session。

**自主设计与代码：**
- `include/Session.h` / `src/Session.cpp`：Session 保存 ID、键值数据、TTL/过期时间，`steady_clock` + `mutex` 保证成员函数内同步；`tryRefresh()` 在同锁内先判断过期再续期；`getValue()` 返回 `optional<string>`，不混淆不存在与空值。
- `include/SessionStorage.h` / `src/SessionStorage.cpp`：纯虚存储接口 `save/load/remove`；MemorySessionStorage 使用带互斥保护的 `unordered_map<string,shared_ptr<Session>>` 持有原 Session 对象；加载时惰性清理过期项；删除映射不自动销毁其他 shared_ptr 正在持有的对象。
- `include/SessionManager.h` / `src/SessionManager.cpp`：独占 `unique_ptr<SessionStorage>`；提供 `createSession(req,resp)`、`findSession(req,resp)`、`destroySession(req,resp)`；Linux `getrandom()` 生成 32 随机字节并编码为 64 字符 Session ID；Cookie 名精确匹配、重复 Cookie 名拒绝、格式验证；创建与有效续期时设置带 Max-Age 的 Set-Cookie，登出删除服务器记录并清除 Cookie。普通查询不会自动创建匿名会话。
- 独立测试 `tests/test_session.cpp`、`tests/test_session_storage.cpp`、`tests/test_session_manager.cpp` 与 CMake 目标已提交。

**编译测试状态：** 用户 2026-11-04 报告 Session/Storage 测试通过，2026-11-17 报告 Manager 测试通过并已 push。GitHub 核实三个提交 `70e72c7`、`130af5d`、`b70d627`。未由助教在 WSL 独立运行；真实 HTTP 网络 Cookie 恢复尚未测试。

**Carl `a441c11` 对照：** 采用 Session / SessionStorage / SessionManager 三层职责，对齐 HttpServer 将持有 Manager 的组织方式。我们采用 `tryRefresh()`、`optional`、内部互斥、系统安全随机源、严格 Cookie 解析和显式 find/create 分离，替代参考版部分较宽松的做法。

**边界：** `tcp_server` 尚未编译链接 Session 三层；MemoryStorage 非 Redis、不主动全量清理过期项；当前 save 为覆盖式，不保证对 ID 碰撞做原子插入；删除记录不立即撤销并发持有的 Session；当前 Cookie 示例不适合生产 HTTPS 身份认证；创建 Session 与更新 Response 不是跨对象事务。

**下一唯一工作：** 从 HTTP 登录/个人资料/登出两次独立 TCP 连接的实例出发，先确定 HttpServer 持有 Manager 的所有权与回调生命周期，再逐段对齐 Carl 的 `setSessionManager()` / `getSessionManager()`，加入正式构建目标并用 curl cookie jar 做真实网络验收。严格遵守第 2 节教学协议。

### 2026-11-17：Stage 6-B HTTP 集成已推送（后续修复另记）

**已核实：** 提交 `3db523c` 将 SessionManager 的持有、访问接口与 Session 登录/资料/登出 Demo 路由接入 HTTP Server，CMake 主目标已包含 Session 三层。初次核实时只有源码证据，独立的完整 HTTP Cookie 网络用例未逐项获得终端输出，不能凭代码存在断言测试。该阶段的注册结果检查、Manager 防替换、Demo 路由整理等问题已在 2026-11-18 后续提交修复，见下节及第 8 节 A01/A02/A03；其余认证、协议和安全边界仍由第 8 节跟踪。**保留最小现有工程布局，不进行全目录迁移。**

### 2026-11-18：审查后的三个小型正确性修复（已推送）

- **`8dbc412` — 测试基线（A04 构建目标 / T02）：** `CMakeLists.txt` 已补 `test_http_request`、`test_http_context`、`test_router` 三个目标，加入 CTest 注册；`test_http_context.cpp` 的 main 已调用 `testBodyFraming()`。用户本地提供 `ctest --test-dir build --output-on-failure` 输出：**7/7 Passed（2.41 s）**。备注：仍可在未来将重复公共源文件整理为库、启用系统性警告，不影响本次测试基线验收。
- **`83e7ef0` — 单请求短连接终态（H04）：** `HttpContext` 已添加 `finished_`/查询和标记接口；`HttpServer::onMessage()` 在再次处理前检查终态，解析失败或完整请求时标记 finished，并清空不再接收的额外数据。用户确认完成并推送，本地测试按其提交约定记录；尚无专门自动化的重复 onMessage 网络用例，记在 T01 后续回归工作中。**不等于实现 Keep-Alive/Pipelining。**
- **`0fbb6a0` — 启动配置（A02/A03）：** `main.cpp` 已检查三个 Demo 路由注册的 bool 结果；`HttpServer::setSessionManager()` 已拒绝空 Manager 和替换已有 Manager。用户确认提交且按照其明确约定表示已推送并本地测试通过；代码在 GitHub 上核实。
- **独立状态：** 已完成源码实现与远端推送（以上三个 commit）；用户报告本地编译测试通过；助教未在用户 WSL 亲自重跑；只把明确得到的七项 CTest 输出写为 7/7，其他不捏造单项执行日志。
- **下一个断点：** A01 `main.cpp` 小规模职责整理；保留原类、Router/Session/Middleware 入口与 `include/src/tests` 大结构，不做大重构。旧技术债在第 8 节按实际功能接入前的门槛处理。

### 2026-11-18：A01 main.cpp 演示业务整理（已完成并推送）

- **源码提交：** `33e699e`，`refactor(app): extract session demo route registration`。GitHub 已核实只修改 `src/main.cpp`（+28 / -15）。
- **具体实现：** 把原来的 Session Demo 登录/资料/登出路由 Lambda 移到 `registerSessionDemoRoutes(http::HttpServer&)`；从已有 HttpServer 取 SessionManager，若不存在返回 false；三次路由注册结果合并成 bool 返回给 main；main 检查失败后终止启动；`/users`、动态路由、StatusLogger 和原有 HTTP/Session 框架保持不变。
- **验收分层：** 用户明确“完成且提交了”＝本地测试通过、已 commit 并推送；助教核实远端代码与提交。没有单独获得本次所有 curl 输出或测试具体数值，不能编造；此前七项 CTest 通过记录依然有效。
- **轻量观察（非当前阻塞）：** main 在调用已经检查 manager 的注册函数后，还保留一组 `getSessionManager()` 空指针检查，未被下方业务使用。可在以后工程整理时删除，但不妨碍本次 A01 核心目标验收。
- **下一唯一断点：** Stage 6-C MySQL 连接池需求与独立设计，先讨论连接复用、同步查询对 EventLoop 的阻塞影响、连接的线程所有权与 RAII，再分小段实现。Carl 的数据库工具/应用层实现用作源码对照，不直接照搬。

### 2026-11-24～26：模块 1「C++ HTTP 服务框架收尾」1/3、2/3（用户报告验收通过并推送）

**1/3 · 请求解析限额：**
- 在 HttpContext 中限制请求行 8 KiB、累计请求头 32 KiB、请求体 1 MiB；超限分别映射到 414、431、413。解析失败原因保存在 ParseError，由 HttpServer::onMessage() 在 I/O 线程拒绝，不进入 worker。
- 涉及 include/HttpContext.h、src/HttpContext.cpp、include/HttpResponse.h、src/HttpServer.cpp、tests/test_http_context.cpp。
- 用户报告本地编译、测试通过并 commit/push；远端提交 d26d382 已核实。

**2/3 · 接收绝对时限与报文边界：**
- 每条连接使用 ConnectionState 保存 HttpContext、steady_clock 截止时间和可选 TimerId；连接建立时设置 10 秒绝对接收期限，分批数据到达不重置期限。完成、解析失败或断连时取消定时器；超时返回 408，并在响应关闭路径使用 2 秒强制关闭宽限期。
- 请求字段名/值、HTTP/1.1 Host、请求目标进行当前支持范围内的校验；请求重复字段按白名单合并，其他重复字段拒绝。响应头校验、保留 Content-Length/Connection/Transfer-Encoding 的框架控制权、多个 Set-Cookie 独立输出、默认 Reason Phrase 与状态码对应。
- 新增 include/HttpField.h、tests/test_http_response.cpp 并更新相关 HTTP 源码、CTest 与 .clang-format；该提交还包含全仓代码格式整理，不能误记为仅改了少数 HTTP 文件。
- 用户明确反馈本课已学会，且本轮全部测试通过、已 commit/push。GitHub main 已核实为 e5bc2a19350a76da1d2f142bf5d303a73966a923。

**测试与理解证据边界：** 编译和测试通过来自用户反馈，本窗口未在其 WSL 重新执行；远端提交与文件变更来自 GitHub 只读核验。用户确认 2/3 已学会，不安排补课。

### 2026-11-24～26：模块 1「C++ HTTP 服务框架收尾」进度更新

- **1/3 请求解析限额：** 请求行 8 KiB、累计请求头 32 KiB、正文 1 MiB；超限分别返回 414/431/413。用户报告本地测试通过、commit、push；远端提交 d26d382 已核实。
- **2/3 接收时限与报文边界：** ConnectionState 组合 HttpContext、steady_clock 绝对截止时间和 TimerId；连接建立后 10 秒接收期限不因分批数据重置，完成/失败/断连时取消定时器，超时返回 408。新增请求字段/Host/请求目标校验、重复字段策略、响应头校验、多 Set-Cookie、保留字段与默认 Reason Phrase。用户明确表示已学会且本地测试全部通过、commit、push；GitHub main 核实为 e5bc2a19350a76da1d2f142bf5d303a73966a923。该提交还包含 .clang-format 与全仓格式整理。
- **理解反馈：** 用户明确 2/3 不需要补讲。后续不得因教学质量反馈而重复第二课；只在 3/3 涉及的具体依赖机制需要时引用已学内容。
- **测试呈现反馈：** 以后逐条提供 Linux 命令并解释测试目的、预期与失败含义；不再一次性给批量 Python 测试脚本。确需 Python 时用 python3 - <<'EOF' 形式。
- **教学质量反馈：** 对陌生 API、Muduo 机制、对象所有权、线程归属、定时器与连接生命周期、异常和失败路径要解释透彻，不用堆代码替代推导。
- **当前下一步：** 模块 1 的 3/3「工作线程有界准入、饱和退让、异常收尾、断连与停机排空」。N02 基础已完成，不重做；ChatRoutes 已入库且用户理解。

## 4. 最终版开发路线（2026-11-26 对齐）

最终交付是完整、可演示、可部署的 CppAIService V2 级 AI 智能学习助手，并包含用户约定的 Redis Session、Redis 限流、SSE 和工程增强。旧 Stage 编号保留在历史记录中，不再作为当前路线。

| 顺序 | 最终模块 | 交付目标 |
|---|---|---|
| **1 · 当前** | **C++ HTTP 服务框架收尾** | 请求限额、绝对接收时限、报文校验、worker 准入、断连与停机 |
| 2 | 真实账号与对话权限 | 真实注册登录、Session 撤销、对话所有权与账号隔离 |
| 3 | 可演示的 AI 聊天 | 浏览器多轮问答、会话切换、历史恢复 |
| 4 | 多模型、知识库与工具调用 | 多模型策略、托管 RAG、两段式工具调用 |
| 5 | RabbitMQ 异步写库 | 可靠投递、消费确认、幂等与恢复 |
| 6 | 图片与语音 | 图片分类、TTS 生成与播放 |
| 7 | V2 框架对齐与部署 | 框架差异收口、Docker/Compose、干净环境复现 |
| 8 | Redis 与工程收尾 | Redis Session、Redis 限流、SSE、运行观测、构建测试；服务端 HTTPS 最后一项 |

**模块边界：** N02 已完成，不属于当前待做任务。ChatRoutes 创建与读取接口已入库且用户表示理解；其真实 HTTP/MySQL、事务失败回滚与重启读回在模块 2 做专项验收，不重写接口。前端自主设计。HTTPS 保持全项目最后一项。

## 5. 当前精确断点（2026-11-26：模块 1 的 1/3、2/3 已完成，进入 3/3）

**当前唯一教学任务：模块 1 · C++ HTTP 服务框架收尾 · 请求接收与工作线程收口 · 3/3。**

### 已完成且不得重复的内容

1. **1/3 · 请求解析限额：** 请求行 8 KiB、累计请求头 32 KiB、请求体 1 MiB；超限错误 414/431/413；已提交并推送，远端提交 d26d382。用户报告测试通过。
2. **2/3 · 接收时限与报文边界：** 连接建立时启动 10 秒绝对接收期限；解析完成/失败/断连时取消定时器；超时 408；请求字段、Host、请求目标校验；重复字段策略；响应头合法性、多个 Set-Cookie、框架保留字段及默认 Reason Phrase。已提交并推送，远端 main 为 e5bc2a19350a76da1d2f142bf5d303a73966a923。用户报告全部测试通过并明确表示已经学会，不需要补讲第二课。
3. **N02 业务线程基础：** 已实现完整请求移交两个业务工作线程，Middleware/Router/Handler 在 worker 执行，响应通过 queueInLoop() 回到连接所属 I/O EventLoop；用户报告测试通过并 push，远端提交 a2f55b8 已核实。不得将 N02 重新列为待开发或要求重做。
4. **ChatRoutes：** POST /api/conversations 创建对话及首句、GET /api/conversations/:id 读取历史已入库，用户表示已经理解。模块 2 做真实 HTTP/MySQL、回滚与重启读回专项验收，不重新开发已完成接口。

### 3/3 本次要解决的问题

- Muduo ThreadPool::run() 的真实队列语义、任务入队和执行时机；必须先读当前依赖源码，不能猜测队列是否有界或 run 是否阻塞。
- 有界准入：如何在 I/O 线程快速判断是否接受任务，避免队列无限增长；饱和时如何明确返回 503/退让，且不阻塞 I/O EventLoop。
- worker 异常与任务所有权：请求对象、TcpConnection 智能指针、响应对象分别由谁持有，异常发生时谁负责构造错误响应、谁负责回到 I/O 线程。
- 客户端在排队期间或 worker 执行期间断开：如何避免对已关闭连接发送响应，如何保证任务和连接对象生命周期安全。
- 服务停机：停止接收新连接/新任务、处理或拒绝排队任务、等待正在执行任务结束、处理回包任务，再按依赖顺序销毁 HttpServer、worker、EventLoop 与数据库池。必须以实际 Muduo ThreadPool/TcpServer/EventLoop 析构和 stop 行为为依据。
- 专项验收：worker 饱和时 I/O 仍能处理另一连接；排队请求断连；运行中请求断连；worker 抛异常；停机时分别存在排队任务和执行中任务；数据库 Lease 不会早于使用它的任务销毁。

### 开课前必须核实的源码

- 本仓库：include/HttpServer.h、src/HttpServer.cpp、src/main.cpp、CMakeLists.txt 及相关测试。
- 实际依赖：$HOME/projects_ai/muduo/muduo/base/ThreadPool.h/.cc、muduo/net/TcpServer.h/.cc、muduo/net/EventLoop.h/.cc、muduo/net/TcpConnection.h/.cc。重点读 run/start/stop/destructor/queueInLoop/quit/connectDestroyed 等真实实现。
- 继续从实际 main() 追踪一次 POST /api/conversations，不把 N02 基础讲成新功能，不重讲 Router、Middleware 或 ChatRoutes 已理解部分。

### 教学反馈与执行约定（2026-11-26）

- 课程要更深入解释 API、参数、返回值、头文件、调用时机、线程归属、所有权、生命周期与失败路径；不能只贴代码或用几句概述代替机制推导。
- 测试默认逐条给 Linux 命令，一次一个动作；解释测试目标、预期结果和失败含义，等待用户执行反馈后再给下一条。避免一次性批量 Python 测试脚本；确需 Python 时使用可直接粘贴的 python3 - <<'EOF' 格式。
- 用户明确“已提交并 push”表示本地测试通过、commit、push；记录为用户报告。远端 SHA 和文件变更由 GitHub 读取核实；不声称助教在用户 WSL 亲自运行。
- 本次 GitHub 远端 main 已核实为 e5bc2a19350a76da1d2f142bf5d303a73966a923。

**下一步唯一行动：** 备课并讲授 3/3。先检查本仓库 HttpServer 与实际 Muduo ThreadPool 的实现，逐步推导有界准入、饱和退让、断连、异常与停机排空；学生动手实现并逐条验收。通过后模块 1 才整体收口，随后进入模块 2「真实账号与对话权限」。

## 5. 当前精确断点（2026-11-19：DbConnection 已报告验收通过，开始 DbConnectionPool V1）

**上阶段已收口：** A01/A02/A03/A04/T02/H04 已完成并推送（提交证据见第 3/8 节）；用户说“提交了”按约定表示本地测试通过、已 commit 和 push。不重复已验收的 HTTP/Session 工作。

### 当前唯一开发模块：Stage 6-C — MySQL 数据库连接池（为 AI 智能学习助手服务）

**2026-11-19 环境与故障记录：** WSL 中已确认 `libmysqlcppconn-dev:amd64` 版本 `1.1.12-4.1ubuntu4`、`/usr/include/mysql_driver.h` 和动态库 `libmysqlcppconn.so`。用户按教学步骤在 `tests/test_mysql_connection.cpp` 与 CMake 中建立独立冒烟测试（当前只依据用户执行记录，助教未读取本地最终源码）。第一次执行 C++ 测试报 `1045 Access denied`；同账户命令行 TCP 登录也报 1045；管理端查询 `mysql.user WHERE User='fxs'` 得到 `Empty set`，证实此前该账户不存在。之后用户按步骤创建/验证本地测试账户并反馈“成功了”，据此记录**本地单连接/`SELECT 1` 冒烟测试用户报告通过**，但本轮未提供最终成功的终端原文，不能扩写为连接池或并发测试通过。凭据不应入库。

1. **需求：** 为未来 AI 智能学习助手的用户登录、会话历史和持久化业务复用 MySQL 连接，避免每次查询重新建立连接；历史环境为 MySQL 8.4，Connector/C++ classic 1.1.12 的头文件及动态库已由用户确认；新的 AI 业务库/数据表尚未设计。**不做 GomokuServer/五子棋业务，不把历史示例数据库当作新的应用设计。**
2. **从零独立设计：** 先用“两个业务请求并发要获取数据库连接”的单例，推导连接池持有者、空闲/借出连接集合、最大连接数、请求等待、超时、失败/失效连接回收、RAII 归还与关闭顺序。然后比较与 Carl 参考项目数据库工具层的设计，不能直接贴完整连接池照抄。
3. **必须提前看清的架构门槛 N02：** 当前 Muduo onMessage 在 IO 线程同步执行 Handler。连接池并不能解决查询阻塞 EventLoop，不能在准备真实 MySQL Handler 时直接把阻塞 query 放进去；可先单独实现和测试连接池，再设计工作线程/异步查询如何把完成结果送回正确 EventLoop，注意连接关闭、请求上下文生命周期。
4. **实施顺序：** 需求/机制→接口与所有权→逐段实现→针对等待/超时/借还/异常/销毁的单测→小型独立数据库调用→Git checkpoint；不改动现有 Router/Session/HTTP 大结构。不把 MySQL 连接池写完等同于异步化已经完成。
5. **原 HTTP 技术债继续有效：** H01 长连接/粘包多请求、H02 报文限额/Host/超时、H03/H09 多 Set-Cookie/CRLF、H10 慢连接/资源保护；N03 多 IO 线程共享状态、N04 SSE、S03/S06 持久化 Session、F01 静态文件路径安全，按第 8 节实际功能触发门槛推进。当前项目仍是单请求短连接教学版，不宣称 HTTP/1.1 全功能或可直接公网部署。

**教学与进度：** 严格执行第 2 节协议和新增的单轮推进量要求；`DbConnection` 已有用户本地通过反馈，不得把它等同于连接池已实现。

**源码对照发现：** Carl 参考项目中真实存在 `HttpServer/include/utils/db/DbConnection.h` / `DbConnectionPool.h` 和 `HttpServer/src/utils/db/DbConnectionPool.cpp`，使用 Connector/C++ 经典 JDBC API、`std::queue<shared_ptr<DbConnection>>`、`mutex`、`condition_variable`、自定义 deleter 归还连接。**不可直接照抄**：其后台检查线程在构造时 `detach()` 且无限循环访问 `this`，对象析构时可能悬空；借出时自定义 deleter 也捕获池指针，池的生命周期必须覆盖最后一个借出对象。当前独立设计优先固定容量、互斥借出、超时等待、RAII 归还、有界关闭与失效连接处理，健康检查线程后置。

**本轮最新验收反馈（2026-11-19）：** 用户明确“全部通过，该完成的我都完成了”，据此记录 `include/DbConnection.h` / `src/DbConnection.cpp` 的本地编码、构建、正常 `ping()`、错误密码 1045 负例以及原有七项 CTest **用户报告通过**。助教未直接运行 WSL、未获逐项终端输出，也未收到该代码阶段明确的 commit/push 语句；Git 远程代码状态暂不推断。

**下一步唯一行动：** 实现固定容量的 `DbConnectionPool` V1，独立使用而不接入 Muduo：池状态以 `shared_ptr<State>` 共享给 move-only Lease，空闲集合使用 `reserve(capacity)` 的 `vector<unique_ptr<DbConnection>>` 保证归还时不扩容；`unique_lock`/`condition_variable` 支持等待超时/关闭唤醒；Lease 析构自动归还，池关闭或销毁后迟归还则销毁连接，禁止池复制/移动。先验收容量 1 的互斥借还、超时、唤醒、池先销毁时 Lease 仍安全归还；断线重连、坏连接淘汰/补位、事务状态重置、异常回收和 Muduo 非阻塞线程桥接属于后续明确工作，不宣称 V1 已解决。

**Git 同步：** 助教此处只修改并提交 `LEARNING_LOG.md`。用户下一次同步时，工作区干净且可快进则使用 `git pull --ff-only origin main`；不要强制覆盖未提交改动。

## 6. 每次开发结束必须填写的记录

### 开发记录模板

**日期：**

**所在阶段：**

**本次需求：**

**为什么需要这一步：**

**我们最初的设计思路：**

**新增或修改的文件：**

**关键实现及原因：**

**实际编译与运行命令：**

**测试结果与证据：**

**与 Carl 源码的差异：**

**仍未解决的问题：**

**本次是否验收通过：**

**Git commit：**

**下一次唯一要推进的步骤：**

记录必须区分：计划、讨论过、已经编码、已编译、已通过测试。

没有证据，不得标记为完成。

## 7. 防止对话压缩导致进度丢失

### 永久规则与近期进度分层

- **长期不变的教学要求：** 本文第 2 节“项目教学协议 V1.0”，无须每次重新由用户提醒。
- **近期唯一工作断点：** 第 5 节；每次阶段收口更新它，而不是在新对话中依赖遥远的口头记忆。
- **已做过的详细历史：** 第 3 节；仅按需查看，不机械全篇重讲。
- **用户本地状态与远程 GitHub 分开：** 同一会话继续推进以明确的用户反馈为准；跨对话恢复时读取档案，必要时核查远程文件。**本用户明确约定“提交了”就是已 commit + 已 push + 本地测试通过**，不要反复追问；但不要编造具体测试用例输出。远程没有新提交不等于本地没写代码。
- **手动同步须保留本地代码：** 当 ChatGPT 更新学习档案到远程后，用户先确认 `git status`；正在开发的新代码要先保存/提交，必要时再 fetch + rebase，不盲目 pull 或覆盖。

### 下一次对话恢复流程

1. 先按第 2 节的**教学协议**检查讲解质量要求，必要时读取全文。
2. 看第 5 节**精确断点**，确认最近已验收、仅在本地的进展、未解决难点及下一步。
3. 用户若给出比档案新的本地进度，先采用其新反馈并区分“尚未推送”，不重复已经完成的步骤。
4. 只有明确涉及 GitHub 提交/远程更新、源码核查或跨对话恢复基线时，才查相关远程内容；不要每次说“继续”都去核查仓库。
5. 专注最近模块，以“为什么 → 设计 → 机制 → 逐段代码 → 数据流跟踪 → 测试 → Git 检查点”继续，不自动跳关。

所有密码、API Key、数据库凭证等敏感信息不得写入学习档案或提交 GitHub。

**会话恢复指令（可复制）：**

“继续我的 C++ http-from-scratch 项目。先遵守 LEARNING_LOG.md 第 2 节冻结的教学协议 V1.0，再根据第 5 节近期断点和我最新的本地测试反馈确认进度。讲解必须从需求、架构职责、具体例子和状态变化出发，完整解释陌生 API 与代码后半段；不要一次贴一大段未经解释的代码。合理提醒 Git commit/push，但我没说已推送时不要反复检查 GitHub。只推进当前一个模块。”

---

**最终原则：我们不是为了看懂 Carl 的代码，而是要理解每个模块如何从需求中诞生，最终自己实现完整项目。**


**业务范围强约束（2026-11-18 再次确认）：** 本仓库后续应用层只规划 CppAIService/AI 智能学习助手，不开发五子棋/GomokuServer。旧历史段落提到 Carl 的例子仅是历史源码研究记录，**不是待实现模块**；未来开发计划不得再引用五子棋作为目标。

## 8. 技术债与延期承诺台账（2026-11-26 更新）

**2026-11-26 最新状态：** A01/A02/A03/A04/T02/H04 及 N02 业务线程基础均已完成并推送；HTTP 收尾模块 1 的请求限额（1/3）与接收时限/报文校验（2/3）已由用户报告测试通过、commit、push，远端 main 为 e5bc2a1。本台账以下条目按最新代码和本次用户反馈更新；未覆盖的长连接、最大连接数、完整 framing、多 I/O 线程、SSE、持久化 Session 等仍按其实际接入阶段处理。


> 规则：曾经说“之后再完善”的问题，必须有编号、当前代码证据、验收标准与处理时机；状态只能是“已验证解决 / 本阶段待修 / 后续明确待做”，不能写“以后优化”后消失。优先级“本阶段”表示不另起大模块的小修；“协议增强必做”表示完整对齐 Carl/对外服务前必须完成；“按需求扩展”表示目前支持范围之外的增强。此表是源码静态审计与历史承诺对照，不是对所有情况的动态测试结论。

| ID | 问题及当前源码事实 | 优先级/时机 | 明确验收标准 | 状态 |
|---|---|---|---|---|
| A01 | `src/main.cpp` 已把三条 Session 演示业务 Lambda 集中到同文件的 `registerSessionDemoRoutes(HttpServer&)`，main 负责创建依赖、调用注册函数与启动；没有迁移全项目目录 | 最小整理完成，完整应用模块化后评估 | GitHub 确认三条注册逻辑移入独立函数，main 检查布尔结果；用户按提交约定本地测试并推送 | 已完成（`33e699e`）；更大规模拆分非本阶段必做 |
| A02 | 已检查 `loginOk/profileOk/logoutOk` 三个注册结果，失败时退出启动 | 已完成 | `src/main.cpp` 已有统一判断；用户按提交约定完成本地测试并 push | 已完成（`0fbb6a0`） |
| A03 | `setSessionManager()` 已拒绝空 Manager 与重复替换，保证 Router Lambda 捕获的 Manager 地址在当前配置下稳定 | 已完成 | `include/HttpServer.h` 中有 `invalid_argument`/`logic_error` 保护；用户按提交约定完成本地测试并 push | 已完成（`0fbb6a0`） |
| A04 | 已补 `test_http_request`/`test_http_context`/`test_router` 三个目标并注册 7 项 CTest；重复列公共源文件与编译警告规范仍是 B01/工程整理后续工作 | 核心构建缺口已完成 | 用户贴出 `ctest --test-dir build --output-on-failure` 七项全部 Passed；远端源码已核查 | 已完成（`8dbc412`） |
| H01 | `HttpServer::onMessage()` 无条件 `setCloseConnection(true)`；单请求后 `HttpContext` 停在 `kGotAll`，缓冲区若含第二个完整请求也未再处理 | 协议增强必做；对外服务/宣称 HTTP/1.1 完成前 | 尊重 HTTP/1.1 Connection 语义，重置每请求 HttpContext，循环处理同连接连续和粘包请求；分别覆盖 Keep-Alive、`Connection: close`、两个请求合包/分包、服务端半关闭与协议异常 | 未实现 |
| H02 | 当前解析范围为 GET/POST + HTTP/1.1 + Content-Length，明确拒绝尚未实现的 Transfer-Encoding；已增加请求行 8 KiB、累计请求头 32 KiB、正文 1 MiB 限额、10 秒绝对接收期限、Host/字段与长度校验 | HTTP 协议增强必做；chunked/HEAD/长连接在对应模块处理 | 覆盖限额临界值、超限、分批、超时、非法/歧义 framing；未实现的传输编码明确拒绝；后续连接复用另测 | 限额与超时已实现并由用户报告验收（d26d382、e5bc2a1）；完整 HTTP framing/长连接未实现 |
| H03 | 普通响应头仍用 Map；Set-Cookie 已单独用 vector 保存并逐条序列化，避免同名 Cookie 覆盖或错误逗号合并 | 多 Cookie/真实登录前 | 两条及以上 Set-Cookie 独立输出，Content-Length/Connection 仍由框架唯一生成 | 已实现并由用户报告验收（e5bc2a1） |
| R01 | `Router` 动态路径通过拷贝请求写入参数；当前代码已将拷贝传给 Handler；URL 解码、重复参数/更复杂路由策略尚未完整定义 | 按需求扩展 | 对支持的路径模式明确优先级/参数编码规则并有边界测试 | 基础功能已实现；扩展待做 |
| M01 | 中间件异常收尾采用 firstError/onError；after 仍能修改错误响应，onError 自身严重失败不能保证完整 500 | 按需求扩展；生产错误处理前 | 固定异常与最终响应策略，测试日志状态与实际发出状态一致、明确清理保证范围 | 基础功能已实现；边界待做 |
| S01 | MemorySessionStorage 只在 load 惰性清理过期项；`save` 会覆盖相同 ID；删除映射不会立即撤销其他 Handler 已持有的 Session 指针 | 按需求扩展；会话规模增大或真实认证前 | 定义过期回收方案、ID 原子条件插入与强制注销语义，并针对并发做验证 | 基础功能已实现；边界待做 |
| S02 | `/demo/login` 固定 user_id=100 无真实认证；HTTP Cookie 不带 Secure，不适合公网上的真实登录 | 真实登录/HTTPS 阶段必做 | 使用有效凭据验证、HTTPS+Secure/HttpOnly/SameSite，完善认证授权/CSRF/会话固定等威胁模型；移除或隔离演示端点 | 教学演示，未生产化 |
| T01 | 用户本地单测通过且按习惯“通过才 commit”；但自动网络回归与覆盖范围未固化为仓库脚本 | 工程清理/持续集成阶段 | 可复现的 HTTP 跨 TCP Cookie 及旧路由回归脚本，明确通过/失败输出与退出码，不要求用户为已通过代码重复人工验收 | 待做 |
| P01 | `include/`、`src/`、`tests/` 三层平铺本身标准，但领域模块增多后不利于检索 | A01 后渐进处理 | 各层按 http/router/middleware/session 分类，更新 include/CMake 后全量编译测试，无逻辑回归；不一次性大移动 | 待做 |
| T02 | `test_http_context.cpp` 的 main 已调用 `testBodyFraming()`，七组 Body/framing 边界检查进入执行路径 | 已完成 | 代码核验＋用户提供七项 CTest 全通过输出；函数本身含 assert | 已完成（`8dbc412`） |
| H04 | `HttpContext` 增加 finished_ 终态，`HttpServer::onMessage` 在再次解析前检查，解析错误和正常处理时均置终态，当前短连接不再重复分发旧请求；专门的自动化重入用例仍归 T01 | 当前短连接守卫已完成，完整长连接另归 H01 | 代码核验＋用户按提交约定完成本地测试并 push；后续 T01 增加重复读回调网络回归 | 已实现并验收（`83e7ef0`）；专项自动回归待补 |
| H05 | 请求字段名按 token 规则校验，拒绝字段名/冒号间空白和非法控制字符；HTTP/1.1 缺失、空值或重复 Host 拒绝；行/头/体大小受限 | 不可信网络接入前 | 畸形字段、缺失/重复 Host、超限请求返回对应 4xx 并关闭 | 当前范围已实现并由用户报告验收（e5bc2a1） |
| H06 | 请求头名称大小写归一；当前白名单中的 Accept、Accept-Encoding、Accept-Language、Cache-Control、Connection 可合并，其他重复字段（含 Host、Content-Length）拒绝 | HTTP 兼容性按支持字段逐步扩展 | 对白名单合并顺序和危险 framing 重复字段有正/负例测试 | 当前白名单策略已实现并由用户报告验收（e5bc2a1）；其他字段语义按需扩展 |
| H07 | 响应头字段名和值校验；Content-Length、Connection、Transfer-Encoding 由框架保留，普通 addHeader 拒绝冲突；多个 Set-Cookie 单独保存与输出 | 响应正确性 | 响应头 CR/LF/NUL 注入负例、多 Cookie、唯一 Content-Length/Connection 序列化测试 | 已实现并由用户报告验收（e5bc2a1） |
| R02 | `include/RouterHandler.h` 自包含自身且声明了并未定义、并非 Handler 职责的 registerHandler/registerDynamicHandler；动态路径仅按字面检测冲突，/users/:id 与 /users/:name 可以共同注册但后一条被遮蔽 | **P1 代码清理，规则按需求** | 删除自包含/幽灵声明；对等价动态模式拒绝注册或清晰定义优先级；增加测试 | 待修 |
| R03 | Router 匹配动态路径时复制完整 HttpRequest 才填入参数，Middleware.after() 接收到外层原请求，读不到路径参数；存在上下文割裂与额外拷贝 | **P2 中间件上下文扩展时** | 明确是否让路由匹配在 Middleware 前发生、是否改为请求可变上下文；同一请求在 Handler/after 看到一致的路径参数，避免不必要 Body 复制 | 待做 |
| S03 | SessionManager 创建会话后先保存共享指针，业务随后 setValue；findSession 中 tryRefresh 后未再 save：对当前 MemorySessionStorage 的同对象存储是正确的，但不满足持久化/快照型 Storage 的写回契约 | **P2 Redis/文件/数据库存储接入前** | 明确 save 语义、写回时机和失败边界；替换为快照存储仍可通过 create/restore/refresh/logout 合同测试 | 待做 |
| S04 | SessionManager.findSession 的 load→tryRefresh→Set-Cookie 与 destroySession 删除映射不构成原子事务；并发登出可能在旧会话已被查询的情况下仍发送 Set-Cookie，但 Storage 删除后旧 ID 通常无法再次 load | **P2 真实鉴权/强制撤销前** | 定义“已开始请求”与“登出后新请求”的撤销语义并测试；不能简单宣称 Cookie 重发就是成功复活会话 | 待做 |
| N01 | HttpServer 未暴露 Muduo TcpServer 线程数设置，现有示例以默认线程配置运行；固定 SessionManager* 捕获依赖单次配置约束 | **P2 多 IO 线程/性能阶段** | 明确 Reactor 线程数量、对象共享与容器锁的持有顺序；有并发测试和可选 TSan；避免基于单线程通过断言推断线程安全 | 待做 |
| A05 | `HttpServer::setHttpCallback()` 直接替换默认 `handleRequest`，于是 Router 注册的路由在该自定义 callback 运行时不再被使用；同时运行期重新配置缺少同步/冻结规则 | P1 启动接口收口 | 明确“自定义回调独占模式”和“路由模式”不可混用，或把自定义 callback 改成有明确定义的 fallback/hook；配置在 start 前冻结，并有回归测试 | 待定设计 |
| N02 | 完整请求从 I/O 回调移交给两个业务 worker；Middleware/Router/Handler 在 worker 执行，响应通过 queueInLoop() 返回连接所属 EventLoop。连接和请求由任务捕获对象维持所需生命周期 | 阻塞 DB/LLM 进入业务路径前已完成基础隔离；有界准入/停机收口归当前模块 1 的 3/3 | 慢请求期间同 EventLoop 仍能处理其他连接；验证 worker 执行、断连、回包线程边界 | 基础 N02 已实现、用户报告测试通过并 push，远端提交 a2f55b8 已核实；饱和与停机专项仍待 3/3 |
| N03 | Router 存共享 Handler、MiddlewareChain 存共享 Middleware；如果多 IO 线程并发调用，共享可变成员有竞态；路由/中间件注册运行中修改也无同步 | **多 IO 线程启用前必须解决** | 冻结 start 后注册，区分无状态/有状态中间件，必要成员加锁或请求局部状态；至少有两并发连接回归与可选 TSan | 待做 |
| N04 | `HttpResponse` 只支持把完整 body_ 作为一次响应序列化，无流式头/片段写入及结束接口；不能仅通过设 text/event-stream 获得 SSE | **CppAIService 流式输出前必须设计** | 定义普通/流式响应生命周期，逐段发送并正确终止；处理连接提前断开、背压、回调线程与分块/流结束语义；独立 SSE 网络测试 | 未实现 |
| H08 | setStatusCode() 清空自定义描述；序列化时按状态码选择默认 Reason Phrase，显式 setStatusMessage() 可覆盖 | 响应层正确性 | 只设置 401/404/500 时默认描述正确；自定义描述拒绝非法控制字符 | 已实现并由用户报告验收（e5bc2a1） |
| H09 | 请求/响应字段共用 HttpField 规则校验字段名 token 和字段值控制字符；响应字段名归一，CR/LF/NUL 与非法控制字符拒绝，保留字段禁止业务覆盖 | 动态用户数据进入响应头前必须修 | 字段名和值注入负例、大小写一致性、多 Cookie 和保留字段冲突测试 | 已实现并由用户报告验收（e5bc2a1） |
| H10 | finished_ 防止重复解析/响应；连接建立时启动 10 秒绝对接收期限，未完整接收则 408；关闭响应后调用 shutdown 并安排 2 秒后强制关闭。最大连接数/FD 上限尚未实现 | 不可信网络接入前 | 慢速/空闲连接在截止时间拒绝；验证响应关闭宽限期；另行限制连接数和 FD 使用 | 部分完成（终态 83e7ef0；接收时限与关闭宽限期 e5bc2a1；连接数/FD 上限待做） |
| F01 | 目前只做 Router 路径匹配，尚未把 URL 映射到本机文件；一旦给 AI 智能学习助手提供 HTML/CSS/JS 等静态资源，原样路径和百分号编码的 .. 若直接拼接访问磁盘会有目录穿越风险 | **静态文件服务/AI 前端资源上线前** | 定义百分号解码、路径规范化与根目录约束，在文件系统实际打开位置做防越界检查；`../`、`%2e%2e`、混合编码等不能读到根目录外文件 | 未来功能安全前提 |
| S05 | `getSessionIdFromCookie()` 收到重复 sessionId 返回空：findSession 失败关闭歧义，但 destroySession 也因此无法定位应删除的服务器记录；不同 Path/Domain 的同名 Cookie 不易由服务端区分 | **真实身份认证/登出语义前** | 对歧义 Cookie 维持 fail-closed，不盲选第一个；定义客户端清理/用户主动注销与服务端撤销策略，测试重复同名 Cookie 不绕过鉴权且登出行为明确 | 待定设计 |
| S06 | `Session` 保存 `steady_clock::time_point`：单进程内存 TTL 合理，但不是可跨进程/重启序列化的绝对过期时间 | **Redis/持久化 Session 前** | 持久化层以 TTL/Unix 时间等可跨进程表示存储、读取后恢复合法有效期，重启/多机有合同测试；不直接序列化 steady_clock 的 time_point | 未来适配 |
| S07 | `Session` 的单 key get/set/remove 各自加锁，但“读-改-写”或多字段修改并非原子事务；未提供一次性消费字段和 clear | **涉及并发会话状态/一次性 nonce 前** | 基于实际业务设计 compare-and-update/take/事务式访问接口，防并发丢失更新/重复消费；clear 是否必要由登录切换策略决定 | 按需求补充 |
| B01 | CMake 的 MUDUO_ROOT 固定指向 `$ENV{HOME}/projects_ai/muduo`，未配置警告或可移植查找；未指定构建类型时单配置生成器可能采用无特定 Debug/Release 标志 | 工程整理/CI 前 | Muduo 路径可覆盖或发现、错误信息明确；指定测试 Debug/关闭 NDEBUG，逐目标加入 -Wall/-Wextra 并清理现有警告；对 CMake 单配置/多配置区别有说明 | 待做 |

### 技术债使用边界

此表区分**当前已经发生的问题**与**未来功能接入前必须满足的门槛**：尚无静态文件映射时不能声称现在已经存在目录穿越；当前单进程的 `steady_clock` 和 `shared_ptr` 用法不等于错误；未写 SSE 也不是现有普通响应的缺陷。特别是 N02：**同步数据库/LLM 查询不得直接阻塞 IO 回调**，N03 在启用多个 IO 线程前落实，N04 在流式 AI 响应前落实。已完成的小修不得因旧审查文字而重新安排。

### 已验证修复或过时的历史问题（不得重复要求用户返工）

- HTTP 请求 Header 名已在 `HttpRequest::addHeader/getHeader/hasHeader` 中转小写，大小写查询一致；同名重复字段当前拒绝。
- `HttpContext` 已有基本 Content-Length 完整数字解析，明确拒绝未实现的 Transfer-Encoding，且覆盖部分分包/非法长度测试；这不意味着完整 HTTP framing 已解决。
- `HttpResponse::appendToBuffer()` 已自动计算发送体的 Content-Length。
- Router 动态请求参数采用 `matchedRequest` 副本交给 Handler，`test_router.cpp` 覆盖了 `id=100`。
- 早期提及 `HttpRequest::swap()` 未交换 Body/Content-Length；现在的 `HttpRequest` 已无这个函数，旧问题不属于当前源码的待修项。
- `StatusLogger` 只作为本地演示，旧的故意抛异常 `/boom` 已清除。

### 每次工程收口的审核规则

1. 每次说“模块完成”都要检查此表是否有当前模块相关未完成项；完成一个项则记录对应 commit/测试结果，未完成则注明明确时机。
2. 用户已说明习惯为“通过测试才提交”，默认接受其提交所代表的本地验收；不用机械质疑。但不要捏造具体未展示的测试输出或声称助教亲自运行。
3. 进入下一模块不等于现有 HTTP 功能全部生产就绪。路线图状态应明确“最小功能完成”和“协议增强/安全工作待做”。


### 2026-11-18 外部审查：证据与误判边界

外部审查发现的 CMake 测试缺口、终态重入、Cookie/Host/响应头等问题已分别归入第 8 节编号台账；已完成项有对应 commit，不得重新排为待办。审查引用的本地测试二进制时间戳并非助教实际核验结果。

避免误判：`SessionStorage` 的 `shared_ptr` 是合法共享所有权，惰性过期是占用风险而非裸指针泄漏；并发登出后 Cookie 被重发不等于服务端已删除的 Session 被复活；重复 Header 应按字段语义区别处理；旧 `kGotAll` 重复分发依赖后续事件触发，不是两个请求合包就必然立即发生。以上边界已纳入对应台账的验收要求。

## 独立工程的执行链 · 2026-11-26

本轮在独立交付副本实现功能、跑工程测试。既有课程记录和理解反馈保持原样。

- main 创建配置、EventLoop、TCP 服务和业务线程池。解析完成的请求移出 Context，在业务线程执行业务，通过 queueInLoop 回包。
- 读取上下文后释放数据库 Lease，模型结束再开启写事务。对话行锁与最后消息序号共同防止并发串话。SSE 仅在持久化完成后发 done。
- Auth Session、聊天对话 ID 和 TCP Context 各有自己的生命周期。Redis GETEX 原子续期，Lua 原子计数。RabbitMQ 的发布确认与消费确认分别覆盖不同的失败窗口。
- 验收范围和真实供应商待测项见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。

### 交付复核与学习接续

- 工程目标按我们约定的能力和原技术债验收。Carl 资料用于核对覆盖。实际改动都留在独立副本。
- 接课可以从 N02 的停机复盘继续。先解释 Ubuntu 26.04 里的依赖线程为什么让 signalfd 丢信号，再看 eventfd/Channel 的唤醒、worker 排空和回包顺序。用户的机制理解沿用历史证据。
- 逐项收口结果见 [PROJECT_STATUS.md](PROJECT_STATUS.md#按原学习约定核对的技术债)。仍有多 I/O、HEAD 与 chunked 请求体边界，需要时继续按工程验收推进。

## 独立工程收尾 · 2026-11-27

本轮在独立副本完成 H02、N01/N03 和 DeepSeek 接入。以下是可接着学的源码链路。本轮没有课后理解反馈，个人学习断点仍从原仓库自己的交接继续。

### H02 · 从同一条 TCP 连接上的三条消息推导

以 `POST /echo`（chunked）→ `HEAD /work/shape` → `GET /work/final` 为例，见 `tests/integration/test_http_persistence.py::verify_framing`。

1. `HttpServer::onMessage` 获得 Muduo 输入 Buffer，`HttpContext::parseRequest` 解析请求行和头部。`finishHeaders` 决定如何判定正文结束。HTTP/1.1 使用 chunked 时，Length 与 Transfer-Encoding 同时出现会使报文定界含糊，因此返回 400。
2. `readChunkSize` 把十六进制转为长度。若本次只收到部分正文，先取可用字节并扣减 `chunkRemaining_`，状态留到下一次读事件。块末必须消费两字节 CRLF。读到零块后消费 trailer 和结尾空行，将已经解码的正文交给 Request。下一条请求仍留在 Muduo Buffer。
3. `Router` 对 HEAD 先查对应路由，再找 GET。业务代码生成与 GET 对应的表示，`HttpResponse::appendToBuffer` 计算 Content-Length，随后只写头部。这样客户端能知道资源长度，下一段字节也正好是流水 GET 的响应起点。
4. 前一条响应交给 TCP 发送后，才重新启动这条连接的 HTTP Context 并继续解析 Buffer。这让流水报文即使同一次 `read` 到达，响应也按原次序写。

### N01/N03 · 线程归属与退出顺序

1. `main` 创建主 EventLoop、HttpServer 和 ShutdownSignals，路由与回调在 `start` 前注册。Muduo 的 Acceptor 遇到连接事件才调用 `HttpTcpListener::accept`。
2. `accept` 选择一条 I/O EventLoop，把 `connectEstablished` 放入它的队列。该 I/O 线程管理 socket、Channel、Context 和 Buffer，避免用一把锁保护所有连接的读写。
3. `onMessage` 移交已经解析好的请求值给业务线程。它经过 Middleware、Router 和应用 Handler。回包通过 `queueForConnection` 送回原 I/O 线程，`TcpConnection::send` 在那里接触写缓冲。B 连接可在另一条 I/O 线程独立推进。
4. SIGTERM 经 eventfd 到主循环，先禁止新业务，等 worker 完成，再停监听并检查尚未执行的回包以及连接的写缓冲。排空或到达两秒预算后，连接在各自循环里完成 `connectDestroyed`。连接表清空后主循环退出，监听器 join I/O 线程。

### DeepSeek · 发送、流回包、对话持久化

`Settings::fromEnvironment` 注册模型配置。`registerChatRoutes` 将对话路由绑定到业务处理函数。浏览器请求流式回复时，`loadContext` 校验归属、读历史并释放 MySQL Lease。`ModelClient::chat` 加系统 Prompt，libcurl 把请求交给 DeepSeek。SSE 解析器只把 `delta.content` 交给前端。完整回复到达后，`saveTurn` 新借连接，在事务里锁对话并校验上一条消息序号，提交后才发送 `done`。可从这条链检查慢 API 时数据库连接何时释放、浏览器中断时如何处理，以及旧会话的模型键何时写回。

工程证据见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。独立副本当前可作为学习对照，Git 仍无提交、无远程。下一个实操点是自己用同一个 socket 复现 H02 的用例，然后在 `accept` 和 `onMessage` 比较连接线程 ID。

## 严格对齐审查 · 2026-11-27

用 PDF 原件、GitHub 两套完整固定源码及独立副本逐项对照。工程证据、未完成项和历史技术债见 [工程状态](PROJECT_STATUS.md)。关注三个架构边界：Carl 的应用职责拆分与当前 main、Caddy 终止 TLS 与 Carl 的进程内 TLS、同源 Cookie 校验与 CORS 预检。临时真服务联调验证 Redis 跨进程共享和 HTTPS SSE。原学习断点以原库为准。本轮没有新教学或理解反馈。

## 工程收尾与复现入口 · 2026-11-27

- 从 `src/main.cpp → src/app/Application.cpp` 读启动。先看装配顺序和回调引用，再看 `ApiPolicy` 的预检短路，最后进入继承的 HTTP、Router、Session 和业务线程实现。
- 用两个应用进程看 Redis 持有的会话与限流计数。`study_redis` 手动缩短隔离 key 的 TTL，再用请求触发 GETEX，直接观察续期结果。
- 用 `ToolRegistry` 看注册、查找、参数校验与结果如何进入第二轮提示。用 `study_sse` 的单线程归属和取消路径复查客户端断线时为什么不能继续等模型。请求 ID 可从浏览器响应头追到出站日志。
- 用 `ChatOutbox` 看消费发生冲突、保留未确认状态、重投和提交后 ACK。用 Compose 观察为什么把数据卷和应用镜像分开，如何验证回滚。
- 本轮未补讲课程，原仓库学习断点与理解记录继续沿用。验收命令与未完成的真实环境项目见 [README](README.md) 和 [PROJECT_STATUS](PROJECT_STATUS.md)。

### DeepSeek 实接验收 · 2026-11-27

通过本地 Caddy HTTPS 使用官方 DeepSeek 接口和 deepseek-flash 发送一条 C++ 问题。浏览器收到 SSE 多段回复和完成信号，刷新后从历史打开原对话并确认文本一致，MySQL 中用户与助手消息各一条。本轮仅做运行验收，原教学断点延续。

### 图片分类交互复验 · 2026-11-27

浏览器选图后用对象 URL 显示预览，FileReader 读取内容，POST /api/classify 仍交给现有 C++ 媒体路由与 MobileNetV2。分类与聊天独立。替换或清除图片时，用 AbortController 结束浏览器等待，旧请求的结果不再写回当前卡片。比对参考工程的上传、显示结果和失败反馈，保留独立副本的实际置信度与图片限额。Caddy 和应用共享网络命名空间，更新应用时一起停，再先启应用后启 Caddy。浏览器验收日志见 [工程状态](PROJECT_STATUS.md#图片分类界面复验)。

### 最终目标对齐复验 · 2026-11-27

从 `main → Application → HttpServer::onSocketMessage` 跟一条原生 HTTPS 请求，区分 SSL_CTX 与每连接 SSL、密文 BIO 与明文缓冲，再跟到业务 worker 和回原线程加密的路径。用 `study_native_https` 分步验证可信证书、长连接、chunked、SSE 和 Secure Cookie。另从 `ModelFactory` 的注册、策略构造进入模型调用，核对工具和 RAG 的运行语义。跟踪 Redis 按命令借还、淘汰失效连接的路径。压测口径、外部凭据阻塞和简历边界见 [最新对齐证据](PROJECT_STATUS.md#最终目标对齐复验--2026-11-27)。本轮为工程验收，原学习断点延续。

### 聊天回复恢复 · 2026-11-27

`replyToConversation` 从历史取当前序号，经模型策略调用 `ModelClient.cpp::request`。libcurl 的写回调统计收到的 SSE 原始字节，`EventParser` 只提取 `delta.content`。因此长回复要分别限制传输、单事件和正文大小。后端先在 `saveTurn` 校验序号并提交，再发 `done`。浏览器 `generateReply` 收到它就能展示答案；丢失流响应先用历史判断是否已经提交，再决定是否用普通请求恢复。已有未回答问题留在历史；发送新问题时采用用户最新提问组织模型上下文。本轮为故障修复，原教学断点延续。

### 百炼云端联调 · 2026-11-27

从 C++ 聊天路由验证了百炼普通模型、天气决策、Open-Meteo 地理编码和天气查询，以及第二次百炼回答后写入 MySQL。本轮仅做工程验收，继续沿用原教学断点。见 [实测记录](PROJECT_STATUS.md#百炼普通模型与天气工具实测--2026-11-27)。
