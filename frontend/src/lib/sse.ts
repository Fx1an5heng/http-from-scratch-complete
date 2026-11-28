import type { SseEvent } from '@/types/api';

/**
 * Incremental Server-Sent Events parser tailored for C++ HttpResponse::sendEvent()
 * Wire format: `event: <name>\ndata: <json>\n\n` (handles arbitrary TCP/chunk splits and CRLF).
 */
export class SseParser {
  private buffer = '';

  push(chunk: string): SseEvent[] {
    this.buffer += chunk;
    const events: SseEvent[] = [];

    for (;;) {
      const lfBoundary = this.buffer.indexOf('\n\n');
      const crlfBoundary = this.buffer.indexOf('\r\n\r\n');

      let boundary = -1;
      let separatorLength = 2;

      if (lfBoundary !== -1 && (crlfBoundary === -1 || lfBoundary < crlfBoundary)) {
        boundary = lfBoundary;
        separatorLength = 2;
      } else if (crlfBoundary !== -1) {
        boundary = crlfBoundary;
        separatorLength = 4;
      }

      if (boundary === -1) break;

      const rawFrame = this.buffer.slice(0, boundary);
      this.buffer = this.buffer.slice(boundary + separatorLength);

      const parsed = this.parseFrame(rawFrame);
      if (parsed) events.push(parsed);
    }

    return events;
  }

  flush(): SseEvent[] {
    const remaining = this.buffer.trim();
    this.buffer = '';
    if (!remaining) return [];
    const parsed = this.parseFrame(remaining);
    return parsed ? [parsed] : [];
  }

  private parseFrame(frame: string): SseEvent | null {
    const lines = frame.split(/\r?\n/);
    let eventName = '';
    const dataLines: string[] = [];

    for (const rawLine of lines) {
      if (!rawLine || rawLine.startsWith(':')) continue;
      if (rawLine.startsWith('event:')) {
        eventName = rawLine.slice(6).trim();
      } else if (rawLine.startsWith('data:')) {
        const value = rawLine.slice(5);
        dataLines.push(value.startsWith(' ') ? value.slice(1) : value);
      }
    }

    if (!eventName || dataLines.length === 0) {
      return null;
    }

    const rawJson = dataLines.join('\n');
    let parsed: Record<string, unknown>;
    try {
      const value: unknown = JSON.parse(rawJson);
      if (!value || typeof value !== 'object' || Array.isArray(value)) {
        throw new Error('SSE payload is not a JSON object');
      }
      parsed = value as Record<string, unknown>;
    } catch {
      throw new Error(`无法解析服务端流式事件 (${eventName})`);
    }

    switch (eventName) {
      case 'ready':
        return {
          event: 'ready',
          data: { model: typeof parsed.model === 'string' ? parsed.model : '' },
        };
      case 'delta':
        return {
          event: 'delta',
          data: { text: typeof parsed.text === 'string' ? parsed.text : '' },
        };
      case 'done':
        return {
          event: 'done',
          data: { answer: typeof parsed.answer === 'string' ? parsed.answer : '' },
        };
      case 'error':
        return {
          event: 'error',
          data: {
            error: typeof parsed.error === 'string' ? parsed.error : '模型生成失败',
            ...(typeof parsed.status === 'number' ? { status: parsed.status } : {}),
          },
        };
      default:
        return null;
    }
  }
}
