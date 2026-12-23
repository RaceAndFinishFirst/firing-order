# Firing Order 1.2 development candidate — NB1 focus

## Included

- 22 procedural engines; 7 Miata variants including the 1999–2000 NB1
  Spec Miata-inspired restrictor and switched intake resonance models.
- Optional smoother exterior microphone mix, continuous RPM interpolation in
  telemetry replay, independently adjustable live microphone mixing.
- NB1-first dashboard with quick variants, Drive/Sound/Effects tabs, one-click
  reset, atomic validation of saved tuned profiles, and comparable WAV export.
- Original engine roster, physical simulation, profiles, CLI and license retained.
- Upstream portable Linux / universal macOS packaging and automated test suite.

## Release readiness

This is a development candidate (the CLI reports `1.2.0-dev`), not a published
release. The Windows, macOS ARM64, macOS Intel and Ubuntu 22.04 matrix must run
successfully before a production tag is created. A separate Intel job executes
the universal macOS package on an Intel runner. No actual NB audio reference
has yet established a perceptual sound match. The desktop UI and real audio
outputs should also be smoke-tested on the intended operating systems.

### Validation matrix

| Gate | Expected result |
|---|---|
| Native core | All 22 self-tests pass. |
| Profile calibration | Each of the 7 shipped profiles passes. |
| CLI | WAV, inputs, playback, faults and microphone isolation pass. |
| Dashboard model | Variant resolution, live mixer, reset and safe profile save pass. |
| Archive | Extract the actual artifact and execute NB1 diagnostic output without an audio device. |
| macOS universal | `lipo -verify_arch arm64 x86_64` plus native package smoke test on Intel. |
| Desktop smoke | Start/stop real audio, change NB1 variant, microphone, sound controls, effects, save and export. |

### Reproduction

```sh
cmake -S . -B build -DFIRING_ORDER_REQUIRE_PYTHON_TESTS=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

GitHub Actions runs the same tests on the build matrix; a manual dispatch
can test a development branch without a release tag. The production
release job runs only on a version tag, after all build and Intel smoke
jobs succeed. Tagged builds must report the exact tagged version from the
CLI, preventing an unversioned development binary from being published
as the final release.

When the gate is satisfied, update the CLI version from `1.2.0-dev` to
`1.2.0`, rerun validation, then create `v1.2.0`. Do not tag merely to
trigger the CI tests.
