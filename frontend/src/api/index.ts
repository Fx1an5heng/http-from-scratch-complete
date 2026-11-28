import type { StudyApiClient } from '@/api/client';
import { MockApiClient } from '@/api/mockClient';
import { RealApiClient } from '@/api/realClient';
import type { ApiMode, ApiModePreference, HealthProbeResult } from '@/types/api';

const realClient = new RealApiClient('/api');
const mockClient = new MockApiClient();

// Mock demo mode is kept accessible for debugging and showcase, while default startup stays strictly on real backend.
export const MOCK_UI_ENABLED = true;

export function getApiClient(mode: ApiMode): StudyApiClient {
  return MOCK_UI_ENABLED && mode === 'mock' ? mockClient : realClient;
}

export function getRealApiClient(): RealApiClient {
  return realClient;
}

export function getMockApiClient(): MockApiClient {
  return mockClient;
}

export function getEnvDefaultModePreference(): ApiModePreference {
  const raw = (import.meta.env.VITE_API_MODE as string | undefined)?.toLowerCase();
  if (raw === 'mock' || raw === 'real' || raw === 'auto') {
    return raw;
  }
  return import.meta.env.DEV ? 'auto' : 'real';
}

export async function resolveInitialApiMode(preference: ApiModePreference): Promise<{
  mode: ApiMode;
  health: HealthProbeResult;
  autoFallbackToMock: boolean;
}> {
  if (preference === 'mock') {
    return {
      mode: 'mock',
      health: await mockClient.probeHealth(),
      autoFallbackToMock: false,
    };
  }
  const health = await realClient.probeHealth({ timeoutMs: 2500 });
  if (preference === 'real' || health.ok) {
    return {
      mode: 'real',
      health,
      autoFallbackToMock: false,
    };
  }
  return {
    mode: 'mock',
    health,
    autoFallbackToMock: true,
  };
}
