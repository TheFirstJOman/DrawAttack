import { WORDS } from "./words";

declare const WebSocketPair: new () => { 0: WebSocket; 1: WebSocket };

const EVENT = {
  VERSION: 0,
  SERVER_SHUTDOWN: 1,
  PLAYER_DATA: 2,
  PLAYER_CONNECTED: 3,
  PLAYER_DISCONNECTED: 4,
  PLAYER_NAME_COLLISION: 5,
  TEXT: 6,
  DRAW_DATA: 7,
  DRAW_MOVE: 8,
  DRAW_ENDLINE: 9,
  DRAW_UNDO: 10,
  DRAW_CLEAR: 11,
  WAIT_FOR_PLAYERS: 12,
  ROUND_START: 13,
  ROUND_WORD: 14,
  ROUND_WIN: 15,
  ROUND_FAIL: 16,
  ROUND_PASS: 17,
  ROUND_TIMEOUT: 18,
  EMPTY: 19,
  PING: 20,
  SERVER_INFO: 21,
  DRAW_COLOR: 22,
  RESERVED_23: 23,
  RESERVED_24: 24,
  SET_READY: 25,
  HOST_START: 26,
  READY_STATE: 27,
  ROUND_COUNTDOWN: 28,
  SPECTATE: 29,
  HOST_STATUS: 30,
} as const;

const CLIENT_VERSION = "1.4";
const SERVER_NAME = "PBJ DrawAttack Global";
const LANGUAGE = "en";
const MIN_PLAYERS = 2;
const MAX_PLAYERS = 16;
const ROUND_DURATION_SECONDS = 90;
const ROUND_COUNTDOWN_SECONDS = 5;
const PING_INTERVAL_SECONDS = 15;
const MAX_MISSED_HEARTBEATS = 2;
const HANDSHAKE_TIMEOUT_SECONDS = 30;
const MAX_PACKET_BYTES = 64 * 1024;
const MAX_DRAW_EVENTS = 2000;

interface StoredPlayer {
  socketId: string;
  name: string;
  score: number;
  joinedAt: number;
  ready: boolean;
}

type DrawRecord =
  | { type: typeof EVENT.DRAW_MOVE | typeof EVENT.DRAW_ENDLINE; x: number; y: number }
  | { type: typeof EVENT.DRAW_COLOR; r: number; g: number; b: number }
  | { type: typeof EVENT.DRAW_UNDO | typeof EVENT.DRAW_CLEAR };

interface StoredRoom {
  players: StoredPlayer[];
  mode: "wait" | "play";
  hostSocketId: string | null;
  activePlayerIds: string[];
  currentDrawerId: string | null;
  lastDrawerId: string | null;
  currentWord: string;
  drawEvents: DrawRecord[];
  roundDeadline: number;
  nextRoundAt: number;
  nextPingAt: number;
  wordIndex: number;
  wordDeck?: string[];
  lastWord?: string;
}

interface SocketAttachment {
  socketId: string;
  connectedAt: number;
  versionOk: boolean;
  pingResponse?: boolean;
  missedPings?: number;
  name?: string;
}

interface HibernatingWebSocket extends WebSocket {
  serializeAttachment(value: unknown): void;
  deserializeAttachment(): unknown;
}

interface DurableStorageLike {
  get<T>(key: string): Promise<T | undefined>;
  put<T>(key: string, value: T): Promise<void>;
  setAlarm(timestamp: number | Date): Promise<void>;
  deleteAlarm(): Promise<void>;
}

interface DurableObjectStateLike {
  storage: DurableStorageLike;
  acceptWebSocket(socket: WebSocket): void;
  getWebSockets(tag?: string): HibernatingWebSocket[];
}

interface RoomRegistryStatement {
  bind(...values: unknown[]): RoomRegistryStatement;
  run(): Promise<unknown>;
}
interface RoomRegistryDatabase {
  prepare(query: string): RoomRegistryStatement;
}
interface RoomEnv {
  DB?: RoomRegistryDatabase;
}
interface RoomMetadata {
  id: string;
  name: string;
  visibility: "global" | "public" | "private";
}

interface ParsedEvent {
  type: number;
  message?: string;
  name?: string;
  text?: string;
  x?: number;
  y?: number;
  color?: { r: number; g: number; b: number };
  ready?: boolean;
}

class PacketReader {
  private offset = 0;
  constructor(private readonly data: Uint8Array) {}

  get remaining(): number { return this.data.length - this.offset; }

  private need(size: number): void {
    if (size < 0 || this.remaining < size) throw new Error("Truncated DrawAttack packet");
  }

  u8(): number {
    this.need(1);
    return this.data[this.offset++];
  }

  u32(): number {
    this.need(4);
    const value = new DataView(this.data.buffer, this.data.byteOffset + this.offset, 4).getUint32(0, false);
    this.offset += 4;
    return value;
  }

  i32(): number {
    this.need(4);
    const value = new DataView(this.data.buffer, this.data.byteOffset + this.offset, 4).getInt32(0, false);
    this.offset += 4;
    return value;
  }

  f32(): number {
    this.need(4);
    const value = new DataView(this.data.buffer, this.data.byteOffset + this.offset, 4).getFloat32(0, true);
    this.offset += 4;
    if (!Number.isFinite(value)) throw new Error("Invalid DrawAttack float");
    return value;
  }

  string(maxBytes = 4096): string {
    const size = this.u32();
    if (size > maxBytes) throw new Error("DrawAttack string exceeds limit");
    this.need(size);
    const value = new TextDecoder("utf-8", { fatal: true }).decode(this.data.subarray(this.offset, this.offset + size));
    this.offset += size;
    return value;
  }

  cppString(maxCodePoints = 512): string {
    const count = this.u32();
    if (count > maxCodePoints) throw new Error("DrawAttack text exceeds limit");
    let value = "";
    for (let i = 0; i < count; i++) {
      const point = this.u32();
      if (point > 0x10ffff || (point >= 0xd800 && point <= 0xdfff))
        throw new Error("Invalid DrawAttack Unicode code point");
      value += String.fromCodePoint(point);
    }
    return value;
  }

  bytes(size: number): Uint8Array {
    if (size > MAX_PACKET_BYTES) throw new Error("DrawAttack payload exceeds limit");
    this.need(size);
    const value = this.data.slice(this.offset, this.offset + size);
    this.offset += size;
    return value;
  }
}

class PacketWriter {
  private values: number[] = [];
  u8(value: number): this { this.values.push(value & 0xff); return this; }
  u32(value: number): this {
    const safe = value >>> 0;
    this.values.push((safe >>> 24) & 0xff, (safe >>> 16) & 0xff, (safe >>> 8) & 0xff, safe & 0xff);
    return this;
  }
  i32(value: number): this { return this.u32(value >>> 0); }
  f32(value: number): this {
    const bytes = new Uint8Array(4);
    new DataView(bytes.buffer).setFloat32(0, value, true);
    return this.raw(bytes);
  }
  string(value: string): this {
    const bytes = new TextEncoder().encode(value);
    this.u32(bytes.length);
    return this.raw(bytes);
  }
  cppString(value: string): this {
    const points = Array.from(value, (character) => character.codePointAt(0) || 0);
    this.u32(points.length);
    for (const point of points) this.u32(point);
    return this;
  }
  raw(bytes: Uint8Array): this { for (const byte of bytes) this.values.push(byte); return this; }
  toArrayBuffer(): ArrayBuffer { return new Uint8Array(this.values).buffer; }
  get length(): number { return this.values.length; }
}

function parseEvents(payload: ArrayBuffer): ParsedEvent[] {
  if (payload.byteLength < 1 || payload.byteLength > MAX_PACKET_BYTES)
    throw new Error("Invalid DrawAttack packet size");
  const reader = new PacketReader(new Uint8Array(payload));
  const events: ParsedEvent[] = [];
  while (reader.remaining > 0) {
    const type = reader.u8();
    const event: ParsedEvent = { type };
    switch (type) {
      case EVENT.VERSION:
      case EVENT.SERVER_SHUTDOWN:
        event.message = reader.string(128);
        break;
      case EVENT.PLAYER_CONNECTED:
      case EVENT.PLAYER_DISCONNECTED:
      case EVENT.PLAYER_NAME_COLLISION:
        event.name = reader.string(64);
        break;
      case EVENT.TEXT:
        event.name = reader.string(64);
        event.text = reader.cppString(512);
        break;
      case EVENT.DRAW_MOVE:
      case EVENT.DRAW_ENDLINE:
        event.x = reader.i32();
        event.y = reader.i32();
        break;
      case EVENT.DRAW_COLOR:
        event.color = { r: reader.u8(), g: reader.u8(), b: reader.u8() };
        break;
      case EVENT.RESERVED_23:
      case EVENT.RESERVED_24: {
        // Consume retired media packets for framing compatibility, but never relay them.
        reader.string(64);
        const length = reader.u32();
        reader.bytes(length);
        break;
      }
      case EVENT.PING:
      case EVENT.DRAW_UNDO:
      case EVENT.DRAW_CLEAR:
      case EVENT.ROUND_PASS:
      case EVENT.SERVER_INFO:
        if (type === EVENT.SERVER_INFO) {
          // ServerInfo is a request when sent by a client. It has no payload.
          // The response form is emitted only by the room.
        }
        break;
      case EVENT.SET_READY:
        event.ready = reader.u8() !== 0;
        break;
      case EVENT.HOST_START:
        break;
      default:
        throw new Error(`Unsupported DrawAttack client event ${type}`);
    }
    events.push(event);
  }
  return events;
}

function event(type: number, write?: (packet: PacketWriter) => void): ArrayBuffer {
  const packet = new PacketWriter().u8(type);
  if (write) write(packet);
  return packet.toArrayBuffer();
}

function concatPackets(...packets: ArrayBuffer[]): ArrayBuffer {
  const length = packets.reduce((sum, packet) => sum + packet.byteLength, 0);
  const result = new Uint8Array(length);
  let offset = 0;
  for (const packet of packets) {
    result.set(new Uint8Array(packet), offset);
    offset += packet.byteLength;
  }
  return result.buffer;
}

function playerDataPacket(players: StoredPlayer[]): ArrayBuffer {
  const packet = new PacketWriter().u8(EVENT.PLAYER_DATA).u8(Math.min(players.length, 255));
  for (const player of players.slice(0, 255)) packet.string(player.name).u32(player.score);
  return packet.toArrayBuffer();
}

function drawDataPacket(records: DrawRecord[]): ArrayBuffer {
  const packet = new PacketWriter().u8(EVENT.DRAW_DATA);
  for (const record of records) {
    packet.u8(record.type);
    if (record.type === EVENT.DRAW_MOVE || record.type === EVENT.DRAW_ENDLINE)
      packet.i32(record.x).i32(record.y);
    else if (record.type === EVENT.DRAW_COLOR)
      packet.u8(record.r).u8(record.g).u8(record.b);
  }
  return packet.toArrayBuffer();
}

function parseAddressName(name: string): string {
  return name.trim().replace(/[\x00-\x1f\x7f]/g, "").slice(0, 64);
}

function defaultRoom(): StoredRoom {
  return {
    players: [], mode: "wait", hostSocketId: null, activePlayerIds: [], currentDrawerId: null, lastDrawerId: null,
    currentWord: "", drawEvents: [], roundDeadline: 0,
    nextRoundAt: 0, nextPingAt: 0, wordIndex: 0, wordDeck: [], lastWord: "",
  };
}

export class DrawAttackRoom {
  private eventQueue: Promise<void> = Promise.resolve();

  constructor(private readonly state: DurableObjectStateLike, private readonly env: RoomEnv) {}

  private async loadMetadata(request?: Request): Promise<RoomMetadata> {
    const headers = request?.headers;
    const id = headers?.get("X-DrawAttack-Room-Id");
    const name = headers?.get("X-DrawAttack-Room-Name");
    const visibility = headers?.get("X-DrawAttack-Room-Visibility");
    if (id && name && (visibility === "public" || visibility === "private" || visibility === "global")) {
      const metadata: RoomMetadata = { id, name, visibility };
      await this.state.storage.put("metadata", metadata);
      return metadata;
    }
    return (await this.state.storage.get<RoomMetadata>("metadata")) || {
      id: "global", name: SERVER_NAME, visibility: "global",
    };
  }

  private async syncRegistry(playerCount: number): Promise<void> {
    const metadata = await this.loadMetadata();
    if (metadata.id === "global" || metadata.visibility === "global" || !this.env.DB) return;
    await this.env.DB.prepare(`
      UPDATE game_rooms SET player_count = ?, last_active_at = unixepoch() WHERE id = ?
    `).bind(playerCount, metadata.id).run();
  }

  private serialize<T>(operation: () => Promise<T>): Promise<T> {
    const result = this.eventQueue.then(operation, operation);
    this.eventQueue = result.then(() => undefined, () => undefined);
    return result;
  }

  private async loadRoom(): Promise<StoredRoom> {
    const room = (await this.state.storage.get<StoredRoom>("room")) || defaultRoom();
    room.players = (room.players || []).map((player) => ({ ...player, ready: player.ready === true }));
    room.activePlayerIds = Array.isArray(room.activePlayerIds) ? room.activePlayerIds : [];
    if (typeof room.hostSocketId !== "string") room.hostSocketId = null;
    // Drop the legacy inactivity deadline so old stored rooms cannot time out.
    delete (room as StoredRoom & { inactiveDeadline?: number }).inactiveDeadline;
    return room;
  }

  private async saveRoom(room: StoredRoom): Promise<void> {
    await this.state.storage.put("room", room);
    await this.scheduleAlarm(room);
  }

  private async scheduleAlarm(room: StoredRoom): Promise<void> {
    const deadlines: number[] = [];
    if (room.mode === "play") {
      if (room.roundDeadline > 0) deadlines.push(room.roundDeadline);
    } else if (room.nextRoundAt > 0) {
      // The countdown has its own deadline. Do not hide it behind heartbeat
      // eligibility checks; handleAlarm() decides whether it should start or cancel.
      deadlines.push(room.nextRoundAt);
    }
    if (room.players.length > 0 && room.nextPingAt > 0) deadlines.push(room.nextPingAt);
    for (const socket of this.sockets()) {
      if (socket.readyState !== WebSocket.OPEN) continue;
      try {
        const attachment = socket.deserializeAttachment() as Partial<SocketAttachment> | null;
        if (attachment && !attachment.name && typeof attachment.connectedAt === "number")
          deadlines.push(attachment.connectedAt + HANDSHAKE_TIMEOUT_SECONDS * 1000);
      } catch { /* Ignore sockets without a valid attachment. */ }
    }
    if (deadlines.length) await this.state.storage.setAlarm(Math.min(...deadlines));
    else await this.state.storage.deleteAlarm();
  }

  private sockets(): HibernatingWebSocket[] { return this.state.getWebSockets(); }

  private send(socket: HibernatingWebSocket, payload: ArrayBuffer): void {
    if (socket.readyState !== WebSocket.OPEN) return;
    try { socket.send(payload); }
    catch { /* A peer may close between the readyState check and send. */ }
  }

  private broadcast(payload: ArrayBuffer): void {
    for (const socket of this.sockets()) this.send(socket, payload);
  }

  private socketAttachment(socket: HibernatingWebSocket): SocketAttachment {
    const value = socket.deserializeAttachment() as Partial<SocketAttachment> | null;
    if (!value || typeof value.socketId !== "string") throw new Error("Missing DrawAttack socket identity");
    return { socketId: value.socketId, connectedAt: typeof value.connectedAt === "number" ? value.connectedAt : Date.now(), versionOk: value.versionOk === true, pingResponse: value.pingResponse !== false, missedPings: typeof value.missedPings === "number" ? value.missedPings : 0, name: value.name };
  }

  fetch(request: Request): Promise<Response> {
    return this.serialize(() => this.fetchInternal(request));
  }

  private async fetchInternal(request: Request): Promise<Response> {
    const url = new URL(request.url);
    const metadata = await this.loadMetadata(request);
    if (url.pathname === "/info" && request.method === "GET") {
      const room = await this.loadRoom();
      return Response.json({
        id: metadata.id,
        name: metadata.name,
        visibility: metadata.visibility,
        language: LANGUAGE,
        playerCount: room.players.length,
        playerMax: MAX_PLAYERS,
        readyCount: room.players.filter((player) => player.ready).length,
        phase: room.mode,
        transport: "wss",
      }, { headers: { "Cache-Control": "no-store" } });
    }

    if (request.headers.get("Upgrade")?.toLowerCase() !== "websocket")
      return new Response("WebSocket upgrade required", { status: 426 });

    const active = this.sockets().filter((socket) => socket.readyState === WebSocket.OPEN).length;
    if (active >= MAX_PLAYERS) return new Response("Game server is full", { status: 503 });

    const room = await this.loadRoom();

    const pair = new WebSocketPair();
    const client = pair[0];
    const server = pair[1] as HibernatingWebSocket;
    const socketId = crypto.randomUUID();
    this.state.acceptWebSocket(server);
    server.serializeAttachment({ socketId, connectedAt: Date.now(), versionOk: false, pingResponse: true, missedPings: 0 } satisfies SocketAttachment);

    this.send(server, playerDataPacket(room.players));
    this.send(server, drawDataPacket(room.drawEvents));
    await this.scheduleAlarm(room);

    return new Response(null, { status: 101, webSocket: client } as ResponseInit & { webSocket: WebSocket });
  }

  webSocketMessage(socket: HibernatingWebSocket, message: string | ArrayBuffer): Promise<void> {
    return this.serialize(() => this.handleWebSocketMessage(socket, message));
  }

  private async handleWebSocketMessage(socket: HibernatingWebSocket, message: string | ArrayBuffer): Promise<void> {
    if (typeof message === "string") {
      socket.close(1003, "Binary DrawAttack packets required");
      return;
    }

    let events: ParsedEvent[];
    try {
      events = parseEvents(message);
    } catch (error) {
      console.warn("Rejected malformed DrawAttack packet", error);
      socket.close(1002, "Malformed DrawAttack packet");
      return;
    }

    let attachment: SocketAttachment;
    try { attachment = this.socketAttachment(socket); }
    catch { socket.close(1008, "Invalid session"); return; }

    const room = await this.loadRoom();
    const outbound: ArrayBuffer[] = [];
    const privateOutbound: ArrayBuffer[] = [];
    let membershipChanged = false;

    for (const incoming of events) {
      if (incoming.type === EVENT.VERSION) {
        if (incoming.message !== CLIENT_VERSION) {
          this.send(socket, event(EVENT.SERVER_SHUTDOWN, (packet) =>
            packet.string(`Incompatible client version ${incoming.message || "unknown"} (needs ${CLIENT_VERSION})`)));
          socket.close(1008, "Incompatible client version");
          return;
        }
        attachment.versionOk = true;
        socket.serializeAttachment(attachment);
        continue;
      }

      if (!attachment.versionOk) {
        socket.close(1008, "Send the client version first");
        return;
      }

      if (incoming.type === EVENT.SERVER_INFO) {
        const metadata = await this.loadMetadata();
        this.send(socket, event(EVENT.SERVER_INFO, (packet) =>
          packet.string(metadata.name).string(LANGUAGE).u32(room.players.length).u32(MAX_PLAYERS)));
        continue;
      }

      if (incoming.type === EVENT.PLAYER_CONNECTED) {
        const name = parseAddressName(incoming.name || "");
        if (!name) continue;
        const existingSession = room.players.find((candidate) => candidate.socketId === attachment.socketId);
        if (existingSession) continue;
        const collision = room.players.some((candidate) => candidate.name.toLowerCase() === name.toLowerCase());
        if (collision) {
          this.send(socket, event(EVENT.PLAYER_NAME_COLLISION, (packet) => packet.string(name)));
          continue;
        }
        if (room.players.length >= MAX_PLAYERS) {
          this.send(socket, event(EVENT.SERVER_SHUTDOWN, (packet) => packet.string("This server is full.")));
          socket.close(1008, "Server full");
          return;
        }
        const newPlayer: StoredPlayer = {
          socketId: attachment.socketId, name, score: 0, joinedAt: Date.now(), ready: false,
        };
        room.players.push(newPlayer);
        const metadata = await this.loadMetadata();
        if (metadata.visibility !== "global" && !room.hostSocketId)
          room.hostSocketId = attachment.socketId;
        if (room.nextPingAt === 0)
          room.nextPingAt = Date.now() + PING_INTERVAL_SECONDS * 1000;
        attachment.name = name;
        attachment.pingResponse = true;
        attachment.missedPings = 0;
        socket.serializeAttachment(attachment);
        membershipChanged = true;
        outbound.push(event(EVENT.PLAYER_CONNECTED, (packet) => packet.string(name)));
        const readyCount = room.players.filter((candidate) => candidate.ready).length;
        outbound.push(event(EVENT.READY_STATE, (packet) => packet.string(name).u8(0).u8(readyCount)));
        for (const candidate of room.players) {
          if (candidate.socketId !== attachment.socketId)
            privateOutbound.push(event(EVENT.READY_STATE, (packet) => packet
              .string(candidate.name).u8(candidate.ready ? 1 : 0).u8(readyCount)));
        }
        privateOutbound.push(event(EVENT.HOST_STATUS, (packet) => packet
          .u8(room.hostSocketId === attachment.socketId ? 1 : 0)
          .u8(metadata.visibility === "global" ? 1 : 0)));
        // Refresh the canvas at membership time, closing the gap between the
        // initial WebSocket upgrade snapshot and the player's join handshake.
        privateOutbound.push(drawDataPacket(room.drawEvents));
        if (room.mode === "play" && room.currentDrawerId) {
          const drawer = room.players.find((candidate) => candidate.socketId === room.currentDrawerId);
          if (drawer) {
            const remaining = Math.max(0, (room.roundDeadline - Date.now()) / 1000);
            privateOutbound.push(event(EVENT.SPECTATE, (packet) => packet.string(drawer.name).f32(remaining)));
          }
        } else if (readyCount < MIN_PLAYERS) {
          privateOutbound.push(event(EVENT.WAIT_FOR_PLAYERS, (packet) => packet.f32(MIN_PLAYERS)));
        } else if (metadata.visibility === "global" && room.mode === "wait") {
          if (room.nextRoundAt > 0) {
            const remaining = Math.max(0, (room.nextRoundAt - Date.now()) / 1000);
            privateOutbound.push(event(EVENT.ROUND_COUNTDOWN, (packet) => packet.f32(remaining)));
          } else {
            privateOutbound.push(...this.updateGlobalCountdown(room, Date.now(), true));
          }
        }
        continue;
      }

      if (incoming.type === EVENT.PING) {
        if (attachment.name) {
          attachment.pingResponse = true;
          attachment.missedPings = 0;
          socket.serializeAttachment(attachment);
        }
        continue;
      }
      const player = room.players.find((candidate) => candidate.socketId === attachment.socketId);
      if (!player) continue;

      if (incoming.type === EVENT.SET_READY) {
        player.ready = incoming.ready === true;
        const metadata = await this.loadMetadata();
        const readyCount = room.players.filter((candidate) => candidate.ready).length;
        outbound.push(event(EVENT.READY_STATE, (packet) => packet
          .string(player.name).u8(player.ready ? 1 : 0).u8(readyCount)));
        if (metadata.visibility === "global" && room.mode === "wait")
          outbound.push(...this.updateGlobalCountdown(room, Date.now(), true));
        continue;
      }

      if (incoming.type === EVENT.HOST_START) {
        const metadata = await this.loadMetadata();
        if (metadata.visibility !== "global" && attachment.socketId === room.hostSocketId && room.mode === "wait") {
          if (room.players.filter((candidate) => candidate.ready).length >= MIN_PLAYERS)
            this.startRound(room, Date.now());
          else
            privateOutbound.push(event(EVENT.WAIT_FOR_PLAYERS, (packet) => packet.f32(MIN_PLAYERS)));
        }
        continue;
      }

      const isDrawer = room.mode === "play" && room.currentDrawerId === player.socketId;
      const isPlaying = room.mode === "play" && room.activePlayerIds.includes(player.socketId);

      switch (incoming.type) {
        case EVENT.TEXT: {
          if (!isPlaying || isDrawer) break;
          const text = incoming.text || "";
          outbound.push(event(EVENT.TEXT, (packet) => packet.string(player.name).cppString(text)));
          if (text.trim().toLowerCase() === room.currentWord.toLowerCase()) {
            player.score++;
            const drawer = room.players.find((candidate) => candidate.socketId === room.currentDrawerId);
            if (drawer) drawer.score++;
            outbound.push(event(EVENT.ROUND_WORD, (packet) => packet.string(room.currentWord)));
            outbound.push(event(EVENT.ROUND_WIN, (packet) => packet.string(player.name).f32(0)));
            room.lastDrawerId = drawer?.socketId || room.lastDrawerId;
            const metadata = await this.loadMetadata();
            outbound.push(...this.finishRound(room, Date.now(), metadata.visibility === "global"));
          }
          break;
        }
        case EVENT.DRAW_MOVE:
        case EVENT.DRAW_ENDLINE:
          if (!isDrawer) break;
          room.drawEvents.push({ type: incoming.type, x: incoming.x || 0, y: incoming.y || 0 });
          outbound.push(event(incoming.type, (packet) => packet.i32(incoming.x || 0).i32(incoming.y || 0)));
          break;
        case EVENT.DRAW_COLOR:
          if (!isDrawer) break;
          room.drawEvents.push({ type: EVENT.DRAW_COLOR, ...(incoming.color || { r: 0, g: 0, b: 0 }) });
          outbound.push(event(EVENT.DRAW_COLOR, (packet) => packet
            .u8(incoming.color?.r || 0).u8(incoming.color?.g || 0).u8(incoming.color?.b || 0)));
          break;
        case EVENT.DRAW_UNDO:
          if (!isDrawer) break;
          room.drawEvents.push({ type: EVENT.DRAW_UNDO });
          outbound.push(event(EVENT.DRAW_UNDO));
          break;
        case EVENT.DRAW_CLEAR:
          if (!isDrawer) break;
          room.drawEvents = [{ type: EVENT.DRAW_CLEAR }];
          outbound.push(event(EVENT.DRAW_CLEAR));
          break;
        case EVENT.ROUND_PASS:
          if (!isDrawer) break;
          outbound.push(event(EVENT.ROUND_WORD, (packet) => packet.string(room.currentWord)));
          outbound.push(event(EVENT.ROUND_PASS));
          room.lastDrawerId = room.currentDrawerId;
          {
            const metadata = await this.loadMetadata();
            outbound.push(...this.finishRound(room, Date.now(), metadata.visibility === "global"));
          }
          break;
        case EVENT.RESERVED_23:
        case EVENT.RESERVED_24:
          // Reserved extension packets are consumed for framing compatibility only.
          break;
        default:
          break;
      }
    }

    if (room.drawEvents.length > MAX_DRAW_EVENTS)
      room.drawEvents = room.drawEvents.slice(-MAX_DRAW_EVENTS);

    if (outbound.length) this.broadcast(concatPackets(...outbound));
    for (const packet of privateOutbound) this.send(socket, packet);
    await this.saveRoom(room);
    if (membershipChanged) await this.syncRegistry(room.players.length);
  }

  webSocketClose(socket: HibernatingWebSocket): Promise<void> {
    return this.serialize(async () => {
      try {
        const attachment = this.socketAttachment(socket);
        await this.removePlayer(attachment.socketId);
      } catch { /* Connection did not complete its handshake. */ }
      try { socket.close(); } catch { /* Already closed by peer/runtime. */ }
    });
  }

  webSocketError(socket: HibernatingWebSocket): Promise<void> {
    return this.serialize(async () => {
      try {
        const attachment = this.socketAttachment(socket);
        await this.removePlayer(attachment.socketId);
      } catch { /* No attachment to clean up. */ }
    });
  }

  private async removePlayer(socketId: string): Promise<void> {
    const room = await this.loadRoom();
    const index = room.players.findIndex((candidate) => candidate.socketId === socketId);
    if (index < 0) return;
    const [removed] = room.players.splice(index, 1);
    const packets: ArrayBuffer[] = [event(EVENT.PLAYER_DISCONNECTED, (packet) => packet.string(removed.name))];
    room.activePlayerIds = room.activePlayerIds.filter((id) => id !== socketId);
    if (room.currentDrawerId === socketId || (room.mode === "play" && room.activePlayerIds.length < MIN_PLAYERS)) {
      packets.push(event(EVENT.ROUND_WORD, (packet) => packet.string(room.currentWord)), event(EVENT.ROUND_FAIL));
      room.lastDrawerId = socketId;
      const metadata = await this.loadMetadata();
      packets.push(...this.finishRound(room, Date.now(), metadata.visibility === "global"));
    }
    let hostChanged = false;
    if (room.hostSocketId === socketId) {
      room.hostSocketId = room.players[0]?.socketId || null;
      hostChanged = true;
    }
    if (room.players.length === 0) room.nextPingAt = 0;
    else if (room.nextPingAt === 0) room.nextPingAt = Date.now() + PING_INTERVAL_SECONDS * 1000;
    const metadata = await this.loadMetadata();
    if (room.mode === "wait" && metadata.visibility === "global") {
      packets.push(...this.updateGlobalCountdown(room, Date.now(), true));
    }
    this.broadcast(concatPackets(...packets));
    if (hostChanged) this.broadcastHostStatus(room, metadata.visibility === "global");
    await this.saveRoom(room);
    await this.syncRegistry(room.players.length);
  }

  alarm(): Promise<void> {
    return this.serialize(() => this.handleAlarm());
  }

  private async handleAlarm(): Promise<void> {
    const room = await this.loadRoom();
    const now = Date.now();
    for (const socket of this.sockets()) {
      if (socket.readyState !== WebSocket.OPEN) continue;
      try {
        const attachment = this.socketAttachment(socket);
        if (!attachment.name && now - attachment.connectedAt >= HANDSHAKE_TIMEOUT_SECONDS * 1000) {
          this.send(socket, event(EVENT.SERVER_SHUTDOWN, (packet) => packet.string("Connection timed out. Please reconnect.")));
          socket.close(1008, "Handshake timeout");
        }
      } catch {
        socket.close(1008, "Invalid session");
      }
    }
    if (room.players.length > 0 && room.nextPingAt > 0 && now >= room.nextPingAt) {
      for (const socket of this.sockets()) {
        if (socket.readyState !== WebSocket.OPEN) continue;
        try {
          const attachment = this.socketAttachment(socket);
          if (!attachment.name) continue;
          if (!attachment.pingResponse) {
            attachment.missedPings = (attachment.missedPings || 0) + 1;
            if (attachment.missedPings >= MAX_MISSED_HEARTBEATS) {
              this.send(socket, event(EVENT.SERVER_SHUTDOWN, (packet) => packet.string("Connection timed out after repeated missed heartbeats. Please reconnect.")));
              socket.close(1001, "Ping timeout after two missed heartbeats");
              continue;
            }
          } else {
            attachment.missedPings = 0;
          }
          attachment.pingResponse = false;
          socket.serializeAttachment(attachment);
          this.send(socket, event(EVENT.PING));
        } catch {
          socket.close(1008, "Invalid session");
        }
      }
      room.nextPingAt = room.players.length > 0 ? now + PING_INTERVAL_SECONDS * 1000 : 0;
    }
    const metadata = await this.loadMetadata();
    if (room.mode === "play") {
      if (room.activePlayerIds.length < MIN_PLAYERS || !room.activePlayerIds.includes(room.currentDrawerId || "")) {
        this.broadcast(concatPackets(
          event(EVENT.ROUND_WORD, (packet) => packet.string(room.currentWord)),
          event(EVENT.ROUND_FAIL),
          ...this.finishRound(room, now, metadata.visibility === "global"),
        ));
      } else if (room.roundDeadline > 0 && now >= room.roundDeadline) {
        this.broadcast(concatPackets(
          event(EVENT.ROUND_WORD, (packet) => packet.string(room.currentWord)),
          event(EVENT.ROUND_FAIL),
          ...this.finishRound(room, now, metadata.visibility === "global"),
        ));
      }
    } else if (room.nextRoundAt > 0) {
      const readyCount = room.players.filter((player) => player.ready).length;
      if (metadata.visibility === "global" && readyCount >= MIN_PLAYERS) {
        // A Durable Object may wake for an earlier heartbeat or handshake alarm.
        // Keep the round countdown alive until its own deadline instead of
        // interpreting every early alarm as a cancellation.
        if (now >= room.nextRoundAt)
          this.startRound(room, now);
      } else {
        room.nextRoundAt = 0;
        this.broadcast(event(EVENT.ROUND_COUNTDOWN, (packet) => packet.f32(0)));
      }
    }
    await this.saveRoom(room);
    // Keep registry activity timestamps fresh while a room remains occupied.
    if (room.players.length > 0) await this.syncRegistry(room.players.length);
  }

  private finishRound(room: StoredRoom, now: number, isGlobal: boolean): ArrayBuffer[] {
    room.mode = "wait";
    room.lastDrawerId = room.currentDrawerId;
    room.currentDrawerId = null;
    room.currentWord = "";
    room.roundDeadline = 0;
    room.activePlayerIds = [];
    room.nextRoundAt = 0;

    // Every client needs an explicit end-of-round signal. In Global rooms the
    // previous implementation returned no packet when nobody had pre-readied,
    // leaving native clients with a stale local round timer. If a new ready
    // countdown starts immediately, that positive countdown is authoritative.
    const nextCountdown = isGlobal ? this.updateGlobalCountdown(room, now, true) : [];
    return nextCountdown.length
      ? nextCountdown
      : [event(EVENT.ROUND_COUNTDOWN, (packet) => packet.f32(0))];
  }

  private startRound(room: StoredRoom, now: number): void {
    const participants = room.players.filter((player) => player.ready);
    if (participants.length < MIN_PLAYERS) {
      room.nextRoundAt = 0;
      return;
    }
    let drawerIndex = 0;
    if (room.lastDrawerId) {
      const previousIndex = participants.findIndex((player) => player.socketId === room.lastDrawerId);
      if (previousIndex >= 0) drawerIndex = (previousIndex + 1) % participants.length;
    }
    const drawer = participants[drawerIndex];
    room.activePlayerIds = participants.map((player) => player.socketId);
    for (const player of participants) player.ready = false;
    const readyCount = room.players.filter((player) => player.ready).length;
    const readyPackets = room.players.map((player) => event(EVENT.READY_STATE, (packet) => packet
      .string(player.name).u8(player.ready ? 1 : 0).u8(readyCount)));
    if (!room.wordDeck || room.wordDeck.length === 0) {
      room.wordDeck = [...WORDS];
      for (let i = room.wordDeck.length - 1; i > 0; i--) {
        const j = Math.floor(Math.random() * (i + 1));
        [room.wordDeck[i], room.wordDeck[j]] = [room.wordDeck[j], room.wordDeck[i]];
      }
      if (room.wordDeck.length > 1 && room.wordDeck[room.wordDeck.length - 1] === room.lastWord) {
        const swap = room.wordDeck[0];
        room.wordDeck[0] = room.wordDeck[room.wordDeck.length - 1];
        room.wordDeck[room.wordDeck.length - 1] = swap;
      }
    }
    const word = room.wordDeck.pop() || WORDS[0];
    room.lastWord = word;
    room.wordIndex++;
    room.mode = "play";
    room.currentDrawerId = drawer.socketId;
    room.currentWord = word;
    room.drawEvents = [];
    room.roundDeadline = now + ROUND_DURATION_SECONDS * 1000;
    room.nextRoundAt = 0;
    this.broadcast(concatPackets(...readyPackets));
    // Every participant and spectator starts the new round on a clean canvas.
    this.broadcast(drawDataPacket(room.drawEvents));
    for (const socket of this.sockets()) {
      const attachment = socket.deserializeAttachment() as Partial<SocketAttachment> | null;
      if (!attachment?.socketId || !attachment.name) continue;
      if (room.activePlayerIds.includes(attachment.socketId)) {
        this.send(socket, event(EVENT.ROUND_START, (packet) => packet.string(drawer.name).f32(ROUND_DURATION_SECONDS)));
      } else {
        this.send(socket, event(EVENT.SPECTATE, (packet) => packet.string(drawer.name).f32(ROUND_DURATION_SECONDS)));
      }
      if (attachment.socketId === drawer.socketId)
        this.send(socket, event(EVENT.ROUND_WORD, (packet) => packet.string(word)));
    }
  }

  private updateGlobalCountdown(room: StoredRoom, now: number, isGlobal: boolean): ArrayBuffer[] {
    if (!isGlobal || room.mode !== "wait") return [];
    const readyCount = room.players.filter((player) => player.ready).length;
    if (readyCount >= MIN_PLAYERS) {
      if (room.nextRoundAt === 0) {
        room.nextRoundAt = now + ROUND_COUNTDOWN_SECONDS * 1000;
        return [event(EVENT.ROUND_COUNTDOWN, (packet) => packet.f32(ROUND_COUNTDOWN_SECONDS))];
      }
      return [];
    }
    if (room.nextRoundAt > 0) {
      room.nextRoundAt = 0;
      return [event(EVENT.ROUND_COUNTDOWN, (packet) => packet.f32(0))];
    }
    return [];
  }

  private broadcastHostStatus(room: StoredRoom, isGlobal: boolean): void {
    for (const socket of this.sockets()) {
      if (socket.readyState !== WebSocket.OPEN) continue;
      try {
        const attachment = this.socketAttachment(socket);
        if (!attachment.name) continue;
        this.send(socket, event(EVENT.HOST_STATUS, (packet) => packet
          .u8(room.hostSocketId === attachment.socketId ? 1 : 0)
          .u8(isGlobal ? 1 : 0)));
      } catch { /* Ignore incomplete sessions. */ }
    }
  }
}
