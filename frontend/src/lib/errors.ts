export type ApiErrorKind =
  | 'unauthorized'
  | 'forbidden'
  | 'not_found'
  | 'conflict'
  | 'payload_too_large'
  | 'rate_limited'
  | 'timeout'
  | 'network'
  | 'aborted'
  | 'server'
  | 'bad_request'
  | 'unsupported';

export interface ApiErrorOptions {
  status?: number;
  kind: ApiErrorKind;
  message: string;
  detail?: string;
  requestId?: string;
  retryAfterSeconds?: number;
  retryable?: boolean;
}

export class ApiClientError extends Error {
  readonly status?: number;
  readonly kind: ApiErrorKind;
  readonly detail?: string;
  readonly requestId?: string;
  readonly retryAfterSeconds?: number;
  readonly retryable: boolean;

  constructor(options: ApiErrorOptions) {
    super(options.message);
    this.name = 'ApiClientError';
    this.status = options.status;
    this.kind = options.kind;
    this.detail = options.detail;
    this.requestId = options.requestId;
    this.retryAfterSeconds = options.retryAfterSeconds;
    this.retryable = options.retryable ?? false;
  }
}

export function isApiClientError(value: unknown): value is ApiClientError {
  return value instanceof ApiClientError;
}

const BACKEND_MESSAGE_MAP: Array<[RegExp, string]> = [
  [/Invalid username or password/i, '用户名或密码错误，请重新核对'],
  [/Invalid invite code/i, '邀请码无效或已过期，请联系站长获取正确邀请码'],
  [/Username is already registered/i, '该用户名已被注册，请换一个用户名或直接登录'],
  [/Sign in required/i, '登录状态已过期，请重新登录'],
  [/Origin is not allowed/i, '当前前端来源未被服务端允许，请检查 HTTP_ORIGIN / HTTP_CORS_ORIGINS 配置'],
  [/Daily AI quota reached/i, '今日对话额度已用完，请明天再试或切换 Mock 体验'],
  [/Daily TTS quota reached/i, '今日云端语音合成额度已用完，可在设置中切换为极速本地朗读'],
  [/Rate limit exceeded/i, '请求过于频繁，请稍后再试'],
  [/Database temporarily unavailable/i, '数据库连接池繁忙或不可用，请稍后重试'],
  [/Redis temporarily unavailable/i, 'Redis 会话与限流服务暂时不可用，请稍后重试'],
  [/No AI model is configured/i, '服务端尚未配置可用 AI 模型，请检查环境变量或切换到 Mock 模式'],
  [/Unknown model option/i, '所选模型在当前服务端不可用，请切换其他模型'],
  [/Conversation not found/i, '对话不存在或无权访问'],
  [/Conversation changed while the model was running/i, '该对话在生成期间发生了并发更新，请刷新历史后继续'],
  [/Complete the outstanding turn first/i, '上一条提问尚未生成回复，请点击「继续获取回复」完成当前轮次'],
  [/A new question is required/i, '请输入新的问题内容'],
  [/Upstream request timed out/i, '上游 AI 模型响应超时，请稍后重试'],
  [/Upstream service declined/i, '上游模型服务暂时拒绝了本次请求，请稍后重试'],
  [/Model returned no usable answer/i, '模型返回的内容格式异常，未写入历史，请重试'],
  [/Model stream ended before completion/i, '模型流式输出提前中断，未写入残缺内容，请重试'],
  [/Stream was interrupted/i, '已停止生成'],
  [/Image model is not configured/i, '服务端尚未配置 MobileNetV2 ONNX 图像模型'],
  [/Speech is not configured/i, '服务端尚未配置百度 TTS 语音合成服务'],
  [/Expected a valid bounded JPEG or PNG image/i, '图片格式或尺寸不符合要求，请更换常见 JPG / PNG 图片重试'],
];

export function translateBackendError(raw?: string): string | undefined {
  if (!raw) return undefined;
  for (const [pattern, localized] of BACKEND_MESSAGE_MAP) {
    if (pattern.test(raw)) return localized;
  }
  return raw;
}

export function fromHttpStatus(
  status: number,
  rawMessage?: string,
  meta?: { requestId?: string; retryAfterHeader?: string | null },
): ApiClientError {
  const retryAfterParsed = meta?.retryAfterHeader ? Number.parseInt(meta.retryAfterHeader, 10) : NaN;
  const retryAfterSeconds = Number.isFinite(retryAfterParsed) && retryAfterParsed > 0 ? retryAfterParsed : undefined;
  const localized = translateBackendError(rawMessage);

  if (status === 401) {
    return new ApiClientError({
      status,
      kind: 'unauthorized',
      message: localized ?? '登录状态已失效，请重新登录',
      detail: rawMessage,
      requestId: meta?.requestId,
      retryable: false,
    });
  }
  if (status === 403) {
    return new ApiClientError({
      status,
      kind: 'forbidden',
      message: localized ?? '当前请求被拒绝（403）',
      detail: rawMessage,
      requestId: meta?.requestId,
      retryable: false,
    });
  }
  if (status === 404) {
    return new ApiClientError({
      status,
      kind: 'not_found',
      message: localized ?? '请求的资源不存在（404）',
      detail: rawMessage,
      requestId: meta?.requestId,
      retryable: false,
    });
  }
  if (status === 408) {
    return new ApiClientError({
      status,
      kind: 'timeout',
      message: localized ?? '请求接收超时（408），请检查网络后重试',
      detail: rawMessage,
      requestId: meta?.requestId,
      retryable: true,
    });
  }
  if (status === 409) {
    return new ApiClientError({
      status,
      kind: 'conflict',
      message: localized ?? '操作存在状态冲突（409），请刷新后重试',
      detail: rawMessage,
      requestId: meta?.requestId,
      retryable: true,
    });
  }
  if (status === 413) {
    return new ApiClientError({
      status,
      kind: 'payload_too_large',
      message: localized ?? '请求体超出服务端 1 MiB 限制（413）',
      detail: rawMessage,
      requestId: meta?.requestId,
      retryable: false,
    });
  }
  if (status === 429) {
    const suffix = retryAfterSeconds ? `（约 ${retryAfterSeconds} 秒后可重试）` : '';
    return new ApiClientError({
      status,
      kind: 'rate_limited',
      message: (localized ?? '请求过于频繁，请稍后重试') + suffix,
      detail: rawMessage,
      requestId: meta?.requestId,
      retryAfterSeconds,
      retryable: true,
    });
  }
  if (status === 504) {
    return new ApiClientError({
      status,
      kind: 'timeout',
      message: localized ?? '上游模型响应超时（504），请稍后重试',
      detail: rawMessage,
      requestId: meta?.requestId,
      retryable: true,
    });
  }
  if (status >= 500) {
    return new ApiClientError({
      status,
      kind: 'server',
      message:
        localized ??
        (status === 503
          ? '服务端工作队列繁忙或依赖暂时不可用（503），请稍后重试'
          : `服务端处理异常（${status}），请稍后重试`),
      detail: rawMessage,
      requestId: meta?.requestId,
      retryable: true,
    });
  }
  return new ApiClientError({
    status,
    kind: 'bad_request',
    message: localized ?? `请求参数无效（${status}）`,
    detail: rawMessage,
    requestId: meta?.requestId,
    retryable: false,
  });
}

export function toClientError(error: unknown, fallback = '请求失败，请稍后重试'): ApiClientError {
  if (isApiClientError(error)) return error;
  if (error instanceof DOMException && error.name === 'AbortError') {
    return new ApiClientError({
      kind: 'aborted',
      message: '请求已取消',
      retryable: false,
    });
  }
  if (error instanceof TypeError) {
    return new ApiClientError({
      kind: 'network',
      message: '无法连接后端服务，请检查网络、C++ 服务是否启动，或在设置中切换至 Mock 演示模式',
      detail: error.message,
      retryable: true,
    });
  }
  if (error instanceof Error) {
    return new ApiClientError({
      kind: 'server',
      message: translateBackendError(error.message) ?? error.message ?? fallback,
      detail: error.message,
      retryable: true,
    });
  }
  return new ApiClientError({
    kind: 'server',
    message: fallback,
    retryable: true,
  });
}
