import type { ApiModePreference, MockFaultType } from '@/types/api';

export type ThemePreference = 'system' | 'light' | 'dark';
export type ResolvedTheme = 'light' | 'dark';
export type FontScale = 'compact' | 'default' | 'comfortable';
export type SendShortcut = 'enter' | 'mod-enter';
export type TtsEngine = 'browser' | 'cloud';

export interface AppPreferences {
  theme: ThemePreference;
  fontScale: FontScale;
  sendShortcut: SendShortcut;
  codeWrap: boolean;
  ttsEngine: TtsEngine;
  autoSpeak: boolean;
  apiModePreference: ApiModePreference;
  preferredModel: string;
  mockFault: MockFaultType;
}

export const DEFAULT_PREFERENCES: AppPreferences = {
  theme: 'system',
  fontScale: 'default',
  sendShortcut: 'enter',
  codeWrap: false,
  ttsEngine: 'browser',
  autoSpeak: false,
  apiModePreference: 'real',
  preferredModel: '',
  mockFault: 'none',
};
