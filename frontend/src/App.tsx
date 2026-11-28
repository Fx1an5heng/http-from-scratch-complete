import { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import { Loader2 } from 'lucide-react';
import { getApiClient, getMockApiClient, getRealApiClient, resolveInitialApiMode } from '@/api';
import { AuthScreen } from '@/components/auth/AuthScreen';
import { Composer } from '@/components/chat/Composer';
import { MessageList } from '@/components/chat/MessageList';
import { Sidebar } from '@/components/layout/Sidebar';
import { TopBar } from '@/components/layout/TopBar';
import { SettingsModal } from '@/components/settings/SettingsModal';
import { BrandMark } from '@/components/ui/BrandMark';
import { ToastStack, type ToastItem } from '@/components/ui/Toast';
import { useAuth } from '@/hooks/useAuth';
import { useChat } from '@/hooks/useChat';
import { useImageClassify } from '@/hooks/useImageClassify';
import { usePreferences } from '@/hooks/usePreferences';
import { useTts } from '@/hooks/useTts';
import type { ApiMode, HealthProbeResult } from '@/types/api';

export function App() {
  const { preferences, resolvedTheme, updatePreferences } = usePreferences();

  const [modeReady, setModeReady] = useState(false);
  const [apiMode, setApiMode] = useState<ApiMode>('real');
  const [health, setHealth] = useState<HealthProbeResult | null>(null);
  const [autoFallbackToMock, setAutoFallbackToMock] = useState(false);

  const [desktopSidebarOpen, setDesktopSidebarOpen] = useState(true);
  const [mobileSidebarOpen, setMobileSidebarOpen] = useState(false);
  const [settingsOpen, setSettingsOpen] = useState(false);
  const [composerValue, setComposerValue] = useState('');

  const [toasts, setToasts] = useState<ToastItem[]>([]);
  const toastIdRef = useRef(0);

  const pushToast = useCallback(
    (message: string, tone: ToastItem['tone'] = 'neutral') => {
      const id = ++toastIdRef.current;
      setToasts((prev) => [...prev.slice(-2), { id, message, tone }]);
      setTimeout(() => {
        setToasts((prev) => prev.filter((item) => item.id !== id));
      }, 4200);
    },
    [],
  );

  const dismissToast = useCallback((id: number) => {
    setToasts((prev) => prev.filter((item) => item.id !== id));
  }, []);

  // Resolve initial API mode once on startup (probes /healthz in `auto` mode)
  useEffect(() => {
    let active = true;
    void resolveInitialApiMode(preferences.apiModePreference).then((resolved) => {
      if (!active) return;
      setApiMode(resolved.mode);
      setHealth(resolved.health);
      setAutoFallbackToMock(resolved.autoFallbackToMock);
      setModeReady(true);
    });
    return () => {
      active = false;
    };
    // Run only once on initial mount; explicit user switches call handleSwitchApiMode.
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, []);

  const client = useMemo(() => getApiClient(apiMode), [apiMode]);

  // Propagate mock fault selection to MockApiClient
  useEffect(() => {
    getMockApiClient().setMockFault(preferences.mockFault);
  }, [preferences.mockFault]);

  const auth = useAuth(client, modeReady);

  const ttsSpeakRef = useRef<((seqNo: number, text: string) => Promise<void>) | null>(null);
  const autoSpeakRef = useRef(preferences.autoSpeak);
  autoSpeakRef.current = preferences.autoSpeak;

  const chat = useChat({
    client,
    enabled: modeReady && auth.phase === 'authenticated',
    preferredModel: preferences.preferredModel,
    onSessionExpired: auth.expireSession,
    onToast: pushToast,
    onReplyComplete: (seqNo, content) => {
      if (autoSpeakRef.current) {
        void ttsSpeakRef.current?.(seqNo, content);
      }
    },
  });

  const image = useImageClassify(client, auth.expireSession);
  const tts = useTts(client, auth.expireSession, preferences.ttsEngine, chat.media.speech);
  ttsSpeakRef.current = tts.speak;

  // Clear media states when logging out or switching data modes
  useEffect(() => {
    if (auth.phase !== 'authenticated') {
      image.clear();
      tts.stop();
      setComposerValue('');
    }
  }, [auth.phase, apiMode, image.clear, tts.stop]);

  // Keyboard shortcut: Alt+N starts a new conversation
  useEffect(() => {
    if (auth.phase !== 'authenticated') return;
    const onKeyDown = (event: KeyboardEvent) => {
      if (event.altKey && event.key.toLowerCase() === 'n') {
        event.preventDefault();
        chat.startNewConversation();
      }
    };
    window.addEventListener('keydown', onKeyDown);
    return () => window.removeEventListener('keydown', onKeyDown);
  }, [auth.phase, chat.startNewConversation]);

  const handleSwitchApiMode = useCallback(
    async (nextMode: ApiMode) => {
      setApiMode(nextMode);
      setAutoFallbackToMock(false);
      updatePreferences({ apiModePreference: nextMode, mockFault: 'none' });
      const result =
        nextMode === 'real'
          ? await getRealApiClient().probeHealth({ timeoutMs: 2000 })
          : await getMockApiClient().probeHealth();
      setHealth(result);
      pushToast(
        nextMode === 'mock'
          ? '已切换至本地 Mock 演示模式'
          : result.ok
            ? '已连接至实时 C++ 后端'
            : '已切换至实时后端模式（当前未检测到 /healthz）',
        nextMode === 'real' && !result.ok ? 'warning' : 'success',
      );
    },
    [updatePreferences, pushToast],
  );

  const handleProbeHealth = useCallback(async () => {
    const result = await getRealApiClient().probeHealth({ timeoutMs: 2500 });
    setHealth(result);
    pushToast(result.detail, result.ok ? 'success' : 'warning');
  }, [pushToast]);

  const handleToggleTheme = useCallback(() => {
    updatePreferences({ theme: resolvedTheme === 'dark' ? 'light' : 'dark' });
  }, [resolvedTheme, updatePreferences]);

  const handleSelectStarterPrompt = useCallback(
    (prompt: string) => {
      setComposerValue('');
      void chat.sendMessage(prompt);
    },
    [chat.sendMessage],
  );

  // Initial bootstrapping screen
  if (!modeReady || auth.phase === 'bootstrapping') {
    return (
      <div className="flex min-h-dvh flex-col items-center justify-center gap-3 bg-canvas text-ink">
        <BrandMark size="lg" />
        <div className="flex items-center gap-2 text-xs text-ink-muted">
          <Loader2 className="h-3.5 w-3.5 animate-spin text-accent-ink" />
          正在初始化研习室并验证会话状态…
        </div>
      </div>
    );
  }

  // Unauthenticated view
  if (auth.phase === 'unauthenticated' || !auth.user) {
    return (
      <>
        <AuthScreen
          apiMode={apiMode}
          inviteRequired={auth.inviteRequired}
          health={health}
          autoFallbackToMock={autoFallbackToMock}
          notice={auth.authNotice}
          bootstrapError={auth.bootstrapError}
          resolvedTheme={resolvedTheme}
          onToggleTheme={handleToggleTheme}
          onSwitchApiMode={(m) => void handleSwitchApiMode(m)}
          onLogin={auth.login}
          onRegister={auth.registerAndLogin}
        />
        <ToastStack items={toasts} onDismiss={dismissToast} />
      </>
    );
  }

  return (
    <div className="flex h-dvh w-full overflow-hidden bg-canvas text-ink">
      <Sidebar
        username={auth.user.username}
        apiMode={apiMode}
        conversations={chat.conversations}
        activeId={chat.activeId}
        loading={chat.loadingConversations}
        loadingMore={chat.loadingMoreConversations}
        hasMore={Boolean(chat.nextConversationCursor)}
        supportsRename={client.supportsRenameConversation}
        supportsDelete={client.supportsDeleteConversation}
        desktopOpen={desktopSidebarOpen}
        mobileOpen={mobileSidebarOpen}
        onCloseDesktop={() => setDesktopSidebarOpen(false)}
        onCloseMobile={() => setMobileSidebarOpen(false)}
        onNewConversation={chat.startNewConversation}
        onSelectConversation={(id) => void chat.selectConversation(id)}
        onLoadMore={() => void chat.loadMoreConversations()}
        onRenameConversation={chat.renameConversation}
        onDeleteConversation={chat.deleteConversation}
        onOpenSettings={() => setSettingsOpen(true)}
        onLogout={() => void auth.logout()}
      />

      <main className="flex min-w-0 flex-1 flex-col bg-canvas">
        <TopBar
          title={chat.activeTitle}
          apiMode={apiMode}
          isStreaming={chat.isStreaming}
          hasPendingTurn={chat.hasPendingUserTurn}
          desktopSidebarOpen={desktopSidebarOpen}
          models={chat.models}
          selectedModel={chat.selectedModel}
          resolvedTheme={resolvedTheme}
          autoSpeak={preferences.autoSpeak}
          canSpeak={chat.media.speech || tts.browserSupported}
          onOpenDesktopSidebar={() => setDesktopSidebarOpen(true)}
          onOpenMobileSidebar={() => setMobileSidebarOpen(true)}
          onSelectModel={chat.setSelectedModel}
          onToggleAutoSpeak={() => {
            const next = !preferences.autoSpeak;
            updatePreferences({ autoSpeak: next });
            if (!next) tts.stop();
            pushToast(next ? '已开启回答完成后自动朗读' : '已关闭自动朗读', 'neutral');
          }}
          onToggleTheme={handleToggleTheme}
          onOpenSettings={() => setSettingsOpen(true)}
        />

        <MessageList
          username={auth.user.username}
          apiMode={apiMode}
          models={chat.models}
          media={chat.media}
          ttsAvailable={chat.media.speech || tts.browserSupported}
          activeId={chat.activeId}
          messages={chat.messages}
          loadingMessages={chat.loadingMessages}
          optimisticUserText={chat.optimisticUserText}
          isStreaming={chat.isStreaming}
          streamStage={chat.streamStage}
          streamContent={chat.streamContent}
          streamModel={chat.streamModel}
          chatError={chat.chatError}
          canRetryError={chat.canRetryError}
          codeWrap={preferences.codeWrap}
          supportsInPlaceRegenerate={client.supportsInPlaceRegenerate}
          ttsState={tts.state}
          onSelectStarterPrompt={handleSelectStarterPrompt}
          onRegenerate={(seqNo) => void chat.regenerateAssistantReply(seqNo)}
          onSpeak={(seqNo, text) => void tts.speak(seqNo, text)}
          onStopSpeak={tts.stop}
          onRetryError={() =>
            void chat.retryLastFailedTurn().then((ok) => {
              if (ok) setComposerValue('');
            })
          }
          onRefreshConversation={() => void chat.refreshActiveConversation()}
          onDismissError={chat.dismissChatError}
        />

        <Composer
          value={composerValue}
          onChange={setComposerValue}
          isStreaming={chat.isStreaming}
          hasPendingTurn={chat.hasPendingUserTurn}
          imageEnabled={chat.media.image}
          imageState={image.state}
          sendShortcut={preferences.sendShortcut}
          onSend={async (text) => {
            const ok = await chat.sendMessage(text);
            if (preferences.mockFault !== 'none') {
              updatePreferences({ mockFault: 'none' });
            }
            return ok;
          }}
          onStop={chat.stopGeneration}
          onSelectImage={image.selectFile}
          onRetryImage={image.retry}
          onClearImage={image.clear}
        />
      </main>

      <SettingsModal
        open={settingsOpen}
        username={auth.user.username}
        apiMode={apiMode}
        health={health}
        models={chat.models}
        media={chat.media}
        preferences={preferences}
        onClose={() => setSettingsOpen(false)}
        onUpdatePreferences={updatePreferences}
        onSwitchApiMode={(m) => void handleSwitchApiMode(m)}
        onProbeHealth={handleProbeHealth}
        onLogout={() => void auth.logout()}
      />

      <ToastStack items={toasts} onDismiss={dismissToast} />
    </div>
  );
}
export default App;
