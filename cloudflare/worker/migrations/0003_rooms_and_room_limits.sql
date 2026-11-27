CREATE TABLE IF NOT EXISTS game_rooms (
    id TEXT PRIMARY KEY,
    name TEXT NOT NULL,
    visibility TEXT NOT NULL CHECK (visibility IN ('public', 'private')),
    join_code TEXT UNIQUE,
    player_count INTEGER NOT NULL DEFAULT 0 CHECK (player_count >= 0),
    max_players INTEGER NOT NULL DEFAULT 16 CHECK (max_players BETWEEN 2 AND 16),
    created_at INTEGER NOT NULL DEFAULT (unixepoch()),
    last_active_at INTEGER NOT NULL DEFAULT (unixepoch()),
    CHECK ((visibility = 'private' AND join_code IS NOT NULL AND length(join_code) = 4)
        OR (visibility = 'public' AND join_code IS NULL))
);

CREATE INDEX IF NOT EXISTS game_rooms_public_activity
    ON game_rooms(visibility, player_count DESC, last_active_at DESC);

CREATE TABLE IF NOT EXISTS room_api_rate_limits (
    ip_hash TEXT NOT NULL,
    action TEXT NOT NULL,
    window_started INTEGER NOT NULL,
    attempts INTEGER NOT NULL,
    PRIMARY KEY (ip_hash, action)
);

CREATE INDEX IF NOT EXISTS room_api_rate_limits_window
    ON room_api_rate_limits(window_started);
