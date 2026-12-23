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

## NB1 Spec Miata development target

The 1999–2000 US BP-4W is the primary race-sound target. Keep the unrestricted
stock-physics reference (`miata-nb1-stock-physics.ini`) and restricted race
prototype (`miata-nb1-spec-race.ini`) separate. They share the same assumed
combustion calibration; neither replaces the original built-in engine.

Documented anchors:
- 1999 US Federal model: 140 hp at 6500 RPM; 119 lb-ft at 5500 RPM;
  compression 9.5:1. Source: [Mazda 1999 US brochure](https://autocatalogarchive.com/wp-content/uploads/2017/04/Mazda-MX-5-1999-USA.pdf).
  The brochure gives separate emissions-variant ratings.
- 1999–2000 Spec Miata: nominal 38 mm restrictor and 2400 lb (1088.6 kg)
  competition weight (without the alternate-overbore adjustment).
  Source: [NASA Spec Miata overview](https://drivenasa.com/road-racing/spec-miata/).
  These are simulation inputs, not advice on current rule compliance.
- BP-4W switched intake resonance system: transition near 5250 RPM, based on
  [Mazda service manual VICS check](https://www.trull.org/~alex/pubmirror/www.mellens.net/mazda/Mazda-Miata-1999-2001.pdf)
  and [Haltech BP-4W documentation](https://support.haltech.com/portal/en/kb/articles/99-00-nb1-1-8l-bp-4w).

New optional keys:
- `intake_restrictor_mm` (0 for none or 15–80 mm), `restrictor_cd` (0.5–1).
  The throttle and restrictor are represented as equivalent serial orifice
  losses: the inverse square of the effective area is the sum of the inverse
  squares of the two areas. This models high-flow intake restriction without
  applying a fixed torque multiplier. The discharge coefficient is estimated.
- `vics_switch_rpm` and `vics_extra_litres` must be set together; both zero
  disables the model. A state with a 100-RPM hysteresis band centered at the
  configured RPM and an 80-ms response increases effective plenum compliance.
  This is an approximation, not a measured manifold geometry or full network
  of switched runners. The 0.6 L compliance input is illustrative.

The race exhaust/microphone gains, muffler loss, effective air flow,
friction and timing are estimated. No measured race dyno curve is implied,
and the simulation output is at the crank, not the wheels. The real
race configuration varies with hardware, vehicle and recording position.
The synthetic NB1 example uses nominal 5-speed gearing for the engaged
sections, includes shifts and lift-off, and contains no real telemetry.
Evaluate the same replay at microphone 0 (exterior) and 2 (cabin) before
adjusting any sound settings. Real NB audio, measured load, and independently
held-out reference recordings are still required to establish acoustic
accuracy.

### Optional smoother exterior perspective

`miata-nb1-spec-race-smooth-exterior.ini` retains the complete race-physics
configuration but applies an alternative exterior microphone mix. It is
a listening-tuned variant, not a measured exhaust modification. Reduced
ground reflections lessen comb-filter coloration as pitch changes; less
mechanical sound and a gently reduced upper spectrum aim to round harsh
transients while retaining the combustion cadence. All five keys affect
only the exterior microphone; default values keep the original sound.

- `exterior_mechanical`: mechanical contribution (0–1.5, default 0.8).
- `exterior_ground`: delayed ground reflection (0–0.6, default 0.30).
- `exterior_wet`: diffuse reflection contribution (0–0.4, default 0.16).
- `exterior_cutoff_hz`: second-order low-pass frequency (500–12000 Hz;
  zero bypasses the filter).
- `exterior_eq_db`: eight bell-filter gains (-8 to +8 dB at the same
  frequencies as the cabin EQ). All zeros bypass the EQ.

Compare both profiles at microphone 0 using the same synthetic replay,
then verify microphone 2 is unchanged. The tuning does not change the
engine firing events, RPM trajectory, power, or fuel/ignition behavior.

## NB1 listening iteration

The NB1 comparison replay now uses sample-rate crank speed interpolation
within each 2 ms segment, with exact interpolated end RPM. This avoids
tiny commanded RPM steps between blocks; throttle, gear and prescribed
speed semantics remain unchanged. It does not alter the original
free-driving dynamics or the fixed-RPM diagnostic.

The dashboard defaults to the race smooth-exterior profile and cabin
microphone. The live mixer controls the signal levels, exterior reflections
and low-pass cutoff, while leaving the physical calibration, exhaust
geometry, and the existing microphone EQ curves intact. A saved tuned
copy contains the original physical configuration plus explicit current
sound and fault settings. Acoustic realism remains a listening judgment;
no independent NB reference recording was available.
