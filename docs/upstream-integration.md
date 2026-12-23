# Upstream integration — 2026-12-23

## Starting points

| Ref | Commit |
|---|---|
| Original project: [Meenic/firing-order](https://github.com/Meenic/firing-order) | [622b846](https://github.com/Meenic/firing-order/commit/622b846b9e3e410847e0b8aa8018cb1798b86d5c) |
| Fork main before integration | [9ee8727](https://github.com/RaceAndFinishFirst/firing-order/commit/9ee8727f30f098fc462a4fe9c866ded3021ccdb0) |
| Common ancestor | [1717462](https://github.com/Meenic/firing-order/commit/17174623e4f0b608fcbf69deacd02b278005e5ad) |

GitHub comparison reported eight fork-only commits (including merge commits)
and two upstream-only commits, with 31 fork-side changed paths and six upstream-side changed paths.

## Upstream inventory and resolution

| Upstream commit | Change | Resolution |
|---|---|---|
| [87d289f](https://github.com/Meenic/firing-order/commit/87d289f41ecc96cfdd1ef0494b75312594e970fd) | WezTerm key-release documentation | Integrated; clarify simultaneous pedal limitation. |
| [622b846](https://github.com/Meenic/firing-order/commit/622b846b9e3e410847e0b8aa8018cb1798b86d5c) | Linux on Ubuntu 22.04, macOS universal build with deployment target 11.0 | Integrated in build workflow; preserve Python setup, tests, and extra packaging. |
| 622b846 | Upstream 1.1.0 → 1.1.1 CMake version | Retain fork CMake 1.2.0. |
| 622b846 | Upstream CLI version string | Retain fork 1.2.0-dev in `src/cli.hpp`. The original monolithic C++ file has been split into headers in this fork. |
| 622b846 | Download instructions | Adapted to distinguish upstream releases from fork releases; build targets explicitly not a compatibility guarantee. |
| 622b846 | Demo moved to hosted video, refreshed screenshot | Use upstream's new screenshot and demo link, labeled original project. Old demo remains in Git history. |

## Fork code inventory

- 22 built-in engine presets, preserving original IDs; NB1, NB2 and NA 1.6.
- Seven opt-in Miata profiles including calibrated NA/NB, NB1 stock physics and
  NB1 Spec Miata-inspired race and smoother exterior variants.
- Modular C++ source with CLI, headless dashboard protocol, native audio,
  drivetrain, WAV rendering, procedural acoustics and profile parser.
- Optional Python/Tk dashboard; engine, settings, microphones, simulation-only
  starvation, misfire and bounded over-rev controls.
- Fixed RPM diagnostic measurements, two synthetic replay CSVs, optional
  replay corner starvation, NB1 intake restrictor and switched manifold,
  independent cabin and exterior acoustic adjustments.
- CMake self-tests and Python CLI regression suite; packages include dashboard,
  profiles, docs and replay examples.

No new upstream engine, audio, or drivetrain algorithm was found in these two
commits. Engine implementation, profile files and tests remain byte-identical
to fork main before integration. This is an integration of compatibility
configuration and documentation, not a new acoustic calibration.

## Merge policy

Use a dedicated integration branch with both history tips as parents of the
integration commit. Review upstream changes against the common ancestor,
then reconcile the affected files rather than resetting the fork's main.
Retain the original MIT license and history. Only merge after regression
validation. Do not publish a release until platform builds and smoke tests
have been verified.

For later upstream changes, compare from the last common ancestor; preserve
the fork's version, tests, calibration, and features when upstream touches
the same functionality.
