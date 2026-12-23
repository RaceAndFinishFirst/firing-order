# Mazda MX-5 Miata NA/NB calibration

## Scope and evidence

The NB1 (1999–2000 US model years) and NB2 (2001–2005 US model years) are the
new naturally aspirated reference presets, not verified sound matches.
Both use four evenly spaced combustion events (1-3-4-2, 180 crank degrees
apart), 1.839 L displacement, 83 mm bore and 85 mm stroke.
NB1 compression is 9.5:1; NB2 compression is 10.0:1. The later 5-speed
ratios are 3.136, 1.888, 1.330, 1.000 and 0.814 with 4.300 final drive.
They are used provisionally for both stock presets.

Sources:
- Mazda 2000 MX-5 Miata owner manual, specifications:
  https://www.mazdausa.com/siteassets/pdf/owners-optimized/2000/mx5-miata/2000-mx-5-miata-owners-manual.pdf
- Mazda 2005 MX-5 Miata technical specifications, powertrain and drivetrain:
  https://news.mazdausa.com/download/cur_mspeed_specs.pdf
- Service information, 1.8L BP Miata firing order:
  https://jdmfsm.info/Auto/Japan/Mazda/--Repair%20Instructions--/1999-2003%20Mazda%20626%20Miata%20Milenia%20MX-6%20Protege/9347MAZ10.htm

Idle target 850 rpm, redline 7000 rpm, rolling radius 0.285 m, mass 1060 kg,
gear ratios for NB1, all manifold and exhaust lengths/diameters, valve timing,
intake and mechanical mix, burn variability, friction and inertia are starting
assumptions or simplified approximations. NB2 VVT is represented only by a
different breath/compression calibration; there is no variable cam phasing model yet.
The engine reports simulated horsepower and torque, not a measured or validated
engine dyno curve. Absolute loudness is normalized; it is not calibrated SPL.

## Calibration workflow

Obtain the user's permitted reference clips, raw PCM if available, and their
matching vehicle build/telemetry. Keep resources out of the public repository
until the user confirms redistribution rights. Record provenance, timestamp,
microphone position, gain, sample rate, RPM, load, gear, speed, and modification
state. Where available use synchronised telemetry (RPM, pedal, gear, acceleration).

Measure the firing fundamental (2 * rpm / 60 Hz for this four-stroke I4),
harmonic levels, broadband spectrum, transients, idle variance, shift times,
lift-off, deceleration and loading. Compare generated PCM at matching RPM/load
and microphone perspectives. First fix physical dimensions, then tune level,
rasp, resonance and combustion variability. Evaluate by listening to reference
versus rendered output. Do not claim a perceptual match from numeric smoke tests.

For Spec Miata, verify donor year, engine/ECU, intake restrictor, exhaust setup,
gearbox, final drive, tyres and actual minimum/with-driver weight. Confirm
permitted recordings before committing any audio. The bundled track profile
is a generic starting point, not a class-legal or verified vehicle configuration.

## Known physics/audio limitations and follow-up

- Simplified pressure waves and approximate valve/cylinder thermodynamics.
- Gear ratio improvement for stock NB; other presets retain estimated gears.
- No measured cam maps, free-driving lateral dynamics, fuel tank/baffle or damage model. Replay supports optional lateral G and fuel fraction as prescribed inputs for an approximate fault effect.
- Manual fault effects are approximate combustion cuts, not a physical fuel
  system, oil starvation or actual engine failure simulation.
- Over-rev headroom is bounded to 8% for simulation demonstrations; mechanical
  downshift protection remains enabled. Do not use this for real car limits.
- Stock and race engine variants require human listening and measurement.
- Live audio and graphical display need Windows/macOS/Linux desktop smoke tests.


## Development presets

Engine 22 is a nominal 1.6 L, 78 x 83.6 mm, 9.4:1 NA baseline. It uses the
same acoustic starting geometry as the NB; measured physical hardware details
are not implied. Preserve the stock NB1/NB2 presets to allow A/B comparison.
`miata-na-1992-track.ini` and `miata-nb1-calibration.ini` are experimental
profiles for track acoustics and simulated power, not validated replicas.
Do not use the track redline or limiter settings as real-car specifications.
A separate `miata-na-wot-calibration.ini` prioritizes full-throttle tone over
closed-throttle consistency; use it for A/B listening. All can be edited and
loaded using `--profile`.

### Calibration inputs

- Geometry: `litres`, paired `bore_mm`/`stroke_mm`, `compression`, `breath`,
  `friction`, `evo`, `evc`, `ivo`, `ivc` (cam timing only for four-stroke),
  `burn_variation`.
- Drivetrain: `gear_ratios` (decreasing positive list), `final_drive`,
  `tyre_radius` (metres), `shift_time` (seconds).
- Acoustic geometry: `header_lengths`, `cylinder_trims` (one per firing
  event in firing order), `exhaust_lengths`, `exhaust_diameters`,
  `exhaust_loss_hz`, `exhaust_gains` (one per section, collector to tip).
  Lengths and diameters are metres. Do not combine absolute and scaling keys
  unless applying their order deliberately.
- Cabin: `cabin_cutoff` (Hz), `cabin_direct`, `cabin_road`, and
  `cabin_eq_db` (eight peaking gains in dB at 125, 200, 315, 500, 800,
  1250, 2000, and 3150 Hz). The EQ affects the cabin microphone only.
  A zero curve leaves the stock mixer untouched.
- Faults: `corner_starvation` (0–1) combines external lateral G and low fuel
  fraction. It is disabled by default; it is a heuristic, not dynamic fluid
  or oil starvation simulation.

Engine- and cabin-specific fitting should stay distinct: a microphone notch
is not evidence of an actual exhaust resonance. Calibration against cabin
audio alone does not establish exterior accuracy. Independent holdout audio
and measured hardware must be used for final validation.
