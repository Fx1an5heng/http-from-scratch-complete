import { useState } from 'react';
import {
  Check,
  Copy,
  Loader2,
  RefreshCw,
  Square,
  Volume2,
  AlertCircle,
} from 'lucide-react';
import { MarkdownContent } from '@/components/chat/MarkdownContent';
import { getModelLabel } from '@/components/chat/ModelSelector';
import { Badge } from '@/components/ui/Badge';
import type { TtsState } from '@/hooks/useTts';
import type { ChatMessage } from '@/types/api';

interface MessageItemProps {
  message: ChatMessage;
  isLatestAssistant: boolean;
  codeWrap: boolean;
  isStreaming: boolean;
  supportsInPlaceRegenerate: boolean;
  showDiagnostics: boolean;
  ttsEnabled: boolean;
  ttsState: TtsState;
  onRegenerate: (seqNo: number) => void;
  onSpeak: (seqNo: number, text: string) => void;
  onStopSpeak: () => void;
}

export function MessageItem({
  message,
  isLatestAssistant,
  codeWrap,
  isStreaming,
  supportsInPlaceRegenerate,
  showDiagnostics,
  ttsEnabled,
  ttsState,
  onRegenerate,
  onSpeak,
  onStopSpeak,
}: MessageItemProps) {
  const [copied, setCopied] = useState(false);

  const handleCopy = async () => {
    try {
      await navigator.clipboard.writeText(message.content);
      setCopied(true);
      setTimeout(() => setCopied(false), 1600);
    } catch {
      // Clipboard fallback ignored if blocked.
    }
  };

  if (message.role === 'user') {
    return (
      <article className="group flex flex-col items-end" aria-label="用户消息">
        <div className="max-w-[88%] rounded-2xl rounded-br-md border border-border bg-user-bubble px-4 py-3 text-sm leading-relaxed text-ink sm:max-w-[80%]">
          <p className="m-0 whitespace-pre-wrap break-words">{message.content}</p>
        </div>
        <div className="mt-1 flex items-center gap-2 pr-1 opacity-0 transition-opacity group-hover:opacity-100 focus-within:opacity-100">
          <button
            type="button"
            onClick={() => void handleCopy()}
            className="inline-flex items-center gap-1 rounded-md px-1.5 py-0.5 text-[11px] text-ink-muted hover:bg-hover hover:text-ink"
          >
            {copied ? <Check className="h-3 w-3 text-success" /> : <Copy className="h-3 w-3" />}
            {copied ? '已复制' : '复制'}
          </button>
        </div>
      </article>
    );
  }

  const isThisTts = ttsState.activeSeqNo === message.seq_no;

  return (
    <article className="group flex items-start gap-0 sm:gap-4" aria-label="AI 助手回复">
      <div
        aria-hidden="true"
        className="mt-0.5 hidden h-7 w-7 shrink-0 items-center justify-center rounded-lg border border-border bg-surface font-mono text-[11px] font-bold text-accent-ink sm:flex"
      >
        &gt;_
      </div>

      <div className="min-w-0 flex-1">
        <div className="mb-1.5 flex flex-wrap items-center gap-2">
          <span
            aria-hidden="true"
            className="inline-flex h-5 w-5 items-center justify-center rounded-md border border-border bg-surface font-mono text-[10px] font-bold text-accent-ink sm:hidden"
          >
            &gt;_
          </span>
          <span className="text-xs font-semibold text-ink">研习助手</span>
          {message.model ? (
            <Badge tone="neutral" className="text-[10px]">
              {getModelLabel(message.model)}
            </Badge>
          ) : null}
          {message.isMock ? (
            <Badge tone="warning" className="text-[10px]">
              Mock
            </Badge>
          ) : null}
          {showDiagnostics && message.latencyMs ? (
            <span className="font-mono text-[11px] text-ink-muted">
              {(message.latencyMs / 1000).toFixed(2)}s
            </span>
          ) : null}
        </div>

        <MarkdownContent content={message.content} codeWrap={codeWrap} />

        {/* TTS Inline Player / Status */}
        {isThisTts && ttsState.status === 'ready' && ttsState.audioUrl ? (
          <div className="mt-3 flex flex-wrap items-center gap-2.5 rounded-xl border border-border bg-subtle px-3 py-2">
            <Volume2 className="h-4 w-4 shrink-0 text-accent-ink" />
            <audio
              controls
              autoPlay
              src={ttsState.audioUrl}
              className="h-8 max-w-full flex-1"
            />
            <button
              type="button"
              onClick={onStopSpeak}
              className="text-xs text-ink-muted hover:text-ink"
            >
              关闭
            </button>
          </div>
        ) : null}

        {isThisTts && ttsState.status === 'error' && ttsState.errorMessage ? (
          <div className="mt-2.5 flex items-center gap-2 rounded-lg border border-danger/30 bg-danger-soft px-3 py-1.5 text-xs text-danger">
            <AlertCircle className="h-3.5 w-3.5 shrink-0" />
            <span>{ttsState.errorMessage}</span>
          </div>
        ) : null}

        {/* Action Toolbar */}
        <div className="mt-2.5 flex flex-wrap items-center gap-1 text-ink-muted">
          <button
            type="button"
            onClick={() => void handleCopy()}
            className="inline-flex items-center gap-1.5 rounded-lg px-2 py-1 text-xs transition-colors hover:bg-hover hover:text-ink"
          >
            {copied ? (
              <>
                <Check className="h-3.5 w-3.5 text-success" />
                <span className="text-success">已复制</span>
              </>
            ) : (
              <>
                <Copy className="h-3.5 w-3.5" />
                <span>复制</span>
              </>
            )}
          </button>

          {isLatestAssistant ? (
            <button
              type="button"
              disabled={isStreaming}
              onClick={() => onRegenerate(message.seq_no)}
              title={
                supportsInPlaceRegenerate
                  ? '使用当前模型重新生成并替换本条回复'
                  : '使用上一个问题发起新一轮回复'
              }
              className="inline-flex items-center gap-1.5 rounded-lg px-2 py-1 text-xs transition-colors hover:bg-hover hover:text-ink disabled:cursor-not-allowed disabled:opacity-45"
            >
              <RefreshCw className="h-3.5 w-3.5" />
              <span>{supportsInPlaceRegenerate ? '重新生成' : '重新提问'}</span>
            </button>
          ) : null}

          {ttsEnabled ? (
            isThisTts && ttsState.status === 'speaking' ? (
              <button
                type="button"
                onClick={onStopSpeak}
                className="inline-flex items-center gap-1.5 rounded-lg px-2 py-1 text-xs text-accent-ink transition-colors hover:bg-hover"
              >
                <Volume2 className="h-3.5 w-3.5 animate-pulse" />
                <span>朗读中… 停止</span>
                <Square className="h-2.5 w-2.5 fill-current" />
              </button>
            ) : isThisTts && ttsState.status === 'synthesizing' ? (
              <button
                type="button"
                onClick={onStopSpeak}
                className="inline-flex items-center gap-1.5 rounded-lg px-2 py-1 text-xs text-accent-ink transition-colors hover:bg-hover"
              >
                <Loader2 className="h-3.5 w-3.5 animate-spin" />
                <span>云端合成中… 取消</span>
                <Square className="h-2.5 w-2.5 fill-current" />
              </button>
            ) : (
              <button
                type="button"
                onClick={() => onSpeak(message.seq_no, message.content)}
                className="inline-flex items-center gap-1.5 rounded-lg px-2 py-1 text-xs transition-colors hover:bg-hover hover:text-ink"
              >
                <Volume2 className="h-3.5 w-3.5" />
                <span>语音朗读</span>
              </button>
            )
          ) : null}

          {showDiagnostics && message.requestId ? (
            <span
              className="ml-auto hidden font-mono text-[10px] text-ink-muted/80 sm:inline"
              title="请求追踪 ID（仅 Mock / 调试模式显示）"
            >
              ID: {message.requestId}
            </span>
          ) : null}
        </div>
      </div>
    </article>
  );
}
