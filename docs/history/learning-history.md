# 历史学习记录

保留 2026-10-16 至 2026-11-18 的逐轮记录，供回查当时的设计、实验和用户反馈。今天从 [课程接续](../../CHAT_HANDOFF.md) 和 [学习档案](../../LEARNING_LOG.md) 开始。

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

### 2026-11-17：Stage 6-B HTTP 集成已推送，代码组织与契约审查（不等于新增功能测试已通过）

**远程核实：** `main` 分支提交 `3db523c`（`feat(http): integrate session manager with HTTP routes`）存在。已核对 `include/HttpServer.h` 中的 `unique_ptr<SessionManager>`、set/get 接口；`src/main.cpp` 的模拟登录/资料/登出路由与本机回环监听；`CMakeLists.txt` 主目标已加入 Session/Storage/Manager 三份实现文件。此前档案写着“尚未 HTTP 集成”，现以实际远程源码纠正。用户尚未提供可独立区分的真实 curl 网络验收记录（无 Cookie 401、带 Cookie 200、登出后旧 ID 401 及旧路由回归），不得据代码存在推断网络测试通过。

**审查结论：** 主体设计（Server 持有 Manager、Manager 持有 Storage、Storage 以 shared_ptr 持有 Session、Handler 通过非拥有指针短期借用）成立；尚非生产级 HTTP/身份认证实现。项目结构 `include/`、`src/`、`tests/` 是正常的基础分层，但当前文件已经适合在各层内按 `http/`、`routing/`、`middleware/`、`session/` 分类；示例启动和业务处理应该进一步分离。

**代码具体问题（按优先级）：**
1. **应当修复：** `src/main.cpp` 定义了 `loginOk/profileOk/logoutOk`，但未检查三个路由注册结果，可能在注册失败时仍启动服务器。与已有 `ok1/ok2` 检查不一致。
2. **应当明确或约束：** 路由 Lambda 按值捕获非拥有 `SessionManager*`，`HttpServer::setSessionManager()` 目前允许再次赋值导致旧 Manager 被销毁、已有路由指针悬空。V1 启动前配置一次且运行时禁止替换；后续可通过 API 设计落实约束。
3. **应该整理：** `main.cpp` 同时定义 `StatusLogger`、`UserDetailHandler`、基本用户路由与 Demo Session 三个 Handler，混合配置/启动/业务；建议单独 `app/DemoRoutes.cpp` + `app/DemoRoutes.h`，main 仅装配对象、注册路由与运行 EventLoop。示例接口有固定 user_id=100，不能视为真实登录验证。
4. **可渐进优化：** `CMakeLists.txt` 当前分别为测试目标重复枚举源码，随着模块增多可抽出可复用的 HTTP 核心库目标；避免一次性大改所有文件。
5. **能力边界和未来单独议题：** HTTP 解析缺少完整 Keep-Alive/Pipelining 与请求大小上限；`HttpResponse` 的单值 map 不支持同名多条 Set-Cookie；Session 查询续期可先于业务认证，当前匿名/认证会话的策略待明确；并发下 Session 撤销、Storage 全量过期清理与随机 ID 原子防碰撞不是 V1 已保证能力。

**重构原则：** 先保留当前代码可工作的基线，不因目录外观一次性全迁移。先拆业务演示与服务器启动职责、补注册结果检查和真实 HTTP 回归，再视规模按领域移动头文件和实现，逐步重构 CMake；每步编译测试后再提交。Carl 对照保留按功能模块组织的方向，而非机械照抄文件路径。

**Git 与状态：** `3db523c` 已推送，以上为源码审查和教学记录，没有擅自修改用户 C++ 文件、没有声称补跑了网络测试。当前学习档案由助手独立 docs commit 维护，用户本地需要安全拉取。

### 已发现的原源码疑点

`GomokuServer.cpp` 中存在：

`httpServer_(port, name, option)`

但 HttpServer 构造函数第三个参数是 `bool useSSL`，第四个参数才是 `TcpServer::Option`。

普通枚举到 bool 的隐式转换可能掩盖参数传递错误。

未来对照源码时检查，当前不提前修改其他模块。

### 原项目环境（历史记录，待重新核实）

此前曾成功编译 Muduo 的 base/net 库、配置 MySQL，并通过浏览器或 curl 访问原五子棋服务器。

这些成果属于原来的 `Kama-HTTPServer` 环境，**不能算作本项目的开发成果**。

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
