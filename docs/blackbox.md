# The engine against real flight logs

Every number here comes from a comparison with recorded flights or with the table of a maker. Where there is no log, it says so.

## Compare your own drone

```bash
build/x64/fpv_logfit data freestyle5 LOG00001.BFL mass=655 kv=1960 poles=14
```

- `freestyle5` is the Vapor X5, `light3` the Seeker3, `air75` the Air75 II. Other parts: `motor=`, `prop=`, `battery=`, `frame=` with ids from `data/components.json`.
- `mass=` is the weight with battery in grams. `poles=` is 14 for most 5-inch motors and 12 for most whoops.
- A `.BFL` or `.BBL` file needs `blackbox_decode` from https://github.com/betaflight/blackbox-tools in the PATH, or its place in `BLACKBOX_DECODE`. The `.csv` it writes works directly.
- The engine gets the motor commands and the voltage of the log and has to reach the same motor speed. Blocks of 10 seconds take turns: one is used for the fit, the next only for the check. Trust the line "blocks held back".
- The printed numbers go into `data/components.json` (`kv`, `r_eff_mohm`, `cp0`, `ct0`, `ir_mohm_cell`; new and optional: `rotor_inertia_gcm2`) and into `tools/gen_data.py`.
- Without a calibrated current sensor only products are certain: resistance x torque and resistance x inertia.

### What to record

Betaflight 4.4 or newer:

```
set dshot_bidir = ON
set motor_poles = 14        # count the magnets of the bell
set blackbox_sample_rate = 1/2   # at least 1 kHz
set blackbox_high_resolution = ON
set thrust_linear = 0
set vbat_sag_compensation = 0
set acc_lpf_hz = 50
```

Log all fields (RPM, unfiltered gyro, accelerometer, battery, motors, setpoint, GPS where there is one). Before the flight check the voltage with a multimeter. After charging, compare the mAh with the OSD and correct the current scale.

Write down: weight with and without battery, KV, propeller, battery with age, distance between motors, height of the battery, air temperature.

Fly, without wind, two or three packs:

1. hover for 20 s, three times during the pack
2. five full-throttle climbs of 1 to 2 s from a hover, each ended with the stick straight to zero for 1 s
3. three long falls, level, sticks centred, throttle zero
4. full-stick steps in roll, pitch and yaw, ten each
5. long straight passes at half and full throttle in both directions, with GPS
6. split-S and dives with a hard recovery

## Sources

| Quad | What is known | Recorded | Licence |
|---|---|---|---|
| Racing quad of [TII drone-racing-dataset](https://github.com/tii-racing/drone-racing-dataset) | T-Motor F60 Pro V 2020KV, T5147, Tattu R-Line 1400 6S. Weight not published | Motion capture, IMU, voltage, motor commands at 100 Hz | CC BY 4.0 |
| [Apex 5](https://github.com/c0debreaker/5inch-apex-rcinpower-bblogs) | RCINPower 2207 1860KV, HQ 5x4.3x3, 6S. Weight and pack not stated | 2 kHz gyro, voltage, current. RPM read from the gyro spectrum | None: not in this repository |
| [Mark4](https://github.com/PawelKwiat8/5-inch-FPV-drone_filters_and_PID-tuning) | 2205 2300KV, 5140x3, 4S 1500 | RPM and gyro at 2 kHz, no voltage | None: not in this repository |
| [3.5-inch "VX3.5"](https://github.com/eddycek/fpvpidlab) | 4S, SpeedyBee F405 Mini. Motor, propeller and weight not stated | RPM, voltage, current, accelerometer, barometer at 1 kHz | GPL-3.0 |

**No log of a GEPRC Vapor X5, a DeepSpace Seeker3 or a BETAFPV Air75 II was found, and none of any 1S whoop with known parts.** The 5-inch and the 3-inch are fitted to logs of their class, the whoop is not checked against any log.

## Results

"Before" is the engine of version 1.0.17. "Held back" logs were not used to choose a number.

| Quantity | Before | Now |
|---|---|---|
| Motor speed at a given throttle, Apex 5, three logs used | 11 to 12 % rms | 2.1 to 2.2 % |
| The same, two logs held back | 11.9 and 14.7 % | 2.5 and 4.2 % |
| Motor speed over time, Mark4, three logs, one free voltage each | 3.2 / 5.4 / 3.7 % | 2.2 / 3.4 / 2.6 % |
| Up and down force, TII, five flights held back | 2.03 m/s2 | 1.56 m/s2 |
| Current, 3.5-inch, engine fitted to RPM only, log / engine | 0.70 | 0.88 |
| Force of idling propellers while climbing or sinking (-7 to +11 m/s), 3.5-inch | not compared | 0.04 to 0.05 g rms |

### Does it float?

23 throttle cuts of the 3.5-inch, middle value, against the engine fitted to the RPM of that quad:

| Time after the cut | 20 ms | 50 ms | 100 ms | 200 ms |
|---|---|---|---|---|
| Motor speed left, log | 0.63 | 0.44 | 0.30 | 0.27 |
| Motor speed left, engine | 0.69 | 0.48 | 0.31 | 0.26 |

In the logs the accelerometer shows no upward force 50 to 100 ms after a cut from a climb. Idling propellers carry 0.11 g in still air and 0.27 to 0.30 g while sinking at 4 to 6 m/s. A real quad therefore does not fall like a stone either. The engine gives 0.11 g and 0.21 to 0.25 g, so it falls slightly faster than the log. `tests/test_core.cpp` guards these numbers for all drones.

### Prop wash and rough air

Gyro minus setpoint in roll and pitch, 10 to 80 Hz, rms in deg/s, middle value. "Cut": 40 to 400 ms after the throttle comes back from
at least 0.3 s below 12 %. The engine flew cuts of 0.35 to 0.85 s from hover and from forward flight.

| | Steady flight, logs | Before | Now | After a cut, logs | Before | Now |
|---|---|---|---|---|---|---|
| 5-inch (Apex 5: 28 cuts in two logs) | 0.7 and 1.1 | 0.1 | 0.7 | 3.5 and 3.2 | 8.0 | 4.4 |
| 3.5-inch (38 cuts in four logs), engine: Seeker3 | 0.7 to 1.5 | 0.1 | 0.9 | 4.9 to 7.1 | 7.5 | 5.3 |
| Whoop, eight logs | 1.1 to 2.0 | 0.1 | 1.6 | none | 21.9 | 11.5 |

### Whoop with the two-blade propeller

| | Real | Before | Now |
|---|---|---|---|
| Meteor75, about 37 g (33 to 41): motor speed in a hover | 24 500 rpm | 27 200 | 24 800 |
| The same: motor output in a hover, middle value of five 75 mm logs | 44.5 % | 53 % | 47 % |
| First Air75, 450 and 550 mAh: throttle stick in a hover | 31 and 33 % | 36 and 37 % | 32 and 33 % |

The Meteor75 values were read from public Betaflight logs by the authors of Propwash FPV and are quoted from their documentation (docs/tools/blackbox-calibration.md, Copyright (c) 2026 lardtom, MIT License). The logs themselves could not be downloaded here. The Air75 values are from [a review](https://oscarliang.com/betafpv-air75/). Only the thrust coefficient was changed, for the motor speed. The weight of the Meteor75 is an ESTIMATE.

### Pavo20 Pro II, 4S with the DJI O4 Pro

No public Betaflight log of this drone was found, so it was set against the load curve of its maker, measured battery discharges and the figures of [a review](https://oscarliang.com/betafpv-pavo20-pro-ii-4s/). `fpv_flighttest` prints the flight figures again.

| | Real | Here |
|---|---|---|
| Weight without and with the 580 mAh pack | 113.3 and 168.3 g | the same |
| Motor on the stand at 16 V, full throttle | 228 g, 7.72 A | 233 g, 7.8 A |
| The same at 50 % | 81 g, 2.00 A | 73 g, 1.8 A |
| LAVA II 580 at 10 A after 100, 300 and 500 mAh | 15.88, 14.88, 14.40 V | 15.80, 14.87, 14.27 V |
| Throttle stick in a hover, factory throttle curve | about 28 % | 27.7 % |
| Top speed | about 100 km/h (the estimate of the review) | 105 km/h |
| Time in the air, hovering | 8.5 min (maker) | 7.7 min |

The drag was chosen for the top speed and the losses at part throttle (`ripple_a`) for the load curve. The propellers hang below the plate and blow freely, so they keep 92 % of the thrust of the stand, like an open quad, an ESTIMATE that fits the hover. The rest follows from the parts. PIDs, filters and throttle curve are those of the maker's file, in the built-in controller too. **Not checked with a log:** how fast the motors spool up, prop wash and drag when falling. A log of a real one settles these: `fpv_logfit`.

Two PID tunes, both read from the Betaflight screens of a video review of the 4S: how the drone came, and what the reviewer tuned with PID Toolbox. The filters of the second were not shown, so it has those of the first (ASSUMPTION). Body rates while nothing is asked for, built-in controller (Betaflight SITL gives the same within 0.5 deg/s):

| | factory | video review |
|---|---|---|
| throttle cut after 0.7 s at full, rms / peak | 10.5 / 25 deg/s | 4.6 / 12 deg/s |
| full fall, then 70 % throttle, rms / peak | 8.1 / 28 deg/s | 5.5 / 17 deg/s |
| full roll step: 90 % after, overshoot | 37 ms, none | 51 ms, 14 deg/s |
| full pitch step: 90 % after, overshoot | 44 ms, none | 60 ms, 25 deg/s |

### Air left behind

Nine TII flights with motion capture, the engine at the recorded places: the drones are in their own trail 2 % of the time at most. Over a whole flight the error of the up and down force stays the same. In the few moments inside the trail it is slightly larger in four flights and smaller in one, so no log confirms the trail yet. After a throttle cut the 5-inch shakes with 4.4 deg/s as before, the Seeker3 with 5.6 (5.3 before, logs 4.9 to 7.1).

## What changed in the engine because of the logs

- **Duty.** A running motor gets 1.5 % more duty than DShot asks for. Not applied to 1S. Logs of four quads say 1.4 to 2.0 %, the TII quad fits best without it.
- **No-load current.** Only 0.3 of it brakes the shaft. Not applied to 1S.
- **Resistance.** In flight 0.7 of the bench value, which comes from a hot motor. Not applied to 1S.
- **Rotor inertia.** Raised by the same factor, because logs with RPM fix resistance times inertia.
- **Propeller in moving air.** Blade element and momentum theory: more thrust in fast flight, less when climbing.
- **Battery.** Sags 1.3 times the cell resistance plus 11 mohm. Not applied to 1S.
- **Rough air.** The wake shakes a 5-inch half as hard as before, small propellers shake faster than large ones, and the air is never quite still.
- **Inertia of 5-inch frames.** 1.15 times the sum of the parts (Mark4: 1.18 in roll, 1.11 in pitch). The 3.5-inch shows no such gap, so the Seeker3 has none.

## Weight against air drag

- **Rotor drag** follows how hard the blades grip (thrust coefficient), measured on a 5-inch. The same factor per disc area for all sizes had left the small quads with too little of it.
- **Ducts** turn the air they swallow into their own direction. Half of the full effect is used, an ESTIMATE.
- **Seeker3:** the 0.7 for motor resistance in flight comes from 6S quads and is no longer applied to it. Its motor stays as on the bench. The cells of the 680 mAh pack have 10 instead of 7 mohm, an ESTIMATE. A punch from hover peaks at 6.0 g (before 7.0, Vapor X5 6.3).

90 degree turn at 60 degrees of bank, coming in at 50 km/h, room needed: Vapor X5 21.8 m before and now, Seeker3 26.1 before and 17.5 now, Air75 II 13.7 before and 7.0 now.

**Damage** pulls because a shaking gyro reads a little wrong. All sizes of it are ESTIMATES: a hovering quad tips by 1 to 2 degrees per second with a chipped blade, 9 to 15 with a whole one gone, 1 to 2 with a cracked arm.

- **High-voltage packs with several cells** lose the extra voltage within the first few percent, as in two measured discharges. Only the two LAVA II packs of the Pavo20 use it.

## What is still open

- Top speed, checked again in level flight: Vapor X5 128 km/h, Seeker3 130 (145 before its motor and battery were corrected), Air75 II 64. GPS logs of freestyle 5-inch quads with low pitch propellers lie at [110 to 130 km/h](https://www.unmannedtechshop.co.uk/blogs/knowledge-base/fpv-drone-top-speed-how-fast-real-world-by-build-class) and a review of the Seeker3 names [about 150](https://oscarliang.com/deepspace-seeker3/). Less drag or a higher zero-thrust airspeed fits the race logs worse, so nothing was changed. One reviewer names [165 km/h](https://oscarliang.com/geprc-vapor-d5-o4/) for the heavier Vapor D5.
- The Air75 II: thrust from the maker, everything about its drag, spool-up and battery sag is an estimate.
- The Meteor75 Pro was compared with [a review of its heavier sister](https://oscarliang.com/betafpv-meteor75-pro-dji-o4-wide/), the Pro II with 1102 21000KV, 1811 propellers and 56.3 g on a full pack. Throttle stick in a hover: 33 % here, 28 % in the review, 35 % reported by a reader. Current of the motor on the bench at 3.81 V: 9.4 A here, 9.2 A from the maker. **Top speed: 61 km/h here, about 80 in the review** (estimated from 70 m in a little over 3 s). Taking the drag of the body away changes it by 2 km/h only, so the propellers in their ducts lose too much at speed here. Not solved.
- Whoops fly longer here than in reality (hover current of the Meteor75 Pro 3 A, about 6 follow from the flight time in the review).
- Prop wash of the whoop: no log with throttle cuts was found, its shaking follows from the size of the propeller.

Not reachable from the build machine, but valuable: NeuroBEM (https://rpg.ifi.uzh.ch/NeuroBEM.html, data on download.ifi.uzh.ch), UZH-FPV (https://fpv.ifi.uzh.ch) and the quadrotor sets on https://data.4tu.nl.
