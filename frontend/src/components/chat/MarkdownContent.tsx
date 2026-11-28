import { isValidElement, useMemo, useState, type ReactNode } from 'react';
import ReactMarkdown from 'react-markdown';
import remarkGfm from 'remark-gfm';
import rehypeHighlight from 'rehype-highlight';
import bash from 'highlight.js/lib/languages/bash';
import c from 'highlight.js/lib/languages/c';
import cmake from 'highlight.js/lib/languages/cmake';
import cpp from 'highlight.js/lib/languages/cpp';
import css from 'highlight.js/lib/languages/css';
import diff from 'highlight.js/lib/languages/diff';
import dockerfile from 'highlight.js/lib/languages/dockerfile';
import http from 'highlight.js/lib/languages/http';
import javascript from 'highlight.js/lib/languages/javascript';
import json from 'highlight.js/lib/languages/json';
import lua from 'highlight.js/lib/languages/lua';
import markdown from 'highlight.js/lib/languages/markdown';
import python from 'highlight.js/lib/languages/python';
import sql from 'highlight.js/lib/languages/sql';
import typescript from 'highlight.js/lib/languages/typescript';
import xml from 'highlight.js/lib/languages/xml';
import yaml from 'highlight.js/lib/languages/yaml';
import { Check, Copy, WrapText } from 'lucide-react';

const HIGHLIGHT_LANGUAGES = {
  bash,
  sh: bash,
  shell: bash,
  c,
  cmake,
  cpp,
  'c++': cpp,
  css,
  diff,
  dockerfile,
  http,
  javascript,
  js: javascript,
  json,
  lua,
  markdown,
  md: markdown,
  python,
  py: python,
  sql,
  typescript,
  ts: typescript,
  html: xml,
  xml,
  yaml,
  yml: yaml,
};

function extractPlainText(node: ReactNode): string {
  if (typeof node === 'string' || typeof node === 'number') return String(node);
  if (Array.isArray(node)) return node.map(extractPlainText).join('');
  if (isValidElement<{ children?: ReactNode }>(node)) {
    return extractPlainText(node.props.children);
  }
  return '';
}

function detectLanguage(node: ReactNode): string {
  if (!isValidElement<{ className?: string }>(node)) return 'text';
  const className = node.props.className ?? '';
  const match = className.match(/language-([a-z0-9_+-]+)/i);
  return match ? match[1] : 'text';
}

interface CodeBlockProps {
  children: ReactNode;
  defaultWrap: boolean;
}

function CodeBlock({ children, defaultWrap }: CodeBlockProps) {
  const [copied, setCopied] = useState(false);
  const [wrapped, setWrapped] = useState(defaultWrap);

  const language = detectLanguage(children);
  const rawCode = useMemo(() => extractPlainText(children).replace(/\n$/, ''), [children]);

  const handleCopy = async () => {
    try {
      await navigator.clipboard.writeText(rawCode);
      setCopied(true);
      setTimeout(() => setCopied(false), 1800);
    } catch {
      // Clipboard API may be unavailable on non-HTTPS non-localhost origins.
    }
  };

  return (
    <div className="my-4 overflow-hidden rounded-xl border border-border bg-code-bg">
      <div className="flex items-center justify-between gap-2 border-b border-border bg-code-header px-3.5 py-1.5">
        <span className="font-mono text-[11px] font-medium tracking-wide text-ink-muted uppercase">
          {language}
        </span>
        <div className="flex items-center gap-1">
          <button
            type="button"
            onClick={() => setWrapped((prev) => !prev)}
            title={wrapped ? '关闭自动换行' : '开启自动换行'}
            className={[
              'inline-flex items-center gap-1 rounded-md px-2 py-0.5 text-[11px] transition-colors',
              wrapped
                ? 'bg-accent-soft text-accent-ink'
                : 'text-ink-muted hover:bg-hover hover:text-ink',
            ].join(' ')}
          >
            <WrapText className="h-3 w-3" />
            <span className="hidden sm:inline">换行</span>
          </button>
          <button
            type="button"
            onClick={() => void handleCopy()}
            aria-label="复制代码"
            className="inline-flex items-center gap-1 rounded-md px-2 py-0.5 text-[11px] text-ink-secondary transition-colors hover:bg-hover hover:text-ink"
          >
            {copied ? (
              <>
                <Check className="h-3 w-3 text-success" />
                <span className="text-success">已复制</span>
              </>
            ) : (
              <>
                <Copy className="h-3 w-3" />
                <span>复制</span>
              </>
            )}
          </button>
        </div>
      </div>
      <pre
        className={[
          'm-0 overflow-x-auto px-4 py-3.5 font-mono text-[13px] leading-relaxed',
          wrapped ? 'whitespace-pre-wrap break-words' : 'whitespace-pre',
        ].join(' ')}
      >
        {children}
      </pre>
    </div>
  );
}

interface MarkdownContentProps {
  content: string;
  codeWrap: boolean;
  streaming?: boolean;
}

export function MarkdownContent({ content, codeWrap, streaming = false }: MarkdownContentProps) {
  const rehypePlugins = useMemo(
    () => [[rehypeHighlight, { languages: HIGHLIGHT_LANGUAGES, ignoreMissing: true }] as never],
    [],
  );

  return (
    <div className="study-prose">
      <ReactMarkdown
        remarkPlugins={[remarkGfm]}
        rehypePlugins={rehypePlugins}
        components={{
          pre({ children }) {
            return <CodeBlock defaultWrap={codeWrap}>{children}</CodeBlock>;
          },
          table({ children }) {
            return (
              <div className="study-table-wrap">
                <table>{children}</table>
              </div>
            );
          },
          a({ href, children, ...props }) {
            const safeHref = href && /^(https?:|mailto:|\/|#)/i.test(href) ? href : undefined;
            return (
              <a
                href={safeHref}
                target={safeHref?.startsWith('http') ? '_blank' : undefined}
                rel={safeHref?.startsWith('http') ? 'noopener noreferrer' : undefined}
                {...props}
              >
                {children}
              </a>
            );
          },
        }}
      >
        {content}
      </ReactMarkdown>
      {streaming ? <span className="stream-caret" aria-hidden="true" /> : null}
    </div>
  );
}
