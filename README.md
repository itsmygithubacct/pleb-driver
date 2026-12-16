# Pleb Driver

A native C arcade racer for Kilix and terminals with kitty graphics. Take
the red coupe from Palm Bay to Midnight Port. Read the bends, thread gaps in
traffic, and use gold ramps to jump cars. The road, vehicles, lettering and
sky are rendered in software.

## Build and play

Use a recursive checkout with the pinned Kilix Game Kit and its dependencies.
Building on Linux requires a C11 compiler, GNU Make, zlib, libm and pthreads.

```sh
make
./pleb-driver
```

Allow at least 500 × 310 pixels for the game, plus one spare terminal row.
A larger window helps with distant traffic. Shrinking below that size pauses
the run. Enlarging the window leaves the pause menu open.

## Controls

| Keys | Action |
| --- | --- |
| W / S or Up / Down | Move through a menu |
| A / D or Left / Right | Change difficulty, value or selection |
| Enter | Choose the highlighted action |
| Tab | Cycle settings pages or switch between paints and records |
| W or Up | Accelerate |
| S or Down | Brake, including with auto throttle on |
| A / D or Left / Right | Steer |
| Space | Hold for boost while moving |
| Esc | Open the pause menu during a drive, go back, or resume from pause |
| P | Pause or resume |
| M | Mute or unmute |
| Q | Open Quit from the main menu, road, pause menu or results |

Choose **Quit**, move from **Cancel** to **Quit game** and press Enter to
return to the terminal. Ctrl+C is ignored in play. Switching focus pauses
a drive on terminals that report focus. Reapply the pedals and steering
after resuming. Kilix keyboard events support simultaneous held controls.
In press-only terminals, short latches and key repeat approximate holding
a key. Auto throttle can help there.

## Driving the coast

**Coast Tour** is a repeatable 6 km run through Palm Bay, Copper Canyon,
Pine Ridge and Midnight Port. The bar under the district shows progress
to the next gate. Unused time carries over.

| Difficulty | Initial time | Time per gate | Hull repair |
| --- | ---: | ---: | ---: |
| Cruise | Untimed | — | 20 |
| Sport | 42 s | 32 s | 20 |
| Pro | 37 s | 27 s | 12 |

Cruise has lighter traffic, gentler turns and reduced damage. On Sport
and Pro a finish earns bronze, 1:54 or faster earns silver, and 1:41 or
faster earns gold. **Endless** changes the road and traffic each time you
start it from the main menu. Retry or restart to run the same seed again.
There is no countdown in Endless.

- Ease off or brake before tight bends. Sustained driving on the shoulder
  damages the hull. A traffic hit costs speed, hull and your pass chain.
- Gain a point per metre. Pass within five seconds of the last clean pass
  to build a chain, up to a 5× score multiplier. A pass earns 35 points
  and 6 boost. A close call earns 100 points and 14 boost.
- Approach gold ramps at 101 km/h (63 mph) or faster. Land on the road to
  earn extra points and 18 boost. Each intermediate gate adds 30 boost.
- Visit **Garage** to preview paints and see their unlock conditions.
  Press Enter to equip an available paint. Records are separate for each
  mode and difficulty. Gates, finishes, wrecks, timeouts and deliberate
  departures bank progress. A new run always starts at the beginning.

**Settings** includes auto throttle, three steering responses, a high
camera, speed units, road hints, larger instruments, high contrast, reduced
motion, a 30 or 60 fps limit and independent sound levels. Simulation runs
at 60 Hz. Actual presentation speed depends on the terminal and display.
If the terminal drops a third of a 30-frame sample at the higher limit,
Driver falls back to 30 fps for six seconds, then tries 60 again.

## Local data and sound

Driver stores settings, paint selection and records in
`$XDG_DATA_HOME/pleb-driver-tour/profile-v1.state` (normally under
`~/.local/share`). The tour uses a separate store from older installations.
For a separate profile, set `PLEB_DRIVER_PROFILE` to an absolute base
directory. An empty or relative override keeps changes in memory.
`--no-save` bypasses all profile loading and saving. **Session
only** means changes stay in memory. This also happens with an unavailable
store, conflicting writer, damaged data or an unknown format.

Audio is optional. The mixer tries available PCM playback commands and
play continues silently if none work. The two engine layers come from
`car_engine_generator`. The seven other stock stems come from
`vehicle_foley_generator`, whose impacts use CC0 recordings. See the
[engine](docs/engine-audio-provenance.json) and
[vehicle](docs/vehicle-audio-provenance.json) provenance for source details,
settings and hashes. Music and menu cues are synthesized in memory.

An optional local `PLEB_DRIVER_ASSETS` directory has the same `sfx/`
layout as `assets/` with mono 44.1 kHz signed 16-bit PCM WAVs. Play falls
back to stock sounds per missing or invalid replacement. The offline
sound test requires a complete valid set.

## Development

```sh
make test
make test-terminal
./pleb-driver --input-test
./pleb-driver --selftest 42 36000
./pleb-driver --render-test 42 1000 640
./pleb-driver --sound-test
./pleb-driver --benchmark 1000 640 240
./pleb-driver --no-save --seed 42 --stats
```

The C tests cover controls, road geometry, traffic, progression, saves,
rendering and offline mixing. `make test-terminal` also needs Python 3.
It drives an isolated pseudo-terminal with enhanced, delayed and legacy
keyboard replies and checks the transmitted frames and terminal cleanup.

`--render-test` writes `render_*.ppm` frames to the working directory.
`--selftest` drives Endless via digital controls. `--benchmark` times the
renderer and RGBA conversion across a Tour without terminal transfer.
`--stats` reports live transport and encoding counts after exit. A seed
makes the sequence of new Endless runs repeatable.

Simulation and controls live in `src/game.c`, `src/road.c` and
`src/menu.c`. `src/render.c` coordinates the 3D renderer, world and UI.
`src/term.c`, `src/profile.c` and `src/sound.c` integrate the pinned SDK.
