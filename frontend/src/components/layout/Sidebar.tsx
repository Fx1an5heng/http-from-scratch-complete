import { useMemo, useState } from 'react';
import {
  Check,
  FlaskConical,
  Loader2,
  LogOut,
  MessageSquare,
  PanelLeftClose,
  Pencil,
  Plus,
  Search,
  Settings,
  Trash2,
  X,
} from 'lucide-react';
import { Badge } from '@/components/ui/Badge';
import { BrandMark } from '@/components/ui/BrandMark';
import { Button } from '@/components/ui/Button';
import type { ApiMode, ConversationSummary } from '@/types/api';

interface SidebarProps {
  username: string;
  apiMode: ApiMode;
  conversations: ConversationSummary[];
  activeId: string | null;
  loading: boolean;
  loadingMore: boolean;
  hasMore: boolean;
  supportsRename: boolean;
  supportsDelete: boolean;
  desktopOpen: boolean;
  mobileOpen: boolean;
  onCloseDesktop: () => void;
  onCloseMobile: () => void;
  onNewConversation: () => void;
  onSelectConversation: (id: string) => void;
  onLoadMore: () => void;
  onRenameConversation: (id: string, title: string) => Promise<boolean>;
  onDeleteConversation: (id: string) => Promise<boolean>;
  onOpenSettings: () => void;
  onLogout: () => void;
}

export function Sidebar({
  username,
  apiMode,
  conversations,
  activeId,
  loading,
  loadingMore,
  hasMore,
  supportsRename,
  supportsDelete,
  desktopOpen,
  mobileOpen,
  onCloseDesktop,
  onCloseMobile,
  onNewConversation,
  onSelectConversation,
  onLoadMore,
  onRenameConversation,
  onDeleteConversation,
  onOpenSettings,
  onLogout,
}: SidebarProps) {
  const [query, setQuery] = useState('');
  const [editingId, setEditingId] = useState<string | null>(null);
  const [editingTitle, setEditingTitle] = useState('');
  const [confirmDeleteId, setConfirmDeleteId] = useState<string | null>(null);

  const filtered = useMemo(() => {
    const q = query.trim().toLowerCase();
    if (!q) return conversations;
    return conversations.filter((c) => c.title.toLowerCase().includes(q));
  }, [conversations, query]);

  const startRename = (conv: ConversationSummary) => {
    if (!supportsRename) return;
    setConfirmDeleteId(null);
    setEditingId(conv.conversation_id);
    setEditingTitle(conv.title);
  };

  const commitRename = async () => {
    if (!editingId) return;
    const trimmed = editingTitle.trim();
    if (trimmed) {
      await onRenameConversation(editingId, trimmed);
    }
    setEditingId(null);
  };

  const renderContent = (isMobile: boolean) => (
    <div className="flex h-full flex-col bg-sidebar text-ink">
      {/* Header */}
      <div className="flex h-14 shrink-0 items-center justify-between border-b border-border px-3.5">
        <div className="flex items-center gap-2.5 min-w-0">
          <BrandMark size="sm" />
          <div className="min-w-0">
            <span className="block truncate text-sm font-semibold tracking-tight text-ink">
              研习室
            </span>
          </div>
        </div>
        <Button
          variant="ghost"
          size="icon"
          onClick={isMobile ? onCloseMobile : onCloseDesktop}
          aria-label="收起侧边栏"
          title="收起侧边栏"
        >
          {isMobile ? <X className="h-4 w-4" /> : <PanelLeftClose className="h-4 w-4" />}
        </Button>
      </div>

      {/* New Chat & Filter */}
      <div className="shrink-0 space-y-2.5 px-3 pt-3 pb-2">
        <Button
          variant="primary"
          className="h-9 w-full justify-between rounded-xl px-3 text-xs font-semibold"
          onClick={() => {
            onNewConversation();
            if (isMobile) onCloseMobile();
          }}
        >
          <span className="inline-flex items-center gap-2">
            <Plus className="h-4 w-4" />
            新建对话
          </span>
          <kbd className="hidden rounded bg-white/15 px-1.5 py-0.5 font-mono text-[10px] font-normal text-white/90 sm:inline">
            Alt+N
          </kbd>
        </Button>

        <div className="relative">
          <Search
            className="pointer-events-none absolute top-1/2 left-2.5 h-3.5 w-3.5 -translate-y-1/2 text-ink-muted"
            aria-hidden="true"
          />
          <input
            type="search"
            value={query}
            onChange={(e) => setQuery(e.target.value)}
            placeholder="筛选已加载会话…"
            aria-label="筛选已加载会话"
            className="h-8 w-full rounded-lg border border-border bg-surface pr-2.5 pl-8 text-xs text-ink placeholder:text-ink-muted/80 transition-colors hover:border-border-strong"
          />
        </div>
      </div>

      {/* Conversation List */}
      <div className="flex-1 overflow-y-auto px-2 py-1.5">
        <div className="flex items-center justify-between px-2 pb-1.5">
          <span className="text-[11px] font-medium tracking-wide text-ink-muted uppercase">
            历史对话
          </span>
          {apiMode === 'mock' ? (
            <Badge tone="warning" className="px-1.5 py-0 text-[10px]">
              Mock 模式
            </Badge>
          ) : conversations.length > 0 ? (
            <span className="font-mono text-[10px] text-ink-muted">{conversations.length}</span>
          ) : null}
        </div>

        {loading && conversations.length === 0 ? (
          <div className="space-y-1.5 px-1 py-2">
            {[1, 2, 3, 4].map((n) => (
              <div key={n} className="h-9 animate-pulse rounded-lg bg-hover/80" />
            ))}
          </div>
        ) : filtered.length === 0 ? (
          <div className="px-3 py-8 text-center">
            <MessageSquare className="mx-auto h-5 w-5 text-ink-muted/60" />
            <p className="mt-2 text-xs text-ink-muted">
              {query ? '没有匹配的会话标题' : '暂无历史对话，发送首个问题即可创建'}
            </p>
          </div>
        ) : (
          <ul className="space-y-0.5" role="list">
            {filtered.map((conv) => {
              const isActive = conv.conversation_id === activeId;
              const isEditing = editingId === conv.conversation_id;
              const isConfirmingDelete = confirmDeleteId === conv.conversation_id;

              if (isEditing) {
                return (
                  <li key={conv.conversation_id} className="rounded-lg bg-surface p-1.5 ring-1 ring-accent">
                    <div className="flex items-center gap-1">
                      <input
                        type="text"
                        autoFocus
                        maxLength={80}
                        value={editingTitle}
                        onChange={(e) => setEditingTitle(e.target.value)}
                        onKeyDown={(e) => {
                          if (e.key === 'Enter') void commitRename();
                          if (e.key === 'Escape') setEditingId(null);
                        }}
                        aria-label="编辑会话标题"
                        className="min-w-0 flex-1 rounded bg-transparent px-1.5 py-1 text-xs text-ink outline-none"
                      />
                      <button
                        type="button"
                        onClick={() => void commitRename()}
                        aria-label="保存标题"
                        className="rounded p-1 text-success hover:bg-hover"
                      >
                        <Check className="h-3.5 w-3.5" />
                      </button>
                      <button
                        type="button"
                        onClick={() => setEditingId(null)}
                        aria-label="取消重命名"
                        className="rounded p-1 text-ink-muted hover:bg-hover"
                      >
                        <X className="h-3.5 w-3.5" />
                      </button>
                    </div>
                  </li>
                );
              }

              if (isConfirmingDelete) {
                return (
                  <li
                    key={conv.conversation_id}
                    className="flex items-center justify-between gap-2 rounded-lg border border-danger/30 bg-danger-soft px-2.5 py-2 text-xs"
                  >
                    <span className="truncate font-medium text-danger">确认删除此会话？</span>
                    <div className="flex shrink-0 items-center gap-1">
                      <button
                        type="button"
                        onClick={() => {
                          setConfirmDeleteId(null);
                          void onDeleteConversation(conv.conversation_id);
                        }}
                        className="rounded bg-danger px-2 py-0.5 text-[11px] font-medium text-white hover:opacity-90"
                      >
                        删除
                      </button>
                      <button
                        type="button"
                        onClick={() => setConfirmDeleteId(null)}
                        className="rounded px-1.5 py-0.5 text-[11px] text-ink-secondary hover:bg-hover"
                      >
                        取消
                      </button>
                    </div>
                  </li>
                );
              }

              return (
                <li key={conv.conversation_id} className="group relative">
                  <button
                    type="button"
                    onClick={() => {
                      onSelectConversation(conv.conversation_id);
                      if (isMobile) onCloseMobile();
                    }}
                    aria-current={isActive ? 'page' : undefined}
                    title={conv.title}
                    className={[
                      'flex w-full items-center gap-2 rounded-lg px-2.5 py-2 text-left text-[13px] transition-colors',
                      isActive
                        ? 'bg-active font-medium text-ink'
                        : 'text-ink-secondary hover:bg-hover hover:text-ink',
                      supportsRename || supportsDelete ? 'pr-14' : '',
                    ].join(' ')}
                  >
                    <MessageSquare
                      className={[
                        'h-3.5 w-3.5 shrink-0',
                        isActive ? 'text-accent-ink' : 'text-ink-muted',
                      ].join(' ')}
                    />
                    <span className="truncate">{conv.title}</span>
                  </button>

                  {supportsRename || supportsDelete ? (
                    <div className="absolute top-1/2 right-1.5 flex -translate-y-1/2 items-center gap-0.5 opacity-0 transition-opacity group-hover:opacity-100 focus-within:opacity-100">
                      {supportsRename ? (
                        <button
                          type="button"
                          onClick={(e) => {
                            e.stopPropagation();
                            startRename(conv);
                          }}
                          aria-label={`重命名会话 ${conv.title}`}
                          title={apiMode === 'mock' ? '重命名（Mock）' : '重命名会话'}
                          className="rounded p-1 text-ink-muted hover:bg-surface hover:text-ink"
                        >
                          <Pencil className="h-3.5 w-3.5" />
                        </button>
                      ) : null}
                      {supportsDelete ? (
                        <button
                          type="button"
                          onClick={(e) => {
                            e.stopPropagation();
                            setConfirmDeleteId(conv.conversation_id);
                          }}
                          aria-label={`删除会话 ${conv.title}`}
                          title={apiMode === 'mock' ? '删除（Mock）' : '删除会话'}
                          className="rounded p-1 text-ink-muted hover:bg-danger-soft hover:text-danger"
                        >
                          <Trash2 className="h-3.5 w-3.5" />
                        </button>
                      ) : null}
                    </div>
                  ) : null}
                </li>
              );
            })}
          </ul>
        )}

        {hasMore ? (
          <div className="px-1 pt-2">
            <Button
              variant="ghost"
              size="xs"
              className="w-full"
              loading={loadingMore}
              onClick={onLoadMore}
            >
              {loadingMore ? '加载中…' : '加载更多历史'}
            </Button>
          </div>
        ) : null}
      </div>

      {/* Footer Account Card */}
      <div className="shrink-0 border-t border-border p-3">
        <div className="flex items-center justify-between gap-2 rounded-xl border border-border bg-surface px-2.5 py-2">
          <div className="flex min-w-0 items-center gap-2.5">
            <span className="flex h-7 w-7 shrink-0 items-center justify-center rounded-full bg-accent-soft text-xs font-semibold text-accent-ink uppercase">
              {username.slice(0, 1) || 'U'}
            </span>
            <div className="min-w-0">
              <p className="truncate text-xs font-semibold text-ink">{username}</p>
              <p className="flex items-center gap-1 text-[10px] text-ink-muted">
                {apiMode === 'mock' ? (
                  <>
                    <FlaskConical className="h-2.5 w-2.5 text-warning" />
                    Mock 演示模式
                  </>
                ) : (
                  '已连接 · 云端持久同步'
                )}
              </p>
            </div>
          </div>
          <div className="flex shrink-0 items-center gap-0.5">
            <Button
              variant="ghost"
              size="icon"
              onClick={() => {
                onOpenSettings();
                if (isMobile) onCloseMobile();
              }}
              aria-label="打开设置"
              title="偏好与连接设置"
            >
              <Settings className="h-4 w-4" />
            </Button>
            <Button
              variant="ghost"
              size="icon"
              onClick={onLogout}
              aria-label="退出登录"
              title="退出登录"
            >
              <LogOut className="h-4 w-4" />
            </Button>
          </div>
        </div>
        {loading && conversations.length > 0 ? (
          <div className="mt-1.5 flex items-center justify-center gap-1 text-[11px] text-ink-muted">
            <Loader2 className="h-3 w-3 animate-spin" />
            同步会话列表中…
          </div>
        ) : null}
      </div>
    </div>
  );

  return (
    <>
      {/* Desktop Sidebar */}
      <aside
        aria-label="会话侧边栏"
        className={[
          'hidden shrink-0 border-r border-border transition-[width] duration-200 md:block',
          desktopOpen ? 'w-[276px]' : 'w-0 overflow-hidden border-r-0',
        ].join(' ')}
      >
        {desktopOpen ? renderContent(false) : null}
      </aside>

      {/* Mobile Drawer */}
      {mobileOpen ? (
        <div
          className="fixed inset-0 z-40 flex md:hidden"
          role="dialog"
          aria-modal="true"
          aria-label="会话列表抽屉"
        >
          <div className="h-full w-[284px] max-w-[85vw] border-r border-border shadow-2xl">
            {renderContent(true)}
          </div>
          <button
            type="button"
            aria-label="关闭侧边栏遮罩"
            onClick={onCloseMobile}
            className="flex-1 bg-black/45 backdrop-blur-[1px]"
          />
        </div>
      ) : null}
    </>
  );
}
