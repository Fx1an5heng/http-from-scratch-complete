import { describe, expect, it } from 'vitest';
import { fromHttpStatus, toClientError } from '@/lib/errors';

describe('API error mapping', () => {
  it('maps 429 with Retry-After and X-Request-ID', () => {
    const err = fromHttpStatus(429, 'Rate limit exceeded', {
      requestId: 'req-42',
      retryAfterHeader: '15',
    });
    expect(err.kind).toBe('rate_limited');
    expect(err.retryAfterSeconds).toBe(15);
    expect(err.requestId).toBe('req-42');
    expect(err.retryable).toBe(true);
    expect(err.message).toContain('15 秒');
  });

  it('maps 401/409/503/504 to distinct actionable kinds', () => {
    expect(fromHttpStatus(401, 'Sign in required').kind).toBe('unauthorized');
    expect(fromHttpStatus(409, 'Conversation changed while the model was running').kind).toBe('conflict');
    expect(fromHttpStatus(503, 'Service Unavailable').kind).toBe('server');
    expect(fromHttpStatus(504, 'Upstream request timed out').kind).toBe('timeout');
  });

  it('maps AbortError and network TypeError cleanly', () => {
    expect(toClientError(new DOMException('aborted', 'AbortError')).kind).toBe('aborted');
    expect(toClientError(new TypeError('Failed to fetch')).kind).toBe('network');
  });
});
