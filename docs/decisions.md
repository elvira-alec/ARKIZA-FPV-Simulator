# Decisions, sources and estimates

What was chosen, why, where the numbers come from, and what is not known.
**ESTIMATE** marks a value without a published source. The same marks are in `data/components.json` and `data/quads.json` (fields `source` and `estimate`), which `tools/gen_data.py` writes.

How the component values were checked: many shop and manufacturer pages could not be opened from the build machine. Those values come from search-result extracts of the listed pages, not from the pages themselves. Check them before relying on one.

## 1. Basic choices

| Decision | Reason |
|---|---|
| C++17 with CMake | Betaflight and the physics need predictable timing at 1 kHz. One code base for Linux, Windows and ARM. |
| raylib 5.5 | Small, permissive licence, handles window, OpenGL, audio and controllers on Linux and Windows. A full engine would add size and input delay. |
| Betaflight 4.5.2 as a separate process, in lockstep | The real firmware runs the PID loop, filters, mixer and rates. Lockstep: it advances exactly one step per physics step, so results do not depend on machine speed. |
| Built-in controller | A copy of the behaviour of Betaflight's PID loop. Used online, and for flying on Windows and macOS, where SITL is not shipped. It differs from SITL by 0.4°/s rms. |
| Double precision, fixed 1 kHz step | No drift between client and server, no dependence on frame rate. |
| Physics in its own library, no graphics inside | Server, client, bot, tests and flight test all use the same code. |
| GPL-3.0 | Betaflight is GPL-3.0. |

### Velocidrone

It is closed source and its physics is its developers' own work, so it was not decompiled or copied. [tuning.md](tuning.md) shows how to compare from the outside, by flying.

## 2. Physics

| Part | Model | Source |
|---|---|---|
| Motion | Six degrees of freedom, inertia from the position, mass and size of every part. The gyroscopic torque is taken in the middle of the step, so a tumble keeps its energy | Standard mechanics; `tests/test_core.cpp` compares with exact solutions |
| Step size | 1 kHz for motion and motors, 4 kHz inside the controller. All of it at 16 kHz changes the body rates by less than 1°/s rms in full roll steps and flips. The 1 ms that sensor, DShot and ESC take on a real quad is not modelled; it would change them by 4 to 5°/s rms and the peak by less than 1 % | Measured |
| Contacts | All touching points are solved together with friction 0.5 and restitution 0.35. Above 20 m/s the way between two steps is checked every 2 cm. A blade that strikes something loses speed and kicks the quad | Values ESTIMATE |
| Runaway take-off protection of Betaflight | Off, it disarmed quads that yawed hard right after the take-off | It protects a workbench |
| Motor | KV, loaded resistance, idle current, current limit | Published thrust tables below |
| Loaded resistance | About 3.1 × the DC winding resistance where no RPM data exists | Fitted to the T-Motor F60 Pro V and EMAX tables. ESTIMATE for other motors. In flight 0.7 of it, except 1S: docs/blackbox.md |
| ESC throttle to duty | Duty is the command plus 1.5 % | A DShot value of 0 to 2000 is about 0 to 97 % duty: https://github.com/mathiasvr/bluejay/issues/39. Up to 1.0.6 the curve came from the bench of a motor maker (30 % duty at 20 % throttle), and a 5-inch hovered at 9.5 %. A GEPRC Vapor D5 of 865 g hovers at about 19 % and reaches about 165 km/h: https://oscarliang.com/geprc-vapor-d5-o4/. The 1.5 % come from flight logs: docs/blackbox.md |
| Thrust on the quad compared with the test bench | 0.92, whoops with ducts 0.85 | ESTIMATE |
| Stock 5-inch | 646 g, 1700 KV, thrust to weight 8.2 on the bench | Usual weight 625 to 670 g: https://blog.uavmodel.com/fpv-drone-weight-reduction-how-to-build-a-lightweight-5-inch/ |
| Rotor inertia | From motor and prop mass, divided by the 0.7 of the resistance in flight | Resistance times inertia fits a log with RPM: docs/blackbox.md |
| Zero-thrust advance ratio J0 | 0.13 + 0.80 × pitch / diameter | Line through four UIUC props of one family (DA4052 5x1.58, 5x2.65, 5x3.75x3, 5x4.92). Props with little pitch still pull beyond their pitch speed. Up to 1.0.17 it was 0.95 × pitch / diameter, too low for the 3-inch |
| Propeller in moving air | Blade element and momentum theory with uniform inflow, for thrust and torque, climb and sideways air in one | One fitted number (3.0 on the square of the sideways air). Checked against motion capture: docs/blackbox.md |
| Rotor and body drag | Quadratic per axis plus rotor drag | TU Delft M16: https://github.com/tudelft/optimal_quad_control_RL. Other frames: ESTIMATE |
| Idle speed | Below 6 % throttle the ESC works as above it. The no-load current fades with motor speed | Follows from motor voltage and KV. The fade is an ESTIMATE |
| Falling flat | Body: seen area times 1.25. Blades: hit flat by the air above the range of the thrust curve, factor 1.1 | Area from the frame dimensions, factors ESTIMATE. A 5-inch settles at 18.4 m/s. For comparison only: 18.5 m/s was reported for an uncontrolled small quadcopter of another type (AIAA 2023-1741, abstract) |
| Battery | Open-circuit voltage curve, 70 % ohmic and 30 % slow resistance with 1.5 s time constant | Curve from UFine, Tycorun and circuits-diy articles. The split follows an idea in SimITL (GPL). All cell resistances: ESTIMATE. From 2S up 1.3 × the cell resistance + 11 mΩ, from logs: docs/blackbox.md |
| Ground effect | Cheeseman and Bennett, limited to about 20 % | Textbook formula |
| Prop wash | 14 % less thrust on average when sinking into your own air, and random changes on top, as strong as in the gyros of real quads | With the propeller model above, 14 % fits the TII flight logs better than 26 % (docs/blackbox.md). Literature reports more than 15 % variation (ScienceDirect). Size and frequency of the random part: ESTIMATE |
| Air left behind (`Wake`) | One puff every 80 ms, at most 32. It starts as momentum theory says and spreads as a free jet (hover) or like the trail behind a wing (fast flight). Gone after 2.4 s. The newest 0.2 s belong to the propeller model | Widening 0.16 and turbulence 0.25: textbook values of round jets. Widening of the trail 0.5: top of the usual 0.25 to 0.5, ESTIMATE. That a trail is worth having was seen in the design notes of Propwash FPV, the model here is our own. Racing logs cross their own trail 2 % of the time at most and do not confirm it |
| Wind gusts | Slow random variation, weaker near the ground | ESTIMATE |
| Damage: strengths, blade wear, arm fatigue, explosion | Impact energy per part | ESTIMATE |
| Worn and cold battery factors | More resistance, less capacity | ESTIMATE |

## 3. Components

### Motors

| Motor | Source | ESTIMATE |
|---|---|---|
| T-Motor F60 Pro V 1950KV | https://www.ligpower.com/product/f60prov-fpv-motor.html | shaft; resistance fitted to the table |
| EMAX ECO II 2207 1700/1900KV | https://shop.emax-usa.com/collections/power-systems/products/eco-ii-2207-brushless-motor-1700kv-1900kv-2400kv | loaded resistance, shaft |
| EMAX ECO II 2306 1900KV | https://www.flyingtech.co.uk/product/emax-eco-ii-series-2306-motor-1700kv-1900kv-2400kv/ | loaded resistance, shaft, lower cell limit |
| iFlight XING2 2207 1855KV | https://shop.iflight.com/xing2-2207-4s-6s-fpv-motor-unibell-pro1464 | loaded resistance, idle current, shaft |
| T-Motor Velox V2207 V3 1950KV | https://store.tmotor.com/product/v2207-v3-kv1950-fpv-motor.html | loaded resistance, cells, shaft |
| T-Motor F1404 3800KV | https://www.ligpower.com/product/f1404-kv3800-fpv-motor.html | shaft; resistance fitted to the table |
| BETAFPV 0802 22000/25000KV | https://betafpv.com/products/0802-brushless-motors-2026 | loaded resistance, idle current, exact mass (1.88 or 1.95 g published) |
| BETAFPV 0702SE II 23000KV | https://betafpv.com/products/0702-ii-brushless-motors | loaded resistance, idle and maximum current |

### Propellers

J0 is an ESTIMATE for all of them.

| Prop | Source | ESTIMATE |
|---|---|---|
| T-Motor T5147 | F60 Pro V table | mass, CP |
| Gemfan 51466 V2 | getfpv.com; thrust from the F60 Pro V table | CP |
| HQProp 5x4.3x3 V1S | racedayquads.com | CT, CP |
| Gemfan 5152 two-blade | getfpv.com | CT, CP, pitch (sources say 5.2 or 4.2) |
| Gemfan 3016 | getfpv.com; thrust from the F1404 table | CP |
| Gemfan 1614 40 mm | https://betafpv.com/products/gemfan-1614-3-blade-propellers-1-0mm-shaft ; two thrust points from rcdrone.top | CT, CP |
| HQProp Ultralight 40 mm | https://www.rotorama.com/product/hqprop-ultralight-40mm | CT, CP, shaft |
| Gemfan 1610 two-blade | getfpv.com ; CT raised from 0.165 to 0.200 because of real whoops, see docs/blackbox.md | CT, CP |

### Batteries, ESCs and frames

| Part | Source | ESTIMATE |
|---|---|---|
| CNHL Black, Tattu R-Line V5, Tattu 450 3S | getfpv, pyrodrone, rotorama, progressiverc, racedayquads (links in `tools/gen_data.py`) | cell resistance |
| BETAFPV LAVA II 480, LAVA 550 | betafpv.com | cell resistance |
| SpeedyBee F405 V4 55A | https://oscarliang.com/speedybee-f405-v4/ | |
| BETAFPV Matrix 1S 5-in-1 II | betafpv.com | size |
| Generic 35A 3-inch AIO | none | everything |
| TBS Source One V6 | https://github.com/tbs-trappy/source_one, drawing dated 2025-08-19: 239.9 mm wheelbase, 50° arms, 6 mm arms, 2 mm plates, 30/22 mm standoffs | mass and others marked in the data |
| TBS Source One V5, ImpulseRC Apex 5 | getfpv.com | body size, limits, others marked |
| BETAFPV Air75 II frame | rcdrone.top | arms, body, limits, drag |
| BETAFPV Meteor75 Pro frame | betafpv.com: 80.8 mm, 7.73 g | arms, body, limits, drag, turning direction |
| Generic 3-inch | none | everything |

The Source One repository contained no licence file. The 3D model uses its dimensions only; the drawing is not included here.

### Stock quads

- **5-inch Freestyle 6S:** 601 g with battery. Masses and positions of camera, video transmitter and wiring are ESTIMATE.
- **Air75 II Freestyle:** published dry weight 21.3 g, 0802 22000KV, Gemfan 1614, LAVA II 480 (12.6 g), 12 A ESC, props-out. https://betafpv.com/products/air75-ii-brushless-whoop-quadcopter and https://www.getfpv.com/betafpv-air75-ii-brushless-whoop-freestyle.html. Canopy, camera and wires are the remainder that gives 21.3 g.
- **Meteor75 Pro:** 31.1 g without and 45.3 g with the 550 mAh pack, 1102 22000KV, Gemfan 45 mm tri-blade (https://oscarliang.com/betafpv-meteor75-pro-whoop-analog/). Motor 2.79 g, propeller 0.43 g. Canopy, camera, video board and wires are the remainder that gives 31.1 g. The review had the F4 5A board; the data uses the 12 A board. Resistance of the motor and thrust and power of the 1811 propeller: the maker's load curve as read in the documentation of [Propwash FPV](https://github.com/lardtom/propwash-fpv) (docs/design/realism/calibration.md, MIT License). The 3D model is our own, built after the photos of that review; no free model of it was found or used.
- **Pavo20 Pro II:** 113.3 g without battery, 168.3 g with the LAVA II 4S 580, LAVA 1104 5500KV, Gemfan D2.2 (https://oscarliang.com/betafpv-pavo20-pro-ii-4s/, betafpv.com). Motors hang under the plate (`pusher`). Plates, rings and cage follow the maker's drawing, read off by `tools/gen_pavo.py`; the rest of the 3D model is our own, built after photos that are not included here. ESTIMATES: how the weight of the O4 Pro splits, drag areas, mass of the rings, current of the electronics. Sources of each part are in the data.
- **3-inch Toothpick 3S:** frame, ESC and extras are ESTIMATE.

### Custom quads

- Motor KV can be changed from 0.5 to 1.6 × the stock value. This stands for the same motor rewound with a different number of turns: turns ∝ 1/KV, so resistance × (KV0/KV)², idle and maximum current × KV/KV0. Torque per copper loss stays the same.
- Extra weight is limited to 60 % of the largest battery the frame takes.
- A validator checks prop size, shaft, stator size, cell count and battery weight, and says what does not fit. The server runs the same check.

## 4. Rates

`c` is the stick from −1 to 1, `e` expo, `s` the super rate field, results in °/s, limited to `rate_limit` (at most 1998).

| Type | Formula |
|---|---|
| Betaflight | c' = c·\|c\|³·e + c(1−e). rc above 2: rc + 14.54(rc−2). Rate = 200·rc·c' / (1−\|c\|·s) |
| Raceflight | c' = (1 + e(c²−1))·c. Rate = 1000·rc·c'·(1 + \|c'\|·s), rc = value/100 |
| KISS | Rate = 2000·(rc/10)·(c³e + c(1−e)) / (1−\|c\|·s) |
| Actual | centre = 1000·rc. Rate = c·centre + max(0, 1000·s − centre)·\|c\|·(c⁵e + c(1−e)) |
| Quick | base = 200·rc, top = max(1000·s, base), f = 1 − base/top. Rate = c·base / (1 − (\|c\|³e + \|c\|(1−e))·f), with `quickrates_rc_expo` off |

Source: Betaflight 4.5.2 code. All five types were checked against the running firmware at 15 points and agree within 2°/s.

- 5-inch default: Betaflight 4.5's own default (Actual, 70 centre, 670 maximum).
- Air75 default: Betaflight type, RC rate 1.10/1.10/1.20, super rate 0.75/0.75/0.64, expo 0.10. From search extracts of https://whooptool.com/samples/air75ii-freestyle and https://whooptool.com/samples/air65ii-freestyle. RC rate and yaw are ESTIMATE (taken from the Air65 II).

## 5. Network protocol (version 3)

| Channel | Used for | Protection |
|---|---|---|
| TCP, port 7777 | Login, settings, list of pilots, setup, web page | TLS (mbedTLS) |
| UDP, port 7777 | Stick inputs and state | ChaCha20-Poly1305, new keys for every session, sent over TLS |

- Every pilot's own computer flies the own quad, with the same code and in the same steps as offline. Nothing from the network changes it, except a hit by another quad and a new map, lobby or quad.
- Up: about 62 packets per second with the way flown, one sample every 16 ms. Every sample goes out three times; what the server still misses (it says up to where it has all) is sent again, up to 16 s back.
- Down: 62 packets per second (`state_hz`) with the others, each on the clock of its own pilot, so they can be drawn evenly however unevenly the packets came.
- The server checks instead of simulating (`src/server/judge.h`): the clock may not run fast, a flight begins on a platform, places and speeds must fit each other, the change of speed must fit the turning speeds of the motors and the attitude, nothing goes through walls, nothing broken becomes whole. Whoever fails is sent back to the last good place, and the log says why.
- Lap times are taken by the server from those samples, to the millisecond. A lap with lost samples, a slowed clock or doubtful motors does not enter the lists. There is no message with which a game could claim a lap.
- Not caught: a program that really simulates the quad and only steers better than a person, and battery charge.
- A replay of the inputs was considered. It would have to give the same result on Windows and ARM to the last bit, or a lap of 30 s ends elsewhere. Checking each 16 ms with the same physics finds the same cheats without that.
- Drones against drones: the server compares the two ways, works out the push and the damage and tells both once.
- Without a link the pilot flies on. After a second the others pass through the quad, after 10 s the server ends the session, after 15 s the game gives up.
- Client and server compare a checksum of the data files, so both simulate the same quads and maps.

## 6. Security

- Nothing has a default password. On first start the server creates an owner token, its certificate and key with random values. Files are readable by the owner only (mode 0600 on Linux).
- `tokens.json` holds SHA-256 hashes only. Tokens are long random values, so a slow password hash is not needed.
- The certificate is self-signed. The client stores its fingerprint on first contact and refuses a different one. The token is sent only after that check.
- Connection attempts are limited per address (a burst of 20, then one every two seconds). Five failed logins within ten minutes are logged as a block, but a correct token still gets in: pilots behind one router or a VPN share an address, and 256-bit random tokens cannot be guessed at this rate. UDP packets are limited per player.
- Attempts, logins and bans are logged. Tokens are never logged.
- No SSH, shell or separate admin port. The systemd services run without privileges and with a read-only system.
- The relay forwards encrypted data. It holds neither tokens nor keys of the simulator. It has its own secret, so nobody else can register a home server on it.

### Updates

- `VERSION` holds the version. A higher number on the main branch becomes a release after all tests pass, also those on Windows.
- The game reads `update.json` from the newest release over HTTPS, using the certificates and proxy of Windows. It sends nothing about the player.
- The installer has to match the size and SHA-256 in `update.json`, otherwise nothing is changed. This protects against damaged downloads. It does not protect against somebody who controls the GitHub account; that would need signed files.
- The server is not part of public releases or public build results. The board reads a private repository with a read-only token (file mode 0600).

## 7. Laps, guide line and route planner

- A map has several tracks. Checkpoints are openings of the map, points in the air, or your own points recorded in flight. They can be tilted, for dives and loops.
- The guide line first tries the curve a pilot would draw from one opening straight into the next. If something is in the way, the curve is bent round it so that it stays as smooth as possible, and if that fails, A* finds the way and the result is bent into shape. Wanted clearance: 0.9 m (5-inch) or 0.6 m (whoop), less only where an opening is narrower.
- `tests/test_tracks.cpp` checks every track with the 5-inch and the Air75: the room beside the line, the tightest turn, and an autopilot that flies the whole lap with the real physics and flight controller.
- It is planned again when you leave it. Planning runs in the background.

There are five tracks on each of the five maps. The longest line takes about 0.25 s to plan in the container, in the background.

### Laps and freestyle on one map

There is no mode to choose. Free flight is the normal state, a start portal begins its track, and flying away ends them: 2 s when far from the planned line, 4 s when a bit beside it, or when the next checkpoint takes much longer than usual. The distances (15 m, half for whoops) and times are ESTIMATES. Without this, a freestyle flight would drag a running timer along. The track key (T) removes gates, arrows and timer completely, for pilots who fly their own lines through the same objects.

## 8. Controllers

Layouts were read from firmware source, not from tests with a radio.

| Device | Channel order | Source |
|---|---|---|
| EdgeTX over USB (RadioMaster Pocket and others) | CH1 to CH8 = axes 0 to 7 | EdgeTX 2.10 `usbd_hid_joystick.c`, `usbd_desc.c`; https://manual.edgetx.org/color-radios/model-settings/model-setup/usb-joystick |
| ExpressLRS Bluetooth joystick | CH1 CH2 CH5 CH6 CH3 CH4 | ExpressLRS `devBLE.cpp` with ESP32-BLE-Gamepad 0.7.5; https://oscarliang.com/expresslrs-bluetooth-joystick/ |
| Gamepad | Right stick roll and pitch, left stick throttle and yaw | raylib/SDL layout |

OSD layouts follow https://betaflight.com/docs/wiki/configurator/osd-tab and https://oscarliang.com/crosshair.

## 9. HOST_RENDER

The server renders the picture and sends H.264 video to a browser. It is experimental:

- On the Orange Pi 4 Pro (Allwinner A733, PowerVR BXM-4-64) the GPU driver needs the vendor's 5.15 kernel, and users report hangs. Sources: cnx-software, boilingsteam, Armbian forum, Phoronix.
- The worker reports whether it has a real GPU or software rendering.
- It is off by default. Automatic mode picks it only if the server offers it, this PC renders below 30 fps, the round trip is under 40 ms and the connection is faster than 6 Mbit/s, or if the server offers nothing else.

## 10. Milestones

The specification arrived incomplete: sections 10 to 12 and milestones 1 to 7 were missing. Milestones 1 to 7 are therefore my own.

| # | Content | State |
|---|---|---|
| 1 | Physics core, components, tests | done |
| 2 | Betaflight SITL in lockstep | done |
| 3 | Built-in controller matched to SITL | done |
| 4 | Maps, collisions, renderer | done |
| 5 | Client: menus, OSD, controllers, sound | done; no real radio or sound card tested |
| 6 | Damage, water, battery options | done |
| 7 | Laps, rates, custom quads, guide line | done |
| 8 | Server and client split | done, tested with artificial delay and loss |
| 9 | Deployment on the Pi | package and scripts written; not run on a board |
| 10 | Public access: port forwarding and relay | done, tested on one machine; not over the internet |
| 11 | HOST_RENDER on the Pi | worker works with software rendering in the container; not run on a board |
| 12 | Final latency report | open. Needs the measurements marked in [perf.md](perf.md) |

## 11. Third-party software

Photographs, sky and scanned objects of the Abandoned Factory: polyhaven.com, CC0. Letters of its graffiti: Sedgwick Ave Display, Bangers and Rubik Bubbles (OFL), Permanent Marker (Apache 2.0). Lists in `tools/looks/` and `tools/things.py`.

Neon District: photographs and the rooms behind its windows from polyhaven.com, CC0. The letters of its signs are drawn with fonts from Google Fonts under the OFL, named in `tools/neon.py`. All shops and firms on them are invented.

| Software | Licence | Use |
|---|---|---|
| Betaflight 4.5.2 | GPL-3.0 | Flight controller (separate program, with a small lockstep addition in `third_party/betaflight_sitl`) |
| raylib 5.5 | zlib | Window, graphics, audio, input |
| x264 (31e19f9) | GPL-2.0 or later | H.264 pictures of clips saved as videos, Windows only. Built from source by `tools/build_media.sh` |
| FFmpeg 7.1.1 (AAC, MP4 and conversion only) | GPL-2.0 or later in this build | Sound and file of those videos |
| mbedTLS 3.6.8 | Apache-2.0 or GPL-2.0-or-later | TLS and encryption |
| nlohmann/json | MIT | JSON files |
| font8x8 by Daniel Hepper | public domain | OSD font |
| FFmpeg (libavcodec), x264 | LGPL/GPL | HOST_RENDER worker only, from the system |

## 12. Known gaps

- Quads do not collide with each other.
- No RPM filter, dynamic notch or turtle mode.
- When an arm is lost, the inertia stays the same. Under Betaflight a three-armed quad spins at more than 300°/s.
- HOST_RENDER viewers get no simulated radio delay, no guide arrows and no live lap difference.
- Windmill blades do not turn.
- The Windows programs were compiled but not started on Windows.
- The Windows program and installer were tested with Wine only, not on a real Windows PC. They are not signed.
- The server installer was tested with emulated ARM programs and a stand-in for systemd. Betaflight restarts itself once at the start, which that emulation cannot do, so this step was only checked in the ARM core tests.
- Not tested: a real radio, a real GPU, sound output, the Orange Pi, the open internet.
