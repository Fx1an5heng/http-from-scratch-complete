import { useState } from 'react';
import {
  Activity,
  CheckCircle2,
  FlaskConical,
  LogOut,
  Monitor,
  Moon,
  Server,
  Sun,
  XCircle,
} from 'lucide-react';
import { MOCK_UI_ENABLED } from '@/api';
import { getModelLabel } from '@/components/chat/ModelSelector';
import { Badge } from '@/components/ui/Badge';
import { Button } from '@/components/ui/Button';
import { Modal } from '@/components/ui/Modal';
import type { ApiMode, HealthProbeResult, MediaCapabilities, MockFaultType } from '@/types/api';
import type { AppPreferences, FontScale, SendShortcut, ThemePreference, TtsEngine } from '@/types/preferences';

interface SettingsModalProps {
  open: boolean;
  username: string;
  apiMode: ApiMode;
  health: HealthProbeResult | null;
  models: string[];
  media: MediaCapabilities;
  preferences: AppPreferences;
  onClose: () => void;
  onUpdatePreferences: (patch: Partial<AppPreferences>) => void;
  onSwitchApiMode: (mode: ApiMode) => void;
  onProbeHealth: () => Promise<void>;
  onLogout: () => void;
}

const FAULT_OPTIONS: Array<{ value: MockFaultType; label: string; hint: string }> = [
  { value: 'none', label: '正常响应', hint: '不注入异常' },
  { value: 'rate_limit_429', label: '429 接口限流', hint: '模拟 Redis 限流与 Retry-After 倒计时' },
  { value: 'session_expired_401', label: '401 登录过期', hint: '模拟 Session 过期并退回登录页' },
  { value: 'conflict_409', label: '409 并发冲突', hint: '模拟同一对话并发更新冲突' },
  { value: 'server_overload_503', label: '503 服务饱和', hint: '模拟工作线程满载快速退让' },
  { value: 'upstream_timeout_504', label: '504 模型超时', hint: '模拟上游 AI 接口超时' },
  { value: 'stream_mid_error', label: 'SSE 流式中途中断', hint: '输出若干分片后触发 error 事件' },
  { value: 'network_offline', label: '网络断开', hint: '模拟离线或连接中断提示' },
];

export function SettingsModal({
  open,
  username,
  apiMode,
  health,
  models,
  media,
  preferences,
  onClose,
  onUpdatePreferences,
  onSwitchApiMode,
  onProbeHealth,
  onLogout,
}: SettingsModalProps) {
  const [probing, setProbing] = useState(false);

  const handleProbe = async () => {
    setProbing(true);
    try {
      await onProbeHealth();
    } finally {
      setProbing(false);
    }
  };

  const capabilityRows = [
    { name: '账号注册 / 登录 / 注销', endpoint: 'POST /api/register · /login · /logout', real: true },
    { name: '历史会话列表与活跃排序', endpoint: 'GET /api/conversations', real: true },
    { name: '创建会话与按序读取历史', endpoint: 'POST /api/conversations · GET /api/conversations/:id', real: true },
    { name: '重命名会话', endpoint: 'PATCH /api/conversations/:id', real: true },
    { name: '删除会话', endpoint: 'DELETE /api/conversations/:id', real: true },
    { name: 'SSE 实时流式生成与取消', endpoint: 'POST /api/conversations/:id/stream', real: true },
    { name: '原地重新生成回复', endpoint: 'POST /api/conversations/:id/regenerate', real: true },
    { name: '模型策略列表与切换', endpoint: 'GET /api/models', real: true },
    { name: 'ONNX 图像分类', endpoint: 'POST /api/classify', real: media.image },
    { name: 'TTS 异步语音合成与轮询', endpoint: 'POST /api/tts · GET /api/tts/:id', real: media.speech },
  ];

  return (
    <Modal
      open={open}
      title="偏好与连接设置"
      description="管理界面外观、快捷操作、模型偏好及前后端连接模式。"
      onClose={onClose}
    >
      <div className="space-y-7 text-sm">
        {/* Account Section */}
        <section className="space-y-3">
          <h3 className="text-xs font-semibold tracking-wide text-ink-muted uppercase">当前账号</h3>
          <div className="flex flex-wrap items-center justify-between gap-3 rounded-xl border border-border bg-subtle px-4 py-3">
            <div className="flex items-center gap-3">
              <span className="flex h-9 w-9 items-center justify-center rounded-full bg-accent-soft text-sm font-semibold text-accent-ink uppercase">
                {username.slice(0, 1) || 'U'}
              </span>
              <div>
                <p className="font-semibold text-ink">{username}</p>
                <p className="text-xs text-ink-muted">
                  已安全登录 · 会话历史云端同步
                </p>
              </div>
            </div>
            <Button
              variant="danger"
              size="sm"
              onClick={() => {
                onClose();
                onLogout();
              }}
            >
              <LogOut className="h-3.5 w-3.5" />
              退出登录
            </Button>
          </div>
        </section>

        {/* Appearance Section */}
        <section className="space-y-4">
          <h3 className="text-xs font-semibold tracking-wide text-ink-muted uppercase">外观与阅读</h3>

          <div className="flex flex-wrap items-center justify-between gap-3">
            <div>
              <p className="font-medium text-ink">主题外观</p>
              <p className="text-xs text-ink-muted">浅色暖纸、深色碳黑或跟随操作系统</p>
            </div>
            <div className="inline-flex rounded-xl border border-border bg-subtle p-1">
              {(
                [
                  { id: 'light', label: '浅色', icon: Sun },
                  { id: 'dark', label: '深色', icon: Moon },
                  { id: 'system', label: '跟随系统', icon: Monitor },
                ] as Array<{ id: ThemePreference; label: string; icon: typeof Sun }>
              ).map((item) => {
                const Icon = item.icon;
                const active = preferences.theme === item.id;
                return (
                  <button
                    key={item.id}
                    type="button"
                    onClick={() => onUpdatePreferences({ theme: item.id })}
                    className={[
                      'inline-flex items-center gap-1.5 rounded-lg px-2.5 py-1 text-xs font-medium transition-colors',
                      active ? 'bg-surface text-ink surface-card' : 'text-ink-muted hover:text-ink',
                    ].join(' ')}
                  >
                    <Icon className="h-3.5 w-3.5" />
                    {item.label}
                  </button>
                );
              })}
            </div>
          </div>

          <div className="flex flex-wrap items-center justify-between gap-3">
            <div>
              <p className="font-medium text-ink">阅读字号</p>
              <p className="text-xs text-ink-muted">调整正文与代码区的阅读密度</p>
            </div>
            <div className="inline-flex rounded-xl border border-border bg-subtle p-1">
              {(
                [
                  { id: 'compact', label: '紧凑' },
                  { id: 'default', label: '标准' },
                  { id: 'comfortable', label: '舒适' },
                ] as Array<{ id: FontScale; label: string }>
              ).map((item) => (
                <button
                  key={item.id}
                  type="button"
                  onClick={() => onUpdatePreferences({ fontScale: item.id })}
                  className={[
                    'rounded-lg px-2.5 py-1 text-xs font-medium transition-colors',
                    preferences.fontScale === item.id
                      ? 'bg-surface text-ink surface-card'
                      : 'text-ink-muted hover:text-ink',
                  ].join(' ')}
                >
                  {item.label}
                </button>
              ))}
            </div>
          </div>

          <div className="flex flex-wrap items-center justify-between gap-3">
            <div>
              <p className="font-medium text-ink">发送快捷键</p>
              <p className="text-xs text-ink-muted">在多行输入框中触发消息提交的方式</p>
            </div>
            <div className="inline-flex rounded-xl border border-border bg-subtle p-1">
              {(
                [
                  { id: 'enter', label: 'Enter 发送' },
                  { id: 'mod-enter', label: 'Ctrl/⌘ + Enter' },
                ] as Array<{ id: SendShortcut; label: string }>
              ).map((item) => (
                <button
                  key={item.id}
                  type="button"
                  onClick={() => onUpdatePreferences({ sendShortcut: item.id })}
                  className={[
                    'rounded-lg px-2.5 py-1 text-xs font-medium transition-colors',
                    preferences.sendShortcut === item.id
                      ? 'bg-surface text-ink surface-card'
                      : 'text-ink-muted hover:text-ink',
                  ].join(' ')}
                >
                  {item.label}
                </button>
              ))}
            </div>
          </div>

          <div className="flex items-center justify-between gap-3">
            <div>
              <p className="font-medium text-ink">代码块默认自动换行</p>
              <p className="text-xs text-ink-muted">关闭时保持横向滚动，适合阅读长代码</p>
            </div>
            <button
              type="button"
              role="switch"
              aria-checked={preferences.codeWrap}
              onClick={() => onUpdatePreferences({ codeWrap: !preferences.codeWrap })}
              className={[
                'relative inline-flex h-6 w-11 shrink-0 items-center rounded-full border transition-colors',
                preferences.codeWrap
                  ? 'border-accent bg-accent'
                  : 'border-border-strong bg-hover',
              ].join(' ')}
            >
              <span
                className={[
                  'inline-block h-4 w-4 rounded-full bg-white shadow transition-transform',
                  preferences.codeWrap ? 'translate-x-5.5' : 'translate-x-1',
                ].join(' ')}
              />
            </button>
          </div>

          <div className="flex items-center justify-between gap-3">
            <div>
              <p className="font-medium text-ink">回答完成后自动朗读</p>
              <p className="text-xs text-ink-muted">开启后每轮回复生成结束立即自动播报</p>
            </div>
            <button
              type="button"
              role="switch"
              aria-checked={preferences.autoSpeak}
              onClick={() => onUpdatePreferences({ autoSpeak: !preferences.autoSpeak })}
              className={[
                'relative inline-flex h-6 w-11 shrink-0 items-center rounded-full border transition-colors',
                preferences.autoSpeak
                  ? 'border-accent bg-accent'
                  : 'border-border-strong bg-hover',
              ].join(' ')}
            >
              <span
                className={[
                  'inline-block h-4 w-4 rounded-full bg-white shadow transition-transform',
                  preferences.autoSpeak ? 'translate-x-5.5' : 'translate-x-1',
                ].join(' ')}
              />
            </button>
          </div>

          <div className="flex flex-wrap items-center justify-between gap-3">
            <div>
              <p className="font-medium text-ink">语音朗读引擎</p>
              <p className="text-xs text-ink-muted">极速本地零等待秒读；云端百度合成音质更自然但需排队</p>
            </div>
            <div className="inline-flex rounded-xl border border-border bg-subtle p-1">
              {(
                [
                  { id: 'browser', label: '极速本地（秒读）' },
                  { id: 'cloud', label: '云端百度语音' },
                ] as Array<{ id: TtsEngine; label: string }>
              ).map((item) => (
                <button
                  key={item.id}
                  type="button"
                  disabled={item.id === 'cloud' && !media.speech}
                  onClick={() => onUpdatePreferences({ ttsEngine: item.id })}
                  className={[
                    'rounded-lg px-2.5 py-1 text-xs font-medium transition-colors disabled:opacity-45',
                    preferences.ttsEngine === item.id
                      ? 'bg-surface text-ink surface-card'
                      : 'text-ink-muted hover:text-ink',
                  ].join(' ')}
                >
                  {item.label}
                </button>
              ))}
            </div>
          </div>
        </section>

        {/* Model Preference */}
        {models.length > 0 ? (
          <section className="space-y-4 border-t border-border pt-6">
            <h3 className="text-xs font-semibold tracking-wide text-ink-muted uppercase">
              模型偏好
            </h3>
            <div className="flex flex-wrap items-center justify-between gap-3">
              <div>
                <p className="font-medium text-ink">新建对话默认模型</p>
                <p className="text-xs text-ink-muted">启动新会话时自动预选的模型策略</p>
              </div>
              <select
                value={preferences.preferredModel}
                onChange={(e) => onUpdatePreferences({ preferredModel: e.target.value })}
                aria-label="新建对话默认模型"
                className="h-9 rounded-xl border border-border bg-surface py-1.5 pr-8 pl-3 text-xs font-medium text-ink transition-colors hover:border-border-strong"
              >
                <option value="">跟随服务端默认</option>
                {models.map((m) => (
                  <option key={m} value={m}>
                    {getModelLabel(m)} ({m})
                  </option>
                ))}
              </select>
            </div>
          </section>
        ) : null}

        {/* Developer & Mock Diagnostics (Collapsed by default in real mode so normal users see a clean UI) */}
        <details open={apiMode === 'mock'} className="border-t border-border pt-5">
          <summary className="cursor-pointer select-none text-xs font-semibold tracking-wide text-ink-muted uppercase hover:text-ink">
            开发者诊断与 Mock 演示模式
          </summary>

          <div className="mt-4 space-y-4">
            <div className="rounded-xl border border-border bg-subtle p-4 space-y-3">
              <div className="flex flex-wrap items-center justify-between gap-2">
                <div className="flex items-center gap-2">
                  {apiMode === 'mock' ? (
                    <FlaskConical className="h-4 w-4 text-warning" />
                  ) : (
                    <Server className="h-4 w-4 text-success" />
                  )}
                  <span className="text-xs font-semibold text-ink">
                    当前数据源：{apiMode === 'mock' ? '本地 Mock 演示模式' : '实时后端 (/api)'}
                  </span>
                </div>
                {MOCK_UI_ENABLED ? (
                  <div className="inline-flex rounded-lg border border-border bg-surface p-0.5 text-xs">
                    <button
                      type="button"
                      onClick={() => onSwitchApiMode('real')}
                      className={[
                        'rounded-md px-2.5 py-1 font-medium transition-colors',
                        apiMode === 'real' ? 'bg-accent text-accent-fg' : 'text-ink-secondary hover:text-ink',
                      ].join(' ')}
                    >
                      实时后端
                    </button>
                    <button
                      type="button"
                      onClick={() => onSwitchApiMode('mock')}
                      className={[
                        'rounded-md px-2.5 py-1 font-medium transition-colors',
                        apiMode === 'mock' ? 'bg-accent text-accent-fg' : 'text-ink-secondary hover:text-ink',
                      ].join(' ')}
                    >
                      Mock 模式
                    </button>
                  </div>
                ) : null}
              </div>

              <div className="flex flex-wrap items-center justify-between gap-2 text-xs text-ink-secondary">
                <span className="inline-flex items-center gap-1.5">
                  {apiMode === 'mock' ? (
                    <>
                      <CheckCircle2 className="h-3.5 w-3.5 text-warning" />
                      本地 Mock 引擎已就绪（{health?.ok ? '同时检测到后端在线' : '离线演示中'}）
                    </>
                  ) : health?.ok ? (
                    <>
                      <CheckCircle2 className="h-3.5 w-3.5 text-success" />
                      {health.detail}
                    </>
                  ) : (
                    <>
                      <XCircle className="h-3.5 w-3.5 text-danger" />
                      {health?.detail ?? '尚未执行健康检测'}
                    </>
                  )}
                </span>
                <Button variant="secondary" size="xs" loading={probing} onClick={() => void handleProbe()}>
                  <Activity className="h-3 w-3" />
                  检测 /healthz
                </Button>
              </div>
            </div>

            {MOCK_UI_ENABLED && apiMode === 'mock' ? (
              <div className="rounded-xl border border-warning/30 bg-warning-soft/70 p-4 space-y-2.5">
                <div className="flex items-center justify-between gap-2">
                  <span className="text-xs font-semibold text-warning">
                    Mock 异常状态模拟器（仅影响下一次请求）
                  </span>
                  <Badge tone="warning">演示工具</Badge>
                </div>
                <p className="text-xs text-ink-secondary">
                  选择一项异常后关闭窗口并发送消息，即可现场验证前端在限流、过期、超时、冲突或流式中断下的交互。
                </p>
                <select
                  value={preferences.mockFault}
                  onChange={(e) => onUpdatePreferences({ mockFault: e.target.value as MockFaultType })}
                  aria-label="Mock 异常注入"
                  className="h-9 w-full rounded-xl border border-border bg-surface py-1.5 pr-8 pl-3 text-xs text-ink transition-colors hover:border-border-strong"
                >
                  {FAULT_OPTIONS.map((opt) => (
                    <option key={opt.value} value={opt.value}>
                      {opt.label} — {opt.hint}
                    </option>
                  ))}
                </select>
              </div>
            ) : null}

            <div className="overflow-hidden rounded-xl border border-border">
              <table className="w-full border-collapse text-left text-xs">
                <thead className="bg-subtle text-ink-muted">
                  <tr>
                    <th className="px-3 py-2 font-medium">能力</th>
                    <th className="hidden px-3 py-2 font-medium sm:table-cell">接口</th>
                    <th className="px-3 py-2 text-right font-medium">状态</th>
                  </tr>
                </thead>
                <tbody className="divide-y divide-border bg-surface">
                  {capabilityRows.map((row) => (
                    <tr key={row.name}>
                      <td className="px-3 py-2 font-medium text-ink">{row.name}</td>
                      <td className="hidden px-3 py-2 font-mono text-[11px] text-ink-muted sm:table-cell">
                        {row.endpoint}
                      </td>
                      <td className="px-3 py-2 text-right">
                        {row.real ? (
                          <Badge tone="success">已启用</Badge>
                        ) : (
                          <Badge tone="neutral">未配置</Badge>
                        )}
                      </td>
                    </tr>
                  ))}
                </tbody>
              </table>
            </div>
          </div>
        </details>
      </div>
    </Modal>
  );
}
