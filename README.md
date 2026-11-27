# PBJ DrawAttack

A PBJ Publishing revival of the DrawAttack multiplayer drawing game.

## Project services

- Website and server directory: <https://drawattack.programsbyjosh.ca/>
- Public server list: <https://drawattack.programsbyjosh.ca/servers.txt>
- Self-hosting: <https://drawattack.programsbyjosh.ca/self-hosted>
- PBJ Global game server: `wss://online.drawattack.programsbyjosh.ca/game`

The Cloudflare Worker, D1 directory, R2 release storage, DNS configuration, and server-review API are documented in [`cloudflare/README.md`](cloudflare/README.md).

## Build prerequisites

The original project depends on the Tween Engine submodule at `external/tween-engine`. The source archive does not contain the submodule contents. Restore it from the upstream repository before compiling:

```sh
git clone https://github.com/cpp3ds/universal-tween-engine-cpp.git external/tween-engine
```

## Server

Self-hosting requirements and the systemd service are in [`deploy/server/README.md`](deploy/server/README.md).

## Credits and license

See [`LICENSE`](LICENSE) for the source license. Third-party components and translations retain their applicable notices.
