import type {
  ApiMode,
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

export interface RequestOptions {
  signal?: AbortSignal;
  timeoutMs?: number;
}

/**
 * Unified API interface implemented by both RealApiClient (C++ HTTP Server)
 * and MockApiClient (local interactive demo).
 */
export interface StudyApiClient {
  readonly mode: ApiMode;
  readonly supportsRenameConversation: boolean;
  readonly supportsDeleteConversation: boolean;
  readonly supportsInPlaceRegenerate: boolean;

  probeHealth(options?: RequestOptions): Promise<HealthProbeResult>;

  // Auth
  getAuthConfig(options?: RequestOptions): Promise<{ invite_required: boolean }>;
  me(options?: RequestOptions): Promise<UserProfile>;
  register(username: string, password: string, inviteCode?: string, options?: RequestOptions): Promise<UserProfile>;
  login(username: string, password: string, options?: RequestOptions): Promise<UserProfile>;
  logout(options?: RequestOptions): Promise<{ signed_out: boolean }>;

  // Models & Media capabilities
  getModels(options?: RequestOptions): Promise<ModelsResponse>;
  getMediaCapabilities(options?: RequestOptions): Promise<MediaCapabilities>;

  // Conversations
  listConversations(cursor?: string | null, limit?: number, options?: RequestOptions): Promise<ConversationListResponse>;
  createConversation(input: CreateConversationInput, options?: RequestOptions): Promise<CreateConversationResponse>;
  getConversation(id: string, after?: number, limit?: number, options?: RequestOptions): Promise<ConversationDetail>;

  // Chat reply (streaming & fallback non-streaming)
  reply(id: string, input: ReplyInput, options?: RequestOptions): Promise<ReplyResponse>;
  streamReply(id: string, input: ReplyInput, handlers: StreamHandlers, options?: RequestOptions): Promise<StreamResult>;

  // Conversation management & in-place regenerate
  renameConversation(id: string, title: string, options?: RequestOptions): Promise<{ conversation_id: string; title: string }>;
  deleteConversation(id: string, options?: RequestOptions): Promise<{ deleted: boolean }>;
  regenerateLastReply(
    id: string,
    model: string | undefined,
    handlers: StreamHandlers,
    options?: RequestOptions,
  ): Promise<StreamResult>;

  // Media
  classifyImage(base64: string, options?: RequestOptions): Promise<ImageClassifyResult>;
  createTtsTask(text: string, options?: RequestOptions): Promise<TtsCreateResponse>;
  queryTtsTask(taskId: string, options?: RequestOptions): Promise<TtsQueryResponse>;

  // Mock fault injector (no-op in Real mode)
  setMockFault?(fault: MockFaultType): void;
}
