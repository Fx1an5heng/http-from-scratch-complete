CREATE TABLE IF NOT EXISTS ai_study.users
(
    user_id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    username VARCHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL UNIQUE,
    password_hash VARCHAR(128) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP
) ENGINE = InnoDB;

-- NULL means a legacy conversation has no verified owner and is hidden from API users.
ALTER TABLE ai_study.conversations
    ADD COLUMN user_id BIGINT UNSIGNED NULL,
    ADD CONSTRAINT fk_conversation_owner FOREIGN KEY (user_id) REFERENCES ai_study.users(user_id),
    ADD INDEX ix_conversation_owner (user_id, conversation_id);
