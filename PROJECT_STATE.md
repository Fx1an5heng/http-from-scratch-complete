# 工程状态

独立完整交付工作树位于 WSL `Ubuntu` 的 `/home/lenovo/projects_ai/http-from-scratch-complete`，原学习仓库 `/home/lenovo/projects_ai/http-from-scratch` 保持独立未改写。

最终生产版本已统一整合为单一 HTTPS 成品栈（镜像 `http-study:final`，入口 `https://localhost:18443/`）：
- **C++17 HTTP/HTTPS 底座**：支持 `GET / HEAD / POST / PATCH / DELETE`、OpenSSL 原生 TLS（自动下发 HSTS / `nosniff` / `Referrer-Policy` 并在收到对端 `close_notify` 时即时中止在途 SSE 流）、可配置 `HTTP_BIND`、MySQL `007_conversation_activity.sql` 活跃时间复合游标分页、会话重命名/级联删除/事务锁定原地重新生成（兼容 Outbox 与 RabbitMQ）、百炼非思考快速首字流式输出与闲置超时保护、天气工具保留单位、百度长文本 TTS `*.bcebos.com` HTTPS 升级。
- **产品级 React 前端**：`frontend/`（React 19 + TypeScript + Vite 6 + Tailwind CSS v4）单包产物已由 `CMakeLists.txt` 与 `Dockerfile` 直接打入镜像，生产构建隐藏开发 Mock 面板并全量直连 10/10 真实 C++ 接口，彻底修复「点击停止触发原地提交导致无限重连」与切换会话竞态等 7 项缺陷。
- **公网 HTTPS 与防刷保护**：已接入 Cloudflare Tunnel 公网 HTTPS（见 [scripts/start_public_tunnel.sh](scripts/start_public_tunnel.sh)）、`REGISTER_INVITE_CODE` 常量时间邀请码校验（`GET /api/auth-config` + `POST /api/register` 拦截 403）、Redis 24 小时按账号 AI/TTS 配额上限（`REDIS_DAILY_CHAT_LIMIT` / `REDIS_DAILY_TTS_LIMIT`）及天气工具 `wttr.in` 自动备用源；前端支持 10 MB 图片本地无感缩放压缩、极速本地/云端百度双引擎语音与自动朗读、登录/注册双表单拆分、普通态隐藏内部 Request ID 与调试细节并将 Mock 演示收拢至设置页可随时展开。
- **实测验收**：本地 Debug 构建零告警，CTest 20/20 执行项全部通过（含邀请码 403/201 集成回归），Vitest 15/15 全部通过；公网 Cloudflare HTTPS 实测通过邀请码防刷、北京实时天气工具（`wttr.in` 回退返回真实温度与风速）、百炼/DeepSeek 流式、托管 RAG（`银杏-4726`）、ONNX 图像分类与百度 TTS。详见 [最终成品验收](PROJECT_STATUS.md#最终成品收口与全链路云端验收--2026-11-27)。
