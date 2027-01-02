# ARKIZA Flight Sim

An FPV quadcopter simulator for Linux and Windows, with a server for a small board such as the Orange Pi 4 Pro.

- Physics at 1 kHz: motor, propeller, battery, drag, prop wash, ground effect and damage are calculated from real component data.
- On Linux the real **Betaflight 4.5.2** firmware flies the quad.
- **Windows uses the built-in controller, not Betaflight SITL.** It follows Betaflight closely (less than 1°/s difference in rotation speed). Online everybody flies with it, on their own computer.
- Five stock quads (GEPRC Vapor X5, DeepSpace Seeker3, BETAFPV Pavo20 Pro II, Air75 II and Meteor75 Pro), your own quads, twelve maps, laps, multiplayer.

Not yet tested: a real Windows PC (only Wine), a real radio, a real GPU, sound output, the Orange Pi, play over the internet. See [docs/decisions.md](docs/decisions.md) for sources and known gaps, [docs/perf.md](docs/perf.md) for measurements.

## Quick start

Get the game from the [newest release](https://github.com/elvira-alec/ARKIZA-FPV-Simulator/releases/latest).

### Windows: the simulator

Double-click `ARKIZA-Flight-Sim-Setup.exe`. It needs no administrator rights, adds Start menu and desktop shortcuts, and works without any server.

- The program is not signed, so Windows may warn: choose "More info", then "Run anyway".
- **Updates:** the game looks for a new version when it starts and offers it. Settings, Updates: ask first, install by themselves, or off.
- Without installing (this one does not update itself): unpack `ARKIZA-Flight-Sim-Portable.zip` completely and start `ARKIZA Flight Sim.exe`.
- To remove it, use Windows Settings, Apps. Your settings and lap times stay.

### In the browser

`tools/build_web.sh` makes `dist/arkiza-web.html`, one file with the whole simulator: offline only, low graphics, keyboard and mouse only. It needs the Emscripten SDK.

### Orange Pi: the server

There is no public download of the server. `tools/package.sh pi` builds `dist/arkiza-server-install.run`. Copy it to the board and run:

```bash
sudo bash arkiza-server-install.run
```

It prints the address and the owner token. Enter both in the game under "Online", then choose "Connect". The game keeps the server in its list; "Remove" takes it off.

- **Updates** come from a private repository. Store a GitHub token that may only read it, once: `sudo arkiza-update --token`. Then `sudo arkiza-update` installs a new version, and `sudo arkiza-update --auto on` does that every night. Pilots who are online get a message a few seconds before, and their game connects again by itself.
- For play from outside your home, see the section about the server below.

### Linux desktop (optional)

Build it with `tools/package.sh linux`, then:

```bash
tar xzf fpvsim-linux-x86_64.tar.gz
```

```bash
fpvsim-linux-x86_64/fpvsim
```

- `./install.sh` in that folder adds a menu entry for your user. `./install.sh --remove` removes it.
- There may also be a single-file version: `fpvsim-x86_64.AppImage`. Make it executable and start it.
- You need OpenGL 3.3 and a system with glibc 2.31 or newer (Ubuntu 20.04, Debian 11 or later).

### First flight

1. Plug in your controller and choose "FLY". Without a controller, first change "Fly with".
2. Pull the throttle all the way down once. After 3, 2, 1 the motors run and you can go. After a landing, or when the quad is stuck, the motors stop by themselves with the throttle down. Throttle up and down again starts them.
3. The mode switch, or G on the keyboard, changes the flight mode. Angle mode levels itself and is the easiest start.
4. Press R for a new quad.

### Flying with others

"Online" on the first screen shows the lobbies of your server as cards: a picture of the map, how many pilots are there, the number of tracks, whether drones collide and who opened it. Up to 10 pilots share a lobby and its map.

- **Quick join** goes where most people are. When every lobby is full, a new one opens.
- **Start this lobby** opens your own on the map you chose. Others see it in their list. Only you can move it to another map.
- **Drones collide** decides whether pilots in a lobby you open can hit each other. You can change it later from the same menu. The main lobby follows `"collisions"` in `server.json`. After a reset you pass through others until you are clear of them.
- The list renews itself every 10 seconds. The round arrow at the top right (or F5) does it at once.
- Change the lobby in flight with Esc, Lobbies.
- Every pilot has a colour, on the quad, on the faint trail behind it and on the leaderboard. A small list on the right always shows everybody in your lobby. While you fly a track it also shows their best laps there, and on the left the three fastest pilots of today, this week and all time (kept by the server in `records.json`, by pilot name, for all drones together; days change at midnight on the server). Trails, names and the list can be turned off under Settings, Online, More options.

## Controls

A controller is found as soon as you plug it in. Every function can be changed under "Controls", to keys, sticks, switches or buttons.
The flying keys below work only while "Fly with" is set to "arrows and WASD" and no controller is plugged in.

| Function | Keyboard | Xbox controller and other gamepads |
|---|---|---|
| Roll, pitch | Arrow keys | Right stick |
| Throttle, yaw | W/S, A/D | Left stick |
| Flight mode | G | B |
| Reset (new quad) | R | X |
| Change view | V | Y |
| Set checkpoint | M | RB |
| Track on/off | T | View button |
| Analogue static on/off | C | |
| Pause menu | P or Esc | Menu button |
| Menus | Arrows, Enter, Esc | D-pad or left stick, A, B |
| Save the last seconds as a clip | B | LB |
| Full screen | F11 | |
| Camera tilt | Page Up/Down, or Up/Down arrows while a controller flies | |

- **Gamepad throttle:** the middle of the left stick is zero, all the way up is full throttle.
- **Xbox 360 wireless:** plug in the PC receiver, switch the controller on and pair it. That also works while the game is running.
- **Two controllers:** the one you move or press in the menu flies.
- **Layouts:** Settings, Controls, Keyboard shows all keys as a picture. Choose a layout there, or click a key and give it another task. "WASD, space, arrows" needs no mouse: WASD tilts, SPACE is the throttle, the left and right arrows turn.
- **WASD and mouse:** change "Fly with" on the first screen or under Settings, Controls. WASD tilts like the right stick, moving the mouse left and right turns, SPACE is the throttle. Letting go of SPACE cuts the throttle. "Letting go of throttle" can also be set to sink slowly, which is easier.
- **Your own keys:** Settings, Controls, Assign keys. Click a line, then press the new key, button or switch: it replaces what was there. The small **+** adds one more instead. Delete removes them. Each controller and each keyboard style keeps its own set.
- **Camera tilt** is saved for each quad.
- **Arming by hand:** Settings, Controls, Arming. Left stick down and right starts the motors, down and left stops them, as on a Betaflight quad without an arm switch. A landing no longer stops them then. Key X, or a switch or button you assign, does both, also with automatic arming.
- **Reset** can be put on a switch or button. To be back in the air at once, turn off "Countdown after a reset" (Settings, Damage, battery, wind, More options).
- **Drift:** during the countdown the game learns where your sticks rest, so leave them alone until GO.

### RadioMaster Pocket and other EdgeTX radios, by USB

1. Turn the radio on and connect it by USB.
2. Choose **USB Joystick** on the radio.
3. Open "Controls" in the simulator. Channels 1 to 4 are roll, pitch, throttle, yaw; channel 6 changes the mode.
4. If a stick does the wrong thing, choose "Set up step by step" and follow the text for each channel.

If a switch does nothing, check that it is assigned to a channel in the radio's mixer.

### ExpressLRS by Bluetooth

1. On the radio, open the ExpressLRS Lua script and start **BLE Joystick**.
2. Pair it with the computer like any Bluetooth device.
3. The simulator recognises its channel order. USB has less delay, so prefer it if you can.

### Calibration

"Controls", "Calibrate sticks":

1. Move both sticks around their full edge and flip every switch. Press Enter.
2. Let go, put the throttle all the way down, wait a moment. Press Enter.
3. Check that every bar follows its stick.

For a gamepad whose throttle stick springs back, set "Throttle" to "zero at stick centre".

### Controller not found?

Set "Fly with" on the first screen to "controller", or just move the sticks of the radio. A radio has to be in USB joystick mode. If it still does not fly, Settings, "Report a problem" writes a file that says what Windows and the game see.

## Clips

B (LB on a gamepad) saves the last 30 seconds of the flight, 10 to 120 under "Clips" in the menu. A clip is not a video: it keeps where the drones were and how they turned, a few kilobytes, and the game draws it again when you watch it, with today's graphics settings, from the cockpit, behind or beside, slower or faster.

**As a video:** press E while a clip runs, or choose "Save as video" on the clip page. The game draws it on your computer and writes an MP4 with sound into `Videos/ARKIZA Flight Sim`. Size (720p to 4K), pictures per second, quality, graphics level, look of the map, camera and speed are your choice, and the page says how long your computer will need. The drone stays the one that was flown.

## Report a problem

Settings, "Report a problem" puts the logs of this run and the one before, and the note of the last crash, into `ARKIZA-report.txt` and opens its folder. Nothing is sent by itself. Tokens, the server address and your pilot name are left out.

## Laps and checkpoints

There is no race mode to choose. You load a map and fly.

- **Free flight** is the normal state: no timer, no arrows. Every map has several tracks, and a white dot marks the start portal of each. The dots are visible through walls. Look at one to read its name.
- **Fly through a start portal** and that track begins: timer, arrows and checkpoints appear, the other portals disappear. Laps run one after another without stopping.
- **Fly away from the track** and after 2 to 4 seconds you are back in free flight and see all portals again. Your best lap is kept. A crash also ends the lap.
- **Press T** (or a switch you choose under "Controls") to turn the track off completely, so nothing can start by accident. The choice is remembered.

The pause menu also changes the drone, and offline the map.
In the pause menu, "Track" chooses between the tracks of the map, your own course, and off.

- **Timer** at the top: green when you are ahead, red when behind. It compares with your best lap or the lap before.
- **Ghost:** the lap you compare with flies along as a pale drone and leaves the start gate when your time begins. Pause, Track and laps switches it off.
- **Sounds** of the countdown and the gates: eight sets under Settings, Sound. Each gate of a lap is a step higher, up to a chord at the finish.
- **Checkpoints** are bright green panes. Speed and split time appear as you pass.
- **Guide arrows** (off, small, medium, large) show a flyable line to the next checkpoint and on to the ones after it.
- **Your own course:** choose "Record my own course", fly, and press M at each checkpoint. The first one is the start line. Fly through it again to finish the course. It is saved per map.
- God mode and slow motion do not set records.

## Your own quads

"Quad and parts" changes frame, motor, motor KV, propeller, battery, ESC, extra weight, camera tilt and rates. Changing a stock quad makes a copy. Parts that do not fit are explained on the screen. Your quads also work online.

## Rates, with Betaflight import and export

All five Betaflight rates types are supported. Each quad remembers its own profile.

- **Import:** run `diff` or `dump` in the Betaflight CLI, copy the text, and choose "Import from clipboard". Or drop a text file on the Rates screen.
- **Export:** copies the commands to the clipboard and saves a file in the `rates` folder next to your settings. Paste them into the Betaflight CLI and type `save`.

Only rates are imported, not PIDs or filters.

## Settings

**Flight and damage** (offline; a server uses its own rules):

- Damage strength, or none. Propellers chip, arms crack and break off. Very hard crashes destroy the quad.
- God mode: nothing breaks, and water does not kill the quad. Without it, landing in water loses the quad.
- Battery: drain speed, wear, winter flying, voltage sag.
- Wind, slow motion, radio delay, automatic new quad after a crash.

**Camera and OSD:** field of view (50 to 130°), video static (only when damaged, off, always), picture shape, OSD layout (classic, minimal, racing, everything, off), centre pointer (8 kinds), horizon, colour, text size, area, damage picture, stick inputs, units.

Settings are stored in `~/.config/fpvsim/client.json` (Linux) or `%APPDATA%\fpvsim\client.json` (Windows). This file also contains your server token, so do not share it.

## Graphics

Settings > Graphics has seven levels and your own choice. A new choice loads once, when you leave the menu. A level sets every graphics setting at once. Change one of them and it becomes "custom". They change only the picture, never the physics.

| Preset | What it is |
|---|---|
| Low | The simple low-poly look. Runs almost anywhere. The server-side video mode always uses it. |
| Medium | Default. Soft shadows, bounce light, ambient occlusion, relief, fractal trees, grass, reflections. |
| High | Adds light shafts, turbulent water, finer textures, denser grass, more particles. |
| Super | Volumetric clouds, real shadow penumbra, finest settings. For a strong graphics card. |
| Ultra | The realistic look: natural colours, weathered walls, camera-like light, a little lens and grain. Same models, a small step more work than Super. |
| Extreme | Ray traced shadows, mirrors and close light, wet ground, mist, cloud shadows. Only for the strongest graphics cards. |
| Extreme performance | Ultra, painted once while a photographed map loads, then much lighter to fly. On all other maps like High. |
| Custom | Chosen automatically as soon as you change a single effect. |

**Look** is a separate setting and works with every level: *realistic* shows photographs and natural light, *game* shows simple painted surfaces and clear colours. It is the same for physics and other pilots. The five original maps always have the game look; their realistic versions are the maps with a 2. Neon District is always realistic. `--look game` or `--look real` sets it at the start.

Every effect has its own switch, under Light and shadow, Surfaces and nature, or Picture:

- **Light:** soft shadows (Poisson disk sampling), global illumination, ambient occlusion, volumetric light, subsurface scattering
- **Surfaces:** procedural textures, displacement, texture splatting, edge wear, alpha masks
- **Nature:** fractal trees, grass, wind, flow map water with turbulence, planar reflections, particles
- **Picture:** clouds, glow, exposure, sharpening, motion blur, lens effects, edge smoothing, render resolution up to 200%

Until you choose a preset yourself, the game goes one level down when it stays below 40 frames per second.
If the graphics driver cannot run the enhanced renderer (OpenGL 3.3), the game uses Low and says so.
`--graphics 0` to `3` starts with Low to Super, `5` with Ultra, `6` with Extreme, `7` with Extreme performance.

**The graphics card that matters is the one in your own computer.** In the normal mode the Orange Pi only runs the physics.

The enhanced renderer has been tested with a software OpenGL driver only. Its speed on real graphics cards is not measured.

### FPV goggles and display glasses

Whatever the computer sees as a monitor works. Plug it in and choose it under Settings, Graphics, "Screen or goggles". The
simulator then opens on it whenever it is connected, also when you plug it in later.

| Device | How |
|---|---|
| FPV goggles with an HDMI input | HDMI cable. For a 4:3 screen, set the picture shape under Camera and OSD to 4:3 |
| Display glasses that act as a monitor (Xreal, Viture, Rokid) | USB-C cable, in a USB-C port that carries video. Use their normal 2D mode |
| Meta Quest | A program that shows the computer's screen in the headset. The simulator is a big flat screen there, not VR |
| DJI Goggles N3 | Not officially: they have no HDMI input. The free [OpenN3Display](https://github.com/nitinbngowda/OpenN3Display) sends the Windows screen to them by USB, on firmware 01.00.0900 only and at your own risk |
| DJI Goggles 2 and Integra | The free [Goggles Bridge](https://github.com/Ammaar-Alam/goggles-bridge) sends the screen to them by USB |
| Meta Ray-Ban Display, Google's glasses | No: we know of no way to use them as a monitor for a computer |

None of these has been tried with this simulator and the real device yet. The programs for the DJI goggles are not ours.

## Server on the Orange Pi

The quick way is `sudo bash arkiza-server-install.run`. To do the same by hand, copy `fpvsim-server-aarch64.tar.gz` to the board (64-bit Linux), then:

```bash
tar xzf fpvsim-server-aarch64.tar.gz && cd fpvsim-server-aarch64
```

```bash
./pi_bench.sh
```

```bash
sudo ./install_server.sh
```

- The benchmark comes first, because it needs the board idle. It tells you whether the board keeps up at 1 kHz.
- The installer creates a service, puts the physics on the fastest core and prints the **owner token**.
- In the client, open "Online", enter address and token, then choose "Connect" (for another port than 7777 write it behind the address, `host:port`).
- On the first connection the client shows the server's fingerprint. Compare it with the one in the server log.

Useful commands on the board:

```bash
journalctl -u fpvsim-server -f
```

```bash
sudo -u fpvsim /opt/fpvsim/fpv_server --config /etc/fpvsim/server.json --add-token anna
```

```bash
sudo -u fpvsim /opt/fpvsim/fpv_server --config /etc/fpvsim/server.json --revoke-token anna
```

```bash
sudo systemctl restart fpvsim-server
```

Give every pilot their own token, so you can remove one without affecting the others. Restart the service after adding or removing one.
Map, damage, wind and other rules are in `/etc/fpvsim/server.json`. Restart the service after a change.

Client and server need the same version, because they compare their data files.

A server also runs on a PC: start `fpv_server` in its folder. It writes `server.json` and `owner.token` there on first start.

## Playing over the internet

### Option A: port forwarding

Lowest delay, but players see your home address.

1. Give the board a fixed address in your router.
2. Forward port **7777, TCP and UDP**, to the board. Forward nothing else, and **never SSH**.
3. If your home address changes, set up dynamic DNS in the router and give players that name.

This does not work if your provider shares one IPv4 address between customers (CGNAT). Use the relay then.

### Option B: relay

A small cloud server forwards the traffic. Players need nothing but the game, your home address stays hidden and you open no port at home. This also works behind a phone hotspot. The way through the cloud adds delay, so pick a location near you.

1. Rent the smallest Linux server with a public IPv4 address, for example Ubuntu. Allow incoming TCP and UDP on ports 7777 and 7778 on the provider's page.
2. Copy `arkiza-relay-install.run` (next to the board's installer) to it and run it. It prints a secret.

   ```bash
   sudo bash arkiza-relay-install.run
   ```

3. On the board, with the address of the cloud server. It asks for the secret and tells you when it is connected.

   ```bash
   sudo arkiza-online ADDRESS
   ```

4. Make a token for every other pilot:

   ```bash
   sudo arkiza-online --invite anna
   ```

5. Everybody enters the address of the cloud server and their own token in the game under "Online".

The relay cannot read the traffic. Login and flight data stay encrypted between player and home server.

## Rendering modes

- **CLIENT_RENDER** (normal): your computer draws the picture and flies your quad, exactly as offline. A bad connection never touches your own flight, only the others move less smoothly. The server checks every flight, times the laps and decides when drones hit each other.
- **HOST_RENDER (experimental):** the server draws the picture and sends video to a browser, for computers without a usable GPU. It is off by default and needs a working GPU driver on the server. In software it managed about 16 fps on the test machine.

To try it on the board: run `./build_worker.sh`, then `sudo ./install_server.sh`, set `modes.host_render` to `true` and restart. Then open `https://<server>:7777` in a browser. The browser warns about the self-signed certificate; compare the fingerprint before you continue.

"Picture is drawn by: automatic" picks HOST_RENDER only if your PC is too slow and the connection is good enough.

## Latency, honestly

- In CLIENT_RENDER your own quad does not wait for the network. Even with 150 ms round trip the controls stay direct.
- Internet play is still **not like LAN**. Other pilots appear slightly in the past, and collisions can be corrected after a round trip. The worse the connection, the more you notice it.
- In HOST_RENDER you feel the whole round trip plus encoding and decoding in every movement.
- For the lowest delay: radio by USB, vertical sync off, a high refresh rate monitor, network cable instead of Wi-Fi.
- Total delay from stick to screen has not been measured. [docs/perf.md](docs/perf.md) lists what has.

## Security

- No default passwords. Tokens, certificate and relay secret are generated on first start.
- Login and settings use TLS, flight data is encrypted with keys that change every session.
- The client remembers the server's fingerprint and refuses to send your token if it changes.
- Connection attempts are logged and limited. Failed logins are logged with the length of the token, never the token. A correct token always gets in, so one pilot with a wrong token cannot lock out others behind the same address.
- Move `owner.token` to your client, then delete it from the server.
- Only port 7777 has to be reachable. For remote maintenance use a VPN, not a public SSH port.

## Build from source

Needed: CMake, a C++17 compiler, git, and on Linux the X11 and OpenGL headers. The first configure downloads raylib and mbedTLS.

```bash
sudo apt install cmake g++ git libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev
```

```bash
cmake -S . -B build/x64 && cmake --build build/x64 -j
```

```bash
tools/build_sitl.sh
```

```bash
build/x64/fpv_client
```

- `tools/build_sitl.sh` downloads and builds Betaflight. Without it the built-in controller flies.
- Server only: add `-DFPV_CLIENT=OFF`.
- All packages: `tools/package.sh all`. The top of the script lists what it needs.

Tests:

```bash
build/x64/test_core data build/betaflight_sitl
```

```bash
tests/net_test.sh build/x64
tests/lobby_test.sh build/x64
```

To make it fly more like another simulator or your real quad, see [docs/tuning.md](docs/tuning.md).

## Licence

GPL-3.0, see [LICENSE](LICENSE). Third-party software is listed in [docs/decisions.md](docs/decisions.md#11-third-party-software).
