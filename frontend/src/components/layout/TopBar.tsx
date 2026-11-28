import {
  FlaskConical,
  Menu,
  Moon,
  PanelLeftOpen,
  Settings,
  Sun,
  Volume2,
  VolumeX,
} from 'lucide-react';
import { ModelSelector } from '@/components/chat/ModelSelector';
import { Badge } from '@/components/ui/Badge';
import { Button } from '@/components/ui/Button';
import type { ApiMode } from '@/types/api';
import type { ResolvedTheme } from '@/types/preferences';

interface TopBarProps {
  title: string;
  apiMode: ApiMode;
  isStreaming: boolean;
  hasPendingTurn: boolean;
  desktopSidebarOpen: boolean;
  models: string[];
  selectedModel: string;
  resolvedTheme: ResolvedTheme;
  autoSpeak: boolean;
  canSpeak: boolean;
  onOpenDesktopSidebar: () => void;
  onOpenMobileSidebar: () => void;
  onSelectModel: (model: string) => void;
  onToggleAutoSpeak: () => void;
  onToggleTheme: () => void;
  onOpenSettings: () => void;
}

export function TopBar({
  title,
  apiMode,
  isStreaming,
  hasPendingTurn,
  desktopSidebarOpen,
  models,
  selectedModel,
  resolvedTheme,
  autoSpeak,
  canSpeak,
  onOpenDesktopSidebar,
  onOpenMobileSidebar,
  onSelectModel,
  onToggleAutoSpeak,
  onToggleTheme,
  onOpenSettings,
}: TopBarProps) {
  return (
    <header className="sticky top-0 z-20 flex h-14 shrink-0 items-center justify-between gap-3 border-b border-border bg-canvas/90 px-3 backdrop-blur-md sm:px-5">
      <div className="flex min-w-0 items-center gap-2">
        <Button
          variant="ghost"
          size="icon"
          className="md:hidden"
          onClick={onOpenMobileSidebar}
          aria-label="打开会话列表"
        >
          <Menu className="h-4 w-4" />
        </Button>

        {!desktopSidebarOpen ? (
          <Button
            variant="ghost"
            size="icon"
            className="hidden md:inline-flex"
            onClick={onOpenDesktopSidebar}
            aria-label="展开侧边栏"
            title="展开侧边栏"
          >
            <PanelLeftOpen className="h-4 w-4" />
          </Button>
        ) : null}

        <div className="flex min-w-0 items-center gap-2">
          <h1 className="truncate text-sm font-semibold tracking-tight text-ink">{title}</h1>
          {isStreaming ? (
            <Badge tone="accent" className="hidden sm:inline-flex">
              生成中
            </Badge>
          ) : hasPendingTurn ? (
            <Badge tone="warning" className="hidden sm:inline-flex">
              待取回回复
            </Badge>
          ) : null}
        </div>
      </div>

      <div className="flex shrink-0 items-center gap-1.5 sm:gap-2">
        <ModelSelector
          models={models}
          selected={selectedModel}
          disabled={isStreaming}
          onChange={onSelectModel}
        />

        {apiMode === 'mock' ? (
          <button
            type="button"
            onClick={onOpenSettings}
            title="当前为 Mock 演示模式，点击切换回实时后端"
            className="hidden items-center gap-1.5 rounded-lg border border-warning/40 bg-warning-soft px-2.5 py-1.5 text-xs font-medium text-warning transition-colors hover:opacity-90 lg:inline-flex"
          >
            <FlaskConical className="h-3.5 w-3.5" />
            <span>Mock 演示</span>
          </button>
        ) : null}

        {canSpeak ? (
          <Button
            variant="ghost"
            size="icon"
            onClick={onToggleAutoSpeak}
            aria-label={autoSpeak ? '关闭回答后自动朗读' : '开启回答后自动朗读'}
            title={autoSpeak ? '自动朗读已开启（点击关闭）' : '开启回答完成后自动朗读'}
            className={autoSpeak ? 'text-accent-ink bg-accent-soft' : ''}
          >
            {autoSpeak ? <Volume2 className="h-4 w-4" /> : <VolumeX className="h-4 w-4" />}
          </Button>
        ) : null}

        <Button
          variant="ghost"
          size="icon"
          onClick={onToggleTheme}
          aria-label="切换浅色或深色主题"
          title="切换主题"
        >
          {resolvedTheme === 'dark' ? <Sun className="h-4 w-4" /> : <Moon className="h-4 w-4" />}
        </Button>

        <Button
          variant="ghost"
          size="icon"
          onClick={onOpenSettings}
          aria-label="打开应用设置"
          title="设置"
          className="hidden sm:inline-flex"
        >
          <Settings className="h-4 w-4" />
        </Button>
      </div>
    </header>
  );
}
