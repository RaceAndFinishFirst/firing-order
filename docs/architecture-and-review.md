# Architecture and initial review

The original 2,150-line, single-source simulator was separated into ordered
internal headers. The public build remains `g++ -O2 -std=c++17 firing-order.cpp ...`.
There are no third-party C++ dependencies.

- `dsp.hpp`, `pipes.hpp`: filters, waves, mass flow.
- `engine_spec.hpp`, `engine.hpp`, `presets.hpp`: definitions, combustion, torque, drivetrain, optional serial intake restriction and switched manifold compliance.
- `profiles.hpp`: strict text-based custom variants, based on any built-in.
- `studio.hpp`, `auto_driver.hpp`, `wav.hpp`: microphone mix and automation/export.
- `diagnostics.hpp`: fixed RPM dyno rendering, bounded offline CSV replay and optional corner-starvation simulation.
- `audio.hpp`, `terminal.hpp`, `interactive.hpp`: native audio and terminal.
- `control.hpp`, `cli.hpp`: local command/telemetry protocol and CLI.
- `dashboard.py`: optional Python/Tk UI. It starts the same engine as a child process,
  not a separate synthesized sound implementation.

The separation is a low-risk first stage rather than independent compiled
libraries. Next: establish stable module interfaces and separate source files.

## Review findings addressed

- Invalid CLI numbers (including NaN, infinity, and partial parses) are rejected.
- WAV output ends at exactly the requested rounded-down PCM frame count; errors
  and 32-bit RIFF limits are checked. Long live recordings still need a UI
  for reporting write failures and segmenting files.
- Failed Windows audio initialization closes the event handle; Linux unloads ALSA.
- Untrusted profile fields are bounded and unknown/duplicate fields fail closed.
- Stock NB disables invented launch control and traction control, and uses
  explicit gearbox ratios rather than generic geometric spacing.
- Runtime fault controls work by modifying simulated combustion/limiter;
  default zero does not alter original presets.
- The terminal roster is paged after 20 engines, preserving existing IDs.

## Remaining high-value tests

C++ smoke tests check finite samples, idle convergence, attainable redline and
nonzero RMS. New Python CLI tests check input validation, exact WAV frames,
profile validation, headless dashboard protocol, fuel starvation and over-rev.
These are not physical engine validations or perceptual audio tests. Add 
loaded acceleration, coast-down, shift/timing, spectral-reference comparison,
audio-device buffer underrun, and desktop GUI integration tests. Windows/macOS
binary publication is gated on a passing CI matrix and a deliberate version tag.
