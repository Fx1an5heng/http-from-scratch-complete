ALTER TABLE ai_study.conversations
    ADD COLUMN model_key VARCHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL DEFAULT '';
