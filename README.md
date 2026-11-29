# DrawAttack

A multiplayer drawing and guessing game for Nintendo 3DS and web browsers.

## Install on Nintendo 3DS

**Quick install with FBI**

1. Connect your Nintendo 3DS to Wi-Fi.
2. Open **FBI** and choose **Remote Install → Scan QR Code**.
3. Scan the QR code below. FBI will download and install DrawAttack.

<p align="center">
  <img src="docs/assets/DrawAttack-FBI-QR.svg" alt="Scan with FBI to install DrawAttack" width="360">
</p>

[Download the CIA directly](https://github.com/TheFirstJOman/DrawAttack/releases/download/v0.7.6.6/DrawAttack.cia) · [View all releases](https://github.com/TheFirstJOman/DrawAttack/releases)

Homebrew Launcher users can download **DrawAttack.3dsx** from the same [release](https://github.com/TheFirstJOman/DrawAttack/releases/tag/v0.7.6.6).

This repository is the **Programs By Josh (PBJ)** continuation of the original DrawAttack project created by [Cruel](https://github.com/Cruel/DrawAttack).

PBJ maintains and extends the game while preserving the original project history and applicable third-party credits.

## Project components

- Nintendo 3DS homebrew application
- Browser-based multiplayer client
- Cloudflare Worker and global multiplayer rooms
- Public server directory
- Self-hosted multiplayer server and WebSocket bridge

## Project services

- **Website:** https://drawattack.programsbyjosh.ca/
- **Public server directory:** https://drawattack.programsbyjosh.ca/servers.txt
- **Self-hosting:** https://drawattack.programsbyjosh.ca/self-hosted
- **PBJ Global game server:** `wss://online.drawattack.programsbyjosh.ca/game`

## Getting the source

Clone the repository and its required Tween Engine submodule:

`git clone --recurse-submodules https://github.com/TheFirstJOman/DrawAttack.git`

`cd DrawAttack`

For an existing clone, initialize the submodule with:

`git submodule update --init --recursive`

The Nintendo 3DS application uses cpp3ds and the devkitPro/devkitARM homebrew toolchain.

## Cloudflare and browser client

The Cloudflare Worker, D1 database, R2 release storage, browser client, and global multiplayer room implementation are documented in `cloudflare/README.md`.

## Self-hosted servers

Server packaging, installation, and the systemd service are documented in `deploy/server/README.md`.

## Contributing

This repository is maintained by Programs By Josh.

The original DrawAttack project remains available at:

https://github.com/Cruel/DrawAttack

The `upstream` Git remote points to the original project. The `origin` remote points to the Programs By Josh fork.

## Credits and license

- **Original DrawAttack project:** [Cruel](https://github.com/Cruel/DrawAttack)
- **Tween Engine:** [cpp3ds universal-tween-engine-cpp](https://github.com/cpp3ds/universal-tween-engine-cpp)
- Third-party components and translations retain their respective authorship and license notices.

See `LICENSE` for licensing terms.
