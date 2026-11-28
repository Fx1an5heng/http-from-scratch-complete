import { useEffect, useRef, useState } from 'react';
import {
  AlertTriangle,
  ArrowDown,
  Clock,
  Loader2,
  RefreshCw,
  RotateCcw,
  WifiOff,
  X,
} from 'lucide-react';
import { MarkdownContent } from '@/components/chat/MarkdownContent';
import { MessageItem } from '@/components/chat/MessageItem';
import { getModelLabel } from '@/components/chat/ModelSelector';
import { WelcomeScreen } from '@/components/chat/WelcomeScreen';
import { Badge } from '@/components/ui/Badge';
import { Button } from '@/components/ui/Button';
import type { TtsState } from '@/hooks/useTts';
import type { ApiClientError } from '@/lib/errors';
import type { ApiMode, ChatMessage, MediaCapabilities } from '@/types/api';

interface MessageListProps {
  username: string;
  apiMode: ApiMode;
  models: string[];
  media: MediaCapabilities;
  ttsAvailable: boolean;
  activeId: string | null;
  messages: ChatMessage[];
  loadingMessages: boolean;
  optimisticUserText: string | null;
  isStreaming: boolean;
  streamStage: 'idle' | 'connecting' | 'streaming';
  streamContent: string;
  streamModel?: string;
  chatError: ApiClientError | null;
  canRetryError: boolean;
  codeWrap: boolean;
  supportsInPlaceRegenerate: boolean;
  ttsState: TtsState;
  onSelectStarterPrompt: (prompt: string) => void;
  onRegenerate: (seqNo: number) => void;
  onSpeak: (seqNo: number, text: string) => void;
  onStopSpeak: () => void;
  onRetryError: () => void;
  onRefreshConversation: () => void;
  onDismissError: () => void;
}

export function MessageList({
  username,
  apiMode,
  models,
  media,
  ttsAvailable,
  activeId,
  messages,
  loadingMessages,
  optimisticUserText,
  isStreaming,
  streamStage,
  streamContent,
  streamModel,
  chatError,
  canRetryError,
  codeWrap,
  supportsInPlaceRegenerate,
  ttsState,
  onSelectStarterPrompt,
  onRegenerate,
  onSpeak,
  onStopSpeak,
  onRetryError,
  onRefreshConversation,
  onDismissError,
}: MessageListProps) {
  const scrollRef = useRef<HTMLDivElement | null>(null);
  const pinnedToBottomRef = useRef(true);
  const [showScrollBottom, setShowScrollBottom] = useState(false);
  const [rateLimitCountdown, setRateLimitCountdown] = useState(0);

  // Live countdown when backend returns 429 + Retry-After
  useEffect(() => {
    if (chatError?.kind === 'rate_limited' && chatError.retryAfterSeconds) {
      setRateLimitCountdown(chatError.retryAfterSeconds);
      const timer = setInterval(() => {
        setRateLimitCountdown((prev) => (prev <= 1 ? 0 : prev - 1));
      }, 1000);
      return () => clearInterval(timer);
    }
    setRateLimitCountdown(0);
    return undefined;
  }, [chatError]);

  const handleScroll = () => {
    const el = scrollRef.current;
    if (!el) return;
    const distance = el.scrollHeight - el.scrollTop - el.clientHeight;
    const nearBottom = distance < 96;
    pinnedToBottomRef.current = nearBottom;
    setShowScrollBottom(!nearBottom && (messages.length > 0 || isStreaming));
  };

  const scrollToBottom = (behavior: ScrollBehavior = 'smooth') => {
    const el = scrollRef.current;
    if (!el) return;
    el.scrollTo({ top: el.scrollHeight, behavior });
    pinnedToBottomRef.current = true;
    setShowScrollBottom(false);
  };

  // Auto-scroll instantly when user stays pinned near bottom (avoids mid-smooth-scroll jitter)
  useEffect(() => {
    if (!pinnedToBottomRef.current) return;
    const frame = requestAnimationFrame(() => {
      if (scrollRef.current && pinnedToBottomRef.current) {
        scrollRef.current.scrollTop = scrollRef.current.scrollHeight;
        setShowScrollBottom(false);
      }
    });
    return () => cancelAnimationFrame(frame);
  }, [messages.length, loadingMessages, optimisticUserText, streamContent, chatError]);

  // Reset scroll pin on switching conversations
  useEffect(() => {
    pinnedToBottomRef.current = true;
    setShowScrollBottom(false);
    const frame = requestAnimationFrame(() => {
      if (scrollRef.current) {
        scrollRef.current.scrollTop = scrollRef.current.scrollHeight;
      }
    });
    return () => cancelAnimationFrame(frame);
  }, [activeId]);

  const isEmpty = !activeId && messages.length === 0 && !optimisticUserText && !isStreaming;

  let lastAssistantSeq = -1;
  for (let i = messages.length - 1; i >= 0; i--) {
    if (messages[i].role === 'assistant') {
      lastAssistantSeq = messages[i].seq_no;
      break;
    }
  }

  return (
    <div className="relative flex min-h-0 flex-1 flex-col">
      <div
        ref={scrollRef}
        onScroll={handleScroll}
        className="flex flex-1 flex-col overflow-y-auto"
      >
        {loadingMessages ? (
          <div className="mx-auto w-full max-w-[760px] space-y-6 px-4 py-10 sm:px-6">
            <div className="ml-auto h-12 w-2/3 animate-pulse rounded-2xl bg-hover/80" />
            <div className="flex gap-3">
              <div className="h-7 w-7 shrink-0 animate-pulse rounded-lg bg-hover/80" />
              <div className="flex-1 space-y-2.5">
                <div className="h-4 w-1/3 animate-pulse rounded bg-hover/80" />
                <div className="h-4 w-full animate-pulse rounded bg-hover/70" />
                <div className="h-4 w-5/6 animate-pulse rounded bg-hover/70" />
                <div className="h-24 w-full animate-pulse rounded-xl bg-hover/60" />
              </div>
            </div>
          </div>
        ) : isEmpty ? (
          <WelcomeScreen
            username={username}
            apiMode={apiMode}
            models={models}
            media={media}
            onSelectPrompt={onSelectStarterPrompt}
          />
        ) : (
          <div className="mx-auto w-full max-w-[760px] space-y-7 px-4 pt-7 pb-12 sm:px-6">
            {messages.map((msg) => (
              <MessageItem
                key={`${msg.seq_no}-${msg.role}`}
                message={msg}
                isLatestAssistant={msg.role === 'assistant' && msg.seq_no === lastAssistantSeq}
                codeWrap={codeWrap}
                isStreaming={isStreaming}
                supportsInPlaceRegenerate={supportsInPlaceRegenerate}
                showDiagnostics={apiMode === 'mock'}
                ttsEnabled={ttsAvailable}
                ttsState={ttsState}
                onRegenerate={onRegenerate}
                onSpeak={onSpeak}
                onStopSpeak={onStopSpeak}
              />
            ))}

            {/* Optimistic pending follow-up user turn before DB commit */}
            {optimisticUserText ? (
              <article className="flex flex-col items-end" aria-label="发送中的用户消息">
                <div className="max-w-[88%] rounded-2xl rounded-br-md border border-border bg-user-bubble px-4 py-3 text-sm leading-relaxed text-ink sm:max-w-[80%]">
                  <p className="m-0 whitespace-pre-wrap break-words">{optimisticUserText}</p>
                </div>
              </article>
            ) : null}

            {/* Live SSE streaming output */}
            {isStreaming ? (
              <article className="animate-fade-up flex items-start gap-0 sm:gap-4" aria-live="polite">
                <div
                  aria-hidden="true"
                  className="mt-0.5 hidden h-7 w-7 shrink-0 items-center justify-center rounded-lg border border-accent/35 bg-accent-soft font-mono text-[11px] font-bold text-accent-ink sm:flex"
                >
                  &gt;_
                </div>
                <div className="min-w-0 flex-1">
                  <div className="mb-1.5 flex items-center gap-2">
                    <span
                      aria-hidden="true"
                      className="inline-flex h-5 w-5 items-center justify-center rounded-md border border-accent/35 bg-accent-soft font-mono text-[10px] font-bold text-accent-ink sm:hidden"
                    >
                      &gt;_
                    </span>
                    <span className="text-xs font-semibold text-ink">研习助手</span>
                    {streamModel ? (
                      <Badge tone="accent" className="text-[10px]">
                        {getModelLabel(streamModel)}
                      </Badge>
                    ) : null}
                    <span className="inline-flex items-center gap-1 text-[11px] text-ink-muted">
                      <Loader2 className="h-3 w-3 animate-spin" />
                      {streamStage === 'connecting' ? '正在建立流式连接…' : '正在流式生成…'}
                    </span>
                  </div>

                  {streamContent ? (
                    <MarkdownContent content={streamContent} codeWrap={codeWrap} streaming />
                  ) : (
                    <div className="space-y-2 py-1">
                      <div className="h-3.5 w-3/4 animate-pulse rounded bg-hover/80" />
                      <div className="h-3.5 w-1/2 animate-pulse rounded bg-hover/65" />
                    </div>
                  )}
                </div>
              </article>
            ) : null}

            {/* Structured Error Banner */}
            {chatError ? (
              <div
                role="alert"
                className="animate-fade-up rounded-2xl border border-danger/30 bg-danger-soft p-4 text-sm text-ink"
              >
                <div className="flex items-start gap-3">
                  {chatError.kind === 'network' ? (
                    <WifiOff className="mt-0.5 h-4 w-4 shrink-0 text-danger" />
                  ) : chatError.kind === 'rate_limited' || chatError.kind === 'timeout' ? (
                    <Clock className="mt-0.5 h-4 w-4 shrink-0 text-danger" />
                  ) : (
                    <AlertTriangle className="mt-0.5 h-4 w-4 shrink-0 text-danger" />
                  )}
                  <div className="min-w-0 flex-1">
                    <div className="flex flex-wrap items-center gap-2">
                      <p className="font-semibold text-danger">
                        {chatError.kind === 'rate_limited'
                          ? '触发接口限流（429）'
                          : chatError.kind === 'conflict'
                            ? '对话状态冲突（409）'
                            : chatError.kind === 'timeout'
                              ? '请求响应超时'
                              : chatError.kind === 'network'
                                ? '网络连接异常'
                                : '请求未完成'}
                      </p>
                      {apiMode === 'mock' && chatError.requestId ? (
                        <span className="font-mono text-[11px] text-ink-muted">
                          X-Request-ID: {chatError.requestId}
                        </span>
                      ) : null}
                    </div>
                    <p className="mt-1 text-xs leading-relaxed text-ink-secondary">
                      {chatError.message}
                    </p>

                    <div className="mt-3 flex flex-wrap items-center gap-2">
                      {chatError.kind === 'conflict' && activeId ? (
                        <Button variant="secondary" size="xs" onClick={onRefreshConversation}>
                          <RefreshCw className="h-3 w-3" />
                          刷新最新历史
                        </Button>
                      ) : null}

                      {canRetryError && chatError.kind !== 'conflict' ? (
                        <Button
                          variant="secondary"
                          size="xs"
                          disabled={rateLimitCountdown > 0}
                          onClick={onRetryError}
                        >
                          <RotateCcw className="h-3 w-3" />
                          {rateLimitCountdown > 0
                            ? `${rateLimitCountdown}s 后可重试`
                            : '重试本次请求'}
                        </Button>
                      ) : null}
                    </div>
                  </div>
                  <button
                    type="button"
                    onClick={onDismissError}
                    aria-label="关闭错误提示"
                    className="rounded-md p-1 text-ink-muted hover:bg-hover hover:text-ink"
                  >
                    <X className="h-4 w-4" />
                  </button>
                </div>
              </div>
            ) : null}
          </div>
        )}
      </div>

      {/* Floating Scroll to Bottom Button */}
      {showScrollBottom ? (
        <div className="pointer-events-none absolute right-0 bottom-3 left-0 flex justify-center">
          <button
            type="button"
            onClick={() => scrollToBottom('smooth')}
            aria-label="回到底部"
            className="animate-fade-up surface-popover pointer-events-auto inline-flex items-center gap-1.5 rounded-full border border-border bg-surface px-3.5 py-1.5 text-xs font-medium text-ink transition-colors hover:border-border-strong hover:bg-hover"
          >
            <ArrowDown className="h-3.5 w-3.5" />
            回到底部
          </button>
        </div>
      ) : null}
    </div>
  );
}
