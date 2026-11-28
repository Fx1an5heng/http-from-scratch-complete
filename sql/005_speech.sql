CREATE TABLE IF NOT EXISTS ai_study.speech_tasks
(
    task_id VARCHAR(64) PRIMARY KEY,
    provider_id VARCHAR(128) NOT NULL,
    user_id BIGINT UNSIGNED NOT NULL,
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    KEY ix_speech_expiration (created_at),
    CONSTRAINT fk_speech_owner FOREIGN KEY (user_id) REFERENCES ai_study.users(user_id)
) ENGINE = InnoDB;
