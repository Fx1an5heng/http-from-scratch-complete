import { ArrowUpRight, BookOpen, Image as ImageIcon, Layers, Radio, Volume2, Wrench } from 'lucide-react';
import { BrandMark } from '@/components/ui/BrandMark';
import type { ApiMode, MediaCapabilities } from '@/types/api';

interface WelcomeScreenProps {
  username: string;
  apiMode: ApiMode;
  models: string[];
  media: MediaCapabilities;
  onSelectPrompt: (prompt: string) => void;
}

const STARTER_PROMPTS = [
  {
    tag: '网络协议',
    title: '解释 TCP 粘包与拆包',
    prompt: '解释 TCP 粘包与拆包，并结合 HTTP/1.1 的 Content-Length 与 chunked 说明服务端怎么正确定界？',
  },
  {
    tag: 'C++ 资源管理',
    title: '数据库连接池为什么需要 RAII',
    prompt: '为什么 C++ MySQL 连接池要用 move-only RAII Lease 管理连接生命周期？异常和池先析构时怎么保证安全？',
  },
  {
    tag: 'Linux 高并发',
    title: '比较 epoll 与 poll 的内核机制',
    prompt: '比较 Linux epoll 和 poll 的工作原理，说明 Muduo 主从 Reactor 为什么默认采用水平触发（LT）？',
  },
  {
    tag: '分布式一致性',
    title: 'Outbox 与 RabbitMQ 幂等写库',
    prompt: '聊一聊聊天系统里如何用 Transactional Outbox + RabbitMQ 发布确认和提交后 ACK 避免丢消息和重复写库？',
  },
];

export function WelcomeScreen({
  username,
  apiMode,
  models,
  media,
  onSelectPrompt,
}: WelcomeScreenProps) {
  const capabilities = [
    { icon: Radio, label: 'SSE 流式输出', active: true },
    { icon: Layers, label: `${models.length} 种模型策略`, active: models.length > 0 },
    { icon: BookOpen, label: '托管知识库 RAG', active: models.includes('rag') },
    { icon: Wrench, label: '工具调用', active: models.includes('tools') },
    { icon: ImageIcon, label: 'ONNX 图像分类', active: media.image },
    { icon: Volume2, label: 'TTS 语音合成', active: media.speech },
  ].filter((cap) => cap.active);

  return (
    <div className="mx-auto flex w-full max-w-[760px] flex-1 flex-col justify-center px-4 py-10 sm:px-6 sm:py-16">
      <div className="animate-fade-up">
        <div className="flex items-center gap-3">
          <BrandMark size="lg" />
          <div>
            <p className="text-xs font-medium text-ink-muted">
              你好，{username}
              {apiMode === 'mock' ? ' · 当前处于 Mock 演示模式' : ''}
            </p>
            <h2 className="mt-0.5 text-2xl font-semibold tracking-tight text-ink sm:text-[1.75rem]">
              今天想深入搞懂什么？
            </h2>
          </div>
        </div>

        <p className="mt-3 max-w-xl text-sm leading-relaxed text-ink-secondary">
          围绕 C++17、Linux 网络编程、数据库事务或系统架构提出问题。会话历史由服务端持久化，刷新页面随时继续。
        </p>

        {/* Active capability pills */}
        <div className="mt-5 flex flex-wrap gap-2">
          {capabilities.map((cap) => {
            const Icon = cap.icon;
            return (
              <span
                key={cap.label}
                className="inline-flex items-center gap-1.5 rounded-full border border-border bg-surface px-2.5 py-1 text-xs text-ink-secondary"
              >
                <Icon className="h-3.5 w-3.5 text-accent-ink" />
                {cap.label}
              </span>
            );
          })}
        </div>

        {/* Starter prompt cards */}
        <div className="mt-8 grid grid-cols-1 gap-3 sm:grid-cols-2">
          {STARTER_PROMPTS.map((item) => (
            <button
              key={item.title}
              type="button"
              onClick={() => onSelectPrompt(item.prompt)}
              className="group surface-card flex flex-col justify-between rounded-2xl border border-border bg-surface p-4 text-left transition-all duration-150 hover:border-border-strong hover:bg-subtle"
            >
              <div>
                <div className="flex items-center justify-between gap-2">
                  <span className="text-[11px] font-medium text-accent-ink">{item.tag}</span>
                  <ArrowUpRight className="h-3.5 w-3.5 text-ink-muted transition-transform duration-150 group-hover:translate-x-0.5 group-hover:-translate-y-0.5 group-hover:text-ink" />
                </div>
                <p className="mt-1.5 text-sm font-semibold text-ink">{item.title}</p>
                <p className="mt-1 line-clamp-2 text-xs leading-relaxed text-ink-muted">
                  {item.prompt}
                </p>
              </div>
            </button>
          ))}
        </div>
      </div>
    </div>
  );
}
