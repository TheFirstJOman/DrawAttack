CREATE TABLE IF NOT EXISTS worker_request_metrics (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    occurred_at INTEGER NOT NULL DEFAULT (unixepoch()),
    route TEXT NOT NULL,
    method TEXT NOT NULL,
    status INTEGER NOT NULL,
    duration_ms INTEGER NOT NULL DEFAULT 0
);

CREATE INDEX IF NOT EXISTS worker_request_metrics_time
    ON worker_request_metrics(occurred_at DESC);

CREATE INDEX IF NOT EXISTS worker_request_metrics_route_time
    ON worker_request_metrics(route, occurred_at DESC);
