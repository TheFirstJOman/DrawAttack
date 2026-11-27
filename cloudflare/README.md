# PBJ DrawAttack Worker v0.3.0

## What this release adds

- `online.drawattack.programsbyjosh.ca/` serves the DrawAttack browser client. `drawattack.programsbyjosh.ca/` keeps the existing PBJ directory landing page.
- PBJ DrawAttack Global remains the legacy shared room at `/game`, so existing 3DS clients continue to connect without a firmware/client update.
- Browser clients can create public or private rooms after joining Global. Public rooms appear in `/api/rooms`; private rooms do not. Private rooms use a four-digit numeric join code and code resolution is rate-limited.
- Each room runs in its own Durable Object. Self-hosted legacy TCP server processes remain one room each.
- The game vocabulary is a shared 2,081-word list with no hyphenated entries of thing nouns for the Worker and self-hosted source kit. Words are shuffled and drawn without replacement per deck.
- The Worker-backed room registry refreshes activity during the existing 15-second heartbeat and tolerates one missed heartbeat before disconnecting a player.
- `/self-hosted` provides the self-hosting instructions and source-kit download.

## Deploy

From this directory, with dependencies installed and the existing Cloudflare account authenticated:

```sh
npm run db:migrate:remote
npm run typecheck
npm run test:room
npm run test:worker
npm run deploy
```

The migration creates the public/private room registry and rate-limit table. The deploy uploads the web client and the self-hosted source-kit archive as Worker static assets. No 3DS source changes are required for this Worker/web release.

## Self-hosted server download

The public self-hosting page includes `DrawAttack-Server-Source-v0.3.0.zip`. This is a source kit, not a precompiled Linux binary. Build requirements and run instructions are in the archive README. A prebuilt Linux binary can be published separately to the configured R2 download key (`DrawAttack-Server-linux-x86_64.tar.gz`).

## Room rules

- PBJ Global is a permanent shared public room, preserving the existing 3DS endpoint.
- Public rooms are discoverable in the browser room list.
- Private rooms are omitted from public listings and require the four-digit room code to resolve and open a WebSocket.
- Room capacity remains 16 players. Empty rooms expire after one hour.
- Legacy self-hosted servers still operate one room per server process.

## Canonical browser client

| `https://online.drawattack.programsbyjosh.ca/play/` | Browser client (canonical online hostname) |

## 0. Deploy a website/guide update to the existing Worker

The canonical browser client remains at `https://online.drawattack.programsbyjosh.ca/play/`; the directory site and self-hosting guide are at `https://drawattack.programsbyjosh.ca/`. Both Custom Domains are served by this same Worker. The browser client assets in `worker/public/play/` and the `/game` WebSocket route are not changed by the self-hosting-page update.

For an ordinary code/static-asset update when the D1 database, R2 bucket, Durable Object, and Custom Domains already exist, run this from the `cloudflare/` directory:

```sh
npm install
npx wrangler login
npx wrangler whoami
npm run typecheck
npm run test:room
npm run test:site
npx wrangler deploy --dry-run --config wrangler.toml
npm run deploy
```

Do **not** rerun `db:create`, `r2:create`, or `db:migrate:remote` merely to publish a page update. Those commands are for first-time provisioning or an intentional database migration. Confirm `wrangler whoami` shows the Cloudflare account that owns the existing `programsbyjosh.ca` zone before deploying. The configured `assets.directory` is `./worker/public`, so the self-hosting page, landing page, and ZIP under `worker/public/downloads/` deploy as Worker Static Assets. The existing `/game` Durable Object route and both Custom Domains remain configured by `wrangler.toml`.

After deployment, check:

- `https://drawattack.programsbyjosh.ca/self-hosted` shows macOS, Windows, and Linux tabs.
- `https://drawattack.programsbyjosh.ca/downloads/DrawAttack-Server-Source-v0.4.0.zip` downloads the source kit.
- `https://online.drawattack.programsbyjosh.ca/play/` remains the browser client.
- `wss://online.drawattack.programsbyjosh.ca/game` remains the PBJ Global WebSocket endpoint.



## Community server submissions and review

The Worker already accepts community server submissions into the D1 moderation queue. The Nintendo 3DS "Submit for review" action uses this endpoint, and browser or other clients can use the same API:

```http
POST /api/servers/submit
Content-Type: application/json

{"address":"game.example.net:443","platform":"Browser","clientVersion":"0.5.2"}
```

`address` must be a hostname or IPv4 address with an optional `:port` (the API normalizes and stores it as `hostname:port`). It does not currently accept a full `wss://` URL or custom WebSocket path. Submissions are rate-limited and remain pending until an administrator reviews them. Duplicate approved and pending addresses are rejected.

Administrators authenticate with the Worker `ADMIN_TOKEN` bearer secret:

```sh
curl -H "Authorization: Bearer $ADMIN_TOKEN" \
  https://drawattack.programsbyjosh.ca/api/admin/submissions

curl -X POST -H "Authorization: Bearer $ADMIN_TOKEN" \
  https://drawattack.programsbyjosh.ca/api/admin/submissions/SUBMISSION_UUID/approve
```

Use `/reject` instead of `/approve` to reject a pending entry. Approved submissions are inserted into the public server directory returned by `/servers.txt`. There is currently an API, not a web-based moderation dashboard.
