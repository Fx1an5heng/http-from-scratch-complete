import { describe, expect, it } from 'vitest';
import {
  buildConversationTitle,
  LIMITS,
  utf8ByteLength,
  validateImageFile,
  validatePassword,
  validateQuestion,
  validateUsername,
} from '@/lib/validation';

describe('validation rules matching C++ backend', () => {
  it('validates usernames matching [a-z0-9_]{3,32}', () => {
    expect(validateUsername('demo_learner')).toBeNull();
    expect(validateUsername('ab')).not.toBeNull();
    expect(validateUsername('BadUser')).not.toBeNull();
    expect(validateUsername('user-name')).not.toBeNull();
    expect(validateUsername('a'.repeat(33))).not.toBeNull();
  });

  it('validates passwords by UTF-8 byte length (8..128)', () => {
    expect(validatePassword('secret123')).toBeNull();
    expect(validatePassword('short')).not.toBeNull();
    expect(validatePassword('中'.repeat(43))).not.toBeNull(); // 129 UTF-8 bytes
    expect(validatePassword('bad\0pass123')).not.toBeNull();
  });

  it('counts UTF-8 bytes accurately and enforces 4096-byte question limit', () => {
    expect(utf8ByteLength('你好')).toBe(6);
    expect(validateQuestion('解释 Muduo EventLoop')).toBeNull();
    expect(validateQuestion('   ')).not.toBeNull();
    expect(validateQuestion('汉'.repeat(1366))).not.toBeNull(); // 4098 bytes > 4096
  });

  it('truncates conversation titles safely within 200 UTF-8 bytes', () => {
    const title = buildConversationTitle('这是一个很长的中文技术问题'.repeat(10));
    expect(utf8ByteLength(title)).toBeLessThanOrEqual(LIMITS.titleMaxBytes);
    expect(title.length).toBeLessThanOrEqual(42);
  });

  it('validates image file type and 10 MB size bound', () => {
    const valid = new File([new Uint8Array(1024)], 'cat.jpg', { type: 'image/jpeg' });
    const validWebp = new File([new Uint8Array(2048)], 'photo.webp', { type: 'image/webp' });
    const badType = new File([new Uint8Array(1024)], 'doc.pdf', { type: 'application/pdf' });
    const tooLarge = new File([new Uint8Array(LIMITS.imageMaxBytes + 1)], 'huge.png', {
      type: 'image/png',
    });
    expect(validateImageFile(valid)).toBeNull();
    expect(validateImageFile(validWebp)).toBeNull();
    expect(validateImageFile(badType)).not.toBeNull();
    expect(validateImageFile(tooLarge)).not.toBeNull();
  });
});
