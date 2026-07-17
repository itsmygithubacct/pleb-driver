# Pleb Driver

Native C terminal racer using the kitty graphics protocol. It follows the
presentation architecture from `Bashed-Earth` and `terminal_lander` while
turning the Python `termdriver*` idea into a compact C prototype: a winding
procedural road, boost, jumps, traffic, HUD, and fixed-timestep physics.

The car now has a live audio mix: idle and power layers track speed/throttle,
tire and nitrous loops follow ground contact and boost, and edge-triggered
Foley covers boost onset, ramps, landings, traffic impacts, and crashes. Missing
media or an unavailable sink degrades to silence without affecting simulation.

Kitty keyboard event reporting provides exact, independent held state for
throttle, steering, braking, and boost. Press-only terminals retain a short
key-repeat fallback.

Built for Linux and kitty-protocol terminals such as kitty, ghostty, and
wezterm.

## Build

Needs a C compiler, zlib, libm, pthreads, and an interactive terminal for play.

```sh
make
./pleb-driver
```

## Controls

| Key | Action |
|-----|--------|
| W / Up | Accelerate |
| S / Down | Brake |
| A / Left | Steer left |
| D / Right | Steer right |
| Space | Boost |
| Enter / Space | Start or restart |
| Esc | Return to title |
| Q | Quit |
| M | Toggle sound |

## Development

```sh
make test
./pleb-driver --input-test
./pleb-driver --selftest 42 3600
./pleb-driver --render-test 7
./pleb-driver --sound-test
```

The selftest runs the fixed-timestep simulation headlessly with a simple
autopilot. The render test writes PPM screenshots for the title, driving, and
crash states.

## Layout

| File | Role |
|------|------|
| `src/term.c` | vendored `kitty_keyboard` input around vendored `kitty-framebuffer` |
| `src/game.c` | driving physics, boost, jumps, traffic, scoring |
| `src/render.c` | software renderer, projected road, 3D vehicles, HUD |
| `src/scene3d.c` | camera, projection, vector math, box-model helpers |
| `src/terrain3d.c` | TermDriver-style heightmap terrain, road carving, colors |
| `src/main.c` | CLI modes and 30 fps interactive loop |
| `src/sound.c` | strict WAV loading, four controlled loops, and one-shot mixing through `pcm-mixer` |

The terminal font is copied from the same public-domain Debian console font
used by the reference C games.

Shared terminal sources live under `third_party/`; the projected 3D renderer
is intentionally game-specific.

## Audio provenance

The two engine layers are original procedural DSP from
`car_engine_generator`. The other seven stems come from
`vehicle_foley_generator`; its impacts use only CC0 recordings. Runtime files
are mono 44.1 kHz signed 16-bit PCM WAV. Exact seeds, settings, source files,
durations, and SHA-256 hashes are in
[`docs/engine-audio-provenance.json`](docs/engine-audio-provenance.json) and
[`docs/vehicle-audio-provenance.json`](docs/vehicle-audio-provenance.json).
