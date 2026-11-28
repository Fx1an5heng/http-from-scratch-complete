import { useState, type FormEvent } from 'react';
import {
  AlertCircle,
  Cpu,
  Database,
  Eye,
  EyeOff,
  FlaskConical,
  Moon,
  Server,
  ShieldCheck,
  Sparkles,
  Sun,
} from 'lucide-react';
import { MOCK_UI_ENABLED } from '@/api';
import { Badge } from '@/components/ui/Badge';
import { BrandMark } from '@/components/ui/BrandMark';
import { Button } from '@/components/ui/Button';
import { toClientError, type ApiClientError } from '@/lib/errors';
import { validatePassword, validateUsername } from '@/lib/validation';
import type { ApiMode, HealthProbeResult } from '@/types/api';
import type { ResolvedTheme } from '@/types/preferences';

interface AuthScreenProps {
  apiMode: ApiMode;
  inviteRequired: boolean;
  health: HealthProbeResult | null;
  autoFallbackToMock: boolean;
  notice: string | null;
  bootstrapError: ApiClientError | null;
  resolvedTheme: ResolvedTheme;
  onToggleTheme: () => void;
  onSwitchApiMode: (mode: ApiMode) => void;
  onLogin: (username: string, password: string) => Promise<unknown>;
  onRegister: (username: string, password: string, inviteCode?: string) => Promise<unknown>;
}

const HIGHLIGHTS = [
  {
    icon: Server,
    title: 'Muduo 主从 Reactor + 有界工作线程池',
    desc: 'I/O 线程与阻塞业务严格解耦，支持 HTTP/1.1 Keep-Alive、SSE 背压与进程内 OpenSSL TLS。',
  },
  {
    icon: Database,
    title: '事务型持久化 + Redis 分布式会话',
    desc: '自研 RAII 连接池、Argon2id 口令哈希、Transactional Outbox 幂等落库与 Lua 原子限流。',
  },
  {
    icon: Cpu,
    title: '多策略模型路由 + 多模态能力',
    desc: '支持 DeepSeek / 百炼 / 托管 RAG / 两段式工具调用，以及 ONNX Runtime 图像分类与 TTS。',
  },
];

export function AuthScreen({
  apiMode,
  inviteRequired,
  health,
  autoFallbackToMock,
  notice,
  bootstrapError,
  resolvedTheme,
  onToggleTheme,
  onSwitchApiMode,
  onLogin,
  onRegister,
}: AuthScreenProps) {
  const [mode, setMode] = useState<'login' | 'register'>('login');
  const [username, setUsername] = useState(apiMode === 'mock' ? 'demo_learner' : '');
  const [password, setPassword] = useState(apiMode === 'mock' ? 'demo1234' : '');
  const [confirmPassword, setConfirmPassword] = useState('');
  const [inviteCode, setInviteCode] = useState('');
  const [showPassword, setShowPassword] = useState(false);
  const [touched, setTouched] = useState<{
    username?: boolean;
    password?: boolean;
    confirm?: boolean;
    invite?: boolean;
  }>({});
  const [submitting, setSubmitting] = useState(false);
  const [errorMsg, setErrorMsg] = useState<string | null>(null);

  const needsInvite = mode === 'register' && inviteRequired && apiMode === 'real';
  const usernameError =
    mode === 'register' ? validateUsername(username) : !username.trim() ? '请输入用户名' : null;
  const passwordError =
    mode === 'register' ? validatePassword(password) : !password ? '请输入密码' : null;
  const confirmError =
    mode === 'register' && confirmPassword !== password ? '两次输入的密码不一致' : null;
  const inviteError = needsInvite && !inviteCode.trim() ? '请输入注册邀请码' : null;

  const switchAuthMode = (next: 'login' | 'register') => {
    setMode(next);
    setErrorMsg(null);
    setTouched({});
    setConfirmPassword('');
    setInviteCode('');
    if (next === 'register' && username === 'demo_learner' && password === 'demo1234') {
      setUsername('');
      setPassword('');
    }
  };

  const handleSubmit = async (event: FormEvent) => {
    event.preventDefault();
    setTouched({ username: true, password: true, confirm: true, invite: true });
    if (usernameError || passwordError || confirmError || inviteError) return;

    setSubmitting(true);
    setErrorMsg(null);
    try {
      if (mode === 'register') {
        await onRegister(username, password, needsInvite ? inviteCode.trim() : undefined);
      } else {
        await onLogin(username, password);
      }
    } catch (error) {
      setErrorMsg(toClientError(error, mode === 'register' ? '注册失败' : '登录失败').message);
    } finally {
      setSubmitting(false);
    }
  };

  const fillDemoAccount = () => {
    setMode('login');
    setUsername('demo_learner');
    setPassword('demo1234');
    setErrorMsg(null);
  };

  return (
    <div className="grid min-h-dvh grid-cols-1 bg-canvas text-ink lg:grid-cols-[1.08fr_0.92fr]">
      {/* Left Editorial Brand Column */}
      <aside className="relative flex flex-col justify-between border-b border-border bg-[#131d19] px-7 py-8 text-[#eef2ef] lg:border-r lg:border-b-0 lg:px-14 lg:py-12">
        <div className="flex items-center justify-between gap-4">
          <div className="flex items-center gap-2.5">
            <BrandMark size="md" inverted />
            <div>
              <span className="block text-sm font-semibold tracking-tight text-white">
                研习室 · StudyRoom
              </span>
              <span className="block text-[11px] text-[#96aba0]">
                C++17 HTTP Server · AI 学习助手
              </span>
            </div>
          </div>
          <span className="inline-flex items-center gap-1.5 rounded-full border border-white/15 bg-white/5 px-2.5 py-1 text-[11px] text-[#cfe0d7]">
            <ShieldCheck className="h-3.5 w-3.5 text-emerald-300" />
            Argon2id + HttpOnly Session
          </span>
        </div>

        <div className="my-10 max-w-lg lg:my-0">
          <p className="inline-flex items-center gap-1.5 text-xs font-medium tracking-wider text-emerald-300/90 uppercase">
            <Sparkles className="h-3.5 w-3.5" />
            面向系统工程师的 AI 对话工作台
          </p>
          <h1 className="mt-4 text-3xl leading-[1.18] font-semibold tracking-tight text-white sm:text-4xl lg:text-[2.65rem]">
            把底层原理与工程问题，
            <br />
            <span className="text-[#a5cdb9]">一路追问到彻底清晰。</span>
          </h1>
          <p className="mt-4 text-sm leading-relaxed text-[#a8bab0]">
            构建于自研 Linux C++17 Muduo HTTP/HTTPS 服务之上，覆盖流式对话、托管知识库、工具调用、图像识别与语音合成的完整端到端平台。
          </p>

          <dl className="mt-8 space-y-4 border-t border-white/10 pt-7">
            {HIGHLIGHTS.map((item) => {
              const Icon = item.icon;
              return (
                <div key={item.title} className="flex items-start gap-3">
                  <span className="mt-0.5 flex h-7 w-7 shrink-0 items-center justify-center rounded-lg bg-white/8 text-emerald-300 ring-1 ring-white/10">
                    <Icon className="h-3.5 w-3.5" />
                  </span>
                  <div>
                    <dt className="text-xs font-semibold text-white">{item.title}</dt>
                    <dd className="mt-0.5 text-xs leading-relaxed text-[#9bb0a5]">{item.desc}</dd>
                  </div>
                </div>
              );
            })}
          </dl>
        </div>

        <div className="flex flex-wrap items-center justify-between gap-2 border-t border-white/10 pt-5 text-[11px] text-[#a7bcb1]">
          <span>http-from-scratch-complete · CppAIService V2</span>
          <span>SSE Streaming · MySQL · Redis · RabbitMQ</span>
        </div>
      </aside>

      {/* Right Auth Form Column */}
      <main className="relative flex flex-col justify-between px-6 py-6 sm:px-10">
        <div className="flex items-center justify-end gap-2">
          {MOCK_UI_ENABLED ? (
            <div className="inline-flex items-center rounded-lg border border-border bg-surface p-0.5 text-xs">
              <button
                type="button"
                onClick={() => onSwitchApiMode('real')}
                className={[
                  'inline-flex items-center gap-1 rounded-md px-2.5 py-1 font-medium transition-colors',
                  apiMode === 'real'
                    ? 'bg-accent text-accent-fg'
                    : 'text-ink-secondary hover:text-ink',
                ].join(' ')}
              >
                <Server className="h-3 w-3" />
                实时后端
              </button>
              <button
                type="button"
                onClick={() => onSwitchApiMode('mock')}
                className={[
                  'inline-flex items-center gap-1 rounded-md px-2.5 py-1 font-medium transition-colors',
                  apiMode === 'mock'
                    ? 'bg-accent text-accent-fg'
                    : 'text-ink-secondary hover:text-ink',
                ].join(' ')}
              >
                <FlaskConical className="h-3 w-3" />
                Mock 演示
              </button>
            </div>
          ) : null}
          <Button
            variant="secondary"
            size="icon"
            onClick={onToggleTheme}
            aria-label="切换浅色或深色主题"
            title="切换主题"
          >
            {resolvedTheme === 'dark' ? <Sun className="h-4 w-4" /> : <Moon className="h-4 w-4" />}
          </Button>
        </div>

        <div className="mx-auto my-8 w-full max-w-[390px]">
          <div className="mb-6">
            <div className="flex items-center gap-2">
              <h2 className="text-2xl font-semibold tracking-tight text-ink">
                {mode === 'login' ? '登录研习室' : '创建新账号'}
              </h2>
              {apiMode === 'mock' ? <Badge tone="warning">Mock 模式</Badge> : null}
            </div>
            <p className="mt-1.5 text-sm text-ink-muted">
              {mode === 'login'
                ? '使用账号密码登录，自动同步你的历史会话与偏好设置。'
                : '用户名支持小写字母、数字和下划线；密码使用 Argon2id 哈希存储。'}
            </p>
          </div>

          {autoFallbackToMock && apiMode === 'mock' ? (
            <div className="mb-4 flex items-start gap-2.5 rounded-xl border border-warning/30 bg-warning-soft px-3.5 py-2.5 text-xs text-warning">
              <FlaskConical className="mt-0.5 h-4 w-4 shrink-0" />
              <div className="leading-relaxed">
                未检测到运行中的 C++ 后端（<code>/healthz</code>），已自动切换为 <strong>Mock 演示模式</strong>，可直接体验完整对话界面。启动后端后点击右上角「实时后端」即可联调。
              </div>
            </div>
          ) : null}

          {notice ? (
            <div
              role="status"
              className="mb-4 flex items-start gap-2.5 rounded-xl border border-warning/30 bg-warning-soft px-3.5 py-2.5 text-xs text-warning"
            >
              <AlertCircle className="mt-0.5 h-4 w-4 shrink-0" />
              <span>{notice}</span>
            </div>
          ) : null}

          {bootstrapError && apiMode === 'real' ? (
            <div className="mb-4 flex items-start gap-2.5 rounded-xl border border-danger/30 bg-danger-soft px-3.5 py-2.5 text-xs text-danger">
              <AlertCircle className="mt-0.5 h-4 w-4 shrink-0" />
              <div>
                <p className="font-medium">{bootstrapError.message}</p>
                {MOCK_UI_ENABLED ? (
                  <button
                    type="button"
                    onClick={() => onSwitchApiMode('mock')}
                    className="mt-1 underline underline-offset-2 hover:opacity-80"
                  >
                    切换到 Mock 演示模式立即预览
                  </button>
                ) : null}
              </div>
            </div>
          ) : null}

          {/* Mode Toggle Segmented Control */}
          <div className="mb-5 grid grid-cols-2 rounded-xl border border-border bg-subtle p-1">
            <button
              type="button"
              onClick={() => switchAuthMode('login')}
              className={[
                'rounded-lg py-1.5 text-xs font-medium transition-colors',
                mode === 'login'
                  ? 'surface-card bg-surface text-ink'
                  : 'text-ink-muted hover:text-ink',
              ].join(' ')}
            >
              登录
            </button>
            <button
              type="button"
              onClick={() => switchAuthMode('register')}
              className={[
                'rounded-lg py-1.5 text-xs font-medium transition-colors',
                mode === 'register'
                  ? 'surface-card bg-surface text-ink'
                  : 'text-ink-muted hover:text-ink',
              ].join(' ')}
            >
              注册账号
            </button>
          </div>

          <form
            key={mode === 'login' ? 'login-form' : 'register-form'}
            onSubmit={handleSubmit}
            noValidate
            className="space-y-4"
          >
            <div>
              <label htmlFor="auth-username" className="block text-xs font-medium text-ink-secondary">
                用户名
              </label>
              <input
                id="auth-username"
                name="username"
                type="text"
                autoComplete="username"
                placeholder={
                  mode === 'register'
                    ? '3–32 位小写字母、数字或下划线'
                    : '请输入用户名'
                }
                value={username}
                onChange={(e) => {
                  setUsername(e.target.value);
                  setErrorMsg(null);
                }}
                onBlur={() => setTouched((prev) => ({ ...prev, username: true }))}
                aria-invalid={Boolean(touched.username && usernameError)}
                className={[
                  'mt-1.5 block w-full rounded-xl border bg-surface px-3.5 py-2.5 text-sm text-ink placeholder:text-ink-muted/70 transition-colors',
                  touched.username && usernameError
                    ? 'border-danger focus-visible:outline-danger'
                    : 'border-border hover:border-border-strong',
                ].join(' ')}
              />
              {touched.username && usernameError ? (
                <p className="mt-1 text-xs text-danger">{usernameError}</p>
              ) : null}
            </div>

            <div>
              <label htmlFor="auth-password" className="block text-xs font-medium text-ink-secondary">
                密码
              </label>
              <div className="relative mt-1.5">
                <input
                  id="auth-password"
                  name="password"
                  type={showPassword ? 'text' : 'password'}
                  autoComplete={mode === 'register' ? 'new-password' : 'current-password'}
                  placeholder={mode === 'register' ? '至少 8 位字符' : '请输入密码'}
                  value={password}
                  onChange={(e) => {
                    setPassword(e.target.value);
                    setErrorMsg(null);
                  }}
                  onBlur={() => setTouched((prev) => ({ ...prev, password: true }))}
                  aria-invalid={Boolean(touched.password && passwordError)}
                  className={[
                    'block w-full rounded-xl border bg-surface py-2.5 pr-10 pl-3.5 text-sm text-ink placeholder:text-ink-muted/70 transition-colors',
                    touched.password && passwordError
                      ? 'border-danger focus-visible:outline-danger'
                      : 'border-border hover:border-border-strong',
                  ].join(' ')}
                />
                <button
                  type="button"
                  onClick={() => setShowPassword((prev) => !prev)}
                  aria-label={showPassword ? '隐藏密码' : '显示密码'}
                  className="absolute top-1/2 right-2.5 -translate-y-1/2 rounded-md p-1 text-ink-muted transition-colors hover:bg-hover hover:text-ink"
                >
                  {showPassword ? <EyeOff className="h-4 w-4" /> : <Eye className="h-4 w-4" />}
                </button>
              </div>
              {touched.password && passwordError ? (
                <p className="mt-1 text-xs text-danger">{passwordError}</p>
              ) : null}
            </div>

            {mode === 'register' ? (
              <div>
                <label
                  htmlFor="auth-confirm-password"
                  className="block text-xs font-medium text-ink-secondary"
                >
                  确认密码
                </label>
                <input
                  id="auth-confirm-password"
                  name="confirmPassword"
                  type={showPassword ? 'text' : 'password'}
                  autoComplete="new-password"
                  placeholder="再次输入密码"
                  value={confirmPassword}
                  onChange={(e) => setConfirmPassword(e.target.value)}
                  onBlur={() => setTouched((prev) => ({ ...prev, confirm: true }))}
                  aria-invalid={Boolean(touched.confirm && confirmError)}
                  className={[
                    'mt-1.5 block w-full rounded-xl border bg-surface px-3.5 py-2.5 text-sm text-ink placeholder:text-ink-muted/70 transition-colors',
                    touched.confirm && confirmError
                      ? 'border-danger focus-visible:outline-danger'
                      : 'border-border hover:border-border-strong',
                  ].join(' ')}
                />
                {touched.confirm && confirmError ? (
                  <p className="mt-1 text-xs text-danger">{confirmError}</p>
                ) : null}
              </div>
            ) : null}

            {needsInvite ? (
              <div>
                <label
                  htmlFor="auth-invite-code"
                  className="block text-xs font-medium text-ink-secondary"
                >
                  邀请码
                </label>
                <input
                  id="auth-invite-code"
                  name="inviteCode"
                  type="text"
                  autoComplete="off"
                  placeholder="请输入注册邀请码"
                  value={inviteCode}
                  onChange={(e) => {
                    setInviteCode(e.target.value);
                    setErrorMsg(null);
                  }}
                  onBlur={() => setTouched((prev) => ({ ...prev, invite: true }))}
                  aria-invalid={Boolean(touched.invite && inviteError)}
                  className={[
                    'mt-1.5 block w-full rounded-xl border bg-surface px-3.5 py-2.5 text-sm text-ink placeholder:text-ink-muted/70 transition-colors',
                    touched.invite && inviteError
                      ? 'border-danger focus-visible:outline-danger'
                      : 'border-border hover:border-border-strong',
                  ].join(' ')}
                />
                {touched.invite && inviteError ? (
                  <p className="mt-1 text-xs text-danger">{inviteError}</p>
                ) : null}
              </div>
            ) : null}

            {errorMsg ? (
              <div
                role="alert"
                className="flex items-start gap-2 rounded-xl border border-danger/30 bg-danger-soft px-3.5 py-2.5 text-xs text-danger"
              >
                <AlertCircle className="mt-0.5 h-4 w-4 shrink-0" />
                <span>{errorMsg}</span>
              </div>
            ) : null}

            <Button
              type="submit"
              variant="primary"
              loading={submitting}
              className="h-10 w-full rounded-xl text-sm"
            >
              {mode === 'login' ? '登录并进入工作台' : '注册并自动登录'}
            </Button>

            {apiMode === 'mock' && mode === 'login' ? (
              <div className="flex items-center justify-between rounded-xl border border-border bg-subtle px-3.5 py-2.5 text-xs text-ink-secondary">
                <span>
                  演示账号：<code className="font-mono text-ink">demo_learner</code> /{' '}
                  <code className="font-mono text-ink">demo1234</code>
                </span>
                <button
                  type="button"
                  onClick={fillDemoAccount}
                  className="font-medium text-accent-ink hover:underline"
                >
                  填入
                </button>
              </div>
            ) : null}
          </form>
        </div>

        <footer className="flex flex-wrap items-center justify-between gap-2 text-[11px] text-ink-muted">
          {apiMode === 'mock' ? (
            <>
              <span>调试状态：本地 Mock 演示引擎（{health?.ok ? health.detail : '离线演示'}）</span>
              <span>认证方式：HttpOnly Cookie · SameSite=Lax</span>
            </>
          ) : (
            <span>研习室 · StudyRoom</span>
          )}
        </footer>
      </main>
    </div>
  );
}
