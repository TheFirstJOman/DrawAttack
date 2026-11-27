const assert = require('node:assert/strict');
const path = require('node:path');
const worker = require(path.join(__dirname, '../../.drawattack-worker-test/index.js')).default;

class Statement {
  constructor(db, sql) { this.db = db; this.sql = sql.replace(/\s+/g, ' ').trim(); this.values = []; }
  bind(...values) { this.values = values; return this; }
  run() { return this.db.run(this.sql, this.values); }
  first() { return this.db.first(this.sql, this.values); }
  all() { return this.db.all(this.sql, this.values); }
}
class Database {
  constructor() { this.metrics = []; }
  prepare(sql) { return new Statement(this, sql); }
  async batch() { return [{ success: true, meta: { changes: 1 } }, { success: true, meta: { changes: 1 } }]; }
  async run(sql, values) {
    if (sql.includes('INSERT INTO worker_request_metrics')) {
      this.metrics.push({ occurred_at: values[0], route: values[1], method: values[2], status: values[3], duration_ms: values[4] });
      return { success: true, meta: { changes: 1 } };
    }
    if (sql.includes('DELETE FROM servers')) return { success: true, meta: { changes: 1 } };
    return { success: true, meta: { changes: 1 } };
  }
  async first(sql) {
    if (sql.includes('FROM worker_request_metrics')) return { request_count: 9, server_errors: 1, client_errors: 2, avg_latency_ms: 31.5, last_request_at: 1900000000 };
    if (sql.includes('FROM servers')) return { total_servers: 3, global_servers: 1, community_servers: 2 };
    if (sql.includes('FROM game_rooms')) return { total_rooms: 4, public_rooms: 2, private_rooms: 2, active_rooms: 1, listed_players: 3 };
    return null;
  }
  async all(sql) {
    if (sql.includes('GROUP BY bucket')) return { success: true, results: [{ bucket: 1899996400, requests: 9, errors: 1 }] };
    if (sql.includes('GROUP BY route')) return { success: true, results: [{ route: 'global.websocket', requests: 9, errors: 1, avg_latency_ms: 31.5 }] };
    if (sql.includes('status >= 500')) return { success: true, results: [{ route: 'rooms.list', method: 'GET', status: 500, duration_ms: 42, occurred_at: 1900000000 }] };
    if (sql.includes('GROUP BY status')) return { success: true, results: [{ status: 'pending', count: 2 }, { status: 'approved', count: 5 }, { status: 'rejected', count: 1 }] };
    if (sql.includes('FROM submissions')) return { success: true, results: [{ id: '123e4567-e89b-12d3-a456-426614174000', address: 'sketch.example:443', platform: 'Browser', client_version: '0.5.2', status: 'pending', submitted_at: 1900000000 }] };
    if (sql.includes('FROM servers')) return { success: true, results: [{ id: 1, address: 'online.drawattack.programsbyjosh.ca:443', host: 'online.drawattack.programsbyjosh.ca', port: 443, source: 'pbj-global', added_at: 1900000000 }] };
    return { success: true, results: [] };
  }
}

const db = new Database();
const env = {
  ADMIN_TOKEN: 'test-admin-token',
  DB: db,
  GAME_ROOMS: { idFromName: (name) => name, get: (id) => ({ fetch: async (request) => {
    if (new URL(request.url).pathname === '/info') return Response.json({ name: 'PBJ DrawAttack Global', playerCount: 2, readyCount: 2, playerMax: 16, phase: 'wait' });
    return new Response('room');
  } }) },
  ASSETS: { fetch: async (request) => {
    const path = new URL(request.url).pathname;
    if (path === '/admin.html') return new Response('<html>DrawAttack Control Room</html>', { status: 200 });
    return new Response(`asset:${path}`, { status: 200 });
  } },
  DOWNLOADS: { head: async () => null, get: async () => null },
  RATE_LIMIT_SALT: 'test-salt',
};
const request = (url, options = {}) => new Request(url, options);
const adminHeaders = { Authorization: 'Bearer test-admin-token' };

(async () => {
  const panel = await worker.fetch(request('https://drawattack.programsbyjosh.ca/admin'), env);
  assert.equal(panel.status, 200);
  assert.match(panel.headers.get('content-security-policy') || '', /script-src 'self'/);
  assert.equal(await panel.text(), '<html>DrawAttack Control Room</html>');

  const denied = await worker.fetch(request('https://drawattack.programsbyjosh.ca/api/admin/session'), env);
  assert.equal(denied.status, 401, 'admin API must reject missing tokens');

  const session = await worker.fetch(request('https://drawattack.programsbyjosh.ca/api/admin/session', { headers: adminHeaders }), env);
  assert.equal(session.status, 200);
  assert.deepEqual(await session.json(), { ok: true });

  const overview = await worker.fetch(request('https://drawattack.programsbyjosh.ca/api/admin/overview?range=7d', { headers: adminHeaders }), env);
  const data = await overview.json();
  assert.equal(overview.status, 200);
  assert.equal(data.range, '7d');
  assert.equal(data.telemetry.requestCount, 9);
  assert.equal(data.submissions.pending, 2);
  assert.equal(data.servers.community, 2);
  assert.equal(data.rooms.global.players, 2);
  assert.equal(data.rooms.global.ready, 2);

  const pending = await worker.fetch(request('https://drawattack.programsbyjosh.ca/api/admin/submissions?status=pending', { headers: adminHeaders }), env);
  assert.equal(pending.status, 200);
  assert.equal((await pending.json()).length, 1);

  const servers = await worker.fetch(request('https://drawattack.programsbyjosh.ca/api/admin/servers', { headers: adminHeaders }), env);
  assert.equal(servers.status, 200);
  assert.equal((await servers.json())[0].source, 'pbj-global');

  const pendingWrites = [];
  const health = await worker.fetch(request('https://drawattack.programsbyjosh.ca/health'), env, { waitUntil: (promise) => pendingWrites.push(promise) });
  assert.equal(health.status, 200);
  await Promise.all(pendingWrites);
  assert.equal(db.metrics.length, 1);
  assert.equal(db.metrics[0].route, 'health');
  assert.equal(db.metrics[0].status, 200);

  console.log('Admin dashboard smoke tests passed: protected panel shell, token authentication, operational overview, submissions, directory listing, and request telemetry capture.');
})().catch((error) => { console.error(error); process.exitCode = 1; });
