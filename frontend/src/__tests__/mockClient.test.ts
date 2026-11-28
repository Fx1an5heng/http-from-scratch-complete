import { describe, expect, it } from 'vitest';
import { MockApiClient } from '@/api/mockClient';

describe('MockApiClient end-to-end contract', () => {
  it('supports register, login, create conversation, stream reply, rename and delete', async () => {
    const client = new MockApiClient({
      currentUser: null,
      users: {},
      conversationsByUser: {},
      ttsPolls: {},
    });

    await client.register('alice_dev', 'password123');
    const user = await client.login('alice_dev', 'password123');
    expect(user.username).toBe('alice_dev');

    const created = await client.createConversation({
      title: 'TCP 粘包测试',
      question: '解释 TCP 粘包',
      model: 'deepseek',
    });
    expect(created.message_count).toBe(1);

    let receivedDeltas = '';
    const streamed = await client.streamReply(
      created.conversation_id,
      { model: 'deepseek' },
      {
        onDelta: (chunk) => {
          receivedDeltas += chunk;
        },
      },
    );
    expect(receivedDeltas.length).toBeGreaterThan(20);
    expect(streamed.answer).toBe(receivedDeltas);

    const detail = await client.getConversation(created.conversation_id);
    expect(detail.messages).toHaveLength(2);
    expect(detail.messages[1].role).toBe('assistant');

    const renamed = await client.renameConversation(created.conversation_id, '新标题');
    expect(renamed.title).toBe('新标题');

    const deleted = await client.deleteConversation(created.conversation_id);
    expect(deleted.deleted).toBe(true);
    await expect(client.getConversation(created.conversation_id)).rejects.toThrow();
  });

  it('injects configured 429 rate-limit fault on next request and resets automatically', async () => {
    const client = new MockApiClient({
      currentUser: 'demo_learner',
      users: { demo_learner: 'demo1234' },
      conversationsByUser: { demo_learner: [] },
      ttsPolls: {},
    });

    client.setMockFault('rate_limit_429');
    await expect(client.listConversations()).rejects.toMatchObject({
      kind: 'rate_limited',
      status: 429,
      retryAfterSeconds: 12,
    });

    // Next request succeeds normally
    const list = await client.listConversations();
    expect(list.conversations).toEqual([]);
  });
});
