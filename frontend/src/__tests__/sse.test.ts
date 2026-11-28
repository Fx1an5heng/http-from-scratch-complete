import { describe, expect, it } from 'vitest';
import { SseParser } from '@/lib/sse';

describe('SseParser', () => {
  it('parses chunked ready/delta/done events across arbitrary TCP boundaries', () => {
    const parser = new SseParser();

    expect(parser.push('event: rea')).toEqual([]);
    expect(parser.push('dy\ndata: {"model":"deep')).toEqual([]);
    expect(parser.push('seek"}\n\nevent: delta\ndata: {"text":"你好"}\n')).toEqual([
      { event: 'ready', data: { model: 'deepseek' } },
    ]);
    expect(parser.push('\nevent: delta\r\ndata: {"text":"世界"}\r\n\r\n')).toEqual([
      { event: 'delta', data: { text: '你好' } },
      { event: 'delta', data: { text: '世界' } },
    ]);
    expect(parser.push('event: done\ndata: {"answer":"你好世界"}\n\n')).toEqual([
      { event: 'done', data: { answer: '你好世界' } },
    ]);
    expect(parser.flush()).toEqual([]);
  });

  it('parses error events and rejects malformed JSON payloads', () => {
    const parser = new SseParser();
    expect(parser.push('event: error\ndata: {"error":"Upstream request timed out"}\n\n')).toEqual([
      { event: 'error', data: { error: 'Upstream request timed out' } },
    ]);

    expect(() => parser.push('event: delta\ndata: {not-json}\n\n')).toThrow();
  });

  it('ignores comment keep-alive frames and unknown events', () => {
    const parser = new SseParser();
    expect(parser.push(': ping\n\nevent: custom\ndata: {"ok":true}\n\n')).toEqual([]);
  });
});
