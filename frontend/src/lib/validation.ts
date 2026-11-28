const encoder = new TextEncoder();

/** Matches C++ backend std::string::size() UTF-8 byte checks in Api.h & ChatRoutes.cpp */
export function utf8ByteLength(value: string): number {
  return encoder.encode(value).length;
}

export const LIMITS = {
  usernameMin: 3,
  usernameMax: 32,
  passwordMin: 8,
  passwordMax: 128,
  titleMaxBytes: 200,
  questionMaxBytes: 4096,
  imageMaxBytes: 10 * 1024 * 1024,
  imagePayloadMaxBytes: 700_000,
  ttsMaxBytes: 16_384,
} as const;

export function validateUsername(username: string): string | null {
  if (!username) return '请输入用户名';
  if (username.length < LIMITS.usernameMin || username.length > LIMITS.usernameMax) {
    return `用户名长度需在 ${LIMITS.usernameMin}–${LIMITS.usernameMax} 个字符之间`;
  }
  if (!/^[a-z0-9_]+$/.test(username)) {
    return '用户名仅支持小写字母、数字和下划线';
  }
  return null;
}

export function validatePassword(password: string): string | null {
  if (!password) return '请输入密码';
  const bytes = utf8ByteLength(password);
  if (bytes < LIMITS.passwordMin || bytes > LIMITS.passwordMax) {
    return `密码长度需在 ${LIMITS.passwordMin}–${LIMITS.passwordMax} 字节之间`;
  }
  if (password.includes('\0')) {
    return '密码不能包含非法控制字符';
  }
  return null;
}

export function validateQuestion(question: string): string | null {
  const trimmed = question.trim();
  if (!trimmed) return '请输入问题内容';
  const bytes = utf8ByteLength(trimmed);
  if (bytes > LIMITS.questionMaxBytes) {
    return `问题内容不能超过 ${LIMITS.questionMaxBytes} 字节（当前 ${bytes} 字节）`;
  }
  return null;
}

export function buildConversationTitle(question: string): string {
  const normalized = question.trim().replace(/\s+/g, ' ');
  const chars = Array.from(normalized);
  let title = '';
  for (const ch of chars) {
    if (title.length >= 42) break;
    const candidate = title + ch;
    if (utf8ByteLength(candidate) > LIMITS.titleMaxBytes) break;
    title = candidate;
  }
  return title || '新对话';
}

export function validateImageFile(file: File): string | null {
  const isImage = file.type
    ? file.type === 'image/jpeg' || file.type === 'image/png' || file.type === 'image/webp'
    : /\.(jpe?g|png|webp)$/i.test(file.name);
  if (!isImage) {
    return '仅支持 JPG、PNG 或 WebP 格式图片';
  }
  if (file.size === 0) {
    return '所选图片文件为空';
  }
  if (file.size > LIMITS.imageMaxBytes) {
    return '图片大小不能超过 10 MB';
  }
  return null;
}
