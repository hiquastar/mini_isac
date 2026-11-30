# mini_isac

A small home build of ISAC (Integrated Sensing and Communication) in C.
The same WiFi link carries the chat and voice, and also senses motion.

- Text chat between clients over TCP, through ZeroMQ (CZMQ, ROUTER/DEALER, port 5555).
- Live voice between clients over plain UDP (port 5556), using SoX for the mic and speaker.
- Motion sensing. The server reads the WiFi signal strength (RSSI) of each client.
  When someone walks between the server and a client, the RSSI jumps around and
  the server sends a motion alert.

## Status

Milestone 1 of 6: the build skeleton. Both programs compile and print their version.

## Setup

Ubuntu (server laptop, or WSL for a chat only client):

```sh
./scripts/setup_ubuntu.sh
```

macOS:

```sh
./scripts/setup_mac.sh
```

## Build

```sh
meson setup build
ninja -C build
./build/isac_server
./build/isac_client
```

## Layout

```
meson.build          build file, two programs: isac_server and isac_client
src/common/          code shared by both programs
src/server/          server: chat relay, voice relay, RSSI sensing
src/client/          client: chat and voice
scripts/             setup scripts (more come in later milestones)
logs/                CSV logs from the sensing part (not in git)
```

## Future ideas

1. `/msg <user>` and `/rename <name>` commands on the server.
2. Move PING to UDP for a more honest link measurement.
3. Opus compression for voice.
4. Web dashboard with a live RSSI chart.
5. Use CSI (channel state information) instead of RSSI for finer sensing.
