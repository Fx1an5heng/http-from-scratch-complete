import { useCallback, useEffect, useRef, useState } from 'react';
import type { StudyApiClient } from '@/api/client';
import { toClientError } from '@/lib/errors';
import { LIMITS, validateImageFile } from '@/lib/validation';
import type { ImageClassifyResult } from '@/types/api';

export type ImageUploadPhase = 'idle' | 'reading' | 'uploading' | 'done' | 'error';

export interface ImageUploadState {
  phase: ImageUploadPhase;
  fileName: string;
  previewUrl: string | null;
  result: ImageClassifyResult | null;
  displayLabel: string | null;
  errorMessage: string | null;
  retryable: boolean;
}

const INITIAL_STATE: ImageUploadState = {
  phase: 'idle',
  fileName: '',
  previewUrl: null,
  result: null,
  displayLabel: null,
  errorMessage: null,
  retryable: false,
};

function readFileAsBase64(file: File, signal: AbortSignal): Promise<string> {
  return new Promise((resolve, reject) => {
    const reader = new FileReader();
    const onAbort = () => reader.abort();
    signal.addEventListener('abort', onAbort, { once: true });
    reader.onloadend = () => signal.removeEventListener('abort', onAbort);
    reader.onload = () => {
      const value = typeof reader.result === 'string' ? reader.result : '';
      const comma = value.indexOf(',');
      if (comma === -1) {
        reject(new Error('无法读取图片内容，请重新选择'));
        return;
      }
      resolve(value.slice(comma + 1));
    };
    reader.onerror = () => reject(new Error('无法读取图片，请重新选择'));
    reader.onabort = () => reject(new DOMException('Aborted', 'AbortError'));
    reader.readAsDataURL(file);
  });
}

async function compressImageToBase64(file: File, signal: AbortSignal): Promise<string> {
  if (signal.aborted) throw new DOMException('Aborted', 'AbortError');
  const needsConvert =
    file.size > LIMITS.imagePayloadMaxBytes ||
    (file.type !== 'image/jpeg' && file.type !== 'image/png');
  if (!needsConvert) {
    return readFileAsBase64(file, signal);
  }

  const objectUrl = URL.createObjectURL(file);
  try {
    const img = await new Promise<HTMLImageElement>((resolve, reject) => {
      const el = new Image();
      const onAbort = () => reject(new DOMException('Aborted', 'AbortError'));
      signal.addEventListener('abort', onAbort, { once: true });
      el.onload = () => {
        signal.removeEventListener('abort', onAbort);
        resolve(el);
      };
      el.onerror = () => {
        signal.removeEventListener('abort', onAbort);
        reject(new Error('无法解码所选图片，请更换常见 JPG/PNG 图片'));
      };
      el.src = objectUrl;
    });

    const attempts: Array<{ maxSide: number; quality: number }> = [
      { maxSide: 1024, quality: 0.86 },
      { maxSide: 768, quality: 0.76 },
      { maxSide: 512, quality: 0.68 },
    ];

    for (const attempt of attempts) {
      if (signal.aborted) throw new DOMException('Aborted', 'AbortError');
      const scale = Math.min(1, attempt.maxSide / Math.max(img.naturalWidth || 1, img.naturalHeight || 1));
      const width = Math.max(1, Math.round((img.naturalWidth || 1) * scale));
      const height = Math.max(1, Math.round((img.naturalHeight || 1) * scale));

      const canvas = document.createElement('canvas');
      canvas.width = width;
      canvas.height = height;
      const ctx = canvas.getContext('2d');
      if (!ctx) throw new Error('当前浏览器不支持图片压缩');
      ctx.drawImage(img, 0, 0, width, height);

      const dataUrl = canvas.toDataURL('image/jpeg', attempt.quality);
      const comma = dataUrl.indexOf(',');
      const b64 = comma === -1 ? '' : dataUrl.slice(comma + 1);
      if (b64 && b64.length <= 980_000) {
        return b64;
      }
    }

    throw new Error('压缩后图片仍然过大，请选择更小的图片');
  } finally {
    URL.revokeObjectURL(objectUrl);
  }
}

function cleanImageNetLabel(raw: string): string {
  return raw.replace(/^n\d+\s+/, '').trim() || raw;
}

export function useImageClassify(
  client: StudyApiClient,
  onSessionExpired: (reason?: string) => void,
) {
  const [state, setState] = useState<ImageUploadState>(INITIAL_STATE);
  const fileRef = useRef<File | null>(null);
  const previewUrlRef = useRef<string | null>(null);
  const controllerRef = useRef<AbortController | null>(null);
  const sequenceRef = useRef(0);

  const revokePreview = useCallback(() => {
    if (previewUrlRef.current) {
      URL.revokeObjectURL(previewUrlRef.current);
      previewUrlRef.current = null;
    }
  }, []);

  const clear = useCallback(() => {
    sequenceRef.current++;
    controllerRef.current?.abort();
    controllerRef.current = null;
    fileRef.current = null;
    revokePreview();
    setState(INITIAL_STATE);
  }, [revokePreview]);

  useEffect(() => () => clear(), [clear]);

  const runUpload = useCallback(
    async (file: File, previewUrl: string | null) => {
      const token = ++sequenceRef.current;
      controllerRef.current?.abort();
      const controller = new AbortController();
      controllerRef.current = controller;

      setState({
        phase: 'reading',
        fileName: file.name,
        previewUrl,
        result: null,
        displayLabel: null,
        errorMessage: null,
        retryable: false,
      });

      try {
        const base64 = await compressImageToBase64(file, controller.signal);
        if (sequenceRef.current !== token) return;
        setState((prev) => ({ ...prev, phase: 'uploading' }));

        const result = await client.classifyImage(base64, {
          signal: controller.signal,
          timeoutMs: 18_000,
        });
        if (sequenceRef.current !== token) return;

        if (
          typeof result.label !== 'string' ||
          !Number.isFinite(result.confidence) ||
          result.confidence < 0 ||
          result.confidence > 1
        ) {
          throw new Error('服务端返回的分类结果格式异常');
        }

        setState({
          phase: 'done',
          fileName: file.name,
          previewUrl,
          result,
          displayLabel: cleanImageNetLabel(result.label),
          errorMessage: null,
          retryable: false,
        });
      } catch (error) {
        if (sequenceRef.current !== token) return;
        const parsed = toClientError(error, '图片识别失败');
        if (parsed.kind === 'unauthorized') {
          clear();
          onSessionExpired('登录已过期，请重新登录后再上传图片');
          return;
        }
        if (parsed.kind === 'aborted') {
          return;
        }
        setState({
          phase: 'error',
          fileName: file.name,
          previewUrl,
          result: null,
          displayLabel: null,
          errorMessage: parsed.message,
          retryable: parsed.retryable,
        });
      } finally {
        if (controllerRef.current === controller) {
          controllerRef.current = null;
        }
      }
    },
    [client, clear, onSessionExpired],
  );

  const selectFile = useCallback(
    (file: File | null | undefined) => {
      if (!file) return;
      controllerRef.current?.abort();
      controllerRef.current = null;
      revokePreview();

      const validationError = validateImageFile(file);
      if (validationError) {
        fileRef.current = null;
        setState({
          phase: 'error',
          fileName: file.name,
          previewUrl: null,
          result: null,
          displayLabel: null,
          errorMessage: validationError,
          retryable: false,
        });
        return;
      }

      const previewUrl = URL.createObjectURL(file);
      previewUrlRef.current = previewUrl;
      fileRef.current = file;
      void runUpload(file, previewUrl);
    },
    [revokePreview, runUpload],
  );

  const retry = useCallback(() => {
    if (!fileRef.current) return;
    void runUpload(fileRef.current, previewUrlRef.current);
  }, [runUpload]);

  return {
    state,
    selectFile,
    retry,
    clear,
  };
}
