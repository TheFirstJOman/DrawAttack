const assert = require('node:assert/strict');
const path = require('node:path');
global.WebSocket = { OPEN: 1 };
const { DrawAttackRoom } = require(path.join(__dirname, '../../.drawattack-room-test/game.js'));
const { WORDS } = require(path.join(__dirname, '../../.drawattack-room-test/words.js'));
const nativeWords = require('node:fs').readFileSync(path.join(__dirname, '../../res/words.txt'), 'utf8').trim().split(/\r?\n/);

assert.ok(WORDS.length > 2000, 'the drawing dictionary should be large');
assert.deepEqual(nativeWords, WORDS, 'the 3DS and Cloudflare dictionaries must remain identical');
assert.ok(WORDS.every(word => !word.includes('-')), 'drawing words must not be hyphenated');
assert.equal(new Set(WORDS).size, WORDS.length, 'dictionary words should be unique');
assert.ok(WORDS.includes('horse'), 'original horse entry should remain');
assert.ok(!WORDS.includes('queen'), 'people nouns must not be in the dictionary');
assert.ok(!WORDS.some(word => ['person', 'people', 'man', 'woman', 'child', 'city', 'country', 'village'].includes(word)), 'people and place nouns are excluded');

class FakeSocket {
  constructor(id) { this.readyState = 1; this.id = id; this.sent = []; this.attachment = null; }
  send(data) { this.sent.push(new Uint8Array(data)); }
  close(code, reason) { this.readyState = 3; this.closeInfo = { code, reason }; }
  serializeAttachment(value) { this.attachment = structuredClone(value); }
  deserializeAttachment() { return this.attachment && structuredClone(this.attachment); }
}

class MemoryStorage {
  constructor() { this.values = new Map(); this.alarmAt = null; }
  async get(key) { return this.values.get(key); }
  async put(key, value) { this.values.set(key, structuredClone(value)); }
  async setAlarm(value) { this.alarmAt = value instanceof Date ? value.getTime() : value; }
  async deleteAlarm() { this.alarmAt = null; }
}

class FakeState {
  constructor() { this.storage = new MemoryStorage(); this.sockets = []; }
  acceptWebSocket(socket) { this.sockets.push(socket); }
  getWebSockets() { return this.sockets.filter(socket => socket.readyState === 1); }
}

function u32(value) {
  return [(value >>> 24) & 255, (value >>> 16) & 255, (value >>> 8) & 255, value & 255];
}
function str(value) {
  const bytes = Buffer.from(value, 'utf8');
  return [...u32(bytes.length), ...bytes];
}
function cppstr(value) {
  const points = Array.from(value, c => c.codePointAt(0));
  return [...u32(points.length), ...points.flatMap(u32)];
}
function packet(...parts) {
  return Uint8Array.from(Buffer.concat(parts.flat().map(part => Buffer.isBuffer(part) ? part : Array.isArray(part) ? Buffer.from(part) : Buffer.from([part])))).buffer;
}
function eventIds(frame) {
  const bytes = Buffer.from(frame);
  const ids = [];
  let offset = 0;
  const readString = () => {
    assert.ok(offset + 4 <= bytes.length, 'string length is present');
    const length = bytes.readUInt32BE(offset);
    offset += 4 + length;
    assert.ok(offset <= bytes.length, 'string payload is complete');
  };
  while (offset < bytes.length) {
    const type = bytes[offset++];
    ids.push(type);
    switch (type) {
      case 0: case 1: readString(); break;
      case 2: {
        const count = bytes[offset++];
        for (let i = 0; i < count; i++) { readString(); offset += 4; }
        break;
      }
      case 3: case 4: case 5: readString(); break;
      case 6: readString(); { const count = bytes.readUInt32BE(offset); offset += 4 + count * 4; break; }
      case 7:
        while (offset < bytes.length) {
          const drawType = bytes[offset++];
          if (drawType === 8 || drawType === 9) offset += 8;
          else if (drawType === 22) offset += 3;
          else assert.ok(drawType === 10 || drawType === 11, 'valid draw replay event');
        }
        break;
      case 8: case 9: offset += 8; break;
      case 12: offset += 4; break;
      case 13: readString(); offset += 4; break;
      case 14: readString(); break;
      case 15: readString(); offset += 4; break;
      case 21: readString(); readString(); offset += 8; break;
      case 22: offset += 3; break;
      case 23: case 24: {
        readString();
        const length = bytes.readUInt32BE(offset);
        offset += 4 + length;
        break;
      }
      case 10: case 11: case 16: case 17: case 18: case 19: case 20: case 26: break;
      case 25: offset += 1; break;
      case 27: readString(); offset += 2; break;
      case 28: offset += 4; break;
      case 29: readString(); offset += 4; break;
      case 30: offset += 2; break;
      default: throw new Error(`Unexpected server event ${type}`);
    }
    assert.ok(offset <= bytes.length, `event ${type} payload is complete`);
  }
  return ids;
}

async function roomHandshake(room, socket, name) {
  await room.webSocketMessage(socket, packet([0], str('1.4')));
  await room.webSocketMessage(socket, packet([3], str(name)));
}

function createSocket(state, id) {
  const socket = new FakeSocket(id);
  socket.serializeAttachment({ socketId: id, connectedAt: Date.now(), versionOk: false, pingResponse: true });
  state.acceptWebSocket(socket);
  return socket;
}

(async () => {
  const state = new FakeState();
  const room = new DrawAttackRoom(state, {});
  const info = await room.fetch(new Request('https://room.internal/info'));
  const status = await info.json();
  assert.equal(status.name, 'PBJ DrawAttack Global');
  assert.equal(status.playerCount, 0);
  assert.equal(status.transport, 'wss');

  const alice = createSocket(state, 'alice');
  const bob = createSocket(state, 'bob');
  await Promise.all([
    room.webSocketMessage(alice, packet([0], str('1.4'))),
    room.webSocketMessage(bob, packet([0], str('1.4'))),
  ]);
  await room.webSocketMessage(bob, packet([21]));
  assert.ok(bob.sent.some(frame => eventIds(frame).includes(21)), 'server info should respond over the existing protocol');
  await Promise.all([
    room.webSocketMessage(alice, packet([3], str('Alice'))),
    room.webSocketMessage(bob, packet([3], str('Bob'))),
  ]);

  let saved = await state.storage.get('room');
  assert.equal(saved.players.length, 2, 'concurrent joins must both be retained');
  assert.equal(saved.nextRoundAt, 0, 'two joined players must not auto-start Global');
  const aliceJoinFrame = alice.sent.findIndex(frame => eventIds(frame).includes(3));
  const aliceWaitFrame = alice.sent.findIndex(frame => eventIds(frame).includes(12));
  assert.ok(aliceJoinFrame >= 0 && aliceWaitFrame > aliceJoinFrame, 'PlayerConnected must precede the private wait notice');
  assert.ok(alice.sent.some(frame => eventIds(frame).includes(3)), 'join event should be broadcast');

  const bobFramesBeforeChat = bob.sent.length;
  await room.webSocketMessage(alice, packet([6], str('Alice'), cppstr('waiting chat')));
  assert.equal(bob.sent.length, bobFramesBeforeChat, 'chat should not broadcast outside an active round');

  await room.webSocketMessage(alice, packet([25], [1]));
  saved = await state.storage.get('room');
  assert.equal(saved.players.filter(player => player.ready).length, 1, 'one ready player is not enough');
  assert.equal(saved.nextRoundAt, 0, 'Global countdown waits for two ready players');
  await room.webSocketMessage(bob, packet([25], [1]));
  saved = await state.storage.get('room');
  assert.ok(saved.nextRoundAt > Date.now(), 'two ready players should start a cancellable countdown');
  assert.ok(alice.sent.some(frame => eventIds(frame).includes(28)), 'Global should broadcast the countdown');

  // A heartbeat alarm can be scheduled earlier than the countdown deadline.
  // It must not be mistaken for an explicit cancellation.
  const originalCountdownDeadline = saved.nextRoundAt;
  saved.nextPingAt = Date.now() - 1;
  await state.storage.put('room', saved);
  await room.alarm();
  saved = await state.storage.get('room');
  assert.equal(saved.nextRoundAt, originalCountdownDeadline, 'an unrelated early alarm must preserve the countdown deadline');
  assert.equal(state.storage.alarmAt, originalCountdownDeadline, 'the countdown deadline must remain the next scheduled alarm');
  assert.equal(saved.mode, 'wait', 'an early alarm must not start the round');
  assert.ok(!alice.sent.some(frame => {
    const bytes = Buffer.from(frame);
    return bytes[0] === 28 && bytes.readFloatLE(1) === 0;
  }), 'an unrelated early alarm must not broadcast countdown cancellation');

  await room.webSocketMessage(alice, packet([25], [0]));
  saved = await state.storage.get('room');
  assert.equal(saved.nextRoundAt, 0, 'unreadying during countdown cancels it');
  assert.equal(saved.players.find(player => player.name === 'Alice').ready, false);
  await room.webSocketMessage(alice, packet([25], [1]));
  saved = await state.storage.get('room');
  saved.nextRoundAt = Date.now() - 1;
  await state.storage.put('room', saved);
  await room.alarm();
  saved = await state.storage.get('room');
  assert.equal(saved.mode, 'play');
  assert.ok(WORDS.includes(saved.currentWord), 'round word must come from the expanded concrete-noun dictionary');
  assert.equal(saved.currentDrawerId, 'alice');
  assert.equal(saved.activePlayerIds.length, 2, 'only ready players become round participants');
  assert.ok(alice.sent.some(frame => eventIds(frame).includes(14)), 'drawer should receive the secret word');
  assert.ok(bob.sent.some(frame => eventIds(frame).includes(13)), 'ready players should receive RoundStart');
  const roundTimeRemaining = saved.roundDeadline - Date.now();
  assert.ok(roundTimeRemaining > 89000 && roundTimeRemaining <= 90000,
    'Global rounds should use the 90-second round duration');

  // Legacy rooms may still contain an expired inactivity deadline from an
  // earlier deployment. It must be ignored and removed without ending play.
  saved.inactiveDeadline = Date.now() - 1000;
  saved.roundDeadline = Date.now() + 60000;
  await state.storage.put('room', saved);
  const aliceEventsBeforeIdleAlarm = alice.sent.length;
  const bobEventsBeforeIdleAlarm = bob.sent.length;
  await room.alarm();
  saved = await state.storage.get('room');
  assert.equal(saved.mode, 'play', 'drawer inactivity must not end an active round');
  assert.equal('inactiveDeadline' in saved, false, 'legacy inactivity deadlines are discarded');
  const idleAlarmEvents = alice.sent.slice(aliceEventsBeforeIdleAlarm)
    .concat(bob.sent.slice(bobEventsBeforeIdleAlarm));
  assert.ok(!idleAlarmEvents.some(frame => eventIds(frame).includes(18)),
    'drawer inactivity must not send ROUND_TIMEOUT');
  assert.ok(!idleAlarmEvents.some(frame => eventIds(frame).includes(16)),
    'drawer inactivity must not send ROUND_FAIL');

  const carol = createSocket(state, 'carol');
  await roomHandshake(room, carol, 'Carol');
  const carolJoinFrame = carol.sent.findIndex(frame => eventIds(frame).includes(3));
  const carolSpectateFrame = carol.sent.findIndex(frame => eventIds(frame).includes(29));
  assert.ok(carolJoinFrame >= 0 && carolSpectateFrame > carolJoinFrame, 'late joiners must receive spectator state, not RoundStart');
  assert.ok(carol.sent.some(frame => eventIds(frame).includes(7)), 'late joiners receive the current drawing snapshot');
  const dave = createSocket(state, 'dave');
  await roomHandshake(room, dave, 'Dave');
  assert.ok(dave.sent.some(frame => eventIds(frame).includes(29)), 'additional nonparticipants are spectators');
  const scoreBeforeSpectatorGuess = (await state.storage.get('room')).players.find(player => player.name === 'Bob').score;
  const activeWord = (await state.storage.get('room')).currentWord;
  await room.webSocketMessage(alice, packet([6], str('Alice'), cppstr(activeWord)));
  assert.equal((await state.storage.get('room')).players.find(player => player.name === 'Bob').score, scoreBeforeSpectatorGuess, 'drawer guesses must be rejected');
  await room.webSocketMessage(carol, packet([6], str('Carol'), cppstr(activeWord)));
  await room.webSocketMessage(carol, packet([8], u32(10), u32(20)));
  saved = await state.storage.get('room');
  assert.equal(saved.players.find(player => player.name === 'Bob').score, scoreBeforeSpectatorGuess, 'spectator guesses must not score');
  assert.equal(saved.drawEvents.length, 0, 'spectator strokes must be rejected');

  const mediaFramesBefore = alice.sent.length + carol.sent.length;
  await room.webSocketMessage(bob, packet([23], str('Bob'), u32(4), [1, 2, 3, 4]));
  await room.webSocketMessage(bob, packet([24], str('Bob'), u32(0)));
  assert.equal(alice.sent.length + carol.sent.length, mediaFramesBefore, 'reserved legacy media events must not be relayed');

  await room.webSocketMessage(alice, packet([8], u32(100), u32(200)));
  assert.equal((await state.storage.get('room')).drawEvents.length, 1, 'drawer strokes should be retained');
  const winFrameStart = bob.sent.length;
  await room.webSocketMessage(bob, packet([6], str('Bob'), cppstr(activeWord)));
  saved = await state.storage.get('room');
  assert.equal(saved.players.find(player => player.name === 'Alice').score, 1);
  assert.equal(saved.players.find(player => player.name === 'Bob').score, 1);
  assert.equal(saved.mode, 'wait');
  assert.equal(saved.roundDeadline, 0, 'a correct guess clears the authoritative round deadline');
  assert.equal(saved.currentDrawerId, null, 'a completed round releases the drawer');
  const winFrames = bob.sent.slice(winFrameStart);
  assert.ok(winFrames.some(frame => eventIds(frame).includes(15)), 'correct guess should broadcast RoundWin');
  assert.ok(winFrames.some(frame => {
    const bytes = Buffer.from(frame);
    return eventIds(frame).includes(28) && bytes.subarray(-5).equals(Buffer.from([28, 0, 0, 0, 0]));
  }), 'Global correct-guess completion must explicitly stop the client countdown when nobody is ready for the next round');

  await room.webSocketMessage(bob, packet([25], [1]));
  await room.webSocketMessage(carol, packet([25], [1]));
  saved = await state.storage.get('room');
  assert.ok(saved.nextRoundAt > 0, 'players may ready up while spectating for the next Global round');
  await room.webSocketMessage(carol, packet([25], [0]));
  saved = await state.storage.get('room');
  assert.equal(saved.nextRoundAt, 0, 'next-round countdown is cancellable after a round ends');

  await room.webSocketMessage(alice, packet([25], [1]));
  await room.webSocketMessage(carol, packet([25], [1]));
  saved = await state.storage.get('room');
  saved.nextRoundAt = Date.now() - 1;
  await state.storage.put('room', saved);
  await room.alarm();
  saved = await state.storage.get('room');
  assert.equal(saved.currentDrawerId, 'bob', 'drawer turn should rotate across the next eligible players');
  const secondSpectateIndex = dave.sent.findLastIndex(frame => eventIds(frame).includes(29));
  const secondCanvasClearIndex = dave.sent.findLastIndex(frame => eventIds(frame).includes(7));
  assert.ok(secondCanvasClearIndex > 0 && secondCanvasClearIndex > dave.sent.findIndex(frame => eventIds(frame).includes(29)), 'a continuing spectator receives a fresh canvas clear before the next round');
  assert.ok(secondSpectateIndex > secondCanvasClearIndex, 'the spectator role follows the new-round canvas reset');
  await room.webSocketMessage(bob, packet([17]));
  saved = await state.storage.get('room');
  assert.equal(saved.mode, 'wait', 'drawer may pass the round');
  assert.equal(saved.currentWord, '');
  assert.equal(saved.nextRoundAt, 0, 'round completion never starts another round without readiness');

  await room.webSocketClose(alice);
  saved = await state.storage.get('room');
  assert.equal(saved.players.length, 3, 'closed player should be removed while other players remain');
  assert.equal(saved.players.some(player => player.name === 'Alice'), false, 'disconnected player should not remain in the room');
  assert.equal(saved.mode, 'wait');

  const stale = createSocket(state, 'stale');
  stale.serializeAttachment({ socketId: 'stale', connectedAt: Date.now() - 31000, versionOk: false });
  await room.alarm();
  assert.equal(stale.closeInfo.code, 1008, 'incomplete handshakes should expire');

  const badClient = createSocket(state, 'bad-client');
  await room.webSocketMessage(badClient, packet([0], str('9.9')));
  assert.equal(badClient.closeInfo.code, 1008, 'incompatible client versions must be rejected');
  assert.ok(badClient.sent.some(frame => eventIds(frame).includes(1)), 'version rejection should explain shutdown');

  const malformed = createSocket(state, 'malformed');
  const originalWarn = console.warn;
  console.warn = () => {};
  await room.webSocketMessage(malformed, packet([6], [0, 0, 0, 8], [65]));
  console.warn = originalWarn;
  assert.equal(malformed.closeInfo.code, 1002, 'truncated protocol packets must be rejected');

  const drawerState = new FakeState();
  const drawerRoom = new DrawAttackRoom(drawerState, {});
  const drawer = createSocket(drawerState, 'drawer');
  const guesser = createSocket(drawerState, 'guesser');
  await roomHandshake(drawerRoom, drawer, 'Drawer');
  await roomHandshake(drawerRoom, guesser, 'Guesser');
  await drawerRoom.webSocketMessage(drawer, packet([25], [1]));
  await drawerRoom.webSocketMessage(guesser, packet([25], [1]));
  const drawerSaved = await drawerState.storage.get('room');
  drawerSaved.nextRoundAt = Date.now() - 1;
  await drawerState.storage.put('room', drawerSaved);
  await drawerRoom.alarm();
  drawer.readyState = 3;
  await drawerRoom.webSocketClose(drawer);
  const afterDrawerDisconnect = await drawerState.storage.get('room');
  assert.equal(afterDrawerDisconnect.mode, 'wait', 'drawer disconnect should end the active round');
  assert.ok(guesser.sent.some(frame => eventIds(frame).includes(16)), 'drawer disconnect should send RoundFail');

  const heartbeatState = new FakeState();
  const heartbeatRoom = new DrawAttackRoom(heartbeatState, {});
  const heartbeatA = createSocket(heartbeatState, 'heartbeat-a');
  const heartbeatB = createSocket(heartbeatState, 'heartbeat-b');
  await roomHandshake(heartbeatRoom, heartbeatA, 'Heartbeat A');
  await roomHandshake(heartbeatRoom, heartbeatB, 'Heartbeat B');
  const heartbeatSaved = await heartbeatState.storage.get('room');
  heartbeatSaved.nextPingAt = Date.now() - 1;
  await heartbeatState.storage.put('room', heartbeatSaved);
  await heartbeatRoom.alarm();
  assert.ok(heartbeatA.sent.some(frame => eventIds(frame).includes(20)), 'server should send the original-protocol PING event');
  await heartbeatRoom.webSocketMessage(heartbeatA, packet([20]));
  assert.equal(heartbeatA.deserializeAttachment().pingResponse, true, 'client PING reply should refresh heartbeat state');
  const heartbeatAfterFirstMiss = await heartbeatState.storage.get('room');
  heartbeatAfterFirstMiss.nextPingAt = Date.now() - 1;
  await heartbeatState.storage.put('room', heartbeatAfterFirstMiss);
  await heartbeatRoom.alarm();
  assert.equal(heartbeatB.closeInfo, undefined, 'one missed PING reply should be tolerated');
  assert.equal(heartbeatB.deserializeAttachment().missedPings, 1, 'first missed reply should be recorded');
  await heartbeatRoom.webSocketMessage(heartbeatA, packet([20]));
  const heartbeatAfterSecondPing = await heartbeatState.storage.get('room');
  heartbeatAfterSecondPing.nextPingAt = Date.now() - 1;
  await heartbeatState.storage.put('room', heartbeatAfterSecondPing);
  await heartbeatRoom.alarm();
  assert.equal(heartbeatB.closeInfo.code, 1001, 'two consecutive missed replies should disconnect a stale client');

  const customState = new FakeState();
  const customRoom = new DrawAttackRoom(customState, {});
  const customInfo = await customRoom.fetch(new Request('https://room.internal/info', { headers: {
    'X-DrawAttack-Room-Id': 'custom-room-123',
    'X-DrawAttack-Room-Name': 'Sketch Club',
    'X-DrawAttack-Room-Visibility': 'private',
  }}));
  const customStatus = await customInfo.json();
  assert.equal(customStatus.id, 'custom-room-123');
  assert.equal(customStatus.name, 'Sketch Club');
  assert.equal(customStatus.visibility, 'private');

  const customHost = createSocket(customState, 'custom-host');
  const customGuest = createSocket(customState, 'custom-guest');
  await roomHandshake(customRoom, customHost, 'Custom Host');
  await roomHandshake(customRoom, customGuest, 'Custom Guest');
  let customSaved = await customState.storage.get('room');
  assert.equal(customSaved.hostSocketId, 'custom-host', "the room creator first connection becomes host");
  await customRoom.webSocketMessage(customHost, packet([25], [1]));
  await customRoom.webSocketMessage(customGuest, packet([25], [1]));
  customSaved = await customState.storage.get('room');
  assert.equal(customSaved.nextRoundAt, 0, 'private rooms never auto-start from readiness or roster count');
  await customRoom.webSocketMessage(customGuest, packet([26]));
  assert.equal((await customState.storage.get('room')).mode, 'wait', 'non-host start requests are ignored');
  await customRoom.webSocketMessage(customHost, packet([26]));
  customSaved = await customState.storage.get('room');
  assert.equal(customSaved.mode, 'play', 'the host may explicitly start with two Ready players');
  assert.equal(customSaved.activePlayerIds.length, 2);

  const countdownState = new FakeState();
  const countdownRoom = new DrawAttackRoom(countdownState, {});
  const countdownA = createSocket(countdownState, 'countdown-a');
  const countdownB = createSocket(countdownState, 'countdown-b');
  await roomHandshake(countdownRoom, countdownA, 'Countdown A');
  await roomHandshake(countdownRoom, countdownB, 'Countdown B');
  await countdownRoom.webSocketMessage(countdownA, packet([25], [1]));
  await countdownRoom.webSocketMessage(countdownB, packet([25], [1]));
  const countdownLate = createSocket(countdownState, 'countdown-late');
  await roomHandshake(countdownRoom, countdownLate, 'Countdown Late');
  assert.ok(countdownLate.sent.some(frame => eventIds(frame).includes(28)), 'players joining mid-countdown receive the remaining countdown');

  const wordState = new FakeState();
  const wordRoom = new DrawAttackRoom(wordState, {});
  const wordA = createSocket(wordState, 'word-a');
  const wordB = createSocket(wordState, 'word-b');
  await roomHandshake(wordRoom, wordA, 'Word A');
  await roomHandshake(wordRoom, wordB, 'Word B');
  const seenWords = new Set();
  for (let i = 0; i < 60; i++) {
    const stored = await wordState.storage.get('room');
    stored.mode = 'wait'; stored.currentDrawerId = null; stored.currentWord = '';
    stored.activePlayerIds = []; stored.players.forEach(player => player.ready = true);
    stored.roundDeadline = 0; stored.nextRoundAt = Date.now() - 1;
    await wordState.storage.put('room', stored);
    await wordRoom.alarm();
    const current = (await wordState.storage.get('room')).currentWord;
    assert.ok(WORDS.includes(current), 'every selected word must be in the dictionary');
    assert.ok(!seenWords.has(current), 'the shuffled word deck should not repeat words within a cycle');
    seenWords.add(current);
  }
  assert.equal(seenWords.size, 60);

  console.log(`Durable Object room tests passed: global/custom room metadata, ready-gated auto-start/cancellation, host-authorized custom starts, mid-countdown joins, live spectator state and permissions, score handling, drawer rotation, pass/disconnect handling, 90-second rounds without inactivity termination, heartbeat, handshake expiry, version validation, malformed packets, and ${WORDS.length}-word dictionary checks.`);
})().catch(error => { console.error(error); process.exitCode = 1; });
