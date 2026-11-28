-- Bo go tieng Viet: schema contract v1, UTF-8.
-- Broker is the only writer. Enable WAL only for a local file, outside this script.
-- alias_key is computed by the application: NFC + deterministic Vietnamese case fold.
-- Never rely on SQLite NOCASE for Vietnamese; never put API keys in this database.
-- Bootstrap migration 0 -> 1 ONLY: inspect user_version before running this file.
-- At version 1 do not rerun it. At a newer unknown version refuse unsafe downgrade.
-- On any statement failure the migration runner must explicitly ROLLBACK; closing
-- the UI or retrying this script is not a substitute for transaction handling.
-- Timestamps 0 below denote bundled seed data; the runner stamps actual migration time.
PRAGMA foreign_keys = ON;
BEGIN IMMEDIATE;

CREATE TABLE schema_migrations (
    version INTEGER PRIMARY KEY,
    applied_at_ms INTEGER NOT NULL,
    description TEXT NOT NULL
);

CREATE TABLE app_profiles (
    id TEXT PRIMARY KEY NOT NULL,
    display_name TEXT NOT NULL CHECK(length(display_name) BETWEEN 1 AND 120),
    match_kind TEXT NOT NULL CHECK(match_kind IN ('exe_name','full_path','package_family')),
    match_value TEXT NOT NULL CHECK(length(match_value) BETWEEN 1 AND 2048),
    match_key TEXT NOT NULL COLLATE BINARY,
    enabled INTEGER NOT NULL DEFAULT 1 CHECK(enabled IN (0,1)),
    exclude_input INTEGER NOT NULL DEFAULT 0 CHECK(exclude_input IN (0,1)),
    vietnamese_enabled INTEGER CHECK(vietnamese_enabled IN (0,1)),
    input_method TEXT CHECK(input_method IN ('telex','vni','simple_telex','viqr')),
    adapter_mode TEXT NOT NULL DEFAULT 'auto' CHECK(adapter_mode IN ('auto','tsf','hook','floating','off')),
    output_mode TEXT NOT NULL DEFAULT 'unicode' CHECK(output_mode IN ('unicode','clipboard')),
    teacher_enabled INTEGER CHECK(teacher_enabled IN (0,1)),
    macro_enabled INTEGER CHECK(macro_enabled IN (0,1)),
    speech_enabled INTEGER CHECK(speech_enabled IN (0,1)),
    reopen_previous INTEGER CHECK(reopen_previous IN (0,1)),
    tone_placement TEXT CHECK(tone_placement IN ('traditional','modern')),
    compatibility_delay_ms INTEGER NOT NULL DEFAULT 0 CHECK(compatibility_delay_ms BETWEEN 0 AND 100),
    notes TEXT NOT NULL DEFAULT '' CHECK(length(notes) <= 2000),
    revision INTEGER NOT NULL DEFAULT 1 CHECK(revision > 0),
    created_at_ms INTEGER NOT NULL,
    updated_at_ms INTEGER NOT NULL,
    UNIQUE(match_kind, match_key)
);

CREATE TABLE macro_entries (
    id TEXT PRIMARY KEY NOT NULL,
    profile_id TEXT REFERENCES app_profiles(id) ON DELETE CASCADE,
    alias TEXT NOT NULL CHECK(length(alias) BETWEEN 1 AND 64),
    alias_key TEXT NOT NULL COLLATE BINARY CHECK(length(alias_key) BETWEEN 1 AND 128),
    expansion TEXT NOT NULL CHECK(length(expansion) BETWEEN 1 AND 4096),
    enabled INTEGER NOT NULL DEFAULT 1 CHECK(enabled IN (0,1)),
    case_sensitive INTEGER NOT NULL DEFAULT 0 CHECK(case_sensitive IN (0,1)),
    case_policy TEXT NOT NULL DEFAULT 'preserve' CHECK(case_policy IN ('preserve','adapt')),
    trigger_mask INTEGER NOT NULL DEFAULT 1 CHECK(trigger_mask BETWEEN 1 AND 15), -- Space=1, Enter=2, Tab=4, punctuation=8
    description TEXT NOT NULL DEFAULT '' CHECK(length(description) <= 1000),
    revision INTEGER NOT NULL DEFAULT 1 CHECK(revision > 0),
    created_at_ms INTEGER NOT NULL,
    updated_at_ms INTEGER NOT NULL
);
-- NULL needs partial indexes: a normal UNIQUE(profile_id, alias_key) is insufficient.
-- One canonical alias per scope by design, including case-sensitive entries. The
-- case_sensitive flag gates matching against original alias; it does not permit
-- separate conflicting "vn" and "VN" rows under the same folded alias_key.
-- Map BoundaryKind to trigger_mask explicitly; enum ordinal values are not bit masks.
CREATE UNIQUE INDEX macro_global_alias ON macro_entries(alias_key) WHERE profile_id IS NULL;
CREATE UNIQUE INDEX macro_profile_alias ON macro_entries(profile_id, alias_key) WHERE profile_id IS NOT NULL;
CREATE INDEX macro_scope_enabled ON macro_entries(profile_id, enabled);

CREATE TABLE app_settings (
    key TEXT PRIMARY KEY NOT NULL,
    value_json TEXT NOT NULL,
    revision INTEGER NOT NULL DEFAULT 1 CHECK(revision > 0),
    updated_at_ms INTEGER NOT NULL
);
-- JSON is validated by C++ before persistence; no optional SQLite JSON extension required.
CREATE TABLE speech_providers (
    id TEXT PRIMARY KEY NOT NULL,
    display_name TEXT NOT NULL,
    kind TEXT NOT NULL CHECK(kind IN ('sapi','http_gateway_v1')),
    endpoint TEXT,
    voice_id TEXT,
    locale TEXT NOT NULL DEFAULT 'vi-VN',
    speed REAL NOT NULL DEFAULT 1.0 CHECK(speed BETWEEN 0.5 AND 2.0),
    volume INTEGER NOT NULL DEFAULT 100 CHECK(volume BETWEEN 0 AND 100),
    credential_ref TEXT,
    enabled INTEGER NOT NULL DEFAULT 0 CHECK(enabled IN (0,1)),
    updated_at_ms INTEGER NOT NULL
);
-- credential_ref points to a DPAPI-protected per-user secret file, never to plain API text.
CREATE TABLE lesson_progress (
    lesson_id TEXT PRIMARY KEY NOT NULL,
    best_accuracy REAL NOT NULL DEFAULT 0 CHECK(best_accuracy BETWEEN 0 AND 1),
    best_wpm REAL NOT NULL DEFAULT 0 CHECK(best_wpm >= 0),
    completed_runs INTEGER NOT NULL DEFAULT 0 CHECK(completed_runs >= 0),
    updated_at_ms INTEGER NOT NULL
);
-- Only counts from deliberate lessons. Do not persist general typing history.
CREATE TABLE config_generation (
    singleton INTEGER PRIMARY KEY CHECK(singleton = 1),
    generation INTEGER NOT NULL CHECK(generation >= 1)
);
INSERT INTO config_generation VALUES(1, 1);

INSERT INTO macro_entries
(id, alias, alias_key, expansion, created_at_ms, updated_at_ms)
VALUES
('seed-tphcm','tphcm','tphcm','thành phố hồ chí minh',0,0),
('seed-ko','ko','ko','không',0,0),
('seed-vn','vn','vn','Việt Nam',0,0);

INSERT INTO schema_migrations VALUES(1,0,'Initial product schema');
PRAGMA user_version = 1;
COMMIT;
