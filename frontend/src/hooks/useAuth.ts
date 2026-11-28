import { useCallback, useEffect, useState } from 'react';
import type { StudyApiClient } from '@/api/client';
import { isApiClientError, toClientError, type ApiClientError } from '@/lib/errors';
import type { UserProfile } from '@/types/api';

export type AuthPhase = 'bootstrapping' | 'authenticated' | 'unauthenticated';

export function useAuth(client: StudyApiClient, ready: boolean) {
  const [phase, setPhase] = useState<AuthPhase>('bootstrapping');
  const [user, setUser] = useState<UserProfile | null>(null);
  const [authNotice, setAuthNotice] = useState<string | null>(null);
  const [bootstrapError, setBootstrapError] = useState<ApiClientError | null>(null);

  const [inviteRequired, setInviteRequired] = useState(false);

  const checkSession = useCallback(async () => {
    setPhase('bootstrapping');
    setBootstrapError(null);
    const configPromise = client.getAuthConfig().catch(() => ({ invite_required: false }));
    try {
      const [profile, cfg] = await Promise.all([client.me(), configPromise]);
      setInviteRequired(Boolean(cfg.invite_required));
      setUser(profile);
      setPhase('authenticated');
      setAuthNotice(null);
    } catch (error) {
      const cfg = await configPromise;
      setInviteRequired(Boolean(cfg.invite_required));
      const clientError = toClientError(error);
      setUser(null);
      setPhase('unauthenticated');
      if (clientError.kind !== 'unauthorized') {
        setBootstrapError(clientError);
      }
    }
  }, [client]);

  useEffect(() => {
    if (!ready) return;
    void checkSession();
  }, [ready, checkSession]);

  const login = useCallback(
    async (username: string, password: string) => {
      const profile = await client.login(username, password);
      setUser(profile);
      setPhase('authenticated');
      setAuthNotice(null);
      setBootstrapError(null);
      return profile;
    },
    [client],
  );

  const registerAndLogin = useCallback(
    async (username: string, password: string, inviteCode?: string) => {
      await client.register(username, password, inviteCode);
      const profile = await client.login(username, password);
      setUser(profile);
      setPhase('authenticated');
      setAuthNotice(null);
      setBootstrapError(null);
      return profile;
    },
    [client],
  );

  const logout = useCallback(async () => {
    try {
      await client.logout();
    } catch (error) {
      if (!isApiClientError(error) || error.kind !== 'unauthorized') {
        // Still clear local state on logout so user is never trapped.
      }
    } finally {
      setUser(null);
      setPhase('unauthenticated');
      setAuthNotice(null);
    }
  }, [client]);

  const expireSession = useCallback((notice = '登录已过期，请重新登录以继续') => {
    setUser(null);
    setPhase('unauthenticated');
    setAuthNotice(notice);
  }, []);

  return {
    phase,
    user,
    inviteRequired,
    authNotice,
    bootstrapError,
    checkSession,
    login,
    registerAndLogin,
    logout,
    expireSession,
    clearNotice: () => setAuthNotice(null),
  };
}
