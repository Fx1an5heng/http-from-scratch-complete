import type { RequestOptions, StudyApiClient } from '@/api/client';
import { ApiClientError, fromHttpStatus, toClientError } from '@/lib/errors';
import { SseParser } from '@/lib/sse';
import type {
  ConversationDetail,
  ConversationListResponse,
  CreateConversationInput,
  CreateConversationResponse,
  HealthProbeResult,
  ImageClassifyResult,
  MediaCapabilities,
  ModelsResponse,
  ReplyInput,
  ReplyResponse,
  StreamHandlers,
  StreamResult,
  TtsCreateResponse,
  TtsQueryResponse,
  UserProfile,
} from '@/types/api';

const DEFAULT_TIMEOUT_MS = 15_000;
const STREAM_TIMEOUT_MS = 120_000;

function combineSignals(external?: AbortSignal, timeoutMs?: number): {
  signal: AbortSignal;
  cleanup: () => void;
  didTimeout: () => boolean;
} {
  const controller = new AbortController();
  let timedOut = false;
  let timer: ReturnType<typeof setTimeout> | undefined;

  const onExternalAbort = () => {
    controller.abort(external?.reason);
  };

  if (external) {
    if (external.aborted) {
      controller.abort(external.reason);
    } else {
      external.addEventListener('abort', onExternalAbort, { once: true });
    }
  }

  if (timeoutMs && timeoutMs > 0) {
    timer = setTimeout(() => {
      timedOut = true;
      controller.abort(new Error('Request timed out'));
    }, timeoutMs);
  }

  return {
    signal: controller.signal,
    cleanup: () => {
      if (timer) clearTimeout(timer);
      external?.removeEventListener('abort', onExternalAbort);
    },
    didTimeout: () => timedOut,
  };
}

export class RealApiClient implements StudyApiClient {
  readonly mode = 'real' as const;
  readonly supportsRenameConversation = true;
  readonly supportsDeleteConversation = true;
  readonly supportsInPlaceRegenerate = true;

  private readonly basePath: string;

  constructor(basePath = '/api') {
    this.basePath = basePath.replace(/\/+$/, '');
  }

  private async requestJson<T>(
    path: string,
    init: { method: 'GET' | 'POST' | 'PATCH' | 'DELETE'; body?: unknown } = { method: 'GET' },
    options?: RequestOptions,
  ): Promise<{ data: T; requestId?: string; latencyMs: number }> {
    const started = performance.now();
    const { signal, cleanup, didTimeout } = combineSignals(
      options?.signal,
      options?.timeoutMs ?? DEFAULT_TIMEOUT_MS,
    );

    try {
      const headers: Record<string, string> = {
        Accept: 'application/json',
      };
      let body: string | undefined;
      if (init.method === 'POST' || init.method === 'PATCH') {
        headers['Content-Type'] = 'application/json';
        body = JSON.stringify(init.body ?? {});
      }

      const response = await fetch(`${this.basePath}${path}`, {
        method: init.method,
        headers,
        body,
        credentials: 'include',
        signal,
      });

      const requestId = response.headers.get('X-Request-ID') ?? undefined;
      const retryAfterHeader = response.headers.get('Retry-After');
      const rawText = await response.text();
      let payload: unknown = {};
      if (rawText) {
        try {
          payload = JSON.parse(rawText);
        } catch {
          payload = { error: rawText.trim() };
        }
      }

      if (!response.ok) {
        const message =
          payload && typeof payload === 'object' && 'error' in payload && typeof (payload as { error: unknown }).error === 'string'
            ? (payload as { error: string }).error
            : undefined;
        throw fromHttpStatus(response.status, message, { requestId, retryAfterHeader });
      }

      return {
        data: payload as T,
        requestId,
        latencyMs: Math.round(performance.now() - started),
      };
    } catch (error) {
      if (didTimeout()) {
        throw new ApiClientError({
          kind: 'timeout',
          message: '请求超时，请检查网络连接或稍后重试',
          retryable: true,
        });
      }
      throw toClientError(error);
    } finally {
      cleanup();
    }
  }

  async probeHealth(options?: RequestOptions): Promise<HealthProbeResult> {
    const started = performance.now();
    const { signal, cleanup } = combineSignals(options?.signal, options?.timeoutMs ?? 2500);
    try {
      const response = await fetch('/healthz', {
        method: 'GET',
        credentials: 'include',
        signal,
      });
      const text = (await response.text()).trim();
      const latencyMs = Math.round(performance.now() - started);
      if (response.ok && text === 'ok') {
        return { ok: true, latencyMs, detail: `C++ HTTP Server 响应正常 (${latencyMs} ms)` };
      }
      return { ok: false, latencyMs, detail: `健康检查异常 (HTTP ${response.status})` };
    } catch {
      return {
        ok: false,
        latencyMs: Math.round(performance.now() - started),
        detail: '未检测到可连接的 C++ 后端 (/healthz)',
      };
    } finally {
      cleanup();
    }
  }

  async getAuthConfig(options?: RequestOptions): Promise<{ invite_required: boolean }> {
    try {
      return (await this.requestJson<{ invite_required: boolean }>('/auth-config', { method: 'GET' }, options)).data;
    } catch {
      return { invite_required: false };
    }
  }

  async me(options?: RequestOptions): Promise<UserProfile> {
    return (await this.requestJson<UserProfile>('/me', { method: 'GET' }, options)).data;
  }

  async register(
    username: string,
    password: string,
    inviteCode?: string,
    options?: RequestOptions,
  ): Promise<UserProfile> {
    const body: Record<string, string> = { username, password };
    if (inviteCode && inviteCode.trim()) body.invite_code = inviteCode.trim();
    return (
      await this.requestJson<UserProfile>('/register', { method: 'POST', body }, options)
    ).data;
  }

  async login(username: string, password: string, options?: RequestOptions): Promise<UserProfile> {
    return (
      await this.requestJson<UserProfile>('/login', { method: 'POST', body: { username, password } }, options)
    ).data;
  }

  async logout(options?: RequestOptions): Promise<{ signed_out: boolean }> {
    return (await this.requestJson<{ signed_out: boolean }>('/logout', { method: 'POST', body: {} }, options)).data;
  }

  async getModels(options?: RequestOptions): Promise<ModelsResponse> {
    return (await this.requestJson<ModelsResponse>('/models', { method: 'GET' }, options)).data;
  }

  async getMediaCapabilities(options?: RequestOptions): Promise<MediaCapabilities> {
    return (await this.requestJson<MediaCapabilities>('/media', { method: 'GET' }, options)).data;
  }

  async listConversations(
    cursor?: string | null,
    limit = 30,
    options?: RequestOptions,
  ): Promise<ConversationListResponse> {
    const params = new URLSearchParams();
    params.set('limit', String(limit));
    if (cursor) params.set('after', cursor);
    return (
      await this.requestJson<ConversationListResponse>(`/conversations?${params.toString()}`, { method: 'GET' }, options)
    ).data;
  }

  async createConversation(
    input: CreateConversationInput,
    options?: RequestOptions,
  ): Promise<CreateConversationResponse> {
    const body: Record<string, string> = {
      title: input.title,
      question: input.question,
    };
    if (input.model) body.model = input.model;
    return (await this.requestJson<CreateConversationResponse>('/conversations', { method: 'POST', body }, options))
      .data;
  }

  async getConversation(
    id: string,
    after?: number,
    limit = 100,
    options?: RequestOptions,
  ): Promise<ConversationDetail> {
    const params = new URLSearchParams();
    params.set('limit', String(limit));
    if (after !== undefined && after > 0) params.set('after', String(after));
    return (
      await this.requestJson<ConversationDetail>(
        `/conversations/${encodeURIComponent(id)}?${params.toString()}`,
        { method: 'GET' },
        options,
      )
    ).data;
  }

  async reply(id: string, input: ReplyInput, options?: RequestOptions): Promise<ReplyResponse> {
    const body: Record<string, string> = {};
    if (input.question) body.question = input.question;
    if (input.model) body.model = input.model;
    return (
      await this.requestJson<ReplyResponse>(
        `/conversations/${encodeURIComponent(id)}/reply`,
        { method: 'POST', body },
        { ...options, timeoutMs: options?.timeoutMs ?? STREAM_TIMEOUT_MS },
      )
    ).data;
  }

  private async consumeSseEndpoint(
    path: string,
    body: Record<string, string>,
    handlers: StreamHandlers,
    options?: RequestOptions,
  ): Promise<StreamResult> {
    const started = performance.now();
    const { signal, cleanup, didTimeout } = combineSignals(
      options?.signal,
      options?.timeoutMs ?? STREAM_TIMEOUT_MS,
    );

    let reader: ReadableStreamDefaultReader<Uint8Array> | undefined;
    try {
      const response = await fetch(`${this.basePath}${path}`, {
        method: 'POST',
        headers: {
          'Content-Type': 'application/json',
          Accept: 'text/event-stream',
        },
        body: JSON.stringify(body),
        credentials: 'include',
        signal,
      });

      const requestId = response.headers.get('X-Request-ID') ?? undefined;
      const retryAfterHeader = response.headers.get('Retry-After');

      if (!response.ok) {
        const rawText = await response.text();
        let message: string | undefined;
        try {
          const parsed: unknown = JSON.parse(rawText);
          if (parsed && typeof parsed === 'object' && 'error' in parsed && typeof (parsed as { error: unknown }).error === 'string') {
            message = (parsed as { error: string }).error;
          }
        } catch {
          message = rawText.trim() || undefined;
        }
        throw fromHttpStatus(response.status, message, { requestId, retryAfterHeader });
      }

      if (!response.body) {
        throw new ApiClientError({
          kind: 'server',
          message: '当前浏览器不支持流式读取响应体',
          requestId,
          retryable: true,
        });
      }

      reader = response.body.getReader();
      const decoder = new TextDecoder();
      const parser = new SseParser();

      let activeModel: string | undefined;
      let accumulated = '';
      let finalAnswer: string | undefined;
      let completed = false;

      const processEvents = (events: ReturnType<SseParser['push']>) => {
        for (const evt of events) {
          if (evt.event === 'ready') {
            activeModel = evt.data.model;
            handlers.onReady?.(evt.data.model);
          } else if (evt.event === 'delta') {
            accumulated += evt.data.text;
            handlers.onDelta(evt.data.text);
          } else if (evt.event === 'done') {
            completed = true;
            finalAnswer = evt.data.answer || accumulated;
            handlers.onDone?.(finalAnswer);
          } else if (evt.event === 'error') {
            if (typeof evt.data.status === 'number' && evt.data.status >= 400) {
              throw fromHttpStatus(evt.data.status, evt.data.error || undefined, { requestId });
            }
            throw new ApiClientError({
              kind: 'server',
              message: evt.data.error || '模型流式生成失败',
              detail: evt.data.error,
              requestId,
              retryable: true,
            });
          }
        }
      };

      for (;;) {
        const { done, value } = await reader.read();
        if (done) break;
        const chunk = decoder.decode(value, { stream: true });
        processEvents(parser.push(chunk));
      }

      const trailing = decoder.decode();
      if (trailing) processEvents(parser.push(trailing));
      processEvents(parser.flush());

      if (!completed) {
        throw new ApiClientError({
          kind: 'server',
          message: '模型流式响应提前中断，内容未写入数据库，请重试',
          requestId,
          retryable: true,
        });
      }

      return {
        answer: finalAnswer ?? accumulated,
        model: activeModel,
        requestId,
        latencyMs: Math.round(performance.now() - started),
      };
    } catch (error) {
      if (didTimeout()) {
        throw new ApiClientError({
          kind: 'timeout',
          message: '模型生成超时，请稍后重试',
          retryable: true,
        });
      }
      throw toClientError(error);
    } finally {
      cleanup();
      if (reader) {
        await reader.cancel().catch(() => undefined);
      }
    }
  }

  async streamReply(
    id: string,
    input: ReplyInput,
    handlers: StreamHandlers,
    options?: RequestOptions,
  ): Promise<StreamResult> {
    const body: Record<string, string> = {};
    if (input.question) body.question = input.question;
    if (input.model) body.model = input.model;
    return this.consumeSseEndpoint(
      `/conversations/${encodeURIComponent(id)}/stream`,
      body,
      handlers,
      options,
    );
  }

  async renameConversation(
    id: string,
    title: string,
    options?: RequestOptions,
  ): Promise<{ conversation_id: string; title: string }> {
    return (
      await this.requestJson<{ conversation_id: string; title: string }>(
        `/conversations/${encodeURIComponent(id)}`,
        { method: 'PATCH', body: { title } },
        options,
      )
    ).data;
  }

  async deleteConversation(id: string, options?: RequestOptions): Promise<{ deleted: boolean }> {
    return (
      await this.requestJson<{ deleted: boolean }>(
        `/conversations/${encodeURIComponent(id)}`,
        { method: 'DELETE' },
        options,
      )
    ).data;
  }

  async regenerateLastReply(
    id: string,
    model: string | undefined,
    handlers: StreamHandlers,
    options?: RequestOptions,
  ): Promise<StreamResult> {
    const body: Record<string, string> = {};
    if (model) body.model = model;
    return this.consumeSseEndpoint(
      `/conversations/${encodeURIComponent(id)}/regenerate`,
      body,
      handlers,
      options,
    );
  }

  async classifyImage(base64: string, options?: RequestOptions): Promise<ImageClassifyResult> {
    return (
      await this.requestJson<ImageClassifyResult>(
        '/classify',
        { method: 'POST', body: { base64 } },
        { ...options, timeoutMs: options?.timeoutMs ?? 20_000 },
      )
    ).data;
  }

  async createTtsTask(text: string, options?: RequestOptions): Promise<TtsCreateResponse> {
    return (await this.requestJson<TtsCreateResponse>('/tts', { method: 'POST', body: { text } }, options)).data;
  }

  async queryTtsTask(taskId: string, options?: RequestOptions): Promise<TtsQueryResponse> {
    return (
      await this.requestJson<TtsQueryResponse>(`/tts/${encodeURIComponent(taskId)}`, { method: 'GET' }, options)
    ).data;
  }
}
