const assert = require('node:assert/strict');
const path = require('node:path');
const worker = require(path.join(__dirname, '../../.drawattack-worker-test/index.js')).default;

class FakeStatement {
  constructor(db, sql) { this.db = db; this.sql = sql.replace(/\s+/g, ' ').trim(); this.values = []; }
  bind(...values) { this.values = values; return this; }
  async run() { return this.db.run(this.sql, this.values); }
  async first() { return this.db.first(this.sql, this.values); }
  async all() { return this.db.all(this.sql, this.values); }
}
class FakeDB {
  constructor() { this.rooms = new Map(); this.rate = new Map(); }
  prepare(sql) { return new FakeStatement(this, sql); }
  async batch() { throw new Error('batch not used in room smoke test'); }
  async run(sql, v) {
    if (sql.startsWith('DELETE FROM game_rooms')) {
      for (const [id, room] of this.rooms) if (room.player_count === 0 && room.last_active_at < Math.floor(Date.now()/1000)-3600) this.rooms.delete(id);
      return { success: true };
    }
    if (sql.startsWith('DELETE FROM room_api_rate_limits')) return { success: true };
    if (sql.startsWith('INSERT INTO room_api_rate_limits')) {
      const key = v[0] + ':' + v[1];
      const now = v[2], floor = v[3];
      const old = this.rate.get(key);
      const attempts = !old || old.window_started <= floor ? 1 : old.attempts + 1;
      this.rate.set(key, { window_started: !old || old.window_started <= floor ? now : old.window_started, attempts });
      return { success: true };
    }
    if (sql.startsWith('INSERT INTO game_rooms')) {
      const [id, name, third, fourth] = v;
      const privateRoom = sql.includes("'private'");
      const code = privateRoom ? third : null;
      const maxPlayers = privateRoom ? fourth : third;
      if (code && [...this.rooms.values()].some(room => room.join_code === code)) throw new Error('UNIQUE constraint failed: game_rooms.join_code');
      this.rooms.set(id, { id, name, visibility: privateRoom ? 'private' : 'public', join_code: code, player_count: 0, max_players: maxPlayers, last_active_at: Math.floor(Date.now()/1000) });
      return { success: true };
    }
    if (sql.startsWith('UPDATE game_rooms')) {
      const [count, id] = v; const room = this.rooms.get(id);
      if (room) { room.player_count = count; room.last_active_at = Math.floor(Date.now()/1000); }
      return { success: true };
    }
    throw new Error('Unhandled DB run: ' + sql);
  }
  async first(sql, v) {
    if (sql.includes("visibility = 'private' AND join_code = ?"))
      return [...this.rooms.values()].find(room => room.visibility === 'private' && room.join_code === v[0]) || null;
    if (sql.includes('FROM game_rooms WHERE id = ?')) return this.rooms.get(v[0]) || null;
    if (sql.includes('RETURNING attempts')) {
      // D1 executes INSERT .. RETURNING through first(), so model its write
      // atomically here rather than expecting run() to be called first.
      const key = v[0] + ':' + v[1];
      const now = v[2], floor = v[3];
      const old = this.rate.get(key);
      const expired = !old || old.window_started <= floor;
      const attempts = expired ? 1 : old.attempts + 1;
      this.rate.set(key, { window_started: expired ? now : old.window_started, attempts });
      return { attempts };
    }
    throw new Error('Unhandled DB first: ' + sql);
  }
  async all(sql) {
    if (sql.includes('FROM game_rooms') && sql.includes("visibility = 'public'"))
      return { success: true, results: [...this.rooms.values()].filter(room => room.visibility === 'public').sort((a,b)=>b.player_count-a.player_count) };
    throw new Error('Unhandled DB all: ' + sql);
  }
}

const calls = [];
const env = {
  DB: new FakeDB(),
  RATE_LIMIT_SALT: 'test-salt',
  ADMIN_TOKEN: 'test-admin',
  GAME_ROOMS: {
    idFromName: name => name,
    get: id => ({ fetch: async request => {
      const url = new URL(request.url); calls.push({ id, path: url.pathname, headers: request.headers });
      if (url.pathname === '/info') return Response.json({ name: id === 'global' ? 'PBJ DrawAttack Global' : 'Test Room', playerCount: 0, playerMax: 16, transport: 'wss' });
      return new Response('room-forwarded', { status: 200 });
    }}),
  },
  ASSETS: { fetch: async request => { const path = new URL(request.url).pathname; return path === '/self-hosted.html' ? new Response('<html><!-- SERVER_DOWNLOAD_LINK --><!-- SERVER_SOURCE_LINK --></html>', { status: 200 }) : new Response('asset:' + path, { status: 200 }); } },
  DOWNLOADS: { head: async () => null, get: async () => null },
};
const request = (url, options={}) => new Request(url, { headers: { 'CF-Connecting-IP': '203.0.113.20', ...(options.headers||{}) }, ...options });

(async () => {
  const hostPage = await worker.fetch(request('https://drawattack.programsbyjosh.ca/self-hosted'), env);
  const hostHtml = await hostPage.text();
  assert.equal(hostPage.status, 200);
  assert.ok(hostHtml.includes('/downloads/DrawAttack-Server-Source-v0.3.0.zip'), 'self-hosted page must offer source kit');
  assert.ok(!hostHtml.includes('SERVER_SOURCE_LINK'), 'source link placeholder must be replaced');

  const online = await worker.fetch(request('https://online.drawattack.programsbyjosh.ca/'), env);
  assert.equal(await online.text(), 'asset:/webapp/index.html', 'online host root must serve the web client');
  const directory = await worker.fetch(request('https://drawattack.programsbyjosh.ca/'), env);
  assert.equal(await directory.text(), 'asset:/', 'drawattack host root must remain the original directory landing page');

  const publicResponse = await worker.fetch(request('https://online.drawattack.programsbyjosh.ca/api/rooms', { method: 'POST', body: JSON.stringify({ name: 'Open Sketches', visibility: 'public' }) }), env);
  assert.equal(publicResponse.status, 201);
  const publicData = await publicResponse.json();
  assert.equal(publicData.room.visibility, 'public');
  assert.ok(publicData.wsPath.includes('/rooms/'));

  const privateResponse = await worker.fetch(request('https://online.drawattack.programsbyjosh.ca/api/rooms', { method: 'POST', body: JSON.stringify({ name: 'Secret Sketches', visibility: 'private' }) }), env);
  assert.equal(privateResponse.status, 201);
  const privateData = await privateResponse.json();
  assert.match(privateData.joinCode, /^\d{4}$/);
  assert.ok(privateData.wsPath.includes('code=' + privateData.joinCode));

  const listed = await worker.fetch(request('https://online.drawattack.programsbyjosh.ca/api/rooms'), env);
  const listedData = await listed.json();
  assert.ok(listedData.rooms.some(room => room.id === publicData.room.id), 'public room should be listed');
  assert.ok(!listedData.rooms.some(room => room.id === privateData.room.id), 'private room must not be listed');
  assert.ok(listedData.rooms.some(room => room.id === 'global'), 'legacy Global room remains listed');

  const resolved = await worker.fetch(request('https://online.drawattack.programsbyjosh.ca/api/rooms/join', { method: 'POST', body: JSON.stringify({ code: privateData.joinCode }) }), env);
  assert.equal(resolved.status, 200);
  const resolvedData = await resolved.json();
  assert.equal(resolvedData.room.id, privateData.room.id);
  assert.equal(resolvedData.wsPath, privateData.wsPath);

  // The first lookup above plus nine further attempts reaches the 10-attempt
  // allowance. The next attempt must be throttled.
  for (let i = 0; i < 9; i++) {
    const repeat = await worker.fetch(request('https://online.drawattack.programsbyjosh.ca/api/rooms/join', { method: 'POST', body: JSON.stringify({ code: privateData.joinCode }) }), env);
    assert.equal(repeat.status, 200);
  }
  const throttled = await worker.fetch(request('https://online.drawattack.programsbyjosh.ca/api/rooms/join', { method: 'POST', body: JSON.stringify({ code: privateData.joinCode }) }), env);
  assert.equal(throttled.status, 429, 'private code guessing must be rate limited');

  const roomId = privateData.room.id;
  const badSocket = await worker.fetch(request(`https://online.drawattack.programsbyjosh.ca/rooms/${roomId}/game`, { headers: { Upgrade: 'websocket' } }), env);
  assert.equal(badSocket.status, 403, 'private room socket must reject a missing four-digit code');
  const goodSocket = await worker.fetch(request(`https://online.drawattack.programsbyjosh.ca${privateData.wsPath}`, { headers: { Upgrade: 'websocket' } }), env);
  assert.equal(await goodSocket.text(), 'room-forwarded');
  assert.equal(calls.at(-1).headers.get('X-DrawAttack-Room-Visibility'), 'private');
  assert.equal(calls.at(-1).headers.get('X-DrawAttack-Room-Name'), 'Secret Sketches');

  console.log('Worker route smoke tests passed: self-hosted source download link, split host routing, public room creation/listing, private four-digit code creation/resolution, private listing exclusion, code-gated WebSocket forwarding, and room metadata propagation.');
})().catch(error => { console.error(error); process.exitCode = 1; });
