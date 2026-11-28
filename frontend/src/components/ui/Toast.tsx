import { AlertCircle, CheckCircle2, Info, X } from 'lucide-react';

export interface ToastItem {
  id: number;
  message: string;
  tone: 'neutral' | 'success' | 'warning' | 'danger';
}

interface ToastStackProps {
  items: ToastItem[];
  onDismiss: (id: number) => void;
}

const TONE_CLASS: Record<ToastItem['tone'], string> = {
  neutral: 'border-border bg-surface text-ink',
  success: 'border-success/30 bg-surface text-ink',
  warning: 'border-warning/35 bg-surface text-ink',
  danger: 'border-danger/35 bg-surface text-ink',
};

export function ToastStack({ items, onDismiss }: ToastStackProps) {
  if (items.length === 0) return null;

  return (
    <div
      className="pointer-events-none fixed right-4 bottom-4 z-50 flex max-w-sm flex-col gap-2"
      aria-live="polite"
    >
      {items.map((item) => (
        <div
          key={item.id}
          className={[
            'animate-fade-up surface-popover pointer-events-auto flex items-start gap-2.5 rounded-xl border px-3.5 py-2.5 text-sm',
            TONE_CLASS[item.tone],
          ].join(' ')}
        >
          {item.tone === 'success' ? (
            <CheckCircle2 className="mt-0.5 h-4 w-4 shrink-0 text-success" />
          ) : item.tone === 'danger' || item.tone === 'warning' ? (
            <AlertCircle
              className={[
                'mt-0.5 h-4 w-4 shrink-0',
                item.tone === 'danger' ? 'text-danger' : 'text-warning',
              ].join(' ')}
            />
          ) : (
            <Info className="mt-0.5 h-4 w-4 shrink-0 text-ink-muted" />
          )}
          <span className="flex-1 leading-snug text-[13px]">{item.message}</span>
          <button
            type="button"
            onClick={() => onDismiss(item.id)}
            aria-label="关闭提示"
            className="rounded p-0.5 text-ink-muted transition-colors hover:bg-hover hover:text-ink"
          >
            <X className="h-3.5 w-3.5" />
          </button>
        </div>
      ))}
    </div>
  );
}
