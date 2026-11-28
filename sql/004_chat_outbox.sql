CREATE TABLE IF NOT EXISTS ai_study.chat_outbox
(
    event_id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    conversation_id VARCHAR(64) NOT NULL,
    seq_no INT UNSIGNED NOT NULL,
    role VARCHAR(16) NOT NULL,
    content TEXT NOT NULL,
    available_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    UNIQUE KEY ux_outbox_message (conversation_id, seq_no),
    KEY ix_outbox_send (available_at, event_id),
    CONSTRAINT fk_outbox_conversation FOREIGN KEY (conversation_id)
        REFERENCES ai_study.conversations(conversation_id) ON DELETE CASCADE,
    CONSTRAINT chk_outbox_role CHECK (role IN ('user', 'assistant'))
) ENGINE = InnoDB;

-- Both sides of the transfer are read from one MVCC snapshot.
CREATE OR REPLACE SQL SECURITY INVOKER VIEW ai_study.visible_chat_messages AS
SELECT conversation_id, seq_no, role, content FROM ai_study.chat_messages
UNION ALL
SELECT conversation_id, seq_no, role, content FROM ai_study.chat_outbox;
