# mini_isac

A small home build of ISAC (Integrated Sensing and Communication) in C.

**The same WiFi link carries the chat and voice, and also senses motion.**

ISAC is one of the main ideas for 6G: a radio link that both carries data
and senses what happens around it. This project tries the idea at home
with plain WiFi and three computers.

- **Chat.** Text chat between clients over TCP, through ZeroMQ (CZMQ, ROUTER/DEALER, port 5555).
- **Voice.** Live voice between clients over plain UDP (port 5556). SoX records and plays the sound.
- **Sensing.** The server is the WiFi hotspot, so it knows the signal strength (RSSI) of
  every client. When someone walks between the server and a client, the RSSI jumps
  around, and the server sends a motion alert to everyone.

## How it fits together

```mermaid
flowchart LR
    subgraph HP["HP laptop (Ubuntu): hotspot + isac_server"]
        NET["net.c<br/>ROUTER, TCP 5555"]
        VR["voice_relay.c<br/>UDP 5556"]
        SEN["sensing.c<br/>iw station dump"]
        ST["state.c<br/>client list + RSSI buffers"]
        NET --- ST
        VR --- ST
        SEN --- ST
    end
    MAC["MacBook<br/>isac_client<br/>chat + voice"]
    WIN["Windows PC (WSL)<br/>isac_client<br/>chat only"]
    MAC <-- "WiFi: chat, PING, voice" --> HP
    WIN <-- "WiFi: chat, PING" --> HP
    SEN -. "RSSI std > threshold" .-> NET
```

Each program runs one event loop with no threads. `zmq_poll()` waits on the
ZeroMQ socket and on plain file descriptors (stdin, the UDP socket, the SoX
pipe) at the same time.

## Hardware

| Machine | Role | OS |
|---|---|---|
| HP laptop | Server and WiFi hotspot. Can also run a client | Ubuntu |
| MacBook | Client: chat and voice | macOS |
| Windows PC | Client: chat only (WSL has no reliable mic) | Windows + WSL Ubuntu |

## Setup and build

```sh
git clone https://github.com/hiquastar/mini_isac.git && cd mini_isac
./scripts/setup_ubuntu.sh      # Ubuntu or WSL
./scripts/setup_mac.sh         # macOS (needs Homebrew)
meson setup build && ninja -C build
```

## Run

On the HP laptop, find the WiFi interface name and start the hotspot:

```sh
nmcli device status                        # the line with TYPE "wifi", e.g. wlp2s0
./scripts/start_ap.sh wlp2s0 <password>    # prints the server IP, usually 10.42.0.1
./build/isac_server --iface wlp2s0 --threshold 3.0
```

Connect the other machines to the `ISAC_LAB` WiFi, then start a client:

```sh
./build/isac_client --server 10.42.0.1 --name Danny --iface en0      # macOS
./build/isac_client --server 10.42.0.1 --name Hieu                   # Linux finds the WiFi card itself
```

In the client, type a message and press Enter to chat. `/talk` turns the mic on
and off (use headphones, or you get echo). `/quit` exits. Ctrl+C works too.

Without `--iface`, the server runs chat and voice only. That is handy for a
quick test on one machine: `./build/isac_server` and
`./build/isac_client --name Test`.

## Message protocol

Every TCP message is one text frame: `TYPE|SENDER|PAYLOAD`.

| Type | Sent by | Payload | Meaning |
|---|---|---|---|
| HELLO | client | `name,mac` | Join. The MAC lets the server match RSSI readings to this client |
| CHAT | client | text | Chat message, sent on to everyone else |
| PING | client | empty | 5 times a second. Heartbeat, and keeps WiFi traffic going so the RSSI stays fresh |
| ALERT | server | text | For example `Motion detected near Danny (std 4.2 dB)` |
| SYSTEM | server | text | For example `Danny joined`, `Danny left`. The text `rejoin` asks the client to send HELLO again |

A client that sends nothing for 3 seconds is removed, and the others see that it left.

## How the sensing works

1. Every 200 ms the server runs `iw dev <iface> station dump` and reads the
   `signal:` value of each connected station.
2. It finds the client with that MAC and puts the value in a buffer of the last
   20 readings (4 seconds).
3. It computes the standard deviation of the buffer. In a still room the signal
   is steady and the std is small. A person walking through the path blocks and
   reflects the signal, and the std grows.
4. If the std is above the threshold, all clients get an ALERT (at most once
   every 3 seconds per client).
5. Every reading goes to `logs/rssi.csv` as `timestamp,name,mac,rssi,std,motion`.

## Measuring the threshold

1. Start the server with `--iface`. Leave the room still for 1 minute, stop
   the server, and run `mv logs/rssi.csv logs/empty.csv`.
2. Start it again and walk back and forth between the HP and the MacBook for
   1 minute. Stop it and run `mv logs/rssi.csv logs/walking.csv`.
3. Compare the two runs:

   ```sh
   python3 scripts/plot_rssi.py logs/empty.csv logs/walking.csv --out docs/rssi.png
   ```

   It prints the average std of each run, suggests a threshold halfway between
   them, and saves the plot.

## Results

Not measured yet. These numbers come from the steps above on the real hardware.

| Recording (1 minute) | Mean RSSI (dBm) | Mean std (dB) | Max std (dB) |
|---|---|---|---|
| Empty room | to measure | to measure | to measure |
| Walking between HP and MacBook | to measure | to measure | to measure |
| Chosen threshold | | to measure | |

The plot goes here after measuring (`docs/rssi.png`).

## Good to know

- **MAC address on macOS.** macOS may use a private WiFi address for each network.
  That is fine, because the client reads the address it uses right now from
  `ifconfig en0`. Just start the client after joining `ISAC_LAB`.
- **iw permissions.** If the server warns that it gets no RSSI readings, try
  running it with `sudo`.
- **Voice is matched by IP.** The server links a UDP packet to a client by its IP
  address, so run one client per machine for voice.
- **Testing without hardware.** The code was tested in Ubuntu containers with fake
  `rec`, `play` and `iw` commands: chat, join and leave, voice relay and motion
  alerts. The real WiFi test needs the HP laptop.

## Layout

```
meson.build              two programs: isac_server and isac_client
src/common/protocol.c    message format for the TCP channel
src/common/log.c         terminal logging, timers, CSV files
src/server/main.c        server event loop
src/server/net.c         ROUTER socket (TCP chat)
src/server/state.c       list of connected clients and their RSSI buffers
src/server/voice_relay.c receive UDP audio, send it to the other clients
src/server/sensing.c     read RSSI, detect motion
src/client/main.c        client event loop
src/client/chat.c        DEALER socket (TCP chat)
src/client/voice.c       mic capture and playback with SoX, UDP send and receive
scripts/                 setup, hotspot and plot scripts
logs/                    CSV logs (not in git)
```

## Future ideas

1. `/msg <user>` and `/rename <name>` commands on the server.
2. Move PING to UDP for a more honest link measurement.
3. Opus compression for voice.
4. Web dashboard with a live RSSI chart.
5. Use CSI (channel state information) instead of RSSI for finer sensing.
