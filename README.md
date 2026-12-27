# AudioCaptureRelay TUI

> ⚠️ **This code was written by an AI (Claude, by Anthropic)** — the design decisions
> too, not just the typing. It has been tested by ear on real hardware, but it has not
> been reviewed line by line by a human. See [How this was built](#how-this-was-built).

[日本語版 README](README.ja.md)

A small relay that reads any PulseAudio / PipeWire-Pulse capture source and plays it
back as **its own playback stream**, with a single-screen `top`-style TUI that draws
the waveform in Unicode braille characters.

Why relay audio back to yourself? Screen sharing in Discord and similar apps picks up
*application playback*, not capture sources. Relaying a `.monitor` source through this
tool turns it into a normal playback stream, so the people you are sharing with can
hear it.

```
AudioCaptureRelay  Monitor of USB Audio -> (default sink)        vol 100%
L █████████████████▒▒▒▒▒······ pk -6.2dB
R ████████████████▒▒▒▒▒▒······ pk -6.8dB  clip none
Latency 60 / 60ms  ring 34 + out 24  drift +0ms
── waveform (mono) [envelope] ─────────────────────────────────
⠀⠀⢀⣀⣤⣶⣿⣿⣷⣶⣤⣀⡀⠀⠀⠀⠀⢀⣠⣴⣾⣿⣿⣶⣄⡀⠀⠀
```

## Requirements

- A PulseAudio-compatible server (PulseAudio, or PipeWire with `pipewire-pulse`)
- C++20 compiler, CMake ≥ 3.16
- `libpulse`, `ncursesw`
- Optional: `libdbus` (`dbus-1`) at build time and `rtkit` at run time. With both, the audio
  threads ask for real-time priority; without them everything works at normal priority.
  The details pane (`d`) shows how many threads got it (`rt threads`).

Arch / CachyOS:

```bash
sudo pacman -S --needed base-devel cmake ninja pkgconf libpulse ncurses dbus
```

Debian / Ubuntu:

```bash
sudo apt install build-essential cmake ninja-build pkg-config libpulse-dev libncursesw5-dev libdbus-1-dev
```

Fedora:

```bash
sudo dnf install gcc-c++ cmake ninja-build pkgconf-pkg-config pulseaudio-libs-devel ncurses-devel dbus-devel
```

## Build

```bash
cmake -S . -B build -G Ninja
cmake --build build
```

Install (optional):

```bash
sudo cmake --install build
```

Arch users can build a package instead:

```bash
cd packaging && makepkg -si
```

## Usage

```bash
./build/audio_capture_relay --list          # list capture sources and output sinks
./build/audio_capture_relay                 # use the default source
./build/audio_capture_relay --source 0      # by index
./build/audio_capture_relay --source monitor # by exact name or substring
./build/audio_capture_relay --select        # pick interactively
./build/audio_capture_relay --sink hdmi     # choose the output sink
./build/audio_capture_relay --no-relay      # capture and visualize only, no playback
./build/audio_capture_relay --no-tui        # one-line status instead of the TUI
./build/audio_capture_relay --view scope    # start from the default layout with the oscilloscope (waveform / scope / lissajous / pan / spectrum / none)
./build/audio_capture_relay --details       # start with the details pane open
```

Waveform drawing style:

```bash
./build/audio_capture_relay --waveform-style line
```

| Style | Looks like | Trade-off |
|---|---|---|
| `envelope` (default) | fills each column from its min to its max | never misses a peak, even in a narrow terminal |
| `line` | picks one sample per column and joins them | thin oscilloscope-style trace |

Press `s` to switch at any time. The style applies to the oscilloscope as well.

### Panes and layout

Below the header the screen is split into **panes**: the level meters, the visualizers and the
details are each a pane. The default layout is the meters on top and one visualizer below.
The selected pane has a highlighted title; arrow keys or Tab move the selection, and
`v` / `s` / `{ }` / `[ ]` act on the selected pane only, so two panes can show the same
visualizer with different settings.

Press `w` to rearrange. The bottom line always lists the keys that work at that moment:

| Key (layout mode) | Action |
|---|---|
| arrows | select a pane |
| `a`, then an arrow | add a new pane on that side of the selected one |
| `x` | close the selected pane |
| `m`, then arrows | swap the selected pane with its neighbour (repeat; Enter when done) |
| `r`, then an arrow, Enter, then arrows | pick an edge, then move it one cell at a time (Enter when done) |
| `c` | change what the selected pane shows (meters / details / waveform / scope / lissajous / pan / spectrum) |
| `R` | reset to the default layout |
| Enter, Esc or `w` | leave layout mode |

The mouse works too, in or out of layout mode: click a pane to select it, and drag a
boundary to move it. Vertical boundaries are the `│` lines; a horizontal boundary is the
title line of the pane below it. While the mouse is captured, most terminals still select
text with Shift+drag; `--no-mouse` leaves the mouse to the terminal entirely.

The layout is saved on exit to `$XDG_CONFIG_HOME/audio_capture_relay/layout` (or
`~/.config/audio_capture_relay/layout`) and restored on the next start. Giving `--view`
(or `--no-waveform`) starts from the default layout instead and does not save, so a
one-off look does not overwrite a layout you built. An unreadable layout file is
reported on the error line and the default is used.

### Visualizers

In a visualizer pane, `v` cycles **waveform → scope → lissajous → pan → spectrum**. The default layout
starts with the one given by `--view waveform|scope|lissajous|pan|spectrum|none` (`none` leaves only
the meters; `--no-waveform` is the same as `--view none`).

| View | Shows |
|---|---|
| `waveform` | the last 4 seconds, mono |
| `scope` | the last few milliseconds, mono, aligned on a rising zero crossing so periodic sounds stand still. `[` / `]` change the time span (5 / 10 / 20 / 50 / 100 ms). The title says `[no trigger]` when nothing could be aligned (silence, noise) |
| `lissajous` | the last 50 ms as dots, left channel on x and right on y. `s` switches to mid/side axes (x = R−L, y = L+R, as on a goniometer): mono is a vertical line, a sound panned left leans to the upper left, a wide stereo image is a round cloud, out-of-phase material lies along the horizontal axis |
| `pan` | the last 50 ms as dots, with each sample's stereo position on x (left edge = left only, centre = mono, right edge = right only; the position of an equal-power pan knob) and the mono value on y, as on the scope. A sound panned left is a vertical line on the left whatever its level. Several sounds playing at once are mixed in each sample, so they show as one cloud rather than separate lines. `s` widens the axis past L and R into an out-of-phase zone (`inv` at both edges, where L = −R; the two edges are the same state) and plots the signed amplitude on y, so out-of-phase material shows up there instead of collapsing to the centre. The bottom row is a phase correlation meter over the last 100 ms (+1 mono, 0 wide or one-sided, −1 out of phase; red when negative). `{ }` zoom only the height |
| `spectrum` | a 4096-point FFT (about 85 ms, mono) on a log frequency axis from 20 Hz to 20 kHz, −90 to 0 dBFS (a full-scale sine reaches the top). Bars jump up at once and fall at 30 dB/s so they can be read. `s` switches between filled bars and an outline |

Quiet sources can be blown up on screen with `{` / `}` without touching the sound.
`auto` fits the recent peak to about 80% of the height (up to x64); it shrinks at once
when the sound gets louder and grows back slowly, so the picture does not pump.

### Visualizing without relaying

```bash
./build/audio_capture_relay --no-relay
```

Reads the source and draws it, but **creates no playback stream at all** — nothing
appears in `pavucontrol`, nothing reaches a screen share, and no drift correction runs.
Use it when you only want to watch levels and the waveform.

This is not the same as `--volume 0`, which still opens a playback stream and keeps the
whole latency machinery going. With `--no-relay` the volume and mute keys and the
`Latency` line are all gone, because none of them mean anything.

### Bluetooth sources

Nothing special is needed. When a Bluetooth audio device is connected, the sound
server exposes it as an ordinary source (`bluez_input.XX_XX_XX_XX_XX_XX.a2dp-source`
for audio coming *from* a phone, or `bluez_output.XX_….monitor` for what is being
sent to a headset), so it shows up in `--list` and can be selected with `--source`.

## Keys

| Key | Action |
|---|---|
| `q` | quit |
| `+` / `-` | software volume |
| `m` | mute / unmute |
| arrows / Tab | select a pane |
| `w` | layout mode (add, close, move and resize panes; see above) |
| `v` | cycle the selected visualizer (waveform / scope / lissajous / pan / spectrum) |
| `s` | drawing style of the selected pane (envelope / line, or bars / line on the spectrum); on a Lissajous pane, the axes (L/R or mid/side); on a pan pane, whether the out-of-phase zone is shown |
| `[` / `]` | scope time span, shorter / longer (scope panes only) |
| `{` / `}` | display zoom of the selected pane: x1, x2, x4, x8, x16, then `auto` (display only — the sound is not touched) |
| `p` or Space | freeze / unfreeze all visualizers (audio and meters keep running) |
| `d` | show / hide the details pane (device names, chunk size, drift-correction counters) at the bottom |

The meters are in dBFS from −60 to 0: the solid part is RMS, the shaded part reaches up
to the peak, and the number is the peak. They turn yellow from −6 dB and red from −1 dB.

## Latency

`--latency-ms` (default 120) targets the **total** delay from capture to audible
output — both this program's own ring buffer and the queue held by the sound server.
The TUI shows the split on the `Latency` line (`ring` = ours, `out` = the server's).

### Start here

```bash
./build/audio_capture_relay --low-latency
```

Same as `--chunk-ms 5 --latency-ms 60`. An explicit `--chunk-ms` / `--latency-ms`
still wins.

### `--chunk-ms` matters more than `--latency-ms`

Shortening the chunk shrinks **both** our own headroom and what the server holds.
Measured on PipeWire-Pulse (runs of 14–90 s, graph quantum already down at 256):

| Settings | Measured | ring / out |
|---|---|---|
| default (`--chunk-ms 20 --latency-ms 120`) | ~121ms | 50 / 58 |
| `--chunk-ms 10 --latency-ms 50` | 71ms | 20 / 41 |
| `--low-latency` (chunk 5 / target 60) | 60ms, 0 underruns in 90 s | 34 / 24 |
| `--chunk-ms 5 --latency-ms 20` | 41ms (`floor` 37) | — |

Add another 5–8 ms for the capture side, which is not included in the display.

### Going lower — the quantum is already down

It is tempting to blame PipeWire's quantum (nominally 1024 = 21.3 ms), but lowering it
does nothing here: **PipeWire already reduces the quantum to match the latency a client
asks for**, so while `--low-latency` is running it is 256 (5.3 ms) without any tuning.

```bash
pw-top -b -n 3
```

The `QUANT` column for `AudioCaptureRelay` and for the output sink should both read 256,
with `clock.force-quantum` still 0. Forcing `clock.force-quantum 256` measurably changed
nothing (total stayed at 60 ms, `out` at 32–35 ms).

What is left in `out` is the **sink's ALSA buffer**:

```bash
pw-dump | grep -A2 api.alsa.period-size
```

The USB CODEC used for these measurements reported `period-size 512` + `headroom 512`
= 1024 frames ≒ 21.3 ms. That is separate from the graph quantum, so `force-quantum`
cannot touch it. To shrink it, override `api.alsa.headroom` per device in WirePlumber —
`~/.config/wireplumber/wireplumber.conf.d/51-alsa-headroom.conf`:

```
monitor.alsa.rules = [
  {
    matches = [ { node.name = "<node.name of the sink>" } ]
    actions = { update-props = { api.alsa.headroom = 128 } }
  }
]
```

Apply with `systemctl --user restart wireplumber` (**all audio cuts out briefly**).
Delete the file and run the same command to revert.

Measured on that USB CODEC over 90 s:

| | before | after |
|---|---|---|
| sink's ALSA side | period 512 + headroom 512 = 21.3ms | period 128 + headroom 256 = 8ms |
| `--low-latency` | 60ms (out 32–35) | 60ms (out 25–28) |
| `--latency-ms 20 --chunk-ms 5` | 44–47ms (`floor` 42) | **41ms** (`floor` 37) |

Zero underruns either way. Note that **writing `headroom = 128` actually settled at 256** —
PipeWire adjusts it to the period size, and it will not go below that.

This is a **persistent system setting**, and cutting too deep invites xruns. Some devices
distort at 128, so lower it in steps.

### What you give up

Thinner buffers starve more easily when the CPU stalls. A starved chunk fades to silence
over a few milliseconds (and bumps `underruns`), which is inaudible once but should be
answered by raising `--latency-ms` if it repeats.

These counters live in the details pane (`d`, or start with `--details`).
`pads` counts chunks that were *not* starved but still needed a frame or two of filler
because of drift correction. A nonzero value is normal. If the requested target is
physically impossible, the tool settles at the shallowest level it can actually hold and
displays it as `floor`.

## Caveats

A `.monitor` source captures whatever is being played to that output device. Sending the
relay back to the *same* device can therefore feed the tool its own output. Use `--sink`
to pick a different one, or move the AudioCaptureRelay stream in `pavucontrol`.

Creating a dedicated null sink:

```bash
pactl load-module module-null-sink \
  sink_name=discord_share \
  sink_properties=device.description=DiscordShare
```

## Development

Tests cover `src/domain/` only — the pure half, which depends on nothing but the standard
library. They build without PulseAudio or ncurses:

```bash
cmake -S . -B build-tests -G Ninja -DACR_BUILD_APP=OFF -DACR_BUILD_TESTS=ON
cmake --build build-tests
ctest --test-dir build-tests --output-on-failure
```

Catch2 v3 is used from the system if present, and fetched otherwise.

Layering is one-directional: `main` → `app` / `adapters` → `domain`. `domain/` must never
include `<pulse/*>`, `<ncurses.h>`, or `<iostream>`. See [CLAUDE.md](CLAUDE.md) for the
full conventions (Japanese).

## How this was built

The C++ in this repository was written by Claude (Anthropic), across a series of
conversations. That includes the design decisions — the layering, the drift-correction
scheme, the pacing logic — not just the code that implements them.

What is actually mine, as the owner of this repository:

- **The conventions.** `CLAUDE.md` is based on a coding standard I wrote. But it was
  Claude that interpreted it and decided what it meant in practice, case by case.
- **Listening to the result.** Every latency figure in this README was measured on my
  own machine, and the calls about whether the audio was actually *right* — no clicks,
  no dropouts, picked up correctly by a screen share — are mine.

What is **not** mine is a careful reading of the code. I have not done one. The tests
under `tests/` cover `src/domain/` and pass, and the tool has been run for long stretches
on PipeWire-Pulse under Arch/CachyOS, but that is testing, not review.

So please **read the code yourself before running it on anything you care about.** It
runs a real-time audio thread and talks directly to your sound server. It is offered as
something that works for me, not as something a human has audited.

## License

MIT. See [LICENSE](LICENSE).
