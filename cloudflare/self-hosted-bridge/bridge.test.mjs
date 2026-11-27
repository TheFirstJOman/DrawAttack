import test from "node:test";
import assert from "node:assert/strict";
import net from "node:net";
import { once } from "node:events";
import WebSocket from "ws";
import { createBridgeServer } from "./server.mjs";

const TOKEN = "test-token-that-is-long-enough-for-secure-checks";
const ORIGIN = "https://online.drawattack.programsbyjosh.ca";

function startMockTcp() {
  const packets = [];
  const server = net.createServer((socket) => {
    let buffer = Buffer.alloc(0);
    socket.on("data", (chunk) => {
      buffer = buffer.length ? Buffer.concat([buffer, chunk]) : chunk;
      while (buffer.length >= 4) {
        const size = buffer.readUInt32BE(0);
        if (buffer.length < size + 4) break;
        const payload = Buffer.from(buffer.subarray(4, 4 + size));
        packets.push(payload);
        const header = Buffer.alloc(4);
        header.writeUInt32BE(payload.length, 0);
        socket.write(Buffer.concat([header, payload]));
        buffer = buffer.subarray(size + 4);
      }
    });
  });
  return new Promise((resolve, reject) => {
    server.once("error", reject);
    server.listen(0, "127.0.0.1", () => resolve({server, port:server.address().port, packets}));
  });
}

function openWebSocket(url, origin = ORIGIN) {
  return new Promise((resolve, reject) => {
    const ws = new WebSocket(url, { origin });
    ws.once("open", () => resolve(ws));
    ws.once("error", reject);
  });
}

test("bridges one binary WebSocket packet to length-prefixed TCP and back", async (t) => {
  const mock = await startMockTcp();
  const bridge = createBridgeServer({token:TOKEN, allowedOrigins:[ORIGIN], targetPort:mock.port});
  const address = await bridge.listen("127.0.0.1", 0);
  t.after(async () => { await bridge.close(); await new Promise(r => mock.server.close(r)); });
  const ws = await openWebSocket(`ws://127.0.0.1:${address.port}/bridge?token=${TOKEN}`);
  t.after(() => { try { ws.close(); } catch {} });
  const payload = Buffer.from([0x00,0x01,0x02,0x7f,0xff]);
  const message = once(ws, "message");
  ws.send(payload);
  const [received, isBinary] = await message;
  assert.equal(isBinary, true);
  assert.deepEqual(Buffer.from(received), payload);
  assert.equal(mock.packets.length, 1);
  assert.deepEqual(mock.packets[0], payload);
});

test("rejects an invalid token", async (t) => {
  const mock = await startMockTcp();
  const bridge = createBridgeServer({token:TOKEN, allowedOrigins:[ORIGIN], targetPort:mock.port});
  const address = await bridge.listen("127.0.0.1", 0);
  t.after(async () => { await bridge.close(); await new Promise(r => mock.server.close(r)); });
  await assert.rejects(openWebSocket(`ws://127.0.0.1:${address.port}/bridge?token=wrong-token`));
});

test("rejects an unapproved browser origin", async (t) => {
  const mock = await startMockTcp();
  const bridge = createBridgeServer({token:TOKEN, allowedOrigins:[ORIGIN], targetPort:mock.port});
  const address = await bridge.listen("127.0.0.1", 0);
  t.after(async () => { await bridge.close(); await new Promise(r => mock.server.close(r)); });
  await assert.rejects(openWebSocket(`ws://127.0.0.1:${address.port}/bridge?token=${TOKEN}`, "https://attacker.example"));
});
