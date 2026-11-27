import { DrawAttackRoom } from "./game";

interface D1Result<T = unknown> {
  success: boolean;
  results?: T[];
  meta?: { changes?: number };
}

interface D1PreparedStatement {
  bind(...values: unknown[]): D1PreparedStatement;
  first<T = Record<string, unknown>>(): Promise<T | null>;
  all<T = Record<string, unknown>>(): Promise<D1Result<T>>;
  run(): Promise<D1Result>;
}

interface D1Database {
  prepare(query: string): D1PreparedStatement;
  batch<T = unknown>(statements: D1PreparedStatement[]): Promise<D1Result<T>[]>;
}

interface Fetcher {
  fetch(request: Request): Promise<Response>;
}

interface R2ObjectBody {
  body: ReadableStream<Uint8Array>;
  size: number;
  httpEtag: string;
  writeHttpMetadata(headers: Headers): void;
}

interface R2Bucket {
  head(key: string): Promise<{ size: number } | null>;
  get(key: string): Promise<R2ObjectBody | null>;
}

interface DurableObjectIdLike {}
interface DurableObjectStubLike { fetch(request: Request): Promise<Response>; }
interface DurableObjectNamespaceLike {
  idFromName(name: string): DurableObjectIdLike;
  get(id: DurableObjectIdLike): DurableObjectStubLike;
}

interface ExecutionContextLike { waitUntil(promise: Promise<unknown>): void; }

interface Env {
  GAME_ROOMS: DurableObjectNamespaceLike;
  DB: D1Database;
  ASSETS: Fetcher;
  DOWNLOADS: R2Bucket;
  ADMIN_TOKEN?: string;
  RATE_LIMIT_SALT?: string;
  SELF_HOSTED_SERVER_KEY?: string;
}

const MAX_SUBMISSION_BYTES = 2048;
const MAX_LIST_BODY_BYTES = 8192;
const RATE_WINDOW_SECONDS = 60 * 60;
const RATE_WINDOW_LIMIT = 5;
const GLOBAL_ROOM_ID = "global";
const GLOBAL_ROOM_NAME = "PBJ DrawAttack Global";
const ROOM_MAX_PLAYERS = 16;
const ROOM_NAME_MAX = 32;
const ROOM_CREATE_LIMIT = 5;
const ROOM_CREATE_WINDOW_SECONDS = 60 * 60;
const PRIVATE_JOIN_LIMIT = 10;
const PRIVATE_JOIN_WINDOW_SECONDS = 5 * 60;
const ONLINE_HOSTNAME = "online.drawattack.programsbyjosh.ca";

interface RoomRegistryRow {
  id: string;
  name: string;
  visibility: "public" | "private";
  player_count: number;
  max_players: number;
  join_code?: string | null;
}

const corsHeaders = {
  "Access-Control-Allow-Origin": "*",
  "Access-Control-Allow-Methods": "GET, POST, DELETE, OPTIONS",
  "Access-Control-Allow-Headers": "Content-Type, Authorization",
  "Access-Control-Max-Age": "86400",
};

function json(data: unknown, status = 200): Response {
  return new Response(JSON.stringify(data), {
    status,
    headers: {
      ...corsHeaders,
      "Content-Type": "application/json; charset=utf-8",
      "Cache-Control": "no-store",
      "X-Content-Type-Options": "nosniff",
    },
  });
}

function validateAddress(value: unknown): { address: string; host: string; port: number } | null {
  if (typeof value !== "string" || value.length > 300) return null;
  const candidate = value.trim();
  const separator = candidate.lastIndexOf(":");
  if (separator <= 0 || separator === candidate.length - 1) return null;

  const host = candidate.slice(0, separator).toLowerCase();
  const portText = candidate.slice(separator + 1);
  if (!/^\d{1,5}$/.test(portText)) return null;
  const port = Number(portText);
  if (!Number.isInteger(port) || port < 1 || port > 65535) return null;
  if (host.length > 253) return null;

  const labels = host.split(".");
  if (labels.some((label) =>
    label.length < 1 || label.length > 63 ||
    !/^[a-z0-9](?:[a-z0-9-]*[a-z0-9])?$/.test(label)
  )) return null;

  return { host, port, address: `${host}:${port}` };
}

async function sha256(value: string): Promise<string> {
  const bytes = new TextEncoder().encode(value);
  const digest = await crypto.subtle.digest("SHA-256", bytes);
  return [...new Uint8Array(digest)].map((byte) => byte.toString(16).padStart(2, "0")).join("");
}

async function enforceSubmissionRateLimit(request: Request, env: Env): Promise<boolean> {
  const clientIp = request.headers.get("CF-Connecting-IP") || "unknown";
  if (!env.RATE_LIMIT_SALT)
    throw new Error("RATE_LIMIT_SALT is not configured");
  const ipHash = await sha256(`${env.RATE_LIMIT_SALT}:${clientIp}`);
  const now = Math.floor(Date.now() / 1000);
  const windowFloor = now - RATE_WINDOW_SECONDS;
  // Keep the throttle table bounded without needing a scheduled Worker.
  await env.DB.prepare(
    "DELETE FROM submission_rate_limits WHERE window_started < ?"
  ).bind(now - 24 * 60 * 60).run();
  const row = await env.DB.prepare(`
    INSERT INTO submission_rate_limits (ip_hash, window_started, attempts)
    VALUES (?, ?, 1)
    ON CONFLICT(ip_hash) DO UPDATE SET
      attempts = CASE
        WHEN submission_rate_limits.window_started <= ? THEN 1
        ELSE submission_rate_limits.attempts + 1
      END,
      window_started = CASE
        WHEN submission_rate_limits.window_started <= ? THEN ?
        ELSE submission_rate_limits.window_started
      END
    RETURNING attempts
  `).bind(ipHash, now, windowFloor, windowFloor, now).first<{ attempts: number }>();

  return !!row && row.attempts <= RATE_WINDOW_LIMIT;
}

async function isAdmin(request: Request, env: Env): Promise<boolean> {
  const authorization = request.headers.get("Authorization") || "";
  const provided = authorization.startsWith("Bearer ") ? authorization.slice(7) : "";
  if (!env.ADMIN_TOKEN || !provided) return false;

  // Compare fixed-length digests so token length does not leak through a
  // straightforward string comparison. The token itself is never logged.
  const digest = async (value: string) => new Uint8Array(await crypto.subtle.digest(
    "SHA-256", new TextEncoder().encode(value),
  ));
  const [actual, expected] = await Promise.all([digest(provided), digest(env.ADMIN_TOKEN)]);
  let difference = 0;
  for (let index = 0; index < actual.length; index++) difference |= actual[index] ^ expected[index];
  return difference === 0;
}

async function readTextLimited(request: Request, maxBytes: number): Promise<string | null> {
  if (!request.body) return "";
  const reader = request.body.getReader();
  const chunks: Uint8Array[] = [];
  let total = 0;
  while (true) {
    const { done, value } = await reader.read();
    if (done) break;
    total += value.byteLength;
    if (total > maxBytes) {
      await reader.cancel();
      return null;
    }
    chunks.push(value);
  }

  const combined = new Uint8Array(total);
  let offset = 0;
  for (const chunk of chunks) {
    combined.set(chunk, offset);
    offset += chunk.byteLength;
  }
  try {
    return new TextDecoder("utf-8", { fatal: true }).decode(combined);
  } catch {
    return null;
  }
}

async function submitServer(request: Request, env: Env): Promise<Response> {
  const length = Number(request.headers.get("Content-Length") || 0);
  if (length > MAX_SUBMISSION_BYTES) return json({ error: "Submission too large" }, 413);

  const raw = await readTextLimited(request, MAX_SUBMISSION_BYTES);
  if (raw === null) return json({ error: "Submission too large or invalid UTF-8" }, 413);

  let decoded: unknown;
  try {
    decoded = JSON.parse(raw) as unknown;
  } catch {
    return json({ error: "Invalid JSON" }, 400);
  }
  if (!decoded || typeof decoded !== "object" || Array.isArray(decoded))
    return json({ error: "Expected a JSON object" }, 400);
  const payload = decoded as Record<string, unknown>;

  const parsed = validateAddress(payload.address);
  if (!parsed) return json({ error: "Address must be hostname:port" }, 400);
  if (typeof payload.platform !== "string" || payload.platform.length > 40)
    return json({ error: "Invalid platform" }, 400);
  if (typeof payload.clientVersion !== "string" || payload.clientVersion.length > 20)
    return json({ error: "Invalid client version" }, 400);

  if (!await enforceSubmissionRateLimit(request, env))
    return json({ error: "Submission limit reached. Try again later." }, 429);

  const existingServer = await env.DB.prepare(
    "SELECT address FROM servers WHERE address = ? LIMIT 1"
  ).bind(parsed.address).first();
  if (existingServer) return json({ error: "Server is already listed" }, 409);

  const pending = await env.DB.prepare(
    "SELECT id FROM submissions WHERE address = ? AND status = 'pending' LIMIT 1"
  ).bind(parsed.address).first();
  if (pending) return json({ error: "Server is already awaiting review" }, 409);

  const id = crypto.randomUUID();
  await env.DB.prepare(`
    INSERT INTO submissions (id, address, host, port, platform, client_version)
    VALUES (?, ?, ?, ?, ?, ?)
  `).bind(
    id, parsed.address, parsed.host, parsed.port,
    payload.platform, payload.clientVersion
  ).run();

  return json({ ok: true, id, status: "pending" }, 202);
}

interface MetricTotalsRow {
  request_count: number | null;
  server_errors: number | null;
  client_errors: number | null;
  avg_latency_ms: number | null;
  last_request_at: number | null;
}

function asNumber(value: unknown): number {
  const parsed = Number(value ?? 0);
  return Number.isFinite(parsed) ? parsed : 0;
}

async function globalRoomInfo(env: Env): Promise<Record<string, unknown> | null> {
  try {
    const roomId = env.GAME_ROOMS.idFromName(GLOBAL_ROOM_ID);
    const headers = new Headers({
      "X-DrawAttack-Room-Id": GLOBAL_ROOM_ID,
      "X-DrawAttack-Room-Name": GLOBAL_ROOM_NAME,
      "X-DrawAttack-Room-Visibility": "global",
    });
    const response = await env.GAME_ROOMS.get(roomId).fetch(new Request("https://room.internal/info", {
      method: "GET", headers,
    }));
    if (!response.ok) return null;
    return await response.json() as Record<string, unknown>;
  } catch {
    return null;
  }
}

async function adminOverview(url: URL, env: Env): Promise<Response> {
  const requestedRange = url.searchParams.get("range") || "24h";
  const range = requestedRange === "7d" || requestedRange === "30d" ? requestedRange : "24h";
  const now = Math.floor(Date.now() / 1000);
  const rangeSeconds = range === "30d" ? 30 * 86400 : range === "7d" ? 7 * 86400 : 86400;
  const bucketSeconds = range === "30d" ? 86400 : range === "7d" ? 21600 : 3600;
  const since = now - rangeSeconds;

  const [totals, series, routes, errors, submissionRows, serverTotals, roomTotals, global] = await Promise.all([
    env.DB.prepare(`
      SELECT COUNT(*) AS request_count,
        SUM(CASE WHEN status >= 500 THEN 1 ELSE 0 END) AS server_errors,
        SUM(CASE WHEN status >= 400 AND status < 500 THEN 1 ELSE 0 END) AS client_errors,
        ROUND(AVG(duration_ms), 1) AS avg_latency_ms,
        MAX(occurred_at) AS last_request_at
      FROM worker_request_metrics WHERE occurred_at >= ?
    `).bind(since).first<MetricTotalsRow>(),
    env.DB.prepare(`
      SELECT CAST(occurred_at / ? AS INTEGER) * ? AS bucket,
        COUNT(*) AS requests,
        SUM(CASE WHEN status >= 500 THEN 1 ELSE 0 END) AS errors
      FROM worker_request_metrics WHERE occurred_at >= ?
      GROUP BY bucket ORDER BY bucket ASC
    `).bind(bucketSeconds, bucketSeconds, since).all(),
    env.DB.prepare(`
      SELECT route, COUNT(*) AS requests,
        SUM(CASE WHEN status >= 500 THEN 1 ELSE 0 END) AS errors,
        ROUND(AVG(duration_ms), 1) AS avg_latency_ms
      FROM worker_request_metrics WHERE occurred_at >= ?
      GROUP BY route ORDER BY requests DESC LIMIT 8
    `).bind(since).all(),
    env.DB.prepare(`
      SELECT route, method, status, duration_ms, occurred_at
      FROM worker_request_metrics WHERE status >= 500
      ORDER BY occurred_at DESC LIMIT 12
    `).all(),
    env.DB.prepare(`SELECT status, COUNT(*) AS count FROM submissions GROUP BY status`).all(),
    env.DB.prepare(`
      SELECT COUNT(*) AS total_servers,
        SUM(CASE WHEN source = 'pbj-global' THEN 1 ELSE 0 END) AS global_servers,
        SUM(CASE WHEN source = 'community-reviewed' THEN 1 ELSE 0 END) AS community_servers
      FROM servers
    `).first(),
    env.DB.prepare(`
      SELECT COUNT(*) AS total_rooms,
        SUM(CASE WHEN visibility = 'public' THEN 1 ELSE 0 END) AS public_rooms,
        SUM(CASE WHEN visibility = 'private' THEN 1 ELSE 0 END) AS private_rooms,
        SUM(CASE WHEN player_count > 0 THEN 1 ELSE 0 END) AS active_rooms,
        SUM(player_count) AS listed_players
      FROM game_rooms
    `).first(),
    globalRoomInfo(env),
  ]);

  const submissionCounts = { pending: 0, approved: 0, rejected: 0 };
  for (const row of submissionRows.results || []) {
    const status = String((row as Record<string, unknown>).status || "") as keyof typeof submissionCounts;
    if (status in submissionCounts) submissionCounts[status] = asNumber((row as Record<string, unknown>).count);
  }

  return json({
    generatedAt: now,
    range,
    telemetry: {
      since,
      requestCount: asNumber(totals?.request_count),
      serverErrors: asNumber(totals?.server_errors),
      clientErrors: asNumber(totals?.client_errors),
      averageLatencyMs: asNumber(totals?.avg_latency_ms),
      lastRequestAt: totals?.last_request_at ?? null,
      series: (series.results || []).map((row) => {
        const item = row as Record<string, unknown>;
        return { bucket: asNumber(item.bucket), requests: asNumber(item.requests), errors: asNumber(item.errors) };
      }),
      routes: routes.results || [],
      recentErrors: errors.results || [],
    },
    submissions: submissionCounts,
    servers: {
      total: asNumber(serverTotals?.total_servers),
      global: asNumber(serverTotals?.global_servers),
      community: asNumber(serverTotals?.community_servers),
    },
    rooms: {
      total: asNumber(roomTotals?.total_rooms),
      public: asNumber(roomTotals?.public_rooms),
      private: asNumber(roomTotals?.private_rooms),
      active: asNumber(roomTotals?.active_rooms),
      listedPlayers: asNumber(roomTotals?.listed_players),
      global: global ? {
        name: global.name || GLOBAL_ROOM_NAME,
        players: asNumber(global.playerCount),
        ready: asNumber(global.readyCount),
        phase: typeof global.phase === "string" ? global.phase : "unknown",
        maxPlayers: asNumber(global.playerMax) || ROOM_MAX_PLAYERS,
      } : null,
    },
  });
}

async function adminApi(request: Request, url: URL, env: Env): Promise<Response> {
  if (!await isAdmin(request, env)) return json({ error: "Unauthorized" }, 401);

  if (request.method === "GET" && url.pathname === "/api/admin/session")
    return json({ ok: true });

  if (request.method === "GET" && url.pathname === "/api/admin/overview")
    return await adminOverview(url, env);

  if (request.method === "GET" && url.pathname === "/api/admin/submissions") {
    const requestedStatus = url.searchParams.get("status") || "pending";
    if (!["pending", "approved", "rejected", "all"].includes(requestedStatus))
      return json({ error: "Invalid submission status" }, 400);
    const result = requestedStatus === "all"
      ? await env.DB.prepare(`
          SELECT id, address, platform, client_version, status, submitted_at, reviewed_at
          FROM submissions ORDER BY submitted_at DESC LIMIT 250
        `).all()
      : await env.DB.prepare(`
          SELECT id, address, platform, client_version, status, submitted_at, reviewed_at
          FROM submissions WHERE status = ? ORDER BY submitted_at DESC LIMIT 250
        `).bind(requestedStatus).all();
    return json(result.results || []);
  }

  if (request.method === "GET" && url.pathname === "/api/admin/servers") {
    const result = await env.DB.prepare(`
      SELECT id, address, host, port, source, added_at
      FROM servers ORDER BY source = 'pbj-global' DESC, added_at DESC, address COLLATE NOCASE ASC
      LIMIT 250
    `).all();
    return json(result.results || []);
  }

  const serverMatch = url.pathname.match(/^\/api\/admin\/servers\/(\d+)$/);
  if (request.method === "DELETE" && serverMatch) {
    const result = await env.DB.prepare(`
      DELETE FROM servers WHERE id = ? AND source != 'pbj-global'
    `).bind(Number(serverMatch[1])).run();
    if (!result.meta?.changes) return json({ error: "Server not found or protected" }, 404);
    return json({ ok: true, removed: Number(serverMatch[1]) });
  }

  const match = url.pathname.match(/^\/api\/admin\/submissions\/([a-f0-9-]{36})\/(approve|reject)$/i);
  if (request.method !== "POST" || !match)
    return json({ error: "Not found" }, 404);

  const [, id, decision] = match;
  const status = decision.toLowerCase() === "approve" ? "approved" : "rejected";
  if (status === "approved") {
    const statements = [
      env.DB.prepare(`
        UPDATE submissions SET status = 'approved', reviewed_at = unixepoch()
        WHERE id = ? AND status = 'pending'
      `).bind(id),
      env.DB.prepare(`
        INSERT OR IGNORE INTO servers (address, host, port, source)
        SELECT address, host, port, 'community-reviewed'
        FROM submissions WHERE id = ? AND status = 'approved'
      `).bind(id),
    ];
    const results = await env.DB.batch(statements);
    if (!results[0]?.meta?.changes) return json({ error: "Pending submission not found" }, 404);
  } else {
    const result = await env.DB.prepare(`
      UPDATE submissions SET status = 'rejected', reviewed_at = unixepoch()
      WHERE id = ? AND status = 'pending'
    `).bind(id).run();
    if (!result.meta?.changes) return json({ error: "Pending submission not found" }, 404);
  }
  return json({ ok: true, id, status });
}

function metricRoute(url: URL, method: string): string | null {
  const path = url.pathname;
  if (path === "/health") return "health";
  if (path === "/servers.txt") return "directory.list";
  if (path === "/game") return "global.websocket";
  if (/^\/rooms\/[a-f0-9-]{36}\/game$/i.test(path)) return "room.websocket";
  if (path === "/api/game/info") return "global.info";
  if (path === "/api/rooms") return method === "POST" ? "rooms.create" : "rooms.list";
  if (path === "/api/rooms/join") return "rooms.private_join";
  if (path === "/api/servers/submit") return "servers.submit";
  if (path === "/self-hosted/download") return "server.download";
  return null;
}

async function recordRequestMetric(
  request: Request,
  response: Response,
  env: Env,
  startedAt: number,
  context?: ExecutionContextLike,
): Promise<void> {
  const route = metricRoute(new URL(request.url), request.method);
  if (!route || !context) return;
  const now = Math.floor(Date.now() / 1000);
  const duration = Math.max(0, Date.now() - startedAt);
  const write = env.DB.prepare(`
    INSERT INTO worker_request_metrics (occurred_at, route, method, status, duration_ms)
    VALUES (?, ?, ?, ?, ?)
  `).bind(now, route, request.method, response.status, duration).run()
    .catch((error) => { console.warn("DrawAttack telemetry write failed", error); });
  context.waitUntil(write);
}

async function enforceRoomApiLimit(
  request: Request,
  env: Env,
  action: string,
  limit: number,
  windowSeconds: number,
): Promise<boolean> {
  if (!env.RATE_LIMIT_SALT) throw new Error("RATE_LIMIT_SALT is not configured");
  const ip = request.headers.get("CF-Connecting-IP") || "unknown";
  const key = await sha256(`${env.RATE_LIMIT_SALT}:${action}:${ip}`);
  const now = Math.floor(Date.now() / 1000);
  const floor = now - windowSeconds;
  const row = await env.DB.prepare(`
    INSERT INTO room_api_rate_limits (ip_hash, action, window_started, attempts)
    VALUES (?, ?, ?, 1)
    ON CONFLICT(ip_hash, action) DO UPDATE SET
      attempts = CASE WHEN room_api_rate_limits.window_started <= ? THEN 1
                      ELSE room_api_rate_limits.attempts + 1 END,
      window_started = CASE WHEN room_api_rate_limits.window_started <= ? THEN ?
                            ELSE room_api_rate_limits.window_started END
    RETURNING attempts
  `).bind(key, action, now, floor, floor, now).first<{ attempts: number }>();
  return !!row && row.attempts <= limit;
}

function randomRoomCode(): string {
  // 4,294,960,000 is the largest multiple of 10,000 below 2^32.
  const value = new Uint32Array(1);
  do { crypto.getRandomValues(value); } while (value[0] >= 4_294_960_000);
  return String(value[0] % 10000).padStart(4, "0");
}

function roomName(value: unknown): string | null {
  if (typeof value !== "string") return null;
  const cleaned = value.replace(/[\x00-\x1f\x7f]/g, "").trim().replace(/\s+/g, " ");
  if (cleaned.length < 3 || cleaned.length > ROOM_NAME_MAX) return null;
  return cleaned;
}

function roomWebSocketPath(id: string, code?: string): string {
  return `/rooms/${encodeURIComponent(id)}/game${code ? `?code=${code}` : ""}`;
}

// Empty rooms expire one hour after their final player disconnects.
const ROOM_IDLE_TTL_SECONDS = 60 * 60;
async function pruneExpiredRooms(env: Env): Promise<void> {
  await env.DB.prepare(`
    DELETE FROM game_rooms
    WHERE player_count = 0 AND last_active_at < unixepoch() - ${ROOM_IDLE_TTL_SECONDS}
  `).run();
}

async function listRooms(request: Request, env: Env): Promise<Response> {
  await pruneExpiredRooms(env);
  const globalId = env.GAME_ROOMS.idFromName(GLOBAL_ROOM_ID);
  const globalUrl = new URL(request.url);
  globalUrl.pathname = "/info";
  const globalResponse = await env.GAME_ROOMS.get(globalId).fetch(new Request(globalUrl.toString(), {
    method: "GET",
    headers: { "X-DrawAttack-Room-Id": GLOBAL_ROOM_ID, "X-DrawAttack-Room-Name": GLOBAL_ROOM_NAME, "X-DrawAttack-Room-Visibility": "global" },
  }));
  const globalInfo = await globalResponse.json() as { name?: string; playerCount?: number; playerMax?: number };
  const result = await env.DB.prepare(`
    SELECT id, name, visibility, player_count, max_players
    FROM game_rooms
    WHERE visibility = 'public' AND (player_count > 0 OR last_active_at >= unixepoch() - 3600)
    ORDER BY player_count DESC, last_active_at DESC, name COLLATE NOCASE ASC
    LIMIT 50
  `).all<RoomRegistryRow>();
  const rooms = [
    { id: GLOBAL_ROOM_ID, name: globalInfo.name || GLOBAL_ROOM_NAME, visibility: "public", playerCount: globalInfo.playerCount || 0, maxPlayers: globalInfo.playerMax || ROOM_MAX_PLAYERS, isGlobal: true, wsPath: "/game" },
    ...(result.results || []).map((row) => ({
      id: row.id,
      name: row.name,
      visibility: row.visibility,
      playerCount: row.player_count,
      maxPlayers: row.max_players,
      isGlobal: false,
      wsPath: roomWebSocketPath(row.id),
    })),
  ];
  return json({ rooms });
}

async function createRoom(request: Request, env: Env): Promise<Response> {
  await pruneExpiredRooms(env);
  await env.DB.prepare("DELETE FROM room_api_rate_limits WHERE window_started < unixepoch() - 86400").run();
  if (!await enforceRoomApiLimit(request, env, "create-room", ROOM_CREATE_LIMIT, ROOM_CREATE_WINDOW_SECONDS))
    return json({ error: "Room creation limit reached. Try again later." }, 429);
  const raw = await readTextLimited(request, 4096);
  if (raw === null) return json({ error: "Request too large or invalid UTF-8" }, 413);
  let payload: unknown;
  try { payload = JSON.parse(raw); } catch { return json({ error: "Invalid JSON" }, 400); }
  if (!payload || typeof payload !== "object" || Array.isArray(payload))
    return json({ error: "Expected a JSON object" }, 400);
  const body = payload as Record<string, unknown>;
  const name = roomName(body.name);
  if (!name) return json({ error: `Room name must be 3–${ROOM_NAME_MAX} characters.` }, 400);
  if (body.visibility !== "public" && body.visibility !== "private")
    return json({ error: "Visibility must be public or private." }, 400);

  const id = crypto.randomUUID();
  if (body.visibility === "public") {
    await env.DB.prepare(`
      INSERT INTO game_rooms (id, name, visibility, join_code, player_count, max_players)
      VALUES (?, ?, 'public', NULL, 0, ?)
    `).bind(id, name, ROOM_MAX_PLAYERS).run();
    return json({
      ok: true,
      room: { id, name, visibility: "public", playerCount: 0, maxPlayers: ROOM_MAX_PLAYERS },
      wsPath: roomWebSocketPath(id),
    }, 201);
  }

  // Four-digit codes are intentionally short for couch/voice sharing. Enforce
  // uniqueness among active rooms and rate-limit resolution attempts.
  for (let attempt = 0; attempt < 16; attempt++) {
    const code = randomRoomCode();
    try {
      await env.DB.prepare(`
        INSERT INTO game_rooms (id, name, visibility, join_code, player_count, max_players)
        VALUES (?, ?, 'private', ?, 0, ?)
      `).bind(id, name, code, ROOM_MAX_PLAYERS).run();
      return json({
        ok: true,
        room: { id, name, visibility: "private", playerCount: 0, maxPlayers: ROOM_MAX_PLAYERS },
        joinCode: code,
        wsPath: roomWebSocketPath(id, code),
      }, 201);
    } catch (error) {
      if (attempt === 15) throw error;
    }
  }
  return json({ error: "Could not allocate a room code. Please try again." }, 503);
}

async function joinPrivateRoom(request: Request, env: Env): Promise<Response> {
  await env.DB.prepare("DELETE FROM room_api_rate_limits WHERE window_started < unixepoch() - 86400").run();
  if (!await enforceRoomApiLimit(request, env, "join-private-room", PRIVATE_JOIN_LIMIT, PRIVATE_JOIN_WINDOW_SECONDS))
    return json({ error: "Too many code attempts. Wait a few minutes and try again." }, 429);
  const raw = await readTextLimited(request, 1024);
  if (raw === null) return json({ error: "Request too large or invalid UTF-8" }, 413);
  let payload: unknown;
  try { payload = JSON.parse(raw); } catch { return json({ error: "Invalid JSON" }, 400); }
  const code = payload && typeof payload === "object" && !Array.isArray(payload)
    ? (payload as Record<string, unknown>).code : null;
  if (typeof code !== "string" || !/^\d{4}$/.test(code))
    return json({ error: "Enter the four-digit private room code." }, 400);
  const row = await env.DB.prepare(`
    SELECT id, name, player_count, max_players FROM game_rooms
    WHERE visibility = 'private' AND join_code = ? AND last_active_at >= unixepoch() - ${ROOM_IDLE_TTL_SECONDS}
    LIMIT 1
  `).bind(code).first<RoomRegistryRow>();
  if (!row) return json({ error: "No active private room uses that code." }, 404);
  if (row.player_count >= row.max_players) return json({ error: "That room is full." }, 409);
  return json({
    ok: true,
    room: { id: row.id, name: row.name, visibility: "private", playerCount: row.player_count, maxPlayers: row.max_players },
    wsPath: roomWebSocketPath(row.id, code),
  });
}

async function forwardRoomSocket(request: Request, env: Env, id: string, code?: string): Promise<Response> {
  const row = await env.DB.prepare(`
    SELECT id, name, visibility, join_code, player_count, max_players
    FROM game_rooms WHERE id = ? LIMIT 1
  `).bind(id).first<RoomRegistryRow>();
  if (!row) return new Response("Room not found or expired", { status: 404 });
  if (row.visibility === "private" && (!code || code !== row.join_code))
    return new Response("A valid four-digit room code is required", { status: 403 });
  if (row.player_count >= row.max_players)
    return new Response("Room is full", { status: 503 });
  const headers = new Headers(request.headers);
  headers.set("X-DrawAttack-Room-Id", row.id);
  headers.set("X-DrawAttack-Room-Name", row.name);
  headers.set("X-DrawAttack-Room-Visibility", row.visibility);
  const forwarded = new Request(request, { headers });
  return env.GAME_ROOMS.get(env.GAME_ROOMS.idFromName(row.id)).fetch(forwarded);
}

async function adminPanel(request: Request, env: Env): Promise<Response> {
  const assetUrl = new URL("/admin.html", request.url);
  const asset = await env.ASSETS.fetch(new Request(assetUrl.toString(), { method: "GET" }));
  const headers = new Headers(asset.headers);
  headers.set("Content-Type", "text/html; charset=utf-8");
  headers.set("Cache-Control", "no-store");
  headers.set("X-Content-Type-Options", "nosniff");
  headers.set("X-Robots-Tag", "noindex, nofollow, noarchive");
  headers.set("Content-Security-Policy", "default-src 'self'; script-src 'self'; style-src 'self'; img-src 'self' data:; connect-src 'self'; base-uri 'none'; form-action 'self'; frame-ancestors 'none'");
  return new Response(asset.body, { status: asset.status, headers });
}

async function selfHostedPage(request: Request, env: Env): Promise<Response> {
  const assetUrl = new URL("/self-hosted.html", request.url);
  const asset = await env.ASSETS.fetch(new Request(assetUrl.toString(), { method: "GET" }));
  let html = await asset.text();
  const key = env.SELF_HOSTED_SERVER_KEY || "DrawAttack-Server-linux-x86_64.tar.gz";
  const archive = await env.DOWNLOADS.head(key);
  const link = archive
    ? `<a class="download" href="/self-hosted/download">Download the Linux x86_64 server (${Math.ceil(archive.size / 1024 / 1024)} MiB)</a>`
    : `<p class="pending">The prebuilt Linux binary has not been published yet. A self-hosted source kit is available below.</p>`;
  const sourceLink = `<a class="download" href="/downloads/DrawAttack-Server-Source-v0.3.0.zip">Download the self-hosted server source kit (v0.3.0)</a>`;
  html = html.replace("<!-- SERVER_DOWNLOAD_LINK -->", link);
  html = html.replace("<!-- SERVER_SOURCE_LINK -->", sourceLink);
  return new Response(html, {
    status: asset.status,
    headers: {
      "Content-Type": "text/html; charset=utf-8",
      "Cache-Control": "public, max-age=60",
      "X-Content-Type-Options": "nosniff",
      "Content-Security-Policy": "default-src 'self'; style-src 'unsafe-inline'; img-src 'self' data:; base-uri 'none'; form-action 'none'; frame-ancestors 'none'",
    },
  });
}

async function downloadSelfHostedServer(env: Env): Promise<Response> {
  const key = env.SELF_HOSTED_SERVER_KEY || "DrawAttack-Server-linux-x86_64.tar.gz";
  const object = await env.DOWNLOADS.get(key);
  if (!object)
    return new Response("The self-hosted server release has not been published yet.\n", {
      status: 404,
      headers: { "Content-Type": "text/plain; charset=utf-8", "Cache-Control": "no-store" },
    });

  const headers = new Headers();
  object.writeHttpMetadata(headers);
  headers.set("Content-Type", "application/gzip");
  headers.set("Content-Disposition", 'attachment; filename="DrawAttack-Server-linux-x86_64.tar.gz"');
  headers.set("Content-Length", String(object.size));
  headers.set("ETag", object.httpEtag);
  headers.set("Cache-Control", "public, max-age=3600");
  headers.set("X-Content-Type-Options", "nosniff");
  return new Response(object.body, { headers });
}

function escapeHtml(value: string): string {
  return value.replace(/[&<>"']/g, (char) => ({
    "&": "&amp;", "<": "&lt;", ">": "&gt;", "\"": "&quot;", "'": "&#39;",
  })[char] || char);
}

async function handleRequest(request: Request, env: Env): Promise<Response> {
    const url = new URL(request.url);

    // Enforce HTTPS on the public hostname. Local Wrangler development stays
    // HTTP so the cpp3ds emulator can use its non-TLS development transport.
    if (url.protocol === "http:" && url.hostname !== "127.0.0.1" && url.hostname !== "localhost") {
      url.protocol = "https:";
      return Response.redirect(url.toString(), 308);
    }

    try {
      if (request.method === "OPTIONS")
        return new Response(null, { status: 204, headers: corsHeaders });

      // The online hostname is the browser play client; drawattack.* retains
      // the original directory/landing page.
      if (url.hostname === ONLINE_HOSTNAME && (url.pathname === "/" || url.pathname === "/index.html")) {
        const appUrl = new URL(request.url);
        appUrl.pathname = "/webapp/index.html";
        return env.ASSETS.fetch(new Request(appUrl.toString(), request));
      }

      if (request.method === "GET" && url.pathname === "/api/rooms")
        return await listRooms(request, env);

      if (request.method === "POST" && url.pathname === "/api/rooms")
        return await createRoom(request, env);

      if (request.method === "POST" && url.pathname === "/api/rooms/join")
        return await joinPrivateRoom(request, env);

      const roomSocketMatch = url.pathname.match(/^\/rooms\/([a-f0-9-]{36})\/game$/i);
      if (roomSocketMatch) {
        if (request.headers.get("Upgrade")?.toLowerCase() !== "websocket")
          return new Response("WebSocket upgrade required", { status: 426 });
        const code = url.searchParams.get("code") || undefined;
        return await forwardRoomSocket(request, env, roomSocketMatch[1], code);
      }

      if (url.pathname === "/game") {
        if (request.headers.get("Upgrade")?.toLowerCase() !== "websocket")
          return new Response("WebSocket upgrade required", { status: 426 });
        const roomId = env.GAME_ROOMS.idFromName(GLOBAL_ROOM_ID);
        const headers = new Headers(request.headers);
        headers.set("X-DrawAttack-Room-Id", GLOBAL_ROOM_ID);
        headers.set("X-DrawAttack-Room-Name", GLOBAL_ROOM_NAME);
        headers.set("X-DrawAttack-Room-Visibility", "global");
        return env.GAME_ROOMS.get(roomId).fetch(new Request(request, { headers }));
      }

      if (request.method === "GET" && url.pathname === "/api/game/info") {
        const roomId = env.GAME_ROOMS.idFromName(GLOBAL_ROOM_ID);
        const internalUrl = new URL(request.url);
        internalUrl.pathname = "/info";
        const headers = new Headers(request.headers);
        headers.set("X-DrawAttack-Room-Id", GLOBAL_ROOM_ID);
        headers.set("X-DrawAttack-Room-Name", GLOBAL_ROOM_NAME);
        headers.set("X-DrawAttack-Room-Visibility", "global");
        return env.GAME_ROOMS.get(roomId).fetch(new Request(internalUrl.toString(), { method: "GET", headers }));
      }

      if (request.method === "GET" && url.pathname === "/health")
        return json({ ok: true, service: "PBJ DrawAttack Directory" });

      if (request.method === "GET" && url.pathname === "/servers.txt") {
        const result = await env.DB.prepare(
          "SELECT address FROM servers ORDER BY source = 'pbj-global' DESC, address COLLATE NOCASE ASC"
        ).all<{ address: string }>();
        const lines = ["# PBJ DrawAttack public server directory", ...(result.results || []).map((row) => row.address)];
        const body = `${lines.join("\n")}\n`;
        if (new TextEncoder().encode(body).byteLength > MAX_LIST_BODY_BYTES)
          return new Response("Directory is temporarily full. Please try again later.\n", {
            status: 503,
            headers: {
              "Content-Type": "text/plain; charset=utf-8",
              "Cache-Control": "no-store",
              "X-Content-Type-Options": "nosniff",
            },
          });
        return new Response(body, {
          headers: {
            ...corsHeaders,
            "Content-Type": "text/plain; charset=utf-8",
            "Cache-Control": "public, max-age=60, s-maxage=60",
            "X-Content-Type-Options": "nosniff",
          },
        });
      }

      if (request.method === "POST" && url.pathname === "/api/servers/submit")
        return await submitServer(request, env);

      if (url.pathname.startsWith("/api/admin/"))
        return await adminApi(request, url, env);

      if (request.method === "GET" && (url.pathname === "/admin" || url.pathname === "/admin/"))
        return await adminPanel(request, env);

      if (request.method === "GET" && (url.pathname === "/self-hosted" || url.pathname === "/self-hosted/"))
        return await selfHostedPage(request, env);

      if (request.method === "GET" && url.pathname === "/self-hosted/download")
        return await downloadSelfHostedServer(env);

      if (request.method === "GET")
        return await env.ASSETS.fetch(request);

      return json({ error: "Not found" }, 404);
    } catch (error) {
      console.error("PBJ DrawAttack Worker error", error);
      return json({ error: "Internal server error" }, 500);
    }
}

export default {
  // Keep one month of request telemetry; the dashboard can chart any of it.
  async scheduled(_event: unknown, env: Env): Promise<void> {
    await pruneExpiredRooms(env);
    await env.DB.prepare("DELETE FROM worker_request_metrics WHERE occurred_at < unixepoch() - 2592000").run();
  },

  async fetch(request: Request, env: Env, context?: ExecutionContextLike): Promise<Response> {
    const startedAt = Date.now();
    const response = await handleRequest(request, env);
    await recordRequestMetric(request, response, env, startedAt, context);
    return response;
  },
};

export { DrawAttackRoom };
