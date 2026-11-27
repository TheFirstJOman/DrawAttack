import test from 'node:test';
import assert from 'node:assert/strict';
import {resolveSocketEndpoint, joinButtonLabel} from '../worker/public/webapp/connection.js';

test('recognizes the canonical PBJ Global socket', () => {
  const endpoint = resolveSocketEndpoint('wss://online.drawattack.programsbyjosh.ca/game');
  assert.equal(endpoint.kind, 'pbj-global');
  assert.equal(endpoint.room.id, 'global');
  assert.equal(joinButtonLabel('wss://online.drawattack.programsbyjosh.ca/game'), 'JOIN GLOBAL ROOM');
});

test('explains that raw host:port and tcp URLs require the bridge', () => {
  for (const value of ['192.168.0.2:5001', 'tcp://192.168.0.2:5001', 'drawattack.local:5001']) {
    assert.throws(() => resolveSocketEndpoint(value), /raw TCP address.*Browsers cannot connect to TCP directly/i);
    assert.equal(joinButtonLabel(value), 'WEBSOCKET BRIDGE REQUIRED');
  }
});

test('recognizes an authenticated self-hosted bridge URL', () => {
  const value = 'wss://silent-otter.trycloudflare.com/bridge?token=0123456789abcdef';
  const endpoint = resolveSocketEndpoint(value);
  assert.equal(endpoint.kind, 'bridge');
  assert.equal(endpoint.room.id, 'self-hosted');
  assert.equal(joinButtonLabel(value), 'JOIN SELF-HOSTED SERVER');
});

test('requires the bridge token and secure transport for remote servers', () => {
  assert.throws(() => resolveSocketEndpoint('wss://example.trycloudflare.com/bridge'), /missing its access token/i);
  assert.throws(() => resolveSocketEndpoint('ws://example.com:8765/bridge?token=12345678901234567890123456789012'), /Use wss:\/\//);
});

test('allows localhost development and arbitrary secure custom WebSocket servers', () => {
  assert.equal(resolveSocketEndpoint('ws://127.0.0.1:8765/game').kind, 'custom');
  assert.equal(resolveSocketEndpoint('wss://my-server.example/game').kind, 'custom');
  assert.equal(joinButtonLabel('wss://my-server.example/game'), 'JOIN CUSTOM SERVER');
});
