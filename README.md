# Sundown Drive

An arcade road game for the M-VAVE FM-1: a sunset coast, a fork to the pine hills or the red canyon, traffic,
checkpoints against the clock, and three synthwave tracks. Art, music and track are made for this project.

**Version 0.1. Never run on hardware yet.**

## Controls

| Do | Buttons | Keys |
|---|---|---|
| Steer | OCT- / OCT+ (or turn KNOB 1) | F3 / G3 |
| Gas / brake | PLAY / REC | G5 / F5 |
| Low / high gear | SEQ | E5 |
| Pick the song | SELECT or PRESETS | |
| Music / engine volume | KNOB 2 / KNOB 3 | |
| Screen speed 12 / 20 MHz | ALGORITHM (turn back if the picture breaks up) | |
| Start screen | HOME | |

Start in LOW, shift to HIGH at about 150 km/h. At the fork, the side of the road you are on picks the way.

## Build

GitHub Actions builds `build/drive.fwsc` on every push (artifact `sundown-drive-firmware`). Locally:
`tools/get_toolchain.sh`, a checkout of the AC79 SDK V1.2.1, then `./build.sh`.
Install with the web installer or `tools/fm1_install.py`. Rescue: hold OCT- at power-on.

## On a computer

`tests/run_host.sh` (needs a C compiler, clang and Pillow) test-drives the game, writes screens and sound to
`build/host/`, and checks the chip's rules. `tests/fuzz.sh` throws random input at it.
