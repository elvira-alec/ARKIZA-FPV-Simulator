# Matching another simulator

You can bring this simulator closer to one you know (Velocidrone, for example) without looking inside it.
Fly a few fixed manoeuvres there, write down the numbers, compare them with the numbers here, and change the matching field.
Nothing from the other program is copied. You only measure how it flies.

Another simulator is not the truth either. If you have a real quad with a blackbox or GPS log, match that instead.

## 1. Set up a fair comparison

- Use the closest quad: 5-inch, 6S, about 600 g with battery, 5.1-inch tri-blade props, 1950 KV. Or the Air75 class whoop.
- Use the same rates in both (Rates screen, import from Betaflight text). Rates change how it feels, not how it flies.
- No wind, full battery, no damage.
- Record the screen with the other simulator's OSD showing speed, altitude and time, then step through the video. At 60 fps the timing error is about 17 ms.
- Fly each manoeuvre at least three times and take the average.

## 2. Manoeuvres and the numbers here

Print the current numbers with (Betaflight SITL is optional):

```bash
build/x64/fpv_flighttest data build/betaflight_sitl
```

| Manoeuvre | How to fly it | 5-inch 6S | Air75 II | 3-inch 3S |
|---|---|---|---|---|
| Hover throttle | Hold still, read throttle | 13.5 % | 22.2 % | 19.8 % |
| Punch-out height | Hover, full throttle, height gained after 1 s | 27.0 m | 9.5 m | 12.3 m |
| Punch-out speed | Same, climb speed after 1 s | 40.0 m/s | 14.9 m/s | 17.5 m/s |
| Top speed | Full throttle at 78° tilt until speed is steady | 155 km/h | 68 km/h | 73 km/h |
| Long fall | Level, zero throttle for 12 s, sink speed | 15.3 m/s | 10.8 m/s | 13.5 m/s |
| Roll step | Full stick roll (667°/s here), time to 50 % / 90 % | 16 / 43 ms | 18 / 38 ms | 16 / 45 ms |

Throttle cut from a level hover in angle mode, sticks centred:

| Time after cut | 5-inch drop | 5-inch sink speed | Air75 drop | Air75 sink speed | No air at all |
|---|---|---|---|---|---|
| 0.5 s | 0.89 m | 3.6 m/s | 0.97 m | 4.1 m/s | 1.23 m |
| 1.0 s | 3.51 m | 6.7 m/s | 3.89 m | 7.3 m/s | 4.91 m |
| 1.5 s | 7.54 m | 9.3 m/s | 8.08 m | 9.2 m/s | 11.04 m |
| 2.0 s | 12.70 m | 11.2 m/s | 12.93 m | 10.1 m/s | 19.62 m |

Coast-down: fly level, cut the throttle, keep the quad level, read forward speed.

| Time after cut | 5-inch from 79 km/h | Air75 from 29 km/h |
|---|---|---|
| 0.5 s | 69 km/h | 24 km/h |
| 1.0 s | 62 km/h | 21 km/h |
| 1.5 s | 55 km/h | 18 km/h |
| 2.0 s | 49 km/h | 16 km/h |

The quad falls more slowly than in a vacuum because the propellers keep turning at idle and the body has drag.

The throttle-cut and coast-down numbers come from a one-off measurement. `fpv_flighttest` does not print them, so repeat them in the client after a change (the OSD shows speed and altitude).

## 3. What to change

All values are in `tools/gen_data.py`. Work from top to bottom, because later rows depend on earlier ones.

| The other simulator... | Change | Direction |
|---|---|---|
| hovers at more throttle | masses (`frames`, `batteries`, quad `extras`), then prop `ct0` | more mass or less `ct0` |
| climbs faster | prop `ct0`, motor `r_eff_mohm`, battery `ir_mohm_cell` | more `ct0`, less resistance |
| climbs equally at first, then faster | prop `j0` (airspeed at which thrust reaches zero) or `pitch_in` | higher |
| has a higher top speed | frame `cda_m2` first two values (front, side), then prop `j0` | lower drag, higher `j0` |
| falls faster after a throttle cut | frame `cda_m2` third value (seen from above), total mass | lower drag, more mass |
| slows down sooner when coasting | frame `cda_m2` first two values | higher |
| drains the battery faster | prop `cp0` | higher |
| sags more | battery `ir_mohm_cell` | higher |
| reacts to throttle more slowly | prop `mass_g`, motor `mass_g` (they set rotor inertia) | higher |
| rotates more lazily | positions and masses in quad `extras`, battery position | further out, heavier |

Two warnings:

- Top speed depends on both drag and `j0`. Use the coast-down to set drag first (no thrust involved), then use top speed to set `j0`.
- `j0` is calculated from `pitch_in`. For a direct change, edit the formula in the function `P`.

If only the stick feel differs, change rates or PIDs, not the physics.

## 4. Apply and check

```bash
python3 tools/gen_data.py
```

```bash
build/x64/fpv_flighttest data build/betaflight_sitl
```

```bash
build/x64/test_core data build/betaflight_sitl
```

- Change one field at a time, about half of the difference you want.
- `test_core` compares the 5-inch motor and prop with T-Motor's published thrust table. If it fails after a change to `ct0`, `cp0` or `r_eff_mohm`, you have moved away from real bench data. That can be right for matching a game, but it is no longer the real motor.
- Online, the client and server compare a checksum of the data, so copy the changed `data` folder to the server too.
- Fields listed under `estimate` are the best ones to change first, because they have no source to contradict. The drag values, propeller `cp0` and battery resistance matter most.
