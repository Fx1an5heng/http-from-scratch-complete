export type ApiMode = 'real' | 'mock';
export type ApiModePreference = 'auto' | 'real' | 'mock';

export type MessageRole = 'user' | 'assistant';

export interface UserProfile {
  username: string;
}

export interface ModelsResponse {
  model_options: string[];
  default: string;
}

export interface ConversationSummary {
  conversation_id: string;
  title: string;
}

export interface ConversationListResponse {
  conversations: ConversationSummary[];
  next_after: string | null;
}

export interface ChatMessage {
  seq_no: number;
  role: MessageRole;
  content: string;
  /** Client-only request metadata populated for responses received in current session */
  requestId?: string;
  latencyMs?: number;
  model?: string;
  /** Indicates message was generated locally in Mock mode */
  isMock?: boolean;
}

export interface ConversationDetail {
  conversation_id: string;
  title: string;
  model: string;
  messages: ChatMessage[];
  next_after: number | null;
}

export interface CreateConversationInput {
  title: string;
  question: string;
  model?: string;
}

export interface CreateConversationResponse {
  conversation_id: string;
  message_count: number;
}

export interface ReplyInput {
  question?: string;
  model?: string;
}

export interface ReplyResponse {
  answer: string;
}

export interface MediaCapabilities {
  image: boolean;
  speech: boolean;
}

export interface ImageClassifyResult {
  label: string;
  confidence: number;
}

export interface TtsCreateResponse {
  task_id: string;
  status: 'pending';
}

export type TtsQueryResponse =
  | { status: 'pending' }
  | { status: 'failed' }
  | { status: 'done'; speech_url: string };

export type SseEvent =
  | { event: 'ready'; data: { model: string } }
  | { event: 'delta'; data: { text: string } }
  | { event: 'done'; data: { answer: string } }
  | { event: 'error'; data: { error: string; status?: number } };

export interface StreamHandlers {
  onReady?: (model: string) => void;
  onDelta: (text: string) => void;
  onDone?: (answer: string) => void;
}

export interface StreamResult {
  answer: string;
  model?: string;
  requestId?: string;
  latencyMs: number;
}

export type MockFaultType =
  | 'none'
  | 'rate_limit_429'
  | 'session_expired_401'
  | 'conflict_409'
  | 'server_overload_503'
  | 'upstream_timeout_504'
  | 'network_offline'
  | 'stream_mid_error';

export interface BackendCapabilities {
  mode: ApiMode;
  streaming: boolean;
  renameConversation: boolean;
  deleteConversation: boolean;
  regenerateInPlace: boolean;
  imageClassify: boolean;
  tts: boolean;
}

export interface HealthProbeResult {
  ok: boolean;
  latencyMs: number;
  detail: string;
}
