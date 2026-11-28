import { useCallback, useEffect, useState } from 'react';
import { getEnvDefaultModePreference } from '@/api';
import {
  DEFAULT_PREFERENCES,
  type AppPreferences,
  type ResolvedTheme,
  type ThemePreference,
} from '@/types/preferences';

const STORAGE_KEY = 'studyroom.preferences.v1';

function getSystemTheme(): ResolvedTheme {
  if (typeof window === 'undefined' || !window.matchMedia) return 'light';
  return window.matchMedia('(prefers-color-scheme: dark)').matches ? 'dark' : 'light';
}

export function resolveTheme(theme: ThemePreference): ResolvedTheme {
  return theme === 'system' ? getSystemTheme() : theme;
}

export function applyPreferencesToDocument(prefs: AppPreferences): ResolvedTheme {
  const resolved = resolveTheme(prefs.theme);
  const root = document.documentElement;
  root.setAttribute('data-theme', resolved);
  root.setAttribute('data-font-scale', prefs.fontScale);
  return resolved;
}

export function loadStoredPreferences(): AppPreferences {
  const envDefault = getEnvDefaultModePreference();
  try {
    const raw = localStorage.getItem(STORAGE_KEY);
    if (raw) {
      const parsed = JSON.parse(raw) as Partial<AppPreferences>;
      return {
        ...DEFAULT_PREFERENCES,
        apiModePreference: envDefault,
        ...parsed,
        // Never persist transient mock fault across full page reloads.
        mockFault: 'none',
      };
    }
  } catch {
    // Ignore storage read errors.
  }
  return {
    ...DEFAULT_PREFERENCES,
    apiModePreference: envDefault,
  };
}

export function usePreferences() {
  const [preferences, setPreferences] = useState<AppPreferences>(loadStoredPreferences);
  const [resolvedTheme, setResolvedTheme] = useState<ResolvedTheme>(() =>
    resolveTheme(preferences.theme),
  );

  useEffect(() => {
    setResolvedTheme(applyPreferencesToDocument(preferences));
    try {
      const toStore: AppPreferences = { ...preferences, mockFault: 'none' };
      localStorage.setItem(STORAGE_KEY, JSON.stringify(toStore));
    } catch {
      // Ignore storage write errors.
    }
  }, [preferences]);

  useEffect(() => {
    if (preferences.theme !== 'system' || !window.matchMedia) return;
    const query = window.matchMedia('(prefers-color-scheme: dark)');
    const onChange = () => {
      setResolvedTheme(applyPreferencesToDocument(preferences));
    };
    query.addEventListener('change', onChange);
    return () => query.removeEventListener('change', onChange);
  }, [preferences]);

  const updatePreferences = useCallback((patch: Partial<AppPreferences>) => {
    setPreferences((prev) => ({ ...prev, ...patch }));
  }, []);

  const cycleTheme = useCallback(() => {
    setPreferences((prev) => {
      const next: ThemePreference =
        prev.theme === 'light' ? 'dark' : prev.theme === 'dark' ? 'system' : 'light';
      return { ...prev, theme: next };
    });
  }, []);

  return {
    preferences,
    resolvedTheme,
    updatePreferences,
    cycleTheme,
  };
}
