# CppAIService 第二版参考资料

[打开 Markdown 全文](article.md) · [PDF 70 页逐项对齐](pdf-coverage.md) · [源码对照](alignment.md) · [从当前断点继续的课程](roadmap.md#从当前断点继续的课程)

原件是用户上传的 70 页 `article-only-raw.pdf`，题名《10:AI应用服务平台(CppAIService)第二版【升级】》。本目录保存文章转录、配图和工程对齐记录。文章提供设计、样例代码及面试讨论，具体实现以对应版本源码为准。[语雀原文入口](https://www.yuque.com/chengxuyuancarl/imh9xc/hzpib1xpx85xbg3n)

原附件 SHA-256 为 `e7cd9bac52824269ef66ad87389b31555e08c067fc10cd1e017fefdf9b11d89c`。本轮复核全部 70 个页标、34 张配图和跨页检索。第 22 页保留原图和图注。若只复制 Markdown，正文和代码依然可搜，配图需要同目录的 `figures/`。

## 按问题跳转

| 想查什么 | 原 PDF 页码 |
|---|---|
| 一二版差异、AIApps 目录、主要新增功能 | [1–3](article.md#pdf-01) |
| 系统架构图、数据表、RabbitMQ、ONNX | [3–7](article.md#pdf-03) |
| 流程图、路由与 Handler、AIUtil 分工 | [8–11](article.md#pdf-08) |
| 从 `main` 启动、加载历史到请求响应 | [11–14](article.md#pdf-11) |
| RAG、MCP、TTS/ASR 前置概念；演示标题 | [14–19](article.md#pdf-14)，[MCP](article.md#pdf-16)，[语音／演示](article.md#pdf-19) |
| Docker 与外部服务配置（原文历史步骤） | [19–35](article.md#pdf-19)。[百炼](article.md#pdf-20)、[豆包](article.md#pdf-21)、[百度](article.md#pdf-24)、[知识库](article.md#pdf-26)、[镜像与启动](article.md#pdf-31) |
| 单用户多会话、`readDataFromMySQL` | [35–37](article.md#pdf-35) |
| 多模型切换、策略模式、注册式工厂 | [37–42](article.md#pdf-37) |
| TTS Handler、任务创建与轮询 | [42–47](article.md#pdf-42) |
| `AIHelper::chat` 的重构 | [47–50](article.md#pdf-47) |
| 两段式工具调用、`AIConfig`、`AIToolRegistry` | [49–58](article.md#pdf-49)，[配置和注册表](article.md#pdf-51)，[第二次推理](article.md#pdf-58) |
| 简历写法；路由、事务后异步入库、锁、SSE、多租户等面试问答 | [59–70](article.md#pdf-59)，[RabbitMQ](article.md#pdf-63)，[SSE／追踪](article.md#pdf-65)，[多租户](article.md#pdf-66) |

## 打开、搜索与引用

1. 在 Antigravity 的 WSL 学习工作区里，新聊天先读根目录的 `CHAT_HANDOFF.md`，再按当堂目标查本目录。本目录负责参考资料，当前进度和测试看交接文件。
2. 在 Markdown 预览里点表中的页码。手动定位时搜索 `## PDF-35` 这类标题，编号等于原 PDF 阅读器页码。搜函数名可直接搜 `readDataFromMySQL`、`AIHelper::chat`、`AIToolRegistry` 等。相同函数在文章里可能有示例摘录、完整段落或面试复述。
3. 引用时写成“CppAIService 第二版文章，PDF 第 36 页，代码 20 原行 1–36”一类格式。跨页围栏带同一个代码编号，按原行号拼接，围栏外的元数据无需复制到代码里。
4. 移动或备份时，将 `cppaiservice-v2/` 完整复制，保留各 Markdown 文件与 `figures/` 的相对位置。

WSL 学习工作区和 Windows 资料副本都保存这套参考。只连接 GitHub 或新聊天无法读本地目录时，可提供本目录的副本。

