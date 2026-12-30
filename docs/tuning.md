# Matching another simulator

You can bring this simulator closer to one you know (Velocidrone, for example) without looking inside it.
Fly a few fixed manoeuvres there, write down the numbers, compare them with the numbers here, and change the matching field.
Nothing from the other program is copied. You only measure how it flies.

Another simulator is not the truth either. If you have a real quad with a blackbox or GPS log, match that instead: [blackbox.md](blackbox.md).

## 1. Set up a fair comparison

- Use the closest quad: 5-inch, 6S, about 650 g with battery, 5-inch tri-blade props, 1700 KV. Or the Air75 class whoop.
- Use the same rates in both (Rates screen, import from Betaflight text). Rates change how it feels, not how it flies.
- No wind, full battery, no damage.
- Record the screen with the other simulator's OSD showing speed, altitude and time, then step through the video. At 60 fps the timing error is about 17 ms.
- Fly each manoeuvre at least three times and take the average.

## 2. Manoeuvres and the numbers here

Print the current numbers with (Betaflight SITL is optional):

```bash
build/x64/fpv_flighttest data build/betaflight_sitl
```

| Manoeuvre | How to fly it | Vapor X5 | Air75 II | Seeker3 |
|---|---|---|---|---|
| Hover throttle | Hold still, read throttle | 20.8 % | 30.6 % | 19.4 % |
| Punch-out height | Hover, full throttle, height gained after 1 s | 17.1 m | 8.1 m | 18.6 m |
| Punch-out speed | Same, climb speed after 1 s | 28.2 m/s | 13.3 m/s | 30.6 m/s |
| Top speed | Full throttle, level flight at the steepest tilt that holds the height | 128 km/h | 67 km/h | 145 km/h |
| Long fall | Level, zero throttle for 12 s, sink speed | 17.7 m/s | 11.5 m/s | 18.4 m/s |
| Roll step | Full stick roll (667°/s here), time to 50 % / 90 % | 22 / 45 ms | 20 / 39 ms | 15 / 42 ms |

Throttle cut from a level hover in angle mode, sticks centred:

| Time after cut | 5-inch drop | 5-inch sink speed | Air75 drop | Air75 sink speed | No air at all |
|---|---|---|---|---|---|
| 0.5 s | 1.07 m | 4.4 m/s | 0.98 m | 4.1 m/s | 1.23 m |
| 1.0 s | 4.30 m | 8.4 m/s | 3.93 m | 7.5 m/s | 4.91 m |
| 1.5 s | 9.34 m | 11.6 m/s | 8.23 m | 9.5 m/s | 11.04 m |
| 2.0 s | 15.77 m | 14.0 m/s | 13.27 m | 10.5 m/s | 19.62 m |

Coast-down: fly level, cut the throttle, keep the quad level, read forward speed.

| Time after cut | 5-inch from 79 km/h | Air75 from 29 km/h |
|---|---|---|
| 0.5 s | 71 km/h | 22 km/h |
| 1.0 s | 65 km/h | 18 km/h |
| 1.5 s | 60 km/h | 15 km/h |
| 2.0 s | 55 km/h | 13 km/h |

The quad falls more slowly than in a vacuum because the propellers keep turning at idle and the body has drag.

The throttle-cut and coast-down numbers come from a one-off measurement of an earlier version with another 5-inch (TBS Source One V6). `fpv_flighttest` does not print them, so repeat them in the client after a change (the OSD shows speed and altitude).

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
