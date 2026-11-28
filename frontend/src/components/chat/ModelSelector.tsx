import { useEffect, useRef, useState } from 'react';
import { BookOpen, Check, ChevronDown, Cpu, Sparkles, Wrench } from 'lucide-react';

interface ModelSelectorProps {
  models: string[];
  selected: string;
  disabled?: boolean;
  onChange: (model: string) => void;
}

interface ModelMeta {
  label: string;
  desc: string;
  icon: typeof Sparkles;
}

const MODEL_META: Record<string, ModelMeta> = {
  deepseek: {
    label: 'DeepSeek',
    desc: '主力对话模型 · 支持 SSE 实时流式输出',
    icon: Sparkles,
  },
  bailian: {
    label: '阿里百炼',
    desc: '通义千问兼容模式 · 通用问答与推导',
    icon: Cpu,
  },
  rag: {
    label: '知识库 RAG',
    desc: '托管知识库检索增强 · 附文档来源引用',
    icon: BookOpen,
  },
  tools: {
    label: '工具模式',
    desc: '两段式结构化工具调用 · 时间与城市天气',
    icon: Wrench,
  },
};

export function getModelLabel(key: string): string {
  return MODEL_META[key]?.label ?? key;
}

export function ModelSelector({ models, selected, disabled, onChange }: ModelSelectorProps) {
  const [open, setOpen] = useState(false);
  const rootRef = useRef<HTMLDivElement | null>(null);

  useEffect(() => {
    if (!open) return;
    const onPointerDown = (event: MouseEvent) => {
      if (rootRef.current && !rootRef.current.contains(event.target as Node)) {
        setOpen(false);
      }
    };
    const onKeyDown = (event: KeyboardEvent) => {
      if (event.key === 'Escape') setOpen(false);
    };
    document.addEventListener('mousedown', onPointerDown);
    window.addEventListener('keydown', onKeyDown);
    return () => {
      document.removeEventListener('mousedown', onPointerDown);
      window.removeEventListener('keydown', onKeyDown);
    };
  }, [open]);

  if (models.length === 0) {
    return (
      <span
        className="rounded-lg border border-border bg-subtle px-2.5 py-1.5 text-xs text-ink-muted"
        title="服务端尚未配置模型环境变量"
      >
        未配置模型
      </span>
    );
  }

  const currentMeta = MODEL_META[selected] ?? {
    label: selected || models[0],
    desc: '后端注册模型策略',
    icon: Cpu,
  };
  const ActiveIcon = currentMeta.icon;

  return (
    <div ref={rootRef} className="relative">
      <button
        type="button"
        disabled={disabled}
        aria-haspopup="listbox"
        aria-expanded={open}
        onClick={() => setOpen((prev) => !prev)}
        className="inline-flex h-8 items-center gap-1.5 rounded-lg border border-border bg-surface px-2.5 text-xs font-medium text-ink transition-colors hover:border-border-strong hover:bg-hover disabled:cursor-not-allowed disabled:opacity-55"
      >
        <ActiveIcon className="h-3.5 w-3.5 text-accent-ink" aria-hidden="true" />
        <span className="max-w-[110px] truncate sm:max-w-[140px]">{currentMeta.label}</span>
        <ChevronDown
          className={[
            'h-3.5 w-3.5 text-ink-muted transition-transform duration-150',
            open ? 'rotate-180' : '',
          ].join(' ')}
          aria-hidden="true"
        />
      </button>

      {open ? (
        <div
          role="listbox"
          aria-label="选择 AI 模型"
          className="animate-fade-up surface-popover absolute right-0 z-30 mt-1.5 w-68 rounded-xl border border-border bg-surface p-1.5"
        >
          <p className="px-2.5 pt-1 pb-1.5 text-[11px] font-medium text-ink-muted">
            选择当前会话模型策略
          </p>
          {models.map((key) => {
            const meta = MODEL_META[key] ?? {
              label: key,
              desc: '后端注册模型策略',
              icon: Cpu,
            };
            const Icon = meta.icon;
            const isSelected = key === selected;
            return (
              <button
                key={key}
                type="button"
                role="option"
                aria-selected={isSelected}
                onClick={() => {
                  onChange(key);
                  setOpen(false);
                }}
                className={[
                  'flex w-full items-start gap-2.5 rounded-lg px-2.5 py-2 text-left transition-colors',
                  isSelected ? 'bg-accent-soft text-ink' : 'hover:bg-hover',
                ].join(' ')}
              >
                <Icon
                  className={[
                    'mt-0.5 h-4 w-4 shrink-0',
                    isSelected ? 'text-accent-ink' : 'text-ink-muted',
                  ].join(' ')}
                />
                <div className="min-w-0 flex-1">
                  <div className="flex items-center justify-between gap-2">
                    <span className="text-xs font-semibold text-ink">{meta.label}</span>
                    {isSelected ? <Check className="h-3.5 w-3.5 text-accent-ink" /> : null}
                  </div>
                  <p className="mt-0.5 text-[11px] leading-snug text-ink-muted">{meta.desc}</p>
                </div>
              </button>
            );
          })}
        </div>
      ) : null}
    </div>
  );
}
