PRAGMA foreign_keys = ON;

CREATE TABLE IF NOT EXISTS servers (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    address TEXT NOT NULL UNIQUE,
    host TEXT NOT NULL,
    port INTEGER NOT NULL CHECK (port BETWEEN 1 AND 65535),
    added_at INTEGER NOT NULL DEFAULT (unixepoch()),
    source TEXT NOT NULL DEFAULT 'reviewed'
);

CREATE TABLE IF NOT EXISTS submissions (
    id TEXT PRIMARY KEY,
    address TEXT NOT NULL,
    host TEXT NOT NULL,
    port INTEGER NOT NULL CHECK (port BETWEEN 1 AND 65535),
    platform TEXT NOT NULL,
    client_version TEXT NOT NULL,
    status TEXT NOT NULL DEFAULT 'pending'
        CHECK (status IN ('pending', 'approved', 'rejected')),
    submitted_at INTEGER NOT NULL DEFAULT (unixepoch()),
    reviewed_at INTEGER
);

CREATE INDEX IF NOT EXISTS submissions_status_time
    ON submissions(status, submitted_at DESC);

CREATE UNIQUE INDEX IF NOT EXISTS submissions_pending_address
    ON submissions(address) WHERE status = 'pending';

CREATE TABLE IF NOT EXISTS submission_rate_limits (
    ip_hash TEXT PRIMARY KEY,
    window_started INTEGER NOT NULL,
    attempts INTEGER NOT NULL
);

-- PBJ Global game room is a TLS WebSocket served by the Cloudflare Worker.
-- The public edge listens on HTTPS/WSS port 443.
INSERT OR IGNORE INTO servers (address, host, port, source)
VALUES (
    'online.drawattack.programsbyjosh.ca:443',
    'online.drawattack.programsbyjosh.ca',
    443,
    'pbj-global'
);
