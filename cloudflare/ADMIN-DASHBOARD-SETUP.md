# DrawAttack Admin Control Room

The protected admin UI is served at `/admin` on either Worker custom domain. The page shell is public, but all operational data and write actions require the `ADMIN_TOKEN` Worker secret as a Bearer token.

## Dashboard contents

- Global room live snapshot: current players, Ready count, and lobby/round phase.
- Custom rooms: active, public and private counts, plus listed player totals.
- Directory: server totals split between the built-in Global endpoint and community-reviewed servers; full address/source list; removal for community entries (the built-in Global entry is protected).
- Submissions: pending queue, approved/rejected history, and approve/reject actions.
- Worker route telemetry: request volume, hourly/six-hour/daily chart, most-used routes, average Worker request duration, 4xx/5xx counts, and recent 5xx responses.

The telemetry is application-level request data recorded by the Worker. It does not include Cloudflare CPU time, billing, bandwidth, cache analytics, Durable Object platform usage or D1 billing metrics; use the Cloudflare dashboard for those. Request telemetry starts after this version is deployed and is retained for 30 days. No IP addresses, room join codes, or player names are stored in the telemetry table.

## D1 migration

Apply `worker/migrations/0004_admin_telemetry.sql` to the remote `pbj-drawattack` database before deploying the new Worker:

```sh
npm run db:migrate:remote
```

## Reset or create the admin token

The token is a Cloudflare Worker secret named `ADMIN_TOKEN`. You do not need the previous value: `wrangler secret put` creates it if missing or replaces the existing value. Store a local copy outside the project and copy it to the clipboard without printing it in the terminal:

```sh
umask 077
mkdir -p "$HOME/.config/pbj-drawattack"
chmod 700 "$HOME/.config/pbj-drawattack"
TOKEN_FILE="$HOME/.config/pbj-drawattack/admin-token.txt"
TOKEN="$(openssl rand -hex 32)"
printf '%s' "$TOKEN" > "$TOKEN_FILE"
chmod 600 "$TOKEN_FILE"
pbcopy < "$TOKEN_FILE"
printf '%s' "$TOKEN" | npx wrangler secret put ADMIN_TOKEN --config wrangler.toml
unset TOKEN
```

`wrangler secret put` creates a new Worker version and deploys it immediately. The new secret invalidates the previous token. The clipboard now contains the new token; paste it into the admin panel login. The file remains at `~/.config/pbj-drawattack/admin-token.txt` for future use. Do not commit it, upload it, or paste it into chat.

## Deploy

From this directory, run the checks, apply the migration, set/rotate the secret, and deploy the Worker:

```sh
npm run typecheck
npm run test:room
npm run test:worker
npm run test:site
npm run test:webapp-tcp
npm run db:migrate:remote
```

Then run the token reset commands above and finish with:

```sh
npm run deploy
```

No 3DS rebuild or D1 data rewrite is required. The migration creates only the telemetry table and indexes.
