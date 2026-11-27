# DrawAttack self-hosted WebSocket bridge v0.2.0

This companion lets the existing browser client at `https://online.drawattack.programsbyjosh.ca/` play on one self-hosted desktop server process.

A normal browser page cannot open an arbitrary raw TCP socket. The DrawAttack server speaks the legacy TCP packet protocol, while the browser uses WebSocket. This bridge runs on the same computer as the desktop server and translates between them:

```text
Browser at online.drawattack.programsbyjosh.ca
        │  WSS (through Cloudflare Quick Tunnel)
        ▼
Cloudflare edge / encrypted tunnel
        │  HTTP WebSocket upgrade to loopback origin
        ▼
127.0.0.1:8765  DrawAttack bridge (Node.js)
        │  TCP + SFML/cpp3ds 4-byte packet framing
        ▼
127.0.0.1:5001  DrawAttack desktop server
```

The bridge is **not** the PBJ Global room service. It does not create PBJ rooms, alter the Worker, or provide a multi-room directory. A desktop TCP server process is still one room. PBJ Global and PBJ-created rooms continue to use the existing Cloudflare WebSocket backend and room manager.

## Requirements and external tools

- Node.js 20 or newer: https://nodejs.org/en/download/
- Cloudflare `cloudflared`: https://developers.cloudflare.com/cloudflare-one/connections/connect-networks/downloads/
- `ws` Node.js WebSocket library, installed by `npm install`: https://www.npmjs.com/package/ws
- Your self-hosted DrawAttack server built and running locally. This project defaults to `127.0.0.1:5001` because macOS Control Center commonly owns port 5000 in this setup.
- The browser client remains at https://online.drawattack.programsbyjosh.ca/.

Quick Tunnels are temporary development/test tunnels, not a permanent production hostname. Official guide: https://developers.cloudflare.com/tunnel/get-started/quick-tunnels/.

## Start the desktop server first

On macOS, in the extracted server source directory:

```sh
./run-macos.sh 5001
```

On Windows, run `run-windows.bat 5001`. On Linux, run `./run-linux.sh 5001`. Confirm that the server prints `Started DrawAttack server on port 5001...`.

## Install and start the bridge

Open a second terminal and enter this directory (`cloudflare/self-hosted-bridge` in the DrawAttack project after applying the companion package):

```sh
npm install
npm test
npm start
```

The bridge binds to `127.0.0.1:8765` only. It does not bind to your LAN address or public interface. At startup it generates a fresh 256-bit URL-safe access token and prints the WSS URL template. Keep the terminal open. Treat this token as a password; do not post it publicly.

Optional configuration uses environment variables:

| Variable | Default | Purpose |
|---|---|---|
| `DA_BRIDGE_HOST` | `127.0.0.1` | Local listen interface. Keep this on loopback. |
| `DA_BRIDGE_PORT` | `8765` | Local HTTP/WebSocket port. |
| `DA_TCP_HOST` | `127.0.0.1` | Desktop TCP server address. |
| `DA_TCP_PORT` | `5001` | Desktop TCP server port. |
| `DA_ALLOWED_ORIGINS` | `https://online.drawattack.programsbyjosh.ca` | Comma-separated exact browser origins accepted by the bridge. |
| `DA_BRIDGE_TOKEN` | Random per launch | Optional custom token, minimum 32 characters. |

For example, in macOS/Linux, to point it at another TCP port:

```sh
DA_TCP_PORT=5002 npm start
```

In PowerShell:

```powershell
$env:DA_TCP_PORT = "5002"
npm start
```

The bridge translates each binary WebSocket message to one SFML/cpp3ds TCP packet by adding the four-byte big-endian packet-length prefix. It strips that prefix from server packets before sending binary WebSocket messages back to the browser. It rejects text frames, packets over 1 MiB, unapproved browser origins, and invalid access tokens.

## Start a Cloudflare Quick Tunnel

Open a third terminal and run:

```sh
cloudflared tunnel --url http://127.0.0.1:8765
```

Cloudflare prints a temporary URL such as `https://quiet-marble-otter.trycloudflare.com`. Do not enter the `https://` URL directly into DrawAttack. Convert its scheme to `wss://` and append the exact path and token shown by the bridge terminal:

```text
wss://quiet-marble-otter.trycloudflare.com/bridge?token=PASTE_THE_TOKEN_FROM_THE_BRIDGE_TERMINAL
```

Keep all three processes running: the DrawAttack server, the bridge, and `cloudflared`. The Quick Tunnel hostname changes each time it is started and becomes unavailable when the tunnel process stops.

## Join from the browser

1. Open https://online.drawattack.programsbyjosh.ca/.
2. Enter a player name.
3. In **SERVER SOCKET (ADVANCED)**, replace the default Global URL with the complete `wss://…trycloudflare.com/bridge?token=…` URL printed from the two terminals.
4. Choose **JOIN SELF-HOSTED SERVER**.

When using the bridge, the PBJ Global room creation controls are hidden because this connection is a single desktop TCP room, not a room in the PBJ Global service. Return to the default `wss://online.drawattack.programsbyjosh.ca/game` address to use Global room browsing and creation again.

## Troubleshooting

- **Raw TCP address warning:** `192.168.x.x:5001` is not a browser WebSocket URL. Start the bridge and use its full `wss://…/bridge?token=…` address.
- **Bridge cannot reach server:** make sure the desktop server is running on the configured `DA_TCP_HOST`/`DA_TCP_PORT`. On this Mac setup, it should be `127.0.0.1:5001`.
- **401 response / WebSocket closes during connect:** copy the full URL again, including the token. Restarting the bridge generates a new token.
- **403 Origin rejected:** keep `DA_ALLOWED_ORIGINS` set to the exact origin `https://online.drawattack.programsbyjosh.ca`.
- **Tunnel URL unavailable:** verify the third terminal still has `cloudflared tunnel --url http://127.0.0.1:8765` running and copy the newly printed hostname.
- **Port 5000 unavailable:** use 5001 as above. Do not terminate unrelated macOS services just to reclaim port 5000.

## Security notes

- The listener binds to loopback by default. Do not change it to `0.0.0.0` or a LAN interface for routine use.
- A high-entropy token is required for every WebSocket connection; token comparison is constant-time and browser Origin is checked exactly.
- The bridge only dials its configured local TCP target. It is not a general-purpose proxy or arbitrary-host relay.
- A Quick Tunnel makes the URL reachable from the public internet while it is running. Anyone who obtains both the temporary URL and token can attempt to connect. Stop the tunnel and bridge when finished.
- The browser page, Cloudflare Worker source, Global WebSocket `/game` route, D1, Durable Objects, and PBJ room APIs are not modified by the bridge itself.
