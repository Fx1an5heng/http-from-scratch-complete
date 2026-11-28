ALTER TABLE ai_study.conversations
    ADD COLUMN updated_at TIMESTAMP(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6) ON UPDATE CURRENT_TIMESTAMP(6),
    ADD INDEX ix_conversation_owner_activity (user_id, updated_at, conversation_id);
