# 前端交付状态清单（FRONTEND_STATUS.md）

记录日期：2026-11-27  
工程路径：`/home/lenovo/projects_ai/http-from-scratch-complete/frontend`  
部署状态：**已打入 `http-study:final` 镜像并通过 `https://localhost:18443/` 实时运行**

---

## 1. 全量真实对接完成清单（10/10 后端能力）

### 1.1 登录与注册（`AuthScreen.tsx` + `useAuth.ts`）
- [x] 分栏式桌面端与单栏移动端登录 / 注册界面，支持浅色 / 深色 / 跟随系统主题切换
- [x] 前端实时表单校验（精确对齐 C++ `AccountRoutes.cpp`：`[a-z0-9_]{3,32}` 与 `8..128` 字节密码 + 二次确认）
- [x] 密码显示/隐藏切换、提交加载态、服务端错误中文映射
- [x] 首次访问自动调用 `GET /api/me` 恢复登录态；401 登录过期自动清理媒体并带提示返回登录页
- [x] 生产构建（`!DEV` 且未设 `VITE_ENABLE_MOCK=true`）自动隐藏本地开发 Mock 面板，默认直连真实 C++ 后端

### 1.2 AI 对话主界面（`Sidebar.tsx` + `TopBar.tsx` + `MessageList.tsx` + `Composer.tsx` + `useChat.ts`）
- [x] 左侧历史会话栏（桌面可收起、移动端抽屉式侧栏）、已加载会话关键词筛选、按最近活跃时间倒序复合游标分页「加载更多」
- [x] **真实会话重命名**（`PATCH /api/conversations/:id`，同步更新侧栏与顶栏并持久落库）
- [x] **真实会话删除**（`DELETE /api/conversations/:id`，二次确认后级联删除 MySQL 消息与 Outbox）
- [x] **真实原地重新生成**（`POST /api/conversations/:id/regenerate`，SSE 流式原地替换末条助手回复，不产生重复消息）
- [x] 欢迎页与 4 张 C++/Linux/MySQL/Outbox 精选提问卡 + 动态真实能力标签栏
- [x] 完整 Markdown 渲染（GFM 表格、引用块、列表、安全外链）与 17 种常用语言代码高亮（支持自动换行切换与一键复制）
- [x] 多行自适应输入框（CSP 安全 `rows` 策略）、UTF-8 字节计数预警（4096B 上限）、可配置发送快捷键
- [x] SSE 实时流式接收与增量渲染（`ready` / `delta` / `done` / `error`），支持**中途即时「停止生成」**（含创建会话阶段取消；彻底修复停止按钮复用为提交按钮导致无限重连的缺陷，且停流后仍可直接输入新问题或点击「继续获取回复」）
- [x] 断流恢复与健壮性：非主动中止断流后自动查询历史对账，已落库直接呈现，未落库且可恢复时自动回退 `/reply` 一次；切换会话带竞态序守卫；修改设置默认模型不重刷当前工作区
- [x] 完整异常状态处理：透传 SSE 结构化 HTTP `status`，精准处理 401 登录过期、408/504 超时、409 并发冲突一键刷新、429 限流实时倒计时、502/503 服务过载重试与离线提示，失败保留未发出草稿

### 1.3 多模态与模型扩展（`ModelSelector.tsx` + `ImageClassifyBar.tsx` + `useTts.ts`）
- [x] 顶部模型策略下拉选择器（阿里百炼 / DeepSeek / 知识库 RAG / 工具模式）
- [x] MobileNetV2 ONNX 图像分类独立上传卡（与聊天并行不阻塞、支持 JPG / PNG / WebP 最大 **10 MB**、浏览器 `<canvas>` 自动无感缩放压缩至 ≤1024px 上传、`blob:` 预览、置信度条、低置信度提醒、取消/重试、「围绕此图提问」）
- [x] 双引擎语音朗读与「回答完自动朗读」：默认极速本地朗读（Web Speech API 去除 Markdown 符号零延迟秒读），支持切换云端百度长文本 TTS（HTTPS MP3 播放器）与顶栏一键开关
- [x] 界面去工程味 + 保留 Mock 演示模式：正常模式隐藏消息 `ID`、报错 `X-Request-ID`、技术协议页脚与冗余标签；登录/注册独立表单且提示语各归其位；设置页底部折叠保留「开发者诊断与 Mock 演示模式」随时切换与故障演练
- [x] 邀请码注册防护：自动探测 `GET /api/auth-config`，服务端启用 `REGISTER_INVITE_CODE` 时注册页自动展示邀请码输入并提示中文错误

### 1.4 用户偏好与设置（`SettingsModal.tsx` + `usePreferences.ts`）
- [x] 账号信息、退出登录、外观主题、阅读字号、发送快捷键、代码块换行、新建对话默认模型
- [x] `/healthz` 在线延迟探测与 10/10 后端接口实时状态透明表
- [x] 本地开发模式（`pnpm dev`）继续保留 Mock 演示引擎与 8 类异常状态模拟器用于离线联调

---

## 2. 最终验证记录

- **TypeScript 严格类型检查**：`tsc -b --noEmit` — **0 错误**
- **Vitest 单元测试**：5 个测试文件、**15/15 全部通过**（含 `composer.test.tsx` 停止按钮不触发二次提交回归与 SSE 结构化状态码单测）
- **生产单包构建**：`vite build` — **通过**（`dist/index.html` 0.44 kB、`dist/app.css` 43.47 kB、`dist/app.js` 772.48 kB，无内联脚本与样式，100% 兼容严格 CSP），已由 `CMakeLists.txt` 与 `Dockerfile` 直接打入 `http-study:final` 镜像
- **真机生产联调浏览器验收**（`http://127.0.0.1:4173` 直连 `https://localhost:18443` 实库实云）：
  - 生产登录页零 Mock 残留、注册/登录、真实百炼 SSE 流式点击「停止」静待 >3s 不重启且输入框可编辑、续问流式、真实 `PATCH` 重命名、真实 `POST /regenerate` 原地替换、设置页 10/10 `已启用` + `/healthz` 绿灯（11ms）、深色模式、F5 刷新持久化恢复、真实 `DELETE` 删除清理及 `390×844` 移动端零横向溢出全部通过
  - **Console 错误：0，页面异常：0，非预期网络错误：0**
