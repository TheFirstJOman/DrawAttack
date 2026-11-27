const PBJ_HOST = "online.drawattack.programsbyjosh.ca";
const RAW_TCP_ADDRESS = /^(?:tcp:\/\/)?(?:\[[0-9a-f:]+\]|[a-z0-9.-]+):\d{1,5}(?:\/.*)?$/i;

export function resolveSocketEndpoint(rawValue) {
  const value = String(rawValue ?? "").trim();
  if (!value) throw new Error("Enter a WebSocket address.");
  if (RAW_TCP_ADDRESS.test(value)) {
    throw new Error(
      "This is a raw TCP address. Browsers cannot connect to TCP directly. Start the DrawAttack WebSocket bridge beside your self-hosted server, then paste its wss://…/bridge?token=… address here. See drawattack.programsbyjosh.ca/self-hosted."
    );
  }

  let url;
  try {
    url = new URL(value);
  } catch {
    throw new Error("Enter a complete WebSocket URL beginning with wss://. For a self-hosted TCP server, use the WebSocket bridge URL, not host:port.");
  }

  if (url.protocol !== "wss:" && url.protocol !== "ws:") {
    throw new Error("Socket must use wss:// or ws://. HTTPS URLs are not WebSocket endpoints.");
  }
  if (url.username || url.password) {
    throw new Error("Do not put credentials in the WebSocket URL.");
  }
  if (url.protocol === "ws:" && !["localhost", "127.0.0.1", "[::1]"].includes(url.hostname)) {
    throw new Error("Use wss:// for remote servers. ws:// is allowed only for local development.");
  }

  if (url.pathname === "/bridge") {
    if (!url.searchParams.get("token")) {
      throw new Error("The self-hosted bridge URL is missing its access token. Copy the complete URL printed by the bridge setup instructions.");
    }
    return {
      url,
      kind: "bridge",
      room: { id: "self-hosted", name: "Self-hosted DrawAttack server", visibility: "self-hosted", wsPath: "/bridge" }
    };
  }

  if (url.hostname === PBJ_HOST && url.pathname === "/game") {
    return {
      url,
      kind: "pbj-global",
      room: { id: "global", name: "PBJ DrawAttack Global", visibility: "public", wsPath: "/game" }
    };
  }
  if (url.hostname === PBJ_HOST && /^\/rooms\/[a-f0-9-]{36}\/game$/i.test(url.pathname)) {
    return { url, kind: "pbj-room", room: null };
  }
  return {
    url,
    kind: "custom",
    room: { id: "custom", name: "Custom WebSocket server", visibility: "custom", wsPath: url.pathname }
  };
}

export function joinButtonLabel(rawValue) {
  try {
    const endpoint = resolveSocketEndpoint(rawValue);
    if (endpoint.kind === "pbj-global") return "JOIN GLOBAL ROOM";
    if (endpoint.kind === "bridge") return "JOIN SELF-HOSTED SERVER";
    if (endpoint.kind === "pbj-room") return "JOIN PBJ ROOM";
    return "JOIN CUSTOM SERVER";
  } catch {
    if (RAW_TCP_ADDRESS.test(String(rawValue ?? "").trim())) return "WEBSOCKET BRIDGE REQUIRED";
    return "JOIN SERVER";
  }
}
