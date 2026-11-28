import type { RequestOptions, StudyApiClient } from '@/api/client';
import { ApiClientError, fromHttpStatus } from '@/lib/errors';
import { validatePassword, validateUsername } from '@/lib/validation';
import type {
  ChatMessage,
  ConversationDetail,
  ConversationListResponse,
  CreateConversationInput,
  CreateConversationResponse,
  HealthProbeResult,
  ImageClassifyResult,
  MediaCapabilities,
  MockFaultType,
  ModelsResponse,
  ReplyInput,
  ReplyResponse,
  StreamHandlers,
  StreamResult,
  TtsCreateResponse,
  TtsQueryResponse,
  UserProfile,
} from '@/types/api';

interface StoredConversation {
  conversation_id: string;
  title: string;
  model: string;
  messages: ChatMessage[];
}

interface MockState {
  currentUser: string | null;
  users: Record<string, string>;
  conversationsByUser: Record<string, StoredConversation[]>;
  ttsPolls: Record<string, number>;
}

const STORAGE_KEY = 'studyroom.mock.state.v1';

function sleep(ms: number, signal?: AbortSignal): Promise<void> {
  return new Promise((resolve, reject) => {
    if (signal?.aborted) {
      reject(new DOMException('Aborted', 'AbortError'));
      return;
    }
    const timer = setTimeout(() => {
      signal?.removeEventListener('abort', onAbort);
      resolve();
    }, ms);
    const onAbort = () => {
      clearTimeout(timer);
      reject(new DOMException('Aborted', 'AbortError'));
    };
    signal?.addEventListener('abort', onAbort, { once: true });
  });
}

function makeSeedConversations(): StoredConversation[] {
  return [
    {
      conversation_id: 'mock-conv-001',
      title: 'Muduo 主从 Reactor 与业务线程池解耦',
      model: 'deepseek',
      messages: [
        {
          seq_no: 1,
          role: 'user',
          content: '在 Muduo HTTP 服务里，为什么不能直接在 onMessage 回调中执行 MySQL 或大模型请求？',
        },
        {
          seq_no: 2,
          role: 'assistant',
          model: 'deepseek',
          requestId: 'mock-req-101',
          latencyMs: 640,
          isMock: true,
          content: `在 Muduo 的 **One Loop Per Thread（主从 Reactor）** 模型中，\`onMessage()\` 运行在该 TCP 连接所属的 **I/O EventLoop 线程** 上。

如果把同步阻塞的 MySQL 查询或耗时的 LLM HTTP 请求直接放进 \`onMessage()\`，会产生三个连锁问题：

1. **阻塞同线程的所有连接**：一条 I/O 线程通常通过 \`epoll_wait\` 同时托管成百上千条活跃连接，单次 3 秒的模型调用会让同线程其他连接的读、写、定时器和心跳全部卡死。
2. **破坏接收超时与背压机制**：慢请求无法按时触发 10 秒接收定时器，写缓冲也无法及时排空。
3. **无法控制并发上限**：大量慢请求堆积会直接耗尽数据库连接池或 FD。

### 推荐解耦链路（对应本项目 \`HttpServer.cpp\`）

| 阶段 | 所属线程 | 核心职责 | 关键保护 |
| --- | --- | --- | --- |
| 报文解析 | I/O EventLoop | 增量解析 HTTP/1.1 请求与限额校验 | 8 KiB 行 / 32 KiB 头 / 1 MiB 体 |
| 非阻塞准入 | I/O EventLoop | 检查 \`inFlightTasks_ < maxInFlightTasks_\` | 饱和立刻返回 **503**，绝不阻塞 I/O |
| 业务执行 | Worker ThreadPool | Session、Redis 限流、MySQL 事务、libcurl 模型 | RAII \`TaskGuard\` 保证名额归还 |
| 安全回包 | 原 I/O EventLoop | \`queueInLoop()\` 切回原线程发送数据 | \`disconnected\` 原子标记 + 写缓冲上限 |

\`\`\`cpp
// 在业务线程执行完后，切回连接所属 I/O EventLoop 安全发送响应
queueForConnection(conn, [this, conn, headersOnly, response = std::move(response)]() mutable {
    if (conn->connected()) {
        sendWorkerResponse(conn, response, headersOnly);
    }
});
\`\`\`

> **关键设计**：在调用大模型 API 之前，应先释放 MySQL 连接池的 RAII \`Lease\`，等流式结果完整返回后再重新借连接开启事务写入，避免长耗时上游拖垮连接池。`,
        },
      ],
    },
    {
      conversation_id: 'mock-conv-002',
      title: 'Transactional Outbox 与 RabbitMQ 幂等落库',
      model: 'rag',
      messages: [
        {
          seq_no: 1,
          role: 'user',
          content: '聊天消息通过 RabbitMQ 异步写库时，怎么避免重复投递和刷新丢消息？',
        },
        {
          seq_no: 2,
          role: 'assistant',
          model: 'rag',
          requestId: 'mock-req-102',
          latencyMs: 520,
          isMock: true,
          content: `要同时解决 **写后立即可读（Read-Your-Writes）** 与 **消费者重投幂等**，最稳妥的方案是 **Transactional Outbox + 统一视图 + 提交后 ACK**：

1. **事务内写 Outbox**：请求完成时在同一个 MySQL 事务中写入 \`ai_study.chat_outbox\`，并由 \`(conversation_id, seq_no)\` 唯一键防并发写冲突。
2. **统一读取视图**：历史查询读取 \`ai_study.visible_chat_messages\`（\`chat_messages UNION ALL chat_outbox\`），哪怕 RabbitMQ 暂时宕机，刷新页面依然能立刻看到刚生成的对话。
3. **消费端幂等搬迁**：消费者拿到 \`event_id\` 后开启事务 \`SELECT ... FOR UPDATE\`，若该行已搬迁则直接提交并 \`BasicAck\`；否则搬入 \`chat_messages\` 并删除 \`chat_outbox\` 行，**事务提交成功后再 ACK**。

\`\`\`sql
CREATE OR REPLACE SQL SECURITY INVOKER VIEW ai_study.visible_chat_messages AS
SELECT conversation_id, seq_no, role, content FROM ai_study.chat_messages
UNION ALL
SELECT conversation_id, seq_no, role, content FROM ai_study.chat_outbox;
\`\`\`

来源：C++ HTTP Service 工程架构设计手册 · 异步持久化章节`,
        },
      ],
    },
    {
      conversation_id: 'mock-conv-003',
      title: 'Redis 分布式 Session 与 Lua 原子限流',
      model: 'tools',
      messages: [
        {
          seq_no: 1,
          role: 'user',
          content: '为什么 Redis 限流推荐用 Lua 脚本而不是分两条命令 INCR + EXPIRE？',
        },
        {
          seq_no: 2,
          role: 'assistant',
          model: 'tools',
          requestId: 'mock-req-103',
          latencyMs: 490,
          isMock: true,
          content: `如果客户端分两次发送 \`INCR\` 和 \`EXPIRE\`，当进程在两条命令之间崩溃或网络超时时，该限流 Key 就会变成**永不过期**（\`TTL = -1\`），导致该 IP 被永久封禁。

通过 \`EVAL\` 执行短小 Lua 脚本，Redis 会在单线程事件循环中**原子执行**计数与过期设置，并直接返回剩余窗口时间用于响应头 \`Retry-After\`：

\`\`\`lua
local n = redis.call('INCR', KEYS[1])
if n == 1 or redis.call('TTL', KEYS[1]) < 0 then
  redis.call('EXPIRE', KEYS[1], ARGV[1])
end
return {n, redis.call('TTL', KEYS[1])}
\`\`\`

- **Session 续期**：同样利用 Redis 7 的 \`GETEX key EX ttl\` 一条命令原子完成读取与滑动续期，避免额外往返。`,
        },
      ],
    },
  ];
}

function loadMockState(): MockState {
  try {
    const raw = localStorage.getItem(STORAGE_KEY);
    if (raw) {
      const parsed = JSON.parse(raw) as MockState;
      if (parsed && typeof parsed === 'object' && parsed.users && parsed.conversationsByUser) {
        return parsed;
      }
    }
  } catch {
    // Ignore corrupted localStorage and recreate clean state.
  }
  return {
    currentUser: 'demo_learner',
    users: { demo_learner: 'demo1234' },
    conversationsByUser: {
      demo_learner: makeSeedConversations(),
    },
    ttsPolls: {},
  };
}

function saveMockState(state: MockState): void {
  try {
    localStorage.setItem(STORAGE_KEY, JSON.stringify(state));
  } catch {
    // Ignore storage quota issues.
  }
}

function generateMockAnswer(question: string, model: string, variant = 0): string {
  const lower = question.toLowerCase();
  const variantNote = variant > 0 ? `\n\n> *（已通过 Mock 模式第 ${variant + 1} 次重新生成）*` : '';

  if (model === 'rag') {
    return `根据知识库检索结果，针对「**${question.slice(0, 60)}**」整理核心要点如下：

### 核心结论
1. **边界清晰**：将协议解析、线程调度与业务持久化严格分层，避免状态耦合。
2. **失败可恢复**：任何跨进程或跨网络调用都应定义超时、重试上限与幂等键。

\`\`\`cpp
// 示例：基于 RAII Lease 保证异常路径自动归还数据库连接
auto lease = pool.acquireFor(std::chrono::milliseconds(500));
if (!lease) {
    throw ApiError(HttpResponse::k503ServiceUnavailable, "Database temporarily unavailable");
}
\`\`\`

来源：http-from-scratch-complete 架构手册
来源：CppAIService V2 工程验收文档${variantNote}`;
  }

  if (model === 'tools') {
    const now = new Date();
    const iso = now.toISOString().replace('T', ' ').slice(0, 19);
    return `已进入 **两段式工具调用模式（Mock 演示）**，第一轮结构化工具决策已完成参数校验与执行：

- **调用工具**：\`${lower.includes('天气') || lower.includes('weather') ? 'get_weather' : 'get_time'}\`
- **工具返回数据**：\`{"timestamp_utc": "${iso}", "status": "ok", "source": "MockToolRegistry"}\`

### 第二轮综合回答
针对你的问题「${question.slice(0, 80)}」：

1. 工具提示词与中间 JSON 仅保存在临时推理上下文中，**不会污染** MySQL 里的持久对话历史。
2. 如果模型第一轮输出的是普通自然语言而非工具 JSON，服务会自动回退到普通回答路径，不会报错中断。${variantNote}`;
  }

  if (lower.includes('tcp') || lower.includes('粘包')) {
    return `**TCP 粘包 / 拆包**本质上不是 TCP 的 Bug，而是因为 TCP 是**面向字节流（Byte Stream）**的传输协议——内核发送缓冲区和接收缓冲区只维护连续字节，不保留应用层“消息边界”。

### 为什么会出现？
- **粘包**：应用层连续 \`send()\` 两次小报文，发送端 Nagle 算法或接收端未能及时 \`read()\`，一次 \`recv()\` 读出了两条拼接在一起的数据。
- **拆包**：单条报文超过 MSS 或接收窗口剩余空间，分多次 TCP 段到达。

### HTTP/1.1 的定界方案（与本项目 \`HttpContext.cpp\` 一致）
1. **头部边界**：使用空行 \`\\r\\n\\r\\n\` 划分请求行/头部与正文。
2. **定长正文**：使用 \`Content-Length\` 精确消费指定字节数，把粘在一起的下一条流水线请求留在 Muduo \`Buffer\` 里。
3. **流式正文**：使用 \`Transfer-Encoding: chunked\` 按十六进制块长度逐块读取，直至 \`0\\r\\n\\r\\n\`。

\`\`\`cpp
// HttpContext 增量解析：数据不足时直接返回 true，等待下一次 epoll 可读事件
if (buf->readableBytes() < length) {
    return true;
}
request_.setBody(buf->retrieveAsString(length));
state_ = kGotAll;
\`\`\`${variantNote}`;
  }

  if (lower.includes('raii') || lower.includes('连接池')) {
    return `数据库连接池引入 **move-only RAII \`Lease\`**，核心目的是把“归还连接”从程序员的记忆义务变成 **C++ 作用域析构的确定性保证**。

### 对比传统手写归还
| 维度 | 手动 \`release(conn)\` | Move-Only RAII \`Lease\` |
| --- | --- | --- |
| 抛异常路径 | 容易漏还，连接池逐渐枯竭 | 栈展开自动触发 \`~Lease()\` 归还 |
| 未提交事务 | 脏事务被下一位借用者继承 | 归还前执行 \`resetForReuse()\` 自动回滚 |
| 池先于 Lease 销毁 | 裸指针悬空 UB | Lease 持有 \`shared_ptr<State>\`，安全销毁连接 |

\`\`\`cpp
// 离开作用域自动归还，且清理连接时不持有连接池 mutex
DbConnectionPool::Lease::~Lease() {
    release();
}
\`\`\`${variantNote}`;
  }

  if (lower.includes('epoll') || lower.includes('poll')) {
    return `\`epoll\` 相比 \`select / poll\` 的核心优势在于**把“关注哪些 fd”和“等待就绪事件”拆开**，避免了每次等待时全量拷贝与线性扫描：

- **数据结构**：\`epoll\` 在内核维护一颗**红黑树**（O(log N) 增删改 fd）和一条**就绪双向链表**（\`rdlist\`）。
- **事件通知**：网卡中断驱动回调 \`ep_poll_callback\`，只把真正就绪的 fd 挂入 \`rdlist\`，因此 \`epoll_wait\` 只返回活跃连接（时间复杂度 O(活跃数) 而非 O(总连接数)）。
- **Muduo 的选择**：Muduo 默认采用 **LT（水平触发）** 模式配合非阻塞 I/O 与应用层 \`Buffer\`，既保证一次读不完不会丢事件，也避免了 ET 模式下复杂的饥饿与读写循环陷阱。${variantNote}`;
  }

  return `已收到你的问题：「**${question.slice(0, 100)}**」（当前运行在 **本地 Mock 演示模式**，使用模型策略：\`${model || 'deepseek'}\`）。

### 思路拆解
1. **问题定位**：先明确该需求在「网络层 → 协议层 → 业务线程池 → 存储层」中的职责边界。
2. **关键实现**：优先保证资源生命周期（RAII）、并发安全与失败回滚，再针对热点路径做基准压测。
3. **验证清单**：分别覆盖正常路径、超时/取消路径、异常输入与重启恢复。

\`\`\`cpp
// 提示：可在右上角「设置」中切换至「实时 C++ 后端 (/api)」模式
// 以直接连接运行在 WSL 中的 tcp_server（支持真实 DeepSeek SSE、MySQL 与 Redis）。
\`\`\`${variantNote}`;
}

function createSilentWavDataUrl(): string {
  // Generates a brief pleasant 440Hz chime as a local Blob URL (allowed by CSP `media-src 'self' https:` — note blob is used only in mock mode).
  const sampleRate = 8000;
  const durationSec = 0.6;
  const numSamples = Math.floor(sampleRate * durationSec);
  const buffer = new ArrayBuffer(44 + numSamples * 2);
  const view = new DataView(buffer);

  const writeStr = (offset: number, str: string) => {
    for (let i = 0; i < str.length; i++) view.setUint8(offset + i, str.charCodeAt(i));
  };

  writeStr(0, 'RIFF');
  view.setUint32(4, 36 + numSamples * 2, true);
  writeStr(8, 'WAVE');
  writeStr(12, 'fmt ');
  view.setUint32(16, 16, true);
  view.setUint16(20, 1, true);
  view.setUint16(22, 1, true);
  view.setUint32(24, sampleRate, true);
  view.setUint32(28, sampleRate * 2, true);
  view.setUint16(32, 2, true);
  view.setUint16(34, 16, true);
  writeStr(36, 'data');
  view.setUint32(40, numSamples * 2, true);

  for (let i = 0; i < numSamples; i++) {
    const t = i / sampleRate;
    const envelope = Math.exp(-t * 5);
    const freq = t < 0.25 ? 523.25 : 659.25;
    const sample = Math.sin(2 * Math.PI * freq * t) * 0.22 * envelope;
    view.setInt16(44 + i * 2, Math.floor(sample * 32767), true);
  }

  return URL.createObjectURL(new Blob([buffer], { type: 'audio/wav' }));
}

export class MockApiClient implements StudyApiClient {
  readonly mode = 'mock' as const;
  readonly supportsRenameConversation = true;
  readonly supportsDeleteConversation = true;
  readonly supportsInPlaceRegenerate = true;

  private state: MockState;
  private fault: MockFaultType = 'none';
  private variantCounter = 0;

  constructor(initialState?: MockState) {
    this.state = initialState ?? loadMockState();
  }

  setMockFault(fault: MockFaultType): void {
    this.fault = fault;
  }

  private consumeFault(context: 'general' | 'stream' = 'general'): void {
    const active = this.fault;
    if (active === 'none') return;
    if (active === 'stream_mid_error' && context !== 'stream') return;
    this.fault = 'none';

    switch (active) {
      case 'rate_limit_429':
        throw fromHttpStatus(429, 'Rate limit exceeded', {
          requestId: `mock-429-${Date.now()}`,
          retryAfterHeader: '12',
        });
      case 'session_expired_401':
        this.state.currentUser = null;
        saveMockState(this.state);
        throw fromHttpStatus(401, 'Sign in required', { requestId: `mock-401-${Date.now()}` });
      case 'conflict_409':
        throw fromHttpStatus(409, 'Conversation changed while the model was running', {
          requestId: `mock-409-${Date.now()}`,
        });
      case 'server_overload_503':
        throw fromHttpStatus(503, 'Service Unavailable', { requestId: `mock-503-${Date.now()}` });
      case 'upstream_timeout_504':
        throw fromHttpStatus(504, 'Upstream request timed out', { requestId: `mock-504-${Date.now()}` });
      case 'network_offline':
        throw new ApiClientError({
          kind: 'network',
          message: '网络连接中断（Mock 故障模拟），请检查网络后重试',
          retryable: true,
        });
      default:
        break;
    }
  }

  private requireUser(): string {
    if (!this.state.currentUser) {
      throw fromHttpStatus(401, 'Sign in required');
    }
    return this.state.currentUser;
  }

  private userConversations(username: string): StoredConversation[] {
    if (!this.state.conversationsByUser[username]) {
      this.state.conversationsByUser[username] = makeSeedConversations();
    }
    return this.state.conversationsByUser[username];
  }

  async probeHealth(): Promise<HealthProbeResult> {
    return {
      ok: true,
      latencyMs: 1,
      detail: '本地 Mock API 引擎运行中（全部数据保存在浏览器 localStorage）',
    };
  }

  async getAuthConfig(): Promise<{ invite_required: boolean }> {
    return { invite_required: false };
  }

  async me(options?: RequestOptions): Promise<UserProfile> {
    await sleep(120, options?.signal);
    this.consumeFault();
    const username = this.requireUser();
    return { username };
  }

  async register(
    username: string,
    password: string,
    _inviteCode?: string,
    options?: RequestOptions,
  ): Promise<UserProfile> {
    await sleep(240, options?.signal);
    this.consumeFault();
    const userErr = validateUsername(username);
    if (userErr) throw fromHttpStatus(400, userErr);
    const passErr = validatePassword(password);
    if (passErr) throw fromHttpStatus(400, passErr);
    if (this.state.users[username]) {
      throw fromHttpStatus(409, 'Username is already registered');
    }
    this.state.users[username] = password;
    this.state.conversationsByUser[username] = makeSeedConversations();
    saveMockState(this.state);
    return { username };
  }

  async login(username: string, password: string, options?: RequestOptions): Promise<UserProfile> {
    await sleep(220, options?.signal);
    this.consumeFault();
    if (!this.state.users[username] || this.state.users[username] !== password) {
      throw fromHttpStatus(401, 'Invalid username or password');
    }
    this.state.currentUser = username;
    saveMockState(this.state);
    return { username };
  }

  async logout(options?: RequestOptions): Promise<{ signed_out: boolean }> {
    await sleep(120, options?.signal);
    this.state.currentUser = null;
    saveMockState(this.state);
    return { signed_out: true };
  }

  async getModels(options?: RequestOptions): Promise<ModelsResponse> {
    await sleep(80, options?.signal);
    this.requireUser();
    return {
      model_options: ['deepseek', 'bailian', 'rag', 'tools'],
      default: 'deepseek',
    };
  }

  async getMediaCapabilities(options?: RequestOptions): Promise<MediaCapabilities> {
    await sleep(80, options?.signal);
    this.requireUser();
    return { image: true, speech: true };
  }

  async listConversations(
    cursor?: string | null,
    limit = 30,
    options?: RequestOptions,
  ): Promise<ConversationListResponse> {
    await sleep(110, options?.signal);
    this.consumeFault();
    const user = this.requireUser();
    const all = this.userConversations(user);
    const startIdx = cursor ? all.findIndex((c) => c.conversation_id === cursor) + 1 : 0;
    const slice = all.slice(Math.max(0, startIdx), Math.max(0, startIdx) + limit);
    const hasMore = Math.max(0, startIdx) + limit < all.length;
    return {
      conversations: slice.map((c) => ({ conversation_id: c.conversation_id, title: c.title })),
      next_after: hasMore && slice.length > 0 ? slice[slice.length - 1].conversation_id : null,
    };
  }

  async createConversation(
    input: CreateConversationInput,
    options?: RequestOptions,
  ): Promise<CreateConversationResponse> {
    await sleep(140, options?.signal);
    this.consumeFault();
    const user = this.requireUser();
    const id = `mock-${Date.now().toString(36)}-${Math.random().toString(36).slice(2, 7)}`;
    const conv: StoredConversation = {
      conversation_id: id,
      title: input.title,
      model: input.model || 'deepseek',
      messages: [{ seq_no: 1, role: 'user', content: input.question }],
    };
    this.userConversations(user).unshift(conv);
    saveMockState(this.state);
    return { conversation_id: id, message_count: 1 };
  }

  async getConversation(
    id: string,
    after = 0,
    limit = 100,
    options?: RequestOptions,
  ): Promise<ConversationDetail> {
    await sleep(90, options?.signal);
    this.consumeFault();
    const user = this.requireUser();
    const conv = this.userConversations(user).find((c) => c.conversation_id === id);
    if (!conv) throw fromHttpStatus(404, 'Conversation not found');
    const filtered = conv.messages.filter((m) => m.seq_no > after);
    const page = filtered.slice(0, limit);
    const hasMore = filtered.length > limit;
    return {
      conversation_id: conv.conversation_id,
      title: conv.title,
      model: conv.model,
      messages: page,
      next_after: hasMore && page.length > 0 ? page[page.length - 1].seq_no : null,
    };
  }

  async reply(id: string, input: ReplyInput, options?: RequestOptions): Promise<ReplyResponse> {
    const result = await this.streamReply(id, input, { onDelta: () => undefined }, options);
    return { answer: result.answer };
  }

  async streamReply(
    id: string,
    input: ReplyInput,
    handlers: StreamHandlers,
    options?: RequestOptions,
  ): Promise<StreamResult> {
    const started = performance.now();
    this.consumeFault();
    const user = this.requireUser();
    const conv = this.userConversations(user).find((c) => c.conversation_id === id);
    if (!conv) throw fromHttpStatus(404, 'Conversation not found');

    const last = conv.messages[conv.messages.length - 1];
    const pending = last?.role === 'user';
    if (pending && input.question) {
      throw fromHttpStatus(409, 'Complete the outstanding turn first');
    }
    if (!pending && !input.question) {
      throw fromHttpStatus(409, 'A new question is required');
    }

    const questionText = pending ? last.content : input.question ?? '';
    const activeModel = input.model || conv.model || 'deepseek';
    const requestId = `mock-req-${Date.now().toString(36)}`;

    await sleep(180, options?.signal);
    handlers.onReady?.(activeModel);

    const answer = generateMockAnswer(questionText, activeModel);
    const midStreamFault = this.fault === 'stream_mid_error';
    if (midStreamFault) this.fault = 'none';

    const chunks = answer.match(/[\s\S]{1,12}/g) ?? [answer];
    let emitted = 0;
    for (const chunk of chunks) {
      await sleep(22, options?.signal);
      handlers.onDelta(chunk);
      emitted++;
      if (midStreamFault && emitted >= Math.min(8, chunks.length)) {
        throw new ApiClientError({
          kind: 'server',
          message: '模型流式输出中途异常中断（Mock 故障模拟），未保存残缺内容',
          requestId,
          retryable: true,
        });
      }
    }

    let nextSeq = last ? last.seq_no : 0;
    if (!pending && input.question) {
      conv.messages.push({ seq_no: ++nextSeq, role: 'user', content: input.question });
    }
    const latencyMs = Math.round(performance.now() - started);
    conv.model = activeModel;
    conv.messages.push({
      seq_no: ++nextSeq,
      role: 'assistant',
      content: answer,
      model: activeModel,
      requestId,
      latencyMs,
      isMock: true,
    });
    saveMockState(this.state);

    handlers.onDone?.(answer);
    return { answer, model: activeModel, requestId, latencyMs };
  }

  async renameConversation(
    id: string,
    title: string,
    options?: RequestOptions,
  ): Promise<{ conversation_id: string; title: string }> {
    await sleep(90, options?.signal);
    const user = this.requireUser();
    const conv = this.userConversations(user).find((c) => c.conversation_id === id);
    if (!conv) throw fromHttpStatus(404, 'Conversation not found');
    conv.title = title.trim() || conv.title;
    saveMockState(this.state);
    return { conversation_id: conv.conversation_id, title: conv.title };
  }

  async deleteConversation(id: string, options?: RequestOptions): Promise<{ deleted: boolean }> {
    await sleep(90, options?.signal);
    const user = this.requireUser();
    const list = this.userConversations(user);
    const index = list.findIndex((c) => c.conversation_id === id);
    if (index === -1) throw fromHttpStatus(404, 'Conversation not found');
    list.splice(index, 1);
    saveMockState(this.state);
    return { deleted: true };
  }

  async regenerateLastReply(
    id: string,
    model: string | undefined,
    handlers: StreamHandlers,
    options?: RequestOptions,
  ): Promise<StreamResult> {
    const started = performance.now();
    this.consumeFault();
    const user = this.requireUser();
    const conv = this.userConversations(user).find((c) => c.conversation_id === id);
    if (!conv || conv.messages.length === 0) throw fromHttpStatus(404, 'Conversation not found');

    const last = conv.messages[conv.messages.length - 1];
    if (last.role === 'user') {
      return this.streamReply(id, { model }, handlers, options);
    }

    const prevUser = [...conv.messages].reverse().find((m) => m.role === 'user');
    const questionText = prevUser?.content ?? '';
    const activeModel = model || conv.model || 'deepseek';
    const requestId = `mock-regen-${Date.now().toString(36)}`;

    await sleep(160, options?.signal);
    handlers.onReady?.(activeModel);

    const answer = generateMockAnswer(questionText, activeModel, ++this.variantCounter);
    const chunks = answer.match(/[\s\S]{1,14}/g) ?? [answer];
    for (const chunk of chunks) {
      await sleep(20, options?.signal);
      handlers.onDelta(chunk);
    }

    const latencyMs = Math.round(performance.now() - started);
    conv.model = activeModel;
    conv.messages[conv.messages.length - 1] = {
      ...last,
      content: answer,
      model: activeModel,
      requestId,
      latencyMs,
      isMock: true,
    };
    saveMockState(this.state);

    handlers.onDone?.(answer);
    return { answer, model: activeModel, requestId, latencyMs };
  }

  async classifyImage(base64: string, options?: RequestOptions): Promise<ImageClassifyResult> {
    await sleep(650, options?.signal);
    this.consumeFault();
    this.requireUser();
    if (!base64 || base64.length < 16) {
      throw fromHttpStatus(400, 'Expected a valid bounded JPEG or PNG image');
    }
    const labels = [
      { label: 'n02111889 Samoyed, Samoyede', confidence: 0.91 },
      { label: 'n02123045 tabby, tabby cat', confidence: 0.86 },
      { label: 'n03642806 laptop, laptop computer', confidence: 0.78 },
      { label: 'n07930864 cup', confidence: 0.42 },
    ];
    const hash = base64.length % labels.length;
    return labels[hash];
  }

  async createTtsTask(text: string, options?: RequestOptions): Promise<TtsCreateResponse> {
    await sleep(220, options?.signal);
    this.consumeFault();
    this.requireUser();
    if (!text.trim()) throw fromHttpStatus(400, 'Expected string field text');
    const id = `mock-tts-${Date.now().toString(36)}`;
    this.state.ttsPolls[id] = 0;
    return { task_id: id, status: 'pending' };
  }

  async queryTtsTask(taskId: string, options?: RequestOptions): Promise<TtsQueryResponse> {
    await sleep(320, options?.signal);
    this.consumeFault();
    this.requireUser();
    const count = (this.state.ttsPolls[taskId] ?? 0) + 1;
    this.state.ttsPolls[taskId] = count;
    if (count < 2) return { status: 'pending' };
    return { status: 'done', speech_url: createSilentWavDataUrl() };
  }
}
