import { AlertCircle, Loader2, RotateCcw, Sparkles, X } from 'lucide-react';
import { Button } from '@/components/ui/Button';
import type { ImageUploadState } from '@/hooks/useImageClassify';

interface ImageClassifyBarProps {
  state: ImageUploadState;
  onRetry: () => void;
  onClear: () => void;
  onAskAboutResult: (label: string, confidence: number) => void;
}

export function ImageClassifyBar({
  state,
  onRetry,
  onClear,
  onAskAboutResult,
}: ImageClassifyBarProps) {
  if (state.phase === 'idle') return null;

  const isBusy = state.phase === 'reading' || state.phase === 'uploading';
  const confidencePct = state.result ? Math.round(state.result.confidence * 100) : 0;
  const isLowConfidence = Boolean(state.result && state.result.confidence < 0.5);

  return (
    <div
      className="animate-fade-up mb-2.5 flex flex-wrap items-center gap-3 rounded-2xl border border-border bg-surface p-2.5 text-xs surface-card"
      aria-label="图片分类状态"
    >
      {state.previewUrl ? (
        <img
          src={state.previewUrl}
          alt="待分类图片预览"
          className="h-12 w-12 shrink-0 rounded-xl border border-border bg-subtle object-cover"
        />
      ) : (
        <div className="flex h-12 w-12 shrink-0 items-center justify-center rounded-xl border border-border bg-subtle text-ink-muted">
          <AlertCircle className="h-5 w-5 text-danger" />
        </div>
      )}

      <div className="min-w-0 flex-1">
        <div className="flex items-center gap-2">
          <p className="truncate font-medium text-ink">{state.fileName}</p>
          <span className="shrink-0 text-[10px] text-ink-muted">MobileNetV2 ONNX</span>
        </div>

        {isBusy ? (
          <p className="mt-1 flex items-center gap-1.5 text-ink-secondary">
            <Loader2 className="h-3.5 w-3.5 animate-spin text-accent-ink" />
            {state.phase === 'reading' ? '正在读取本地图片…' : '正在上传并推理分类…'}
          </p>
        ) : null}

        {state.phase === 'done' && state.result && state.displayLabel ? (
          <div className="mt-1 space-y-1">
            <div className="flex flex-wrap items-center gap-2">
              <span className="font-semibold text-ink">{state.displayLabel}</span>
              <span className="font-mono text-[11px] text-ink-secondary">
                置信度 {confidencePct}%
              </span>
              {isLowConfidence ? (
                <span className="text-[11px] text-warning">置信度偏低，可换一张主体更清晰的图片</span>
              ) : null}
            </div>
            <progress
              className="confidence-meter block w-full max-w-[220px]"
              max={100}
              value={confidencePct}
              data-low={isLowConfidence ? 'true' : 'false'}
              aria-label={`识别置信度 ${confidencePct}%`}
            />
          </div>
        ) : null}

        {state.phase === 'error' && state.errorMessage ? (
          <p className="mt-1 flex items-center gap-1 text-danger">
            <AlertCircle className="h-3.5 w-3.5 shrink-0" />
            <span>{state.errorMessage}</span>
          </p>
        ) : null}
      </div>

      <div className="flex shrink-0 items-center gap-1.5">
        {state.phase === 'done' && state.result && state.displayLabel ? (
          <Button
            variant="secondary"
            size="xs"
            onClick={() => onAskAboutResult(state.displayLabel!, state.result!.confidence)}
          >
            <Sparkles className="h-3 w-3 text-accent-ink" />
            围绕此图提问
          </Button>
        ) : null}
        {state.phase === 'error' && state.retryable ? (
          <Button variant="secondary" size="xs" onClick={onRetry}>
            <RotateCcw className="h-3 w-3" />
            重试
          </Button>
        ) : null}
        <Button
          variant="ghost"
          size="xs"
          onClick={onClear}
          aria-label={isBusy ? '取消图片上传' : '清除图片'}
        >
          <X className="h-3.5 w-3.5" />
          {isBusy ? '取消' : '清除'}
        </Button>
      </div>
    </div>
  );
}
