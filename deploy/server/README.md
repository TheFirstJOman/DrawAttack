# PBJ Global game-server host

`online.drawattack.programsbyjosh.ca` is the public hostname for the original DrawAttack TCP game protocol. It is **not** the Worker/API hostname.

## Host requirements

- Linux x86_64 (or another platform supported by the cpp3ds emulator/server target)
- cpp3ds build environment and the SFML 2.x development packages required by its emulator target
- Public IPv4 address and inbound TCP port 5000

Build from the project root:

```sh
cmake -S . -B build -D CMAKE_BUILD_TYPE=Release
cmake --build build --target DrawAttack-server -j2
```

Set `CPP3DS` to the cpp3ds installation before running CMake. The project expects the `cpp3ds` CMake module and libraries to be available there.

Install the resulting `DrawAttack-server` binary and `res/server.xml` / `res/words.txt` under `/opt/drawattack`. Create a restricted service account named `drawattack`, install `drawattack.service` as `/etc/systemd/system/drawattack.service`, then run:

```sh
sudo systemctl daemon-reload
sudo systemctl enable --now drawattack
sudo systemctl status drawattack
```

Open TCP/5000 on the host firewall and point the Cloudflare DNS record `online.drawattack` at this host's public IP with **Proxy status: DNS only**. The game server currently speaks raw TCP; Cloudflare's regular orange-cloud HTTP proxy and Workers route do not proxy this protocol.

The current game traffic itself is not TLS-encrypted. HTTPS/TLS is used for the directory, server submissions, and website. End-to-end game-protocol encryption would require a separate protocol change on both server and 3DS client.
