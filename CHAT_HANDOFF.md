# 当前接续点

在 `/home/lenovo/projects_ai/http-from-scratch-complete`（WSL Ubuntu）继续。原生 OpenSSL、ONNX Runtime、注册式多模型工厂、Redis 连接池与业务压测已完成，读 [最新对齐证据](PROJECT_STATUS.md#最终目标对齐复验--2026-11-27) 和 [架构](ARCHITECTURE.md)。本地 Caddy 稳定入口为 18443，原生 HTTPS Mock 为 18543。

聊天断流与输入锁定已修并上线 18443。可从 `web/app.js::generateReply` 跟到 `src/app/ChatRoutes.cpp::replyToConversation` 和 `src/ai/ModelClient.cpp::request`。验收见 [聊天回复恢复](PROJECT_STATUS.md#聊天回复恢复--2026-11-27)。

百炼普通模型和百炼天气工具已走真实云端及 MySQL 历史读回，见 [实测记录](PROJECT_STATUS.md#百炼普通模型与天气工具实测--2026-11-27)。RAG 因试用到期会自动后付费留在草稿。百度长文本 TTS 播放、公网证书与真实 GitHub Actions 待验收。原学习断点继续沿用。原仓库和简历文件保持原件。
