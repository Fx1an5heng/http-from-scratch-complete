import { act, useState } from 'react';
import { createRoot } from 'react-dom/client';
import { describe, expect, it, vi } from 'vitest';
import { Composer } from '@/components/chat/Composer';
import { SseParser } from '@/lib/sse';
import type { ImageUploadState } from '@/hooks/useImageClassify';

const IDLE_IMAGE: ImageUploadState = {
  phase: 'idle',
  fileName: '',
  previewUrl: null,
  result: null,
  displayLabel: null,
  errorMessage: null,
  retryable: false,
};

describe('Composer stop-button regression & SSE status parsing', () => {
  it('clicking Stop while streaming with hasPendingTurn=true never triggers form submit', async () => {
    (globalThis as unknown as { IS_REACT_ACT_ENVIRONMENT: boolean }).IS_REACT_ACT_ENVIRONMENT = true;
    const container = document.createElement('div');
    document.body.appendChild(container);
    const root = createRoot(container);

    const onSend = vi.fn(async () => true);
    const onStopSpy = vi.fn();

    function Harness() {
      const [streaming, setStreaming] = useState(true);
      const [value, setValue] = useState('');
      return (
        <Composer
          value={value}
          onChange={setValue}
          isStreaming={streaming}
          hasPendingTurn={true}
          imageEnabled={false}
          imageState={IDLE_IMAGE}
          sendShortcut="enter"
          onSend={onSend}
          onStop={() => {
            onStopSpy();
            setStreaming(false);
          }}
          onSelectImage={() => undefined}
          onRetryImage={() => undefined}
          onClearImage={() => undefined}
        />
      );
    }

    await act(async () => {
      root.render(<Harness />);
    });

    const stopBtn = container.querySelector('button[aria-label="停止生成"]') as HTMLButtonElement | null;
    expect(stopBtn).not.toBeNull();
    expect(stopBtn?.type).toBe('button');

    await act(async () => {
      stopBtn?.click();
    });

    expect(onStopSpy).toHaveBeenCalledTimes(1);
    expect(onSend).not.toHaveBeenCalled();

    const submitBtn = container.querySelector('button[aria-label="继续获取回复"]') as HTMLButtonElement | null;
    expect(submitBtn).not.toBeNull();
    expect(submitBtn).not.toBe(stopBtn);

    await act(async () => {
      root.unmount();
    });
    container.remove();
  });

  it('preserves structured HTTP status in SSE error events', () => {
    const parser = new SseParser();
    const events = parser.push('event: error\ndata: {"error":"Conversation already busy","status":409}\n\n');
    expect(events).toEqual([
      {
        event: 'error',
        data: { error: 'Conversation already busy', status: 409 },
      },
    ]);
  });
});
