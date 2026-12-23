# Firing Order

Twenty-two built-in engines you can drive from your terminal. Every sound is simulated live in C++, with no audio samples and no third-party libraries.

![Upstream simulator terminal dashboard](media/screenshot.png)

**Original project demo** (78 seconds; enable audio):

https://github.com/user-attachments/assets/74216b72-36c0-47c5-95ef-14dddc2c9f09

The upstream demo shows the original simulator rather than the fork's newer
Miata profiles and dashboard.

## Download / compatibility targets

The [fork's releases](https://github.com/RaceAndFinishFirst/firing-order/releases)
are separate from the [original project's releases](https://github.com/Meenic/firing-order/releases).
Until a tested fork release is published, [build the fork from source](#build)
to use the Miata and calibration features. The upstream build is not a
substitute for the fork.

The integrated packaging configuration targets:

- **Windows:** 64-bit Intel or AMD; no signed installer is supplied.
- **macOS:** a universal binary for Apple Silicon and Intel, macOS 11 or later.
- **Linux:** x86-64, targeting Ubuntu 22.04 / Debian 12 or newer; live audio
  uses ALSA (`libasound.so.2`).

These are build targets, not verified compatibility claims for this fork.
Check the origin of downloaded executables before running them.

## How it makes sound

The program simulates each engine 96,000 times a second, and the sound comes out of that:

- Every cylinder has a volume, pressure, temperature and gas mass.
- Valves open by crank angle, and gas flows through them.
- Fuel burns and pushes the piston, which turns the crankshaft.
- Pressure waves run through the headers, mufflers and tailpipes and bounce off every joint.
- A clutch, gearbox, tyres and car set the load on the engine.

So the V8 burble comes from its firing order, and the boxer rumble from headers of unequal length. The physics is simplified: it aims for believable sound, not engineering accuracy.

## The engines

| | |
|---|---|
| **V engines** | Muscle V8, Supercharged V8, Flat-plane V8, Exotic V10, Grand Tourer V12, Grand Prix V10 |
| **Sixes, fives and fours** | Air-cooled Flat-six, Turbo Straight-six, Rally Five-cylinder, Hot Hatch Four, Boxer Four Turbo |
| **Bikes and oddballs** | Twin-rotor Rotary, Cruiser V-twin, Superbike Four, Two-stroke Dirt Bike, Fart Engine |
| **Heavy and airborne** | Semi-truck Diesel, Radial Aircraft, Fighter-plane V12 |
| **Miata** | Miata NB1 1.8, Miata NB2 1.8, Miata NA 1.6 (provisional stock baselines) |

## Build

The core is a single translation unit with modular internal headers. With CMake, on any system:

```sh
cmake -S . -B build
cmake --build build --config Release
```

Or directly:

```sh
# Linux
g++ -O2 -std=c++17 firing-order.cpp -o firing-order -pthread -ldl
# macOS
clang++ -O2 -std=c++17 firing-order.cpp -o firing-order -framework AudioToolbox
# Windows (Visual Studio developer prompt)
cl /O2 /std:c++17 /EHsc /utf-8 firing-order.cpp
```

CMake puts the program in `build/`, or in `build\Release\` with Visual Studio. The direct commands put it in the current folder.

Keep optimisation on. An unoptimised build may be too slow for live sound.

## Drive

In the program's folder, run `./firing-order` (just `firing-order` in the Windows Command Prompt). The terminal must be at least 80 x 24.

| Key | Action | Key | Action |
|---|---|---|---|
| `W` / `↑` | Gas | `←` `→` | Change engine |
| `S` / `↓` | Brake | `G` | Automatic gearbox |
| `X` / `Z` | Gear up / down | `T` | Traction control |
| `V` | Clutch | `C` | Microphone: outside, engine bay, cabin |
| `Space` | Blip the throttle | `A` | Let it drive itself |
| `0`-`9` | Hold a throttle position | `R` | Record to a WAV file |
| `E` | Ignition | `+` `-` / `Q` | Volume / quit |

**Launch control:** in first gear, hold the brake and the gas together, then let go of the brake. Most of the cars and bikes have it.

**The g-meter** fills to the right when the car speeds up and to the left when it brakes.

**On Linux and macOS**, use a terminal that reports key releases, such as
kitty, Ghostty or foot. For WezTerm, set
[`config.enable_kitty_keyboard = true`](https://wezterm.org/config/lua/config/enable_kitty_keyboard.html).
Other terminals have less precise pedal control and cannot reliably handle
simultaneous inputs such as launch control.

## Write sound files

```sh
./firing-order --list                       # numbered list of engines
./firing-order --render 6 v10.wav 30        # 30 seconds of engine 6
./firing-order --render-all sounds 30       # every engine
./firing-order --test                       # check every engine on this computer
```

## Add your own engine

Create a custom variant from any built-in profile without recompiling. See
[`profiles/miata-nb-track.ini`](profiles/miata-nb-track.ini) for an example:

```sh
./firing-order --profile profiles/miata-nb-track.ini --list
./firing-order --profile profiles/miata-nb-track.ini --render 23 nb-track.wav 30
```

Fields include idle/redline, mass, inertia, header diameter, runner length,
exhaust and header length scaling, exhaust diameter scaling, exhaust/intake/
mechanical levels, gear whine, rasp, crackle, fuel starvation, misfire, and
bounded over-rev headroom. Each field is checked; invalid inputs fail.
For a new cylinder layout edit `src/presets.hpp`.

## Optional graphical dashboard

After building, run `python dashboard.py` (Python 3 with Tkinter required),
or `python dashboard.py --binary /path/to/firing-order`. On launch, the
NB1 Spec Race smooth-exterior variant and cabin microphone are selected.
Other NB1 variants are one click away; choose **All built-in engines** for
the original full engine roster. Custom INI profiles can still be loaded.

- **Drive**: throttle, brake, clutch, gearbox, ignition and automatic demo.
- **Sound**: select the microphone and adjust live exhaust, intake, mechanical,
  outside reflections and low-pass filter. Reset to the selected variant.
- **Effects**: adjust simulation-only fuel starvation, misfire and bounded
  over-rev; clear the applied effects with one button.
- **Save tuned copy**: preserves the active profile's restrictor, drivetrain,
  acoustic EQ and other physical settings while saving live controls.
- **Advanced profile**: edit the complete profile and validate before saving.
- **Export comparison WAV**: uses the current mixer and effects. NB1 exports
  render the same 25-second synthetic geared comparison sequence used in
  calibration; other engines render an automatic demo.

Desktop display and live audio devices are required for the driving UI.
The headless engine and validated export do not require an audio device.
See [v1.2 release readiness](docs/release-v1.2.md).

## Offline calibration and telemetry replay

```sh
./firing-order --hold 20 6500 1 2 dyno.wav 2 fixed
./firing-order --profile profiles/miata-nb1-calibration.ini --hold 23 6500 1 2 calibrated.wav 2
./firing-order --replay 22 examples/miata-synthetic-replay.csv replay.wav 2
```

`--hold` fixes RPM for diagnostic measurements, accepts throttle from 0 to 1,
discards a one-second warm-up, renders a WAV, and prints average simulated
torque/power, RMS, mean manifold pressure ratio, and intake-switch state. Use `fixed` to disable the automatic gain adjustment.
The underlying sample limiter remains active.

`--replay` accepts user-supplied, local CSV with the exact header
`time,rpm,throttle,gear,speed_kmh`; optional `,lateral_g,fuel_fraction` enables
replay-only starvation if the profile turns on `corner_starvation`.
Time starts at zero (seconds), strictly increases, and adjacent rows may be
at most one second apart. RPM, throttle, speed and optional fuel/G data are
interpolated, gear is held until the next row. Crank speed now ramps at the
simulation sample rate across each short replay block rather than stepping
in 2 ms increments. This prescribes RPM and
vehicle speed rather than predicting them from the engine. Never confuse
synthetic telemetry with measured vehicle logs.

Additional profile keys are documented in [calibration](docs/miata-calibration.md).

## Miata calibration

Engine IDs 20 and 21 are provisional stock US-market NB1 and NB2 variants;
22 is the 1990–1993 NA 1.6 reference.
For the 1999–2000 NB1, load the optional
[`miata-nb1-spec-race.ini`](profiles/miata-nb1-spec-race.ini) profile for a
Spec Miata-inspired 38 mm intake restrictor and switched intake-resonance model,
or [`miata-nb1-stock-physics.ini`](profiles/miata-nb1-stock-physics.ini) for
the unrestricted comparison. Original built-in presets remain available.

```sh
./firing-order --profile profiles/miata-nb1-spec-race.ini --replay 23 examples/nb1-spec-synthetic-replay.csv nb1-race.wav 2
```

For a less harsh outside recording, load
[`miata-nb1-spec-race-smooth-exterior.ini`](profiles/miata-nb1-spec-race-smooth-exterior.ini).
It reduces metallic/mechanical content, ground reflections and upper
harmonics only at microphone 0. The original race profile and its cabin
and engine-bay sound remain unchanged.

Physical dimensions and class parameters are documented; acoustic settings
are provisional. These profiles are neither measured sound matches nor
certifications of real-world class eligibility.
See [calibration sources and next steps](docs/miata-calibration.md) and
[architecture and review](docs/architecture-and-review.md).

## How it was made

The original [Meenic/firing-order](https://github.com/Meenic/firing-order)
simulator was built and tested with AI-assisted development and quantitative
sound measurements. This fork adds the modular engine studio, Mazda Miata
profiles, diagnostics, configurable effects and regression tests; see
[upstream integration history](docs/upstream-integration.md).

## Licence

[MIT](LICENSE)
