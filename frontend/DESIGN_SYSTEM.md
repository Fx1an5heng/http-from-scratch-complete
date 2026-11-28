# 研习室 · StudyRoom 设计系统规范（DESIGN_SYSTEM.md）

本设计系统面向长时间阅读技术内容、代码和流式文本的 AI 对话平台，吸收了 Claude、Linear、Vercel 等成熟产品的克制视觉原则，避免廉价渐变、大面积发光和过度玻璃拟态。

---

## 1. 设计原则

1. **内容优先，退居幕后**：AI 回复的正文与代码是视觉主角；边框、工具栏和侧边栏保持低饱和、细线（1px）和安静层级。
2. **语义令牌驱动**：所有颜色通过 CSS Custom Properties 定义，浅色与深色模式通过 `<html data-theme="light|dark">` 无缝切换，不依赖硬编码色值。
3. **零内联样式与严格 CSP 兼容**：兼容 C++ `WebRoutes.cpp` 发送的 `Content-Security-Policy: default-src 'self'`，不使用内联 `<script>` 或 JSX `style={...}` 属性。
4. **诚实状态反馈**：所有按钮、Badge、空状态与错误提示均反映真实后端能力，未实现的接口明确标明 `Mock` 或「后端暂未开放」。

---

## 2. 色彩系统（Color Tokens）

所有令牌定义于 `src/styles/globals.css`：

### 2.1 浅色模式（Warm Editorial Paper）

| 令牌 | 色值 | 用途 |
| --- | --- | --- |
| `--bg-canvas` | `#FAFAF8` | 主对话区暖纸背景，降低长文阅读眩光 |
| `--bg-sidebar` | `#F3F2EE` | 左侧会话栏温润石灰色 |
| `--bg-surface` | `#FFFFFF` | 输入框、弹窗、卡片、下拉菜单浮层 |
| `--bg-subtle` | `#F5F4F0` | 表格表头、引用块、次级底色 |
| `--bg-user-bubble` | `#EFEEE8` | 用户消息气泡底色 |
| `--bg-code` | `#F5F5F2` | 代码块内容区 |
| `--bg-code-header` | `#ECEBE5` | 代码块语言与操作顶栏 |
| `--text-primary` | `#18181B` | 主标题、正文（对比度 > 15:1） |
| `--text-secondary` | `#4A4A52` | 次要说明、引用、按钮默认文字 |
| `--text-muted` | `#71717A` | 辅助元数据、时间戳、快捷键提示 |
| `--border-default` | `#E6E4DC` | 1px 细分隔线 |
| `--accent-primary` | `#1D5C49` | 克制深松绿主强调色（呼应研习室品牌基因） |
| `--accent-soft` | `#E7F3EE` | 强调标签与选中态浅底 |
| `--status-danger` | `#C2362B` | 错误提示、停止生成、删除确认 |
| `--status-warning` | `#A15C07` | 限流、Mock 徽章、待取回轮次提醒 |
| `--status-success` | `#1B7350` | 已复制、连接健康、后端已支持 |

### 2.2 深色模式（Carbon Charcoal）

| 令牌 | 色值 | 用途 |
| --- | --- | --- |
| `--bg-canvas` | `#111214` | 深碳灰主画布（避免纯黑造成高反差割裂） |
| `--bg-sidebar` | `#16171A` | 侧边栏次级暗面 |
| `--bg-surface` | `#1B1D21` | 浮层、输入框与卡片 |
| `--bg-user-bubble` | `#22252B` | 用户消息气泡 |
| `--bg-code` | `#15171B` | 代码块内容区 |
| `--text-primary` | `#ECEEF2` | 暖白主文字 |
| `--text-secondary` | `#A6ABB8` | 次要文字 |
| `--text-muted` | `#767C8A` | 辅助元数据 |
| `--border-default` | `#262930` | 1px 暗色细边 |
| `--accent-primary` | `#2F9B78` | 暗色高可读翡翠松绿 |
| `--accent-ink` | `#6EE0B8` | 暗色强调文字与图标 |

---

## 3. 排版与字号系统（Typography）

- **无衬线正文字体栈**（离线可用，零外链字体请求）：
  `"Inter", "PingFang SC", "Noto Sans SC", "Microsoft YaHei UI", "Microsoft YaHei", system-ui, -apple-system, sans-serif`
- **等宽代码字体栈**：
  `"JetBrains Mono", "Fira Code", "Cascadia Code", ui-monospace, SFMono-Regular, Menlo, Monaco, Consolas, monospace`
- **阅读列宽**：主对话区与输入区统一限制在 `max-w-[760px]`（约 65–72 字符最佳阅读行宽），AI 正文行高 `1.74`。
- **用户可调字号缩放**（`<html data-font-scale="...">`）：
  - `compact`：`14px`
  - `default`：`15px`
  - `comfortable`：`16px`

---

## 4. 间距、圆角与阴影

- **空间网格**：4px 基准（常用 `p-3` / `p-4` / `gap-2.5` / `space-y-7`）。
- **圆角阶梯**：
  - 小按钮 / 输入筛选 / Badge：`rounded-lg`（8px）或 `rounded-full`
  - 代码块 / 提示卡片 / 菜单：`rounded-xl`（12px）
  - 底部输入框 / 对话框 / 气泡 / 启动卡：`rounded-2xl`（16px）
- **克制阴影**：仅用于浮层卡片（`.surface-card`）与弹窗/下拉菜单（`.surface-popover`），不滥用重阴影。

---

## 5. 核心组件规范

| 组件 | 视觉与交互要求 |
| --- | --- |
| `Button` | 四种语义变体：`primary` / `secondary` / `ghost` / `danger`；内置 `loading` 旋转图标与禁用态；支持 `focus-visible` 焦点环。 |
| `Badge` | 胶囊标签（`neutral` / `accent` / `warning` / `danger` / `success`），用于明确区分 `Mock`、模型策略、流式状态与接口能力。 |
| `MarkdownContent` | 完整 GFM（表格、引用、有序/无序列表、行内代码、安全外链）+ 按需注册 17 种常用语言的高亮代码块 + 语言顶栏、自动换行开关与一键复制。 |
| `MessageItem` | 用户消息右对齐浅底卡片；AI 消息左对齐开放式长文排版（无厚重外框），底部提供复制、重新提问/重新生成、TTS 朗读与 `X-Request-ID` 元信息。 |
| `ImageClassifyBar` | 使用原生 `blob:` 预览图与 CSS 定制 `<progress class="confidence-meter">`，支持低置信度（< 50%）温和提醒、取消、重试与「围绕此图提问」。 |
| `Composer` | 使用动态 `rows` 属性（2–7 行）实现多行自适应，无需内联 `style`；实时按 UTF-8 字节计数预警（匹配 C++ `4096` 字节上限）；流式时无缝切换为红色「停止」按钮。 |

---

## 6. 响应式断点与无障碍（A11y）

- **桌面端（`>= 768px`）**：左侧 276px 可收起侧边栏 + 右侧弹性主对话区。
- **移动端（`< 768px`）**：隐藏常驻侧边栏，顶部栏提供汉堡菜单呼出抽屉（带半透明遮罩与点击外部关闭）；底部输入框保持安全边距，触摸目标高度 `>= 32px`。
- **键盘与语义**：所有弹窗支持 `Esc` 关闭与 `aria-modal="true"`；`Alt+N` 快速新建对话；状态与错误区域均标注 `role="status"` / `role="alert"` / `aria-live="polite"`。
