import { useCallback, useEffect, useRef, useState } from 'react';
import type { StudyApiClient } from '@/api/client';
import { isApiClientError, toClientError, type ApiClientError } from '@/lib/errors';
import { buildConversationTitle } from '@/lib/validation';
import type {
  ChatMessage,
  ConversationSummary,
  MediaCapabilities,
} from '@/types/api';

interface UseChatOptions {
  client: StudyApiClient;
  enabled: boolean;
  preferredModel: string;
  onSessionExpired: (reason?: string) => void;
  onToast: (message: string, tone?: 'neutral' | 'success' | 'warning' | 'danger') => void;
  onReplyComplete?: (seqNo: number, content: string) => void;
}

export function useChat({
  client,
  enabled,
  preferredModel,
  onSessionExpired,
  onToast,
  onReplyComplete,
}: UseChatOptions) {
  const [conversations, setConversations] = useState<ConversationSummary[]>([]);
  const [nextConversationCursor, setNextConversationCursor] = useState<string | null>(null);
  const [loadingConversations, setLoadingConversations] = useState(false);
  const [loadingMoreConversations, setLoadingMoreConversations] = useState(false);

  const [activeId, setActiveId] = useState<string | null>(null);
  const [activeTitle, setActiveTitle] = useState<string>('新对话');
  const [messages, setMessages] = useState<ChatMessage[]>([]);
  const [loadingMessages, setLoadingMessages] = useState(false);

  const [models, setModels] = useState<string[]>([]);
  const [defaultModel, setDefaultModel] = useState<string>('');
  const [selectedModel, setSelectedModel] = useState<string>('');
  const [media, setMedia] = useState<MediaCapabilities>({ image: false, speech: false });

  const [isStreaming, setIsStreaming] = useState(false);
  const [streamStage, setStreamStage] = useState<'idle' | 'connecting' | 'streaming'>('idle');
  const [streamContent, setStreamContent] = useState('');
  const [streamModel, setStreamModel] = useState<string | undefined>(undefined);
  const [optimisticUserText, setOptimisticUserText] = useState<string | null>(null);
  const [chatError, setChatError] = useState<ApiClientError | null>(null);

  const abortRef = useRef<AbortController | null>(null);
  const preferredModelRef = useRef(preferredModel);
  preferredModelRef.current = preferredModel;
  const onReplyCompleteRef = useRef(onReplyComplete);
  onReplyCompleteRef.current = onReplyComplete;
  const messagesRef = useRef<ChatMessage[]>(messages);
  messagesRef.current = messages;
  const selectSeqRef = useRef(0);
  const lastSubmissionRef = useRef<{
    conversationId: string;
    question?: string;
    model?: string;
    mode: 'normal' | 'regenerate';
  } | null>(null);

  const handleError = useCallback(
    (error: unknown, fallback?: string): ApiClientError => {
      const parsed = toClientError(error, fallback);
      if (parsed.kind === 'unauthorized') {
        onSessionExpired(parsed.message);
      }
      return parsed;
    },
    [onSessionExpired],
  );

  const bumpConversationToTop = useCallback((convId: string, title?: string) => {
    setConversations((prev) => {
      const existing = prev.find((c) => c.conversation_id === convId);
      const nextItem: ConversationSummary = {
        conversation_id: convId,
        title: title ?? existing?.title ?? '新对话',
      };
      return [nextItem, ...prev.filter((c) => c.conversation_id !== convId)];
    });
  }, []);

  const resetAll = useCallback(() => {
    selectSeqRef.current += 1;
    abortRef.current?.abort();
    abortRef.current = null;
    setConversations([]);
    setNextConversationCursor(null);
    setActiveId(null);
    setActiveTitle('新对话');
    setMessages([]);
    messagesRef.current = [];
    setModels([]);
    setDefaultModel('');
    setSelectedModel('');
    setMedia({ image: false, speech: false });
    setIsStreaming(false);
    setStreamStage('idle');
    setStreamContent('');
    setStreamModel(undefined);
    setOptimisticUserText(null);
    setChatError(null);
    lastSubmissionRef.current = null;
  }, []);

  const fetchAllMessages = useCallback(
    async (id: string) => {
      const first = await client.getConversation(id, 0, 100);
      const collected = [...first.messages];
      let cursor = first.next_after;
      while (cursor !== null) {
        const nextPage = await client.getConversation(id, cursor, 100);
        collected.push(...nextPage.messages);
        cursor = nextPage.next_after;
      }
      return {
        conversation_id: first.conversation_id,
        title: first.title,
        model: first.model,
        messages: collected,
      };
    },
    [client],
  );

  const bootstrap = useCallback(async () => {
    setLoadingConversations(true);
    setChatError(null);
    try {
      const [convPage, modelData, mediaData] = await Promise.all([
        client.listConversations(null, 30),
        client.getModels(),
        client.getMediaCapabilities(),
      ]);
      setConversations(convPage.conversations);
      setNextConversationCursor(convPage.next_after);
      setModels(modelData.model_options);
      setDefaultModel(modelData.default);
      const preferred = preferredModelRef.current;
      const chosen =
        preferred && modelData.model_options.includes(preferred)
          ? preferred
          : modelData.default || modelData.model_options[0] || '';
      setSelectedModel(chosen);
      setMedia(mediaData);
    } catch (error) {
      const parsed = handleError(error, '初始化工作区失败');
      if (parsed.kind !== 'unauthorized') {
        setChatError(parsed);
      }
    } finally {
      setLoadingConversations(false);
    }
  }, [client, handleError]);

  useEffect(() => {
    if (!enabled) {
      resetAll();
      return;
    }
    void bootstrap();
  }, [enabled, bootstrap, resetAll]);

  const loadMoreConversations = useCallback(async () => {
    if (!nextConversationCursor || loadingMoreConversations) return;
    setLoadingMoreConversations(true);
    try {
      const page = await client.listConversations(nextConversationCursor, 30);
      setConversations((prev) => {
        const existing = new Set(prev.map((c) => c.conversation_id));
        const added = page.conversations.filter((c) => !existing.has(c.conversation_id));
        return [...prev, ...added];
      });
      setNextConversationCursor(page.next_after);
    } catch (error) {
      const parsed = handleError(error, '加载更多历史对话失败');
      if (parsed.kind !== 'unauthorized') {
        onToast(parsed.message, 'danger');
      }
    } finally {
      setLoadingMoreConversations(false);
    }
  }, [client, nextConversationCursor, loadingMoreConversations, handleError, onToast]);

  const selectConversation = useCallback(
    async (id: string) => {
      if (isStreaming) {
        onToast('正在生成回复，请先停止或等待本轮完成', 'warning');
        return;
      }
      const seq = ++selectSeqRef.current;
      setLoadingMessages(true);
      setChatError(null);
      setOptimisticUserText(null);
      try {
        const detail = await fetchAllMessages(id);
        if (seq !== selectSeqRef.current) return;
        setActiveId(detail.conversation_id);
        setActiveTitle(detail.title);
        setMessages(detail.messages);
        messagesRef.current = detail.messages;
        if (detail.model && models.includes(detail.model)) {
          setSelectedModel(detail.model);
        }
      } catch (error) {
        if (seq !== selectSeqRef.current) return;
        const parsed = handleError(error, '读取会话历史失败');
        if (parsed.kind !== 'unauthorized') {
          setChatError(parsed);
        }
      } finally {
        if (seq === selectSeqRef.current) {
          setLoadingMessages(false);
        }
      }
    },
    [isStreaming, fetchAllMessages, models, handleError, onToast],
  );

  const startNewConversation = useCallback(() => {
    if (isStreaming) {
      onToast('请先停止当前生成再新建对话', 'warning');
      return;
    }
    selectSeqRef.current += 1;
    setLoadingMessages(false);
    setActiveId(null);
    setActiveTitle('新对话');
    setMessages([]);
    messagesRef.current = [];
    setOptimisticUserText(null);
    setChatError(null);
    lastSubmissionRef.current = null;
    const preferred = preferredModelRef.current;
    const chosen =
      preferred && models.includes(preferred)
        ? preferred
        : defaultModel || models[0] || '';
    if (chosen) setSelectedModel(chosen);
  }, [isStreaming, models, defaultModel, onToast]);

  const stopGeneration = useCallback(() => {
    if (!abortRef.current) return;
    abortRef.current.abort();
    abortRef.current = null;
  }, []);

  const runStreamTurn = useCallback(
    async (
      convId: string,
      questionForTurn: string | undefined,
      modelToUse: string | undefined,
      mode: 'normal' | 'regenerate' = 'normal',
      existingController?: AbortController,
    ): Promise<boolean> => {
      if (existingController?.signal.aborted) {
        setIsStreaming(false);
        setStreamStage('idle');
        return false;
      }

      const controller = existingController ?? new AbortController();
      abortRef.current = controller;
      lastSubmissionRef.current = {
        conversationId: convId,
        question: questionForTurn,
        model: modelToUse,
        mode,
      };

      const priorCount = messagesRef.current.length;
      const priorLastContent = messagesRef.current[messagesRef.current.length - 1]?.content;

      setIsStreaming(true);
      setStreamStage('connecting');
      setStreamContent('');
      setStreamModel(modelToUse);
      setChatError(null);
      if (questionForTurn) {
        setOptimisticUserText(questionForTurn);
      }

      const applyRefreshed = (
        refreshed: Awaited<ReturnType<typeof fetchAllMessages>>,
        meta?: { requestId?: string; latencyMs?: number; model?: string },
      ) => {
        const enriched = refreshed.messages.map((msg, idx) =>
          idx === refreshed.messages.length - 1 && msg.role === 'assistant'
            ? {
                ...msg,
                requestId: meta?.requestId ?? msg.requestId,
                latencyMs: meta?.latencyMs ?? msg.latencyMs,
                model: meta?.model ?? modelToUse ?? msg.model,
                isMock: client.mode === 'mock',
              }
            : msg,
        );
        setMessages(enriched);
        messagesRef.current = enriched;
        setActiveTitle(refreshed.title);
        bumpConversationToTop(convId, refreshed.title);
        if (refreshed.model && models.includes(refreshed.model)) {
          setSelectedModel(refreshed.model);
        }
        setOptimisticUserText(null);
        setStreamContent('');
        const lastAssistant = enriched[enriched.length - 1];
        if (lastAssistant?.role === 'assistant' && lastAssistant.content) {
          onReplyCompleteRef.current?.(lastAssistant.seq_no, lastAssistant.content);
        }
      };

      try {
        const handlers = {
          onReady: (resolvedModel: string) => {
            setStreamStage('streaming');
            if (resolvedModel) setStreamModel(resolvedModel);
          },
          onDelta: (chunk: string) => {
            setStreamStage('streaming');
            setStreamContent((prev) => prev + chunk);
          },
        };

        const result =
          mode === 'regenerate'
            ? await client.regenerateLastReply(convId, modelToUse, handlers, { signal: controller.signal })
            : await client.streamReply(
                convId,
                {
                  ...(questionForTurn ? { question: questionForTurn } : {}),
                  ...(modelToUse ? { model: modelToUse } : {}),
                },
                handlers,
                { signal: controller.signal },
              );

        const refreshed = await fetchAllMessages(convId);
        applyRefreshed(refreshed, {
          requestId: result.requestId,
          latencyMs: result.latencyMs,
          model: result.model,
        });
        return true;
      } catch (error) {
        const parsed = handleError(error, '生成回复失败');
        if (parsed.kind === 'aborted') {
          onToast('已停止本次生成，未写入残缺回复', 'neutral');
          setOptimisticUserText(null);
          setStreamContent('');
          return false;
        }
        if (parsed.kind === 'unauthorized') {
          setOptimisticUserText(null);
          setStreamContent('');
          return false;
        }

        const recoverableStatus =
          parsed.status !== 400 &&
          parsed.status !== 409 &&
          parsed.status !== 429 &&
          parsed.status !== 503 &&
          parsed.status !== 504;

        if (recoverableStatus && !controller.signal.aborted) {
          try {
            const refreshed = await fetchAllMessages(convId);
            const lastMsg = refreshed.messages[refreshed.messages.length - 1];
            const normalCommitted =
              mode === 'normal' &&
              refreshed.messages.length > priorCount &&
              lastMsg?.role === 'assistant';
            const regenCommitted =
              mode === 'regenerate' &&
              refreshed.messages.length === priorCount &&
              lastMsg?.role === 'assistant' &&
              lastMsg.content !== priorLastContent;
            if (normalCommitted || regenCommitted) {
              applyRefreshed(refreshed);
              return true;
            }
          } catch {
            // Fall through to optional non-streaming fallback or error display.
          }

          if (
            mode === 'normal' &&
            client.mode === 'real' &&
            (!parsed.status || parsed.status === 502) &&
            !controller.signal.aborted
          ) {
            try {
              await client.reply(
                convId,
                {
                  ...(questionForTurn ? { question: questionForTurn } : {}),
                  ...(modelToUse ? { model: modelToUse } : {}),
                },
                { signal: controller.signal },
              );
              const recovered = await fetchAllMessages(convId);
              applyRefreshed(recovered);
              return true;
            } catch (fallbackError) {
              const fallbackParsed = handleError(fallbackError, '生成回复失败');
              if (fallbackParsed.kind === 'aborted') {
                onToast('已停止本次生成，未写入残缺回复', 'neutral');
              } else if (fallbackParsed.kind !== 'unauthorized') {
                setChatError(fallbackParsed);
              }
              setOptimisticUserText(null);
              setStreamContent('');
              return false;
            }
          }
        }

        setChatError(parsed);
        setOptimisticUserText(null);
        setStreamContent('');
        return false;
      } finally {
        if (abortRef.current === controller) {
          abortRef.current = null;
        }
        setIsStreaming(false);
        setStreamStage('idle');
      }
    },
    [client, fetchAllMessages, bumpConversationToTop, models, handleError, onToast],
  );

  const hasPendingUserTurn = messages.length > 0 && messages[messages.length - 1].role === 'user';

  const sendMessage = useCallback(
    async (rawInput: string) => {
      if (isStreaming) return false;
      selectSeqRef.current += 1;
      const trimmed = rawInput.trim();
      const modelToUse = selectedModel || defaultModel || undefined;

      // Case 1: Empty input on an unanswered user turn -> resume generating reply for the pending turn
      if (activeId && hasPendingUserTurn && !trimmed) {
        return runStreamTurn(activeId, undefined, modelToUse, 'normal');
      }

      if (!trimmed) return false;

      // Case 2: Brand-new conversation (atomic create + first user message, then stream reply with empty question)
      if (!activeId) {
        const controller = new AbortController();
        abortRef.current = controller;
        setChatError(null);
        setIsStreaming(true);
        setStreamStage('connecting');
        const title = buildConversationTitle(trimmed);
        try {
          const created = await client.createConversation(
            {
              title,
              question: trimmed,
              ...(modelToUse ? { model: modelToUse } : {}),
            },
            { signal: controller.signal },
          );
          const initialMessages: ChatMessage[] = [{ seq_no: 1, role: 'user', content: trimmed }];
          setActiveId(created.conversation_id);
          setActiveTitle(title);
          setConversations((prev) => [{ conversation_id: created.conversation_id, title }, ...prev]);
          setMessages(initialMessages);
          messagesRef.current = initialMessages;

          if (controller.signal.aborted) {
            if (abortRef.current === controller) abortRef.current = null;
            setIsStreaming(false);
            setStreamStage('idle');
            onToast('已停止本次生成，未写入残缺回复', 'neutral');
            return true;
          }

          await runStreamTurn(created.conversation_id, undefined, modelToUse, 'normal', controller);
          // First user question was already persisted to DB, so clearing composer is accurate.
          return true;
        } catch (error) {
          if (abortRef.current === controller) abortRef.current = null;
          setIsStreaming(false);
          setStreamStage('idle');
          const parsed = handleError(error, '创建对话失败');
          if (parsed.kind === 'aborted') {
            onToast('已取消本次发送', 'neutral');
          } else if (parsed.kind !== 'unauthorized') {
            setChatError(parsed);
          }
          return false;
        }
      }

      // Case 3: Follow-up turn on an existing conversation (works whether previous turn was answered or stopped)
      // Return false on failure so Composer preserves the user's unsent draft.
      return runStreamTurn(activeId, trimmed, modelToUse, 'normal');
    },
    [
      isStreaming,
      selectedModel,
      defaultModel,
      activeId,
      hasPendingUserTurn,
      client,
      runStreamTurn,
      handleError,
      onToast,
    ],
  );

  const retryLastFailedTurn = useCallback(async (): Promise<boolean> => {
    if (isStreaming) return false;
    const last = lastSubmissionRef.current;
    if (last && last.mode === 'regenerate' && activeId === last.conversationId) {
      return runStreamTurn(last.conversationId, undefined, last.model ?? selectedModel, 'regenerate');
    }
    if (activeId && hasPendingUserTurn) {
      return runStreamTurn(activeId, undefined, selectedModel || defaultModel || undefined, 'normal');
    }
    if (last) {
      return runStreamTurn(last.conversationId, last.question, last.model ?? selectedModel, last.mode);
    }
    return false;
  }, [isStreaming, activeId, hasPendingUserTurn, selectedModel, defaultModel, runStreamTurn]);

  const regenerateAssistantReply = useCallback(
    async (assistantMessageSeq: number) => {
      if (!activeId || isStreaming) return;
      const modelToUse = selectedModel || defaultModel || undefined;
      const isLastMessage = messages.length > 0 && messages[messages.length - 1].seq_no === assistantMessageSeq;

      if (client.supportsInPlaceRegenerate && isLastMessage) {
        await runStreamTurn(activeId, undefined, modelToUse, 'regenerate');
        return;
      }

      const idx = messages.findIndex((m) => m.seq_no === assistantMessageSeq);
      if (idx <= 0) return;
      let userPrompt: string | undefined;
      for (let i = idx - 1; i >= 0; i--) {
        if (messages[i].role === 'user') {
          userPrompt = messages[i].content;
          break;
        }
      }
      if (!userPrompt) return;
      await runStreamTurn(activeId, userPrompt, modelToUse, 'normal');
    },
    [activeId, isStreaming, selectedModel, defaultModel, messages, client.supportsInPlaceRegenerate, runStreamTurn],
  );

  const renameConversation = useCallback(
    async (id: string, nextTitle: string) => {
      if (!client.supportsRenameConversation) {
        onToast('当前后端未启用重命名接口', 'warning');
        return false;
      }
      try {
        const updated = await client.renameConversation(id, nextTitle);
        setConversations((prev) =>
          prev.map((c) => (c.conversation_id === id ? { ...c, title: updated.title } : c)),
        );
        if (activeId === id) setActiveTitle(updated.title);
        onToast(client.mode === 'mock' ? '已重命名会话（Mock 模式）' : '已重命名会话', 'success');
        return true;
      } catch (error) {
        const parsed = handleError(error, '重命名失败');
        if (parsed.kind !== 'unauthorized') onToast(parsed.message, 'danger');
        return false;
      }
    },
    [client, activeId, handleError, onToast],
  );

  const deleteConversation = useCallback(
    async (id: string) => {
      if (!client.supportsDeleteConversation) {
        onToast('当前后端未启用删除接口', 'warning');
        return false;
      }
      try {
        await client.deleteConversation(id);
        setConversations((prev) => prev.filter((c) => c.conversation_id !== id));
        if (activeId === id) {
          selectSeqRef.current += 1;
          setActiveId(null);
          setActiveTitle('新对话');
          setMessages([]);
          messagesRef.current = [];
          setChatError(null);
        }
        onToast(client.mode === 'mock' ? '已删除会话（Mock 模式）' : '已删除会话', 'neutral');
        return true;
      } catch (error) {
        const parsed = handleError(error, '删除会话失败');
        if (parsed.kind !== 'unauthorized') onToast(parsed.message, 'danger');
        return false;
      }
    },
    [client, activeId, handleError, onToast],
  );

  const refreshActiveConversation = useCallback(async () => {
    if (!activeId) return;
    await selectConversation(activeId);
  }, [activeId, selectConversation]);

  const dismissChatError = useCallback(() => {
    setChatError(null);
  }, []);

  return {
    conversations,
    nextConversationCursor,
    loadingConversations,
    loadingMoreConversations,
    activeId,
    activeTitle,
    messages,
    loadingMessages,
    models,
    defaultModel,
    selectedModel,
    setSelectedModel,
    media,
    isStreaming,
    streamStage,
    streamContent,
    streamModel,
    optimisticUserText,
    chatError,
    hasPendingUserTurn,
    canRetryError: Boolean(chatError?.retryable && (hasPendingUserTurn || lastSubmissionRef.current)),
    isUnauthorizedError: isApiClientError(chatError) && chatError.kind === 'unauthorized',
    bootstrap,
    loadMoreConversations,
    selectConversation,
    startNewConversation,
    sendMessage,
    stopGeneration,
    retryLastFailedTurn,
    regenerateAssistantReply,
    renameConversation,
    deleteConversation,
    refreshActiveConversation,
    dismissChatError,
  };
}
