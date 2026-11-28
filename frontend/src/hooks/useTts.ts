import { useCallback, useEffect, useRef, useState } from 'react';
import type { StudyApiClient } from '@/api/client';
import { toClientError } from '@/lib/errors';
import type { TtsEngine } from '@/types/preferences';

export interface TtsState {
  activeSeqNo: number | null;
  status: 'idle' | 'synthesizing' | 'speaking' | 'ready' | 'error';
  engine: TtsEngine | null;
  audioUrl: string | null;
  errorMessage: string | null;
}

const INITIAL_TTS: TtsState = {
  activeSeqNo: null,
  status: 'idle',
  engine: null,
  audioUrl: null,
  errorMessage: null,
};

export function isBrowserSpeechSupported(): boolean {
  return (
    typeof window !== 'undefined' &&
    'speechSynthesis' in window &&
    typeof SpeechSynthesisUtterance !== 'undefined'
  );
}

export function stripMarkdownForSpeech(raw: string): string {
  return raw
    .replace(/```[\s\S]*?```/g, '（此处为代码片段）')
    .replace(/`([^`]+)`/g, '$1')
    .replace(/!\[[^\]]*\]\([^)]*\)/g, '')
    .replace(/\[([^\]]+)\]\([^)]*\)/g, '$1')
    .replace(/^\[\^\d+\]:.*$/gm, '')
    .replace(/\[\^\d+\]/g, '')
    .replace(/^#{1,6}\s+/gm, '')
    .replace(/[*_~>-]{1,3}/g, ' ')
    .replace(/\s+/g, ' ')
    .trim();
}

function wait(ms: number, signal: AbortSignal): Promise<void> {
  return new Promise((resolve, reject) => {
    if (signal.aborted) {
      reject(new DOMException('Aborted', 'AbortError'));
      return;
    }
    const timer = setTimeout(() => {
      signal.removeEventListener('abort', onAbort);
      resolve();
    }, ms);
    const onAbort = () => {
      clearTimeout(timer);
      reject(new DOMException('Aborted', 'AbortError'));
    };
    signal.addEventListener('abort', onAbort, { once: true });
  });
}

export function useTts(
  client: StudyApiClient,
  onSessionExpired: (reason?: string) => void,
  preferredEngine: TtsEngine = 'browser',
  cloudSupported = true,
) {
  const [state, setState] = useState<TtsState>(INITIAL_TTS);
  const controllerRef = useRef<AbortController | null>(null);
  const blobUrlRef = useRef<string | null>(null);
  const speechSeqRef = useRef(0);

  const stop = useCallback(() => {
    speechSeqRef.current += 1;
    controllerRef.current?.abort();
    controllerRef.current = null;
    if (isBrowserSpeechSupported()) {
      window.speechSynthesis.cancel();
    }
    if (blobUrlRef.current) {
      URL.revokeObjectURL(blobUrlRef.current);
      blobUrlRef.current = null;
    }
    setState(INITIAL_TTS);
  }, []);

  useEffect(() => () => stop(), [stop]);

  const speak = useCallback(
    async (seqNo: number, text: string, overrideEngine?: TtsEngine) => {
      const token = ++speechSeqRef.current;
      controllerRef.current?.abort();
      if (isBrowserSpeechSupported()) {
        window.speechSynthesis.cancel();
      }
      if (blobUrlRef.current) {
        URL.revokeObjectURL(blobUrlRef.current);
        blobUrlRef.current = null;
      }

      const desired = overrideEngine ?? preferredEngine;
      const useBrowser =
        (desired === 'browser' || !cloudSupported) && isBrowserSpeechSupported();

      if (useBrowser) {
        const cleanText = stripMarkdownForSpeech(text);
        if (!cleanText) {
          setState(INITIAL_TTS);
          return;
        }
        const utterance = new SpeechSynthesisUtterance(cleanText);
        utterance.lang = 'zh-CN';
        utterance.rate = 1.08;
        const voices = window.speechSynthesis.getVoices();
        const zhVoice =
          voices.find((v) => /zh[-_]CN/i.test(v.lang) && /Microsoft|Google|Natural|Xiaoxiao|Yunxi/i.test(v.name)) ||
          voices.find((v) => /^zh/i.test(v.lang));
        if (zhVoice) utterance.voice = zhVoice;

        utterance.onend = () => {
          if (speechSeqRef.current === token) {
            setState(INITIAL_TTS);
          }
        };
        utterance.onerror = () => {
          if (speechSeqRef.current === token) {
            setState(INITIAL_TTS);
          }
        };

        setState({
          activeSeqNo: seqNo,
          status: 'speaking',
          engine: 'browser',
          audioUrl: null,
          errorMessage: null,
        });
        window.speechSynthesis.speak(utterance);
        return;
      }

      const controller = new AbortController();
      controllerRef.current = controller;

      setState({
        activeSeqNo: seqNo,
        status: 'synthesizing',
        engine: 'cloud',
        audioUrl: null,
        errorMessage: null,
      });

      try {
        const created = await client.createTtsTask(text, { signal: controller.signal });
        const deadline = Date.now() + 120_000;

        while (Date.now() < deadline) {
          const query = await client.queryTtsTask(created.task_id, { signal: controller.signal });
          if (query.status === 'failed') {
            throw new Error('上游语音合成任务执行失败');
          }
          if (query.status === 'done') {
            if (query.speech_url.startsWith('blob:')) {
              blobUrlRef.current = query.speech_url;
            }
            setState({
              activeSeqNo: seqNo,
              status: 'ready',
              engine: 'cloud',
              audioUrl: query.speech_url,
              errorMessage: null,
            });
            return;
          }
          await wait(2500, controller.signal);
        }

        throw new Error('语音合成轮询超时，请稍后重试或切换极速本地朗读');
      } catch (error) {
        const parsed = toClientError(error, '语音合成失败');
        if (parsed.kind === 'aborted') return;
        if (parsed.kind === 'unauthorized') {
          stop();
          onSessionExpired(parsed.message);
          return;
        }
        setState({
          activeSeqNo: seqNo,
          status: 'error',
          engine: 'cloud',
          audioUrl: null,
          errorMessage: parsed.message,
        });
      } finally {
        if (controllerRef.current === controller) {
          controllerRef.current = null;
        }
      }
    },
    [client, preferredEngine, cloudSupported, stop, onSessionExpired],
  );

  return {
    state,
    browserSupported: isBrowserSpeechSupported(),
    speak,
    stop,
  };
}
