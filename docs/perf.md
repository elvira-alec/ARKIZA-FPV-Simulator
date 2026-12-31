# Measurements

Every number here was measured on the machine named above it. Anything not measured says "not measured" and gives the command that fills it in.

## Test machine

Cloud container: 4 virtual cores of an Intel Xeon at 2.30 GHz, 15 GB RAM, no GPU, no sound card, no screen, no USB devices.
This is **not** the target hardware. It is a shared virtual machine, so the maximum values include pauses caused by other guests.

## Physics and Betaflight at 1 kHz

`fpv_server --bench N --bench-seconds 10`. The time budget per step is 1000 µs.

| Controller | Players | Mean | 99 % | 99.9 % | Max | Budget used |
|---|---|---|---|---|---|---|
| Built-in | 1 | 1.1 µs | 2 µs | 35 µs | 45 µs | 0.1 % |
| Betaflight SITL | 1 | 34.0 µs | 59 µs | 81 µs | 192 µs | 3.4 % |
| Built-in | 4 | 3.5 µs | 5 µs | 18 µs | 33 µs | 0.4 % |
| Betaflight SITL | 4 | 63.6 µs | 91 µs | 111 µs | 258 µs | 6.4 % |

Running server with one player over loopback, 11 s: server process about 5 % of one core and 27 MB, Betaflight process about 3 % of one core and 2.4 MB.

## Network

`tests/net_test.sh build/x64`. Server, bot and an artificial delay on the same machine. "One way" is applied in both directions.
"Correction" is how far the client's prediction was from the server when a state arrived.

| One-way delay / jitter / loss | Round trip | Input margin | Correction, mean | Attitude correction | Download |
|---|---|---|---|---|---|
| 0 / 0 / 0 % | 0.1 ms | 6.3 ms | 0.00 mm | 0.009° | 352 kbit/s |
| 10 / 2 ms / 0 % | 22.6 ms | 7.7 ms | 0.13 mm | 0.013° | 351 kbit/s |
| 25 / 5 ms / 1 % | 54.7 ms | 10.7 ms | 0.83 mm | 0.064° | 346 kbit/s |
| 75 / 10 ms / 3 % | 159.0 ms | 15.5 ms | 7.41 mm | 0.389° | 337 kbit/s |
| Through the relay, loopback | 0.1 ms | 6.2 ms | 0.00 mm | 0.008° | 352 kbit/s |

- Input margin: how long before its use an input sample reaches the server. It is a buffer against jitter, chosen automatically.
- The bot flies smooth, simple inputs. Aggressive flying and collisions will cause larger corrections.
- Client prediction cost 15 to 62 µs per update on average, 1.8 ms at worst.
- State packet: 192 bytes when alone, 1215 bytes with 31 other pilots.

## What latency means here

- **CLIENT_RENDER** (normal): your own quad is simulated on your computer, so the picture does not wait for the network. Sticks to screen depends on your radio, USB, frame rate and monitor. The network delay shows up in other places: other pilots are drawn slightly in the past, and collisions the server saw differently are corrected after a round trip.
- **HOST_RENDER** (experimental): the picture waits for the whole path: input, network, simulation, rendering, encoding, network, decoding, display. The round trip is always felt.
- Internet play is **not** the same as LAN. With 150 ms round trip the simulator still flies smoothly in CLIENT_RENDER, but corrections grow and contact with objects can jump.

Total time from stick to screen: **not measured** on any machine. It needs a high-speed camera pointed at the stick and the monitor.

## Rendering

| Case | Result |
|---|---|
| Client, 1280×720, software rendering in the container, original graphics | 17 to 120 ms per frame, up to 325,000 triangles |
| Client, 2560×1600, software rendering in the container | 38 to 73 ms per frame |
| Client on a real GPU | not measured. Turn on "Show frame rate" in Settings, Video and set vertical sync off |
| HOST_RENDER worker, 854×480, software rendering, libx264, 150 frames | 58.2 ms render and readback, 3.56 ms encode per frame |
| HOST_RENDER worker on a real GPU | not measured. `fpv_render_worker data 854 480 60 4000 libx264 auto --bench 300` |

The software figures say nothing about a gaming PC. They only show that HOST_RENDER **cannot** reach 60 fps without a working GPU driver: 58 ms per frame is about 16 fps.

## Orange Pi 4 Pro

Everything below is **not measured**. Unpack the server package on the board and run:

```bash
./pi_bench.sh
```

It writes `pi_bench_<date>.txt`. Copy the numbers into this table.

| Measurement | Result |
|---|---|
| Physics + SITL, 1 player, on an A76 core: mean / 99.9 % / max | not measured |
| Physics + SITL, 4 players: mean / 99.9 % / max | not measured |
| CPU load and memory of the server | not measured |
| GPU driver actually in use (PowerVR or llvmpipe) | not measured |
| Hardware H.264 encoder present and working | not measured |
| HOST_RENDER 854×480 at 60: render / encode | not measured (build the worker first with `./build_worker.sh`) |
| Temperature after the test | not measured |

What to look for:

- "99.9 %" below 500 µs and "max" below 1000 µs: 1 kHz is safe. Pass or fail is decided by the slow steps, not the mean.
- If `eglinfo` names `llvmpipe`, there is no GPU acceleration and HOST_RENDER is not usable on the board.

## Raspberry Pi

**Not measured.** The same package and script run on any 64-bit ARM Linux board.

## Real internet connection

**Not measured.** From another network, with a token file:

```bash
./fpv_bot --host your.server.example --port 7777 --token-file my.token --data data --seconds 60
```

It prints round trip, jitter, loss, input margin and corrections. Run it once by port forwarding and once through the relay. `fpv_bot` is in the server package.

| Path | Round trip | Jitter | Loss | Correction |
|---|---|---|---|---|
| Port forwarding | not measured | not measured | not measured | not measured |
| Relay | not measured | not measured | not measured | not measured |

## Accuracy

| Check | Result |
|---|---|
| 5-inch thrust per motor against T-Motor's table | 100 %: 2003 g (table 1990 g), 48.7 A (table 49.3 A). 20 %: 290 g (table 258 g) |
| Built-in controller against Betaflight SITL, body rates | 0.4°/s rms (5-inch and Air75) |
| Maximum rates of all five rates types against SITL, 15 points | all within 2°/s |

Flight numbers for all three quads are in [tuning.md](tuning.md).

## Full lobbies

Measured on the build machine, not on the Pi: 10 players take 0.9 % of the time budget with the built-in controller and
19 % with one Betaflight process each. The server therefore gives the first `sitl_players` (4) pilots Betaflight and the
others the built-in controller. Ten pilots in one lobby receive about 640 kbit/s each.

## Online, 1.0.28 against 1.0.26

Hard acro for 16 s, measured with `fpv_bot --acro` (tests/flight_test.sh). "Pull" is every correction of the own drone.

| Way to the server | 1.0.26: off the offline flight | pulls | 1.0.28: off the offline flight | pulls |
|---|---|---|---|---|
| 0, 200 and 300 ms, 100 ms jitter, 2 % loss, bursts | 3.9 m (another flight controller) | 0 | 0 | 0 |
| stalls of 700 ms | 94 m | 133, up to 8 m | 0 | 0 |
| 5 s without a connection | not measured | not measured | 0 | 0 |

| Cost | 1.0.26 | 1.0.28 |
|---|---|---|
| client, per picture, at 0 / 200 / 300 ms | 0.048 / 0.294 / 0.424 ms | 0.022 ms at each |
| up / down with four pilots | 346 / 550 kbit/s | 114 / 107 kbit/s |
| server, processor time for 18 s with four pilots | 2810 ms | 390 ms |
