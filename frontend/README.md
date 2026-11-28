# 研习室 · StudyRoom Frontend

面向 C++17 Linux HTTP Server + AI Backend（`http-from-scratch-complete`）打造的独立产品级前端工程。

- **定位**：独立位于 `frontend/` 目录，不侵入 C++ 后端源码与 `web/` 原有页面；既可在无后端环境下通过内置 **Mock 引擎** 完整预览与测试，也可通过 Vite 代理联调或构建单包产物交由 C++ `WebRoutes.cpp` 托管。
- **技术栈**：React 19 · TypeScript 5.9 · Vite 6 · Tailwind CSS v4 · Lucide Icons · `react-markdown` + `remark-gfm` + `rehype-highlight`（按需注册 17 种常用语言）· Vitest。

---

## 1. 环境要求与安装

推荐 Node.js `>= 20`（当前 WSL 环境实测 Node `v22.22.1` + `corepack pnpm@9.15.4`）：

```bash
cd ~/projects_ai/http-from-scratch-complete/frontend

# 使用项目锁定的 pnpm 9（WSL 若未单独安装 Linux npm，直接用 corepack 即可）
corepack pnpm install
```

> 若系统已安装 Linux 原生 `npm`，也可用 `npm install` 替代。

---

## 2. 开发启动与模式切换

```bash
# 默认启动开发服务器：http://127.0.0.1:5173
corepack pnpm dev
```

### 数据源模式（Real / Mock）

可通过 `.env.local`（参考 `.env.example`）或页面右上角 **设置 / 顶部模式开关** 动态切换：

| `VITE_API_MODE` | 行为说明 |
| --- | --- |
| `auto`（默认） | 启动时自动探测 `/healthz`；检测到运行中的 C++ 后端即直连真实接口，否则自动切换至 **Mock 演示模式**（演示账号 `demo_learner` / `demo1234`）。 |
| `real` | 强制直连 C++ 后端 `/api`（通过开发代理或同源部署）。 |
| `mock` | 强制使用本地 Mock 引擎（含预置 C++/Muduo/Outbox/Redis 对话、流式打字机效果、本地 `localStorage` 持久化与异常故障模拟器）。 |

---

## 3. 前后端联调（Vite Proxy）

在 `frontend/` 下创建 `.env.local`（已被 `.gitignore` 忽略，切勿提交敏感信息）：

```env
VITE_API_MODE=real
# 指向本机运行的 C++ tcp_server（HTTP 或 Caddy/原生 TLS HTTPS 均可）
VITE_BACKEND_ORIGIN=http://127.0.0.1:8080
VITE_PROXY_SECURE=false
```

`vite.config.ts` 已自动配置 `/api`、`/healthz`、`/readyz` 反向代理并透传匹配后端校验的 `Origin` 请求头，同时保持 SSE 流式响应透传。

---

## 4. 构建与交付给 C++ HTTP Server 托管

```bash
# 类型检查
corepack pnpm typecheck

# 单元测试（SSE 解析、UTF-8/表单校验、错误映射、Mock 契约）
corepack pnpm test

# 生产构建（输出到 frontend/dist/）
corepack pnpm build
```

### 与 C++ `WebRoutes.cpp` 零改动对接

后端 `src/app/WebRoutes.cpp` 仅托管白名单静态文件 `/ -> index.html`、`/app.css -> app.css`、`/app.js -> app.js`，并强制返回严格 CSP 头：

```text
Content-Security-Policy: default-src 'self'; img-src 'self' blob:; media-src 'self' https:; object-src 'none'; base-uri 'none'; frame-ancestors 'none'
```

本前端已完成专项工程适配：
1. `vite.config.ts` 将生产产物收口为单一 `dist/index.html`、`dist/app.js`、`dist/app.css`（零额外 chunk 文件）。
2. 全工程零内联 `<script>`、零 JSX `style={...}` 内联样式、零外链字体请求，完全兼容严格 CSP。

后端启动时只需将 `HTTP_WEB_ROOT` 指向本前端构建目录即可直接提供服务（无需修改任何 C++ 代码）：

```bash
HTTP_WEB_ROOT="$HOME/projects_ai/http-from-scratch-complete/frontend/dist" ./build/debug/tcp_server
```

如果使用项目根目录的 Docker Compose（Caddy HTTPS 托管），也可以通过 `frontend/compose.https.yaml` 覆盖挂载 `frontend/dist`（不改动根目录 `compose.yaml`）：

```bash
docker compose -f compose.yaml -f frontend/compose.https.yaml up -d --no-deps --no-build --force-recreate --wait app caddy
```

---

## 5. 文档索引

- [DESIGN_SYSTEM.md](./DESIGN_SYSTEM.md)：色彩令牌、浅/深色模式、字体排版、组件与响应式规范
- [API_CONTRACT.md](./API_CONTRACT.md)：C++ 真实接口清单、SSE 帧格式与拟议新增接口
- [FRONTEND_ARCHITECTURE.md](./FRONTEND_ARCHITECTURE.md)：目录结构、分层数据流与 5 条完整教学调用链
- [FRONTEND_STATUS.md](./FRONTEND_STATUS.md)：已完成项、Mock 项、待联调项与已知问题清单
