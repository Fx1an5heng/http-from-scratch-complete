import { useRef, type ChangeEvent, type FormEvent, type KeyboardEvent } from 'react';
import { ArrowUp, ImagePlus, RotateCcw, Square } from 'lucide-react';
import { ImageClassifyBar } from '@/components/chat/ImageClassifyBar';
import { Button } from '@/components/ui/Button';
import type { ImageUploadState } from '@/hooks/useImageClassify';
import { LIMITS, utf8ByteLength } from '@/lib/validation';
import type { SendShortcut } from '@/types/preferences';

interface ComposerProps {
  value: string;
  onChange: (value: string) => void;
  isStreaming: boolean;
  hasPendingTurn: boolean;
  imageEnabled: boolean;
  imageState: ImageUploadState;
  sendShortcut: SendShortcut;
  onSend: (text: string) => Promise<boolean>;
  onStop: () => void;
  onSelectImage: (file: File | null | undefined) => void;
  onRetryImage: () => void;
  onClearImage: () => void;
}

export function Composer({
  value,
  onChange,
  isStreaming,
  hasPendingTurn,
  imageEnabled,
  imageState,
  sendShortcut,
  onSend,
  onStop,
  onSelectImage,
  onRetryImage,
  onClearImage,
}: ComposerProps) {
  const fileInputRef = useRef<HTMLInputElement | null>(null);
  const textareaRef = useRef<HTMLTextAreaElement | null>(null);

  const byteCount = utf8ByteLength(value);
  const overLimit = byteCount > LIMITS.questionMaxBytes;
  const nearLimit = byteCount > LIMITS.questionMaxBytes * 0.8;

  // Dynamic rows attribute (CSP-safe: avoids inline style mutations)
  const lineCount = value.split('\n').length;
  const approxWrappedLines = Math.ceil(value.length / 64);
  const rows = Math.max(2, Math.min(7, Math.max(lineCount, approxWrappedLines)));

  const trimmed = value.trim();
  const willCompletePending = hasPendingTurn && trimmed.length === 0;
  const canSubmit = !isStreaming && !overLimit && (hasPendingTurn || trimmed.length > 0);

  const submit = async () => {
    if (!canSubmit) return;
    const text = value;
    const hadText = text.trim().length > 0;
    const ok = await onSend(text);
    if (ok && hadText) {
      onChange('');
    }
  };

  const handleFormSubmit = (event: FormEvent) => {
    event.preventDefault();
    void submit();
  };

  const handleKeyDown = (event: KeyboardEvent<HTMLTextAreaElement>) => {
    if (event.nativeEvent.isComposing) return;
    if (event.key !== 'Enter') return;

    if (sendShortcut === 'enter') {
      if (!event.shiftKey && !event.ctrlKey && !event.metaKey) {
        event.preventDefault();
        void submit();
      }
    } else if (event.ctrlKey || event.metaKey) {
      event.preventDefault();
      void submit();
    }
  };

  const handleFileChange = (event: ChangeEvent<HTMLInputElement>) => {
    const file = event.target.files?.[0];
    event.target.value = '';
    if (file) onSelectImage(file);
  };

  const handleAskAboutImage = (label: string, confidence: number) => {
    const pct = Math.round(confidence * 100);
    const snippet = `我刚上传了一张图片，MobileNetV2 分类结果是「${label}」（置信度 ${pct}%）。请介绍一下它的特点以及图像分类模型判断它的关键视觉特征。`;
    onChange(snippet);
    textareaRef.current?.focus();
  };

  return (
    <div className="shrink-0 bg-canvas px-3 pt-2 pb-4 sm:px-6 sm:pb-5">
      <div className="mx-auto w-full max-w-[760px]">
        <ImageClassifyBar
          state={imageState}
          onRetry={onRetryImage}
          onClear={onClearImage}
          onAskAboutResult={handleAskAboutImage}
        />

        {hasPendingTurn && !isStreaming ? (
          <div className="mb-2.5 flex flex-wrap items-center justify-between gap-2 rounded-xl border border-warning/35 bg-warning-soft px-3.5 py-2 text-xs text-warning">
            <span>上一条提问已保存但尚未完成模型回复，你可以点击继续取回，或直接输入新问题。</span>
            <Button variant="secondary" size="xs" onClick={() => void onSend('')}>
              <RotateCcw className="h-3 w-3" />
              继续获取回复
            </Button>
          </div>
        ) : null}

        <form
          onSubmit={handleFormSubmit}
          className={[
            'surface-card rounded-2xl border bg-surface transition-colors',
            overLimit
              ? 'border-danger'
              : 'border-border focus-within:border-border-strong',
          ].join(' ')}
        >
          <textarea
            ref={textareaRef}
            rows={rows}
            value={value}
            onChange={(e) => onChange(e.target.value)}
            onKeyDown={handleKeyDown}
            placeholder={
              hasPendingTurn
                ? '输入新问题，或留空点击「取回回复」继续上一条…'
                : '输入你想讨论的问题…'
            }
            aria-label="输入问题"
            className="block w-full resize-none bg-transparent px-4 pt-3.5 pb-2 text-sm leading-relaxed text-ink placeholder:text-ink-muted/75 focus:outline-none disabled:cursor-not-allowed"
          />

          <div className="flex items-center justify-between gap-2 px-3 pb-2.5">
            <div className="flex items-center gap-1.5">
              {imageEnabled ? (
                <>
                  <input
                    ref={fileInputRef}
                    type="file"
                    accept="image/jpeg,image/png,image/webp"
                    onChange={handleFileChange}
                    className="hidden"
                  />
                  <Button
                    variant="ghost"
                    size="xs"
                    onClick={() => fileInputRef.current?.click()}
                    title="上传图片（支持 JPG / PNG / WebP，最大 10 MB，大图自动优化）"
                  >
                    <ImagePlus className="h-4 w-4" />
                    <span className="hidden sm:inline">图片分类</span>
                  </Button>
                </>
              ) : null}

              <span className="hidden text-[11px] text-ink-muted sm:inline">
                {sendShortcut === 'enter'
                  ? 'Enter 发送 · Shift+Enter 换行'
                  : 'Ctrl/⌘+Enter 发送 · Enter 换行'}
              </span>
            </div>

            <div className="flex items-center gap-2.5">
              {nearLimit ? (
                <span
                  className={[
                    'font-mono text-[11px]',
                    overLimit ? 'font-semibold text-danger' : 'text-warning',
                  ].join(' ')}
                >
                  {byteCount} / {LIMITS.questionMaxBytes} B
                </span>
              ) : null}

              {isStreaming ? (
                <Button
                  key="composer-stop-btn"
                  type="button"
                  variant="danger"
                  size="sm"
                  onClick={(event) => {
                    event.preventDefault();
                    event.stopPropagation();
                    onStop();
                  }}
                  aria-label="停止生成"
                  className="rounded-xl"
                >
                  <Square className="h-3 w-3 fill-current" />
                  停止
                </Button>
              ) : (
                <Button
                  key="composer-submit-btn"
                  type="submit"
                  variant="primary"
                  size="sm"
                  disabled={!canSubmit}
                  aria-label={willCompletePending ? '继续获取回复' : '发送消息'}
                  className="rounded-xl"
                >
                  {willCompletePending ? (
                    <>
                      <RotateCcw className="h-3.5 w-3.5" />
                      取回回复
                    </>
                  ) : (
                    <>
                      <ArrowUp className="h-4 w-4" />
                      发送
                    </>
                  )}
                </Button>
              )}
            </div>
          </div>
        </form>

        <p className="mt-2 text-center text-[11px] text-ink-muted">
          AI 生成内容仅供参考，请核实重要信息。
        </p>
      </div>
    </div>
  );
}
