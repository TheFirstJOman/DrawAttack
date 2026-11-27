import http from "node:http";
import net from "node:net";
import { randomBytes, timingSafeEqual } from "node:crypto";
import { pathToFileURL } from "node:url";
import { WebSocket, WebSocketServer } from "ws";

const DEFAULT_ORIGIN = "https://online.drawattack.programsbyjosh.ca";
const DEFAULT_MAX_FRAME = 1024 * 1024;

function sameSecret(provided, expected) {
  if (typeof provided !== "string" || !provided || typeof expected !== "string" || !expected) return false;
  const a = Buffer.from(provided, "utf8");
  const b = Buffer.from(expected, "utf8");
  return a.length === b.length && timingSafeEqual(a, b);
}

function rejectUpgrade(socket, status, message) {
  const body = Buffer.from(message, "utf8");
  socket.write(
    `HTTP/1.1 ${status}\r\nConnection: close\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: ${body.length}\r\n\r\n`
  );
  socket.write(body);
  socket.destroy();
}

export function createBridgeServer(options = {}) {
  const token = options.token;
  if (typeof token !== "string" || token.length < 32) {
    throw new Error("Bridge token must contain at least 32 characters.");
  }
  const allowedOrigins = new Set(options.allowedOrigins || [DEFAULT_ORIGIN]);
  const targetHost = options.targetHost || "127.0.0.1";
  const targetPort = Number(options.targetPort ?? 5001);
  const maxFrameBytes = Number(options.maxFrameBytes ?? DEFAULT_MAX_FRAME);
  if (!Number.isInteger(targetPort) || targetPort < 1 || targetPort > 65535) throw new Error("Invalid TCP target port.");
  if (!Number.isInteger(maxFrameBytes) || maxFrameBytes < 1 || maxFrameBytes > 4 * 1024 * 1024) throw new Error("Invalid frame-size limit.");

  const server = http.createServer((req, res) => {
    const url = new URL(req.url || "/", "http://127.0.0.1");
    if (req.method === "GET" && url.pathname === "/health") {
      res.writeHead(200, { "content-type": "application/json; charset=utf-8", "cache-control": "no-store", "x-content-type-options": "nosniff" });
      res.end(JSON.stringify({ ok: true, service: "DrawAttack self-hosted WebSocket bridge" }));
      return;
    }
    if (req.method === "GET" && url.pathname === "/") {
      res.writeHead(200, { "content-type": "text/plain; charset=utf-8", "cache-control": "no-store" });
      res.end("DrawAttack bridge is running. Connect with /bridge?token=<bridge-token> from the PBJ web client.\n");
      return;
    }
    res.writeHead(404, { "content-type": "text/plain; charset=utf-8", "cache-control": "no-store" });
    res.end("Not found\n");
  });

  const wss = new WebSocketServer({ noServer: true, maxPayload: maxFrameBytes, perMessageDeflate: false });

  server.on("upgrade", (req, socket, head) => {
    let url;
    try {
      url = new URL(req.url || "/", "http://127.0.0.1");
    } catch {
      rejectUpgrade(socket, "400 Bad Request", "Bad request URL.");
      return;
    }
    if (url.pathname !== "/bridge") {
      rejectUpgrade(socket, "404 Not Found", "Unknown bridge endpoint.");
      return;
    }
    const origin = req.headers.origin;
    if (typeof origin !== "string" || !allowedOrigins.has(origin)) {
      rejectUpgrade(socket, "403 Forbidden", "Origin is not allowed.");
      return;
    }
    if (!sameSecret(url.searchParams.get("token"), token)) {
      rejectUpgrade(socket, "401 Unauthorized", "Invalid bridge token.");
      return;
    }
    wss.handleUpgrade(req, socket, head, (ws) => wss.emit("connection", ws, req));
  });

  wss.on("connection", (ws) => {
    const tcp = net.createConnection({ host: targetHost, port: targetPort });
    let inbound = Buffer.alloc(0);
    let ended = false;

    const closePair = (code = 1000, reason = "Connection closed") => {
      if (ended) return;
      ended = true;
      if (tcp && !tcp.destroyed) tcp.destroy();
      if (ws.readyState === WebSocket.OPEN || ws.readyState === WebSocket.CONNECTING) {
        try { ws.close(code, reason.slice(0, 120)); } catch { ws.terminate(); }
      }
    };

    ws.on("message", (data, isBinary) => {
      if (!isBinary) {
        closePair(1003, "Binary DrawAttack packets only");
        return;
      }
      const payload = Buffer.from(data);
      if (payload.length < 1 || payload.length > maxFrameBytes) {
        closePair(1009, "Packet size is outside the allowed range");
        return;
      }
      if (tcp.destroyed || !tcp.writable) {
        closePair(1011, "Native TCP server is unavailable");
        return;
      }
      // SFML/cpp3ds TCP packet transport prefixes each Packet with a
      // four-byte, network-order payload length. Browser WS messages carry
      // the packet payload only, so translate the outer frame here.
      const frame = Buffer.allocUnsafe(4 + payload.length);
      frame.writeUInt32BE(payload.length, 0);
      payload.copy(frame, 4);
      tcp.write(frame);
      if (tcp.writableLength > 2 * 1024 * 1024) closePair(1013, "Native TCP write queue is full");
    });

    tcp.on("data", (chunk) => {
      if (ended) return;
      inbound = inbound.length ? Buffer.concat([inbound, chunk]) : chunk;
      while (inbound.length >= 4) {
        const length = inbound.readUInt32BE(0);
        if (length < 1 || length > maxFrameBytes) {
          closePair(1009, "Native server sent an invalid packet length");
          return;
        }
        if (inbound.length < 4 + length) break;
        const payload = inbound.subarray(4, 4 + length);
        inbound = inbound.subarray(4 + length);
        if (ws.readyState !== WebSocket.OPEN) {
          closePair(1001, "Browser connection closed");
          return;
        }
        ws.send(payload, { binary: true }, (err) => {
          if (err) closePair(1011, "WebSocket send failed");
        });
        if (ws.bufferedAmount > 2 * 1024 * 1024) {
          closePair(1013, "Browser write queue is full");
          return;
        }
      }
      if (inbound.length > maxFrameBytes + 4) closePair(1009, "Native packet buffer exceeded its limit");
    });

    tcp.on("error", (err) => {
      console.error(`[bridge] TCP connection failed: ${err.code || err.message}`);
      closePair(1011, "Could not reach the local DrawAttack TCP server");
    });
    tcp.on("close", () => closePair(1011, "Local DrawAttack TCP server disconnected"));
    ws.on("close", () => closePair(1000, "Browser disconnected"));
    ws.on("error", () => closePair(1011, "WebSocket error"));
  });

  return {
    server,
    webSocketServer: wss,
    listen(host = "127.0.0.1", port = 8765) {
      return new Promise((resolve, reject) => {
        const onError = (err) => { server.off("listening", onListening); reject(err); };
        const onListening = () => { server.off("error", onError); resolve(server.address()); };
        server.once("error", onError);
        server.once("listening", onListening);
        server.listen(port, host);
      });
    },
    close() {
      return new Promise((resolve) => {
        for (const client of wss.clients) client.terminate();
        wss.close(() => server.close(() => resolve()));
      });
    }
  };
}

async function main() {
  const token = process.env.DA_BRIDGE_TOKEN || randomBytes(32).toString("base64url");
  const allowedOrigins = (process.env.DA_ALLOWED_ORIGINS || DEFAULT_ORIGIN).split(",").map((x) => x.trim()).filter(Boolean);
  const targetHost = process.env.DA_TCP_HOST || "127.0.0.1";
  const targetPort = Number(process.env.DA_TCP_PORT || 5001);
  const bindHost = process.env.DA_BRIDGE_HOST || "127.0.0.1";
  const bindPort = Number(process.env.DA_BRIDGE_PORT || 8765);
  const bridge = createBridgeServer({ token, allowedOrigins, targetHost, targetPort });
  const address = await bridge.listen(bindHost, bindPort);
  console.log("DrawAttack self-hosted WebSocket bridge is ready.");
  console.log(`HTTP health check: http://${bindHost}:${address.port}/health`);
  console.log(`TCP target: ${targetHost}:${targetPort}`);
  console.log(`Allowed browser origin: ${allowedOrigins.join(", ")}`);
  console.log("Start a Cloudflare Quick Tunnel in another terminal, then enter:");
  console.log(`wss://YOUR-QUICK-TUNNEL.trycloudflare.com/bridge?token=${token}`);
  console.log("Keep this terminal and the tunnel terminal running. Treat the token as a password.");
  const stop = async () => { await bridge.close(); process.exit(0); };
  process.once("SIGINT", stop);
  process.once("SIGTERM", stop);
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  main().catch((err) => { console.error(err.message); process.exitCode = 1; });
}
