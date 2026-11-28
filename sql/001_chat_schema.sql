-- 创建业务数据库
CREATE DATABASE IF NOT EXISTS ai_study
CHARACTER SET utf8mb4
COLLATE utf8mb4_0900_ai_ci;

-- 每段聊天只有一条对话记录
CREATE TABLE IF NOT EXISTS ai_study.conversations
(
    conversation_id VARCHAR(64) PRIMARY KEY,
    title VARCHAR(200) NOT NULL,
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP
) ENGINE = InnoDB;

-- 一段对话可以拥有多条消息
CREATE TABLE IF NOT EXISTS ai_study.chat_messages
(
    conversation_id VARCHAR(64) NOT NULL,
    seq_no INT UNSIGNED NOT NULL,
    role VARCHAR(16) NOT NULL,
    content TEXT NOT NULL,

    PRIMARY KEY (conversation_id, seq_no),

    CONSTRAINT fk_message_conversation
        FOREIGN KEY (conversation_id)
        REFERENCES ai_study.conversations(conversation_id)
        ON DELETE CASCADE,

    CONSTRAINT chk_message_role
        CHECK (role IN ('user', 'assistant'))
) ENGINE = InnoDB;