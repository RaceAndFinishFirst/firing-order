// SPDX-License-Identifier: MIT
#pragma once

// =============================================================================
//  4. THE ENGINE SIMULATION
// =============================================================================

struct Telemetry {
    double rpm = 0, throttle = 0, pedal = 0, brake = 0, clutch = 1, map = 1, boost = 0, kmh = 0, kw = 0, nm = 0, slip = 0, g = 0;
    int  gear = 0;
    bool running = false, limiter = false, shifting = false, clutchSlip = false, traction = false, launch = false;
    bool automatic = false, tcOn = true, overrev = false;
    unsigned faultCuts = 0;
    double vicsFraction = 0;
};

class Engine {
public:
    EngineSpec spec;

    explicit Engine(const EngineSpec& s, bool calibrate = true) : spec(s) {
        tcOn = spec.tractionAvailable;
        setStarvation(spec.starvation); setMisfire(spec.misfire); setOverrev(spec.overrevHeadroom);
        build();
        if (calibrate) calibrateLevels();
    }

    // ---- controls ------------------------------------------------------------
    // The pedals are targets: a foot needs a moment to travel, see pedals().
    void setThrottle(double t) { gasTarget = clampd(t, 0, 1); }
    void setStarvation(double amount) { starvation = clampd(amount,0,1); }
    void setMisfire(double amount) { misfire = clampd(amount,0,1); }
    void setOverrev(double amount) { overrevHeadroom = clampd(amount,0,0.08); }
    void setBrake(double b)    { brakeTarget = clampd(b, 0, 1); }
    void setClutch(double c)   { clutchTarget = clampd(c, 0, 1); }              // 1 = pedal pushed down
    void setAutomatic(bool on) { automatic = on && !spec.propeller; }
    void setTraction(bool on)  { tcOn = on && spec.tractionAvailable; }
    void toggleIgnition()      { if (ignition) ignition = false; else start(); }
    void start()               { ignition = true; starter = 5.0; catchT = 0.45 + 0.5 * rng.uni(); }
    void warmStart()           { ignition = true; catchT = 0; omega = spec.idle * 2 * PI / 60; }

    // Offline diagnostic input, not a real-time vehicle controller.
    void setDrivenState(double r, double t, int g=0, double kmh=0,
                        double lateralG=0, double fuelFraction=1, double rpmPerSecond=0) {
        if (!externalDrive) {
            ignition = true; catchT = starter = 0; holdRpm = true;
            gasTarget = pedal = clampd(t,0,1); heat = 0.3+0.6*pedal;
            automatic = shifting = false; tcHeld = tcCut = 0;
            externalDrive = true;
        }
        omega = clampd(r,0,spec.redline*1.12)*2*PI/60;
        drivenOmegaSlope = rpmPerSecond*2*PI/60;
        setThrottle(t);
        gear = std::max(0,std::min(g,spec.gears));
        wheel = vel = std::max(0.0,kmh)/3.6;
        slip = 0;
        // Deliberately simplified: low fuel under strong lateral acceleration.
        // Disabled unless the profile explicitly opts in; no actual tank geometry.
        cornerTarget = spec.cornerStarvation * smooth01((std::fabs(lateralG)-0.35)/0.9)
                      * smooth01((0.40-fuelFraction)/0.40);
    }

    enum class Shift { Ok, AtEnd, TooFast };
    Shift shift(int dir) {
        if (spec.propeller) return Shift::AtEnd;
        const int from = shifting ? shiftTo : gear;
        int to = std::max(0, std::min(spec.gears, from + dir));
        if (to == from) return Shift::AtEnd;
        // From neutral while rolling, pick the gear that suits the speed.
        if (from == 0) while (to < spec.gears && gearRpm(to) > spec.redline * 0.85) ++to;
        if (dir < 0 && to > 0 && gearRpm(to) > spec.redline * 1.02) return Shift::TooFast;   // would over-rev
        if (shifting && swapped) { queued = dir; return Shift::Ok; }                       // finish this one first
        if (shifting) { shiftTo = to; return Shift::Ok; }
        beginShift(to);
        return Shift::Ok;
    }
    Shift userShift(int dir) { userHold = 2.5; return shift(dir); }     // the automatic leaves the driver's choice alone for a bit
    void neutral() { if (gear || shifting) { queued = 0; beginShift(0); } }
    double gearRpm(int g) const { return wheel * ratio(g) * 60 / (2 * PI); }              // rpm the wheels would ask for

    Telemetry telemetry() const {
        Telemetry t;
        t.rpm = rpm(); t.throttle = thr; t.pedal = pedal; t.brake = brake; t.clutch = 1 - clutchPedal;
        t.map = pPlenum / PATM; t.boost = boost / 1e5;
        t.kmh = vel * 3.6; t.nm = showT; t.kw = std::max(0.0, showT * omega / 1000);
        t.gear = shifting && swapped ? shiftTo : gear;
        t.running = ignition && rpm() > spec.idle * 0.5; t.limiter = limiting;
        t.shifting = shifting; t.clutchSlip = gear > 0 && !shifting && !locked && pedal > 0.03 && ignition;
        t.slip = slip; t.g = accel / 9.81; t.traction = tcCut > 0.08; t.launch = launchHold; t.automatic = automatic; t.tcOn = tcOn;
        t.overrev = rpm() > spec.redline * 1.02; t.faultCuts = faultCuts; t.vicsFraction = vicsFraction;
        return t;
    }
    double rpm() const { return omega * 60 / (2 * PI); }

    double road = 0;             // tyres and wind, a fifth microphone signal written by step()

    // One simulation step. Fills the exhaust (stereo), intake and mechanical signals.
    void step(double& exL, double& exR, double& in, double& mech) {
        pedals();
        gearbox();
        controls();
        if (externalDrive) cornerCut += (cornerTarget-cornerCut)*DT/(cornerTarget>cornerCut?0.20:0.65);
        const double dTheta = omega * DT;                               // crank radians this step
        thetaDeg += dTheta * (180 / PI);
        if (thetaDeg >= cycle) thetaDeg -= cycle;

        const double gasSpeed = 0.86 + 0.18 * heat;
        for (auto& h : headers) { h.pipe.arrive(gasSpeed); h.U = 0; }
        for (auto& b : banks) for (auto& p : b.pipes) p.arrive(gasSpeed);

        double torque = 0, knock = 0, runnerFlow = 0;
        for (auto& c : cyls) {
            if (spec.kind == Kind::TwoStroke) stepTwoStroke(c, dTheta, torque, knock, runnerFlow);
            else                              stepFourStroke(c, dTheta, torque, knock, runnerFlow);
        }

        stepIntake(runnerFlow, in);
        stepExhaust(exL, exR);
        if (spec.flap) exL = exR = flapSound();
        stepCrank(torque);
        stepMechanical(knock, mech);
        road = roadSound();

        exL *= gEx * spec.exLevel; exR *= gEx * spec.exLevel;
        in = in * gIn * spec.inLevel + blowerSound();
        if (spec.propeller) { double p = propSound(); exL += p; exR += p; }
    }

private:
    struct Cylinder {
        CylSpec s{};
        int header = 0;
        double V = 0, P = PATM, T = 400, m = 0, mf = 0;   // volume, pressure, temp, mass, fresh mass
        double back = 0;                                   // burnt gas pushed back into the intake
        double Q = 0, xb = 0, burnStart = 0, burnDur = 50; // heat release
        bool   armed = true, burning = false;
        double Ux = 0;                                     // last exhaust flow
        double trim = 1;                                   // each cylinder is a little different
        double Pcc = PATM;                                 // crankcase pressure (two-stroke)
        double lastPh = 0;
        Pipe   runner;
    };
    struct Header { Pipe pipe; int bank = 0; double U = 0, Ulast = 0; };
    struct Bank {
        std::vector<Pipe> pipes;
        std::vector<int>  heads;
        OnePole tip, n1, n2, air;
        double fuel = 0, popEnv = 0, popTail = 0, popAmp = 0, popRise = 0, popTau = 0.002, panL = 0.7, panR = 0.7;
        double pj = 0, fIn = 0;
    };

    std::vector<Cylinder> cyls;
    std::vector<Header>   headers;
    std::vector<Bank>     banks;
    Pipe duct;
    OnePole ductTip, inNoise;
    Rng rng, faultRng;
    double starvation=0, misfire=0, overrevHeadroom=0;
    unsigned faultCuts=0;

    double cycle = 720, norm = 1;             // shaft degrees per cycle; scale to 4-stroke degrees
    double Vd = 0, Vc = 0, crankR = 0, rodL = 0, pistonA = 0;
    double Aex = 0, Ain = 0, Athr = 0, Vpl = 0, restrictorArea = 0;
    double vicsFraction = 0;
    bool vicsOpen = false;

    double omega = 0, thetaDeg = 0;
    double pedal = 0, thr = 0, thrLP = 0, idleTrim = 0.02, idleAir = 0, idleSpark = 1, rateLP = 0, lastRpm = 0, brake = 0;
    double gasTarget = 0, brakeTarget = 0, clutchTarget = 0, clutchPedal = 0, want = 0, alpha = 0, lastOmega = 0;
    double pPlenum = PATM, boost = 0, turbo = 0, exFlow = 0, exFlowRef = 1, throttleFlow = 0;
    double heat = 0.4, torqueLP = 0, peakTorque = 100;
    bool   ignition = false;
    double catchT = 0, starter = 0, fuelCut = 0, limitHold = 0;
    bool   limiting = false, overrun = false, cutSpark = false;
    bool   holdRpm = false, externalDrive = false;
    double cornerTarget=0, cornerCut=0, drivenOmegaSlope=0;
    // gearbox and clutch
    int    gear = 0, shiftFrom = 0, shiftTo = 0, queued = 0;
    bool   shifting = false, swapped = false, quick = false, locked = false, automatic = false, launchHold = false;
    double shiftT = 0, bite = 1, twist = 0, shaftT = 0, autoWait = 0, userHold = 0, matchedT = 0;
    // car
    double vel = 0, accel = 0, wheel = 0, slip = 0, tyreF = 0, gTop = 1, tcCut = 0, tcHeld = 0, showT = 0;
    bool   tcOn = true;
    double bovPhase = 0, bovT = 0, bovAmp = 0, lastThr = 0;
    double phTurbo = 0, phBlower = 0, phGear = 0, phStart = 0, phProp = 0;
    OnePole bovLp, bovHp, propLp, propHp, whLp, roadLp, windLp, windHp, scrubLp;
    Biquad sq1, sq2;
    double sqEnv = 0, clunk = 0;
    double wob = 0;

    // loose flap
    double push = 0, gut = 0, tank = 1, flapX = -1, flapV = 0, flowWas = 0, leak = 0, grip = 1;
    OnePole sway, soft, wet;
    Biquad cheeks;

    Biquad res[3];
    double tick = 0; OnePole tickLp, knockHp, mechLp;

    double gEx = 1, gIn = 1, gMech = 1;

    // ---- construction --------------------------------------------------------
    void build() {
        const int n = static_cast<int>(spec.cyl.size());
        cycle = spec.kind == Kind::Rotary ? 1080 : (spec.kind == Kind::TwoStroke ? 360 : 720);
        norm  = spec.kind == Kind::Rotary ? 720.0 / 1080.0 : 1.0;
        Vd = spec.litres * 1e-3 / n;
        if (spec.kind == Kind::Rotary) Vd = spec.litres * 1e-3 / (n / 3.0);     // three faces per rotor
        Vc = Vd / (spec.compression - 1);
        const double bore = std::cbrt(4 * Vd * spec.boreStroke / PI);
        pistonA = PI * bore * bore / 4;
        crankR = Vd / pistonA / 2;
        rodL = crankR * 2 * spec.rodRatio;
        Aex = 0.120 * pistonA * spec.breath;
        Ain = 0.155 * pistonA * spec.breath;
        const int breathers = spec.kind == Kind::Rotary ? n / 3 : n;
        // Few cylinders share a throttle poorly (their intake strokes do not overlap), so it must be larger.
        Athr = 0.085 * pistonA * breathers * spec.breath * std::pow(std::max(1.0, 4.0 / breathers), 0.7);
        if (spec.kind == Kind::TwoStroke) Athr *= 1.4;
        Vpl = spec.plenum * 1e-3;
        restrictorArea = spec.restrictorCd * PI / 4 * std::pow(spec.intakeRestrictorMm * 1e-3, 2);

        const double cEx = 575, rhoEx = 0.40, cIn = 345, rhoIn = 1.19;

        int nb = 0;
        for (auto& c : spec.cyl) nb = std::max(nb, c.bank + 1);
        banks.resize(nb);
        const double Sh = PI * spec.headerDia * spec.headerDia / 4;

        cyls.resize(n);
        for (int i = 0; i < n; ++i) {
            Cylinder& c = cyls[i];
            c.s = spec.cyl[i];
            c.trim = c.s.trim * (1 + 0.012 * rng.bi());
            c.V = volume(0); c.m = PATM * c.V / (RGAS * 400);
            const double Sr = 0.28 * pistonA * spec.breath;
            c.runner.init(spec.runnerLen * (1 + 0.008 * rng.bi()), Sr, cIn, rhoIn, 6500, 1.0, 0);   // no broadband loss: it would act as an air leak
            int h = c.s.header;
            if (h < 0) h = static_cast<int>(headers.size());
            if (h >= static_cast<int>(headers.size())) {
                headers.resize(h + 1);
                headers[h].bank = c.s.bank;
                headers[h].pipe.init(c.s.headerLen * (1 + 0.004 * rng.bi()), Sh, cEx * 1.06, rhoEx, 14000, 0.985, spec.steep);
                banks[c.s.bank].heads.push_back(h);
            }
            c.header = h;
        }
        for (int b = 0; b < nb; ++b) {
            Bank& bk = banks[b];
            for (auto& p : spec.exhaust) {
                bk.pipes.emplace_back();
                // small left/right length differences keep the two tips from sounding cloned
                bk.pipes.back().init(p.len * (1 + 0.035 * b / std::max(1, nb)), PI * p.dia * p.dia / 4,
                                     cEx * 0.95, rhoEx, p.lossHz, p.gain, spec.steep);
            }
            const double rTip = spec.exhaust.back().dia / 2;
            bk.tip.set(clampd(0.18 * cEx / rTip, 800, 9000));
            bk.n1.set(3200); bk.n2.set(260); bk.air.set(spec.airHz);
            const double pan = nb == 1 ? 0 : (2.0 * b / (nb - 1) - 1) * 0.55;
            bk.panL = std::cos((pan + 1) * PI / 4); bk.panR = std::sin((pan + 1) * PI / 4);
        }

        duct.init(spec.ductLen, Athr * 1.7, cIn, rhoIn, 7000, 0.97, 0);
        ductTip.set(clampd(0.18 * cIn / std::sqrt(Athr * 1.7 / PI), 500, 6000));
        inNoise.set(3500);

        for (int i = 0; i < 3; ++i) res[i].bandpass(spec.block[i], i == 0 ? 2.2 : 3.0, SR);
        tickLp.set(5500); knockHp.set(700); mechLp.set(9000);
        kOpen = lpCoef(25); kClose = lpCoef(spec.shiftTime < 0.1 ? 18 : 11);
        bovLp.set(5200); bovHp.set(900); propLp.set(700); propHp.set(60); whLp.set(9000);
        roadLp.set(260); windLp.set(900); windHp.set(250); scrubLp.set(2600);
        sway.set(2.5); soft.set(2600); wet.set(3500); cheeks.bandpass(250, 1.1, SR);
        sq1.bandpass(815, 14, SR); sq2.bandpass(1240, 11, SR);

        const double perCycle = spec.kind == Kind::TwoStroke ? 2 : 1;
        const double shown = spec.litres * (spec.kind == Kind::Rotary ? 2 : 1);
        peakTorque = 95 * shown * perCycle * (1 + 0.8 * spec.boostBar);
        exFlowRef = shown * 1e-3 * perCycle * 1.1 * spec.redline / 120 * 0.42;
        gTop = spec.ratios.empty() ? spec.redline * 2 * PI / 60 / (spec.vmax / 3.6)
                                  : spec.ratios.back() * spec.finalDrive / spec.tyreRadius;
    }

    // Run on a virtual dyno for a moment and set each microphone to the same level,
    // so exLevel / inLevel / mechLevel mean the same thing for every engine.
    void calibrateLevels() {
        Engine t(spec, false);
        t.setStarvation(0); t.setMisfire(0); t.setOverrev(0);
        t.ignition = true; t.holdRpm = true; t.gasTarget = t.pedal = 1; t.heat = 1; t.turbo = 1;
        t.omega = spec.redline * 0.7 * 2 * PI / 60;
        double e = 0, i = 0, m = 0; int k = 0;
        OnePole hL, hR, hI; hL.set(35); hR.set(35); hI.set(35);
        const int warm = static_cast<int>(SR * 0.45), total = static_cast<int>(SR * 0.85);
        t.spec.exLevel = t.spec.inLevel = t.spec.mechLevel = 1; t.muteExtras = true;
        for (int s = 0; s < total; ++s) {
            double a, b, c, d; t.step(a, b, c, d);
            a = hL.hp(a); b = hR.hp(b); c = hI.hp(c);
            if (s > warm) { e += a * a + b * b; i += c * c; m += d * d; ++k; }
        }
        gEx = 1 / std::sqrt(e / k + 1e-12);
        gIn = 1 / std::sqrt(i / k + 1e-12);
        gMech = 1 / std::sqrt(m / k + 1e-12);
    }
    bool muteExtras = false;

    // ---- geometry ------------------------------------------------------------
    double volume(double deg) const {
        const double a = deg * PI / 180;
        if (spec.kind == Kind::Rotary) return Vc + Vd * 0.5 * (1 - std::cos(a));
        const double s = crankR * std::sin(a);
        return Vc + pistonA * (crankR + rodL - crankR * std::cos(a) - std::sqrt(rodL * rodL - s * s));
    }
    // Opening of a valve (smooth cam) or port (quick, square-ish) at an angle, 0..1.
    double opening(double ph, double open, double close) const {
        double u = (ph - open) / (close - open);
        if (u <= 0 || u >= 1) return 0;
        double s = std::sin(PI * u);
        return spec.kind == Kind::FourStroke ? s * s * (1.35 - 0.35 * s * s) : std::sqrt(s);
    }

    // ---- the driver's feet ----------------------------------------------------------
    static double travel(double now, double to, double secondsUp, double secondsDown) {
        return now + clampd(to - now, -DT / secondsDown, DT / secondsUp);
    }
    void pedals() {
        pedal       = travel(pedal, gasTarget, spec.pedalTime, spec.pedalTime * 0.55);
        brake       = travel(brake, brakeTarget, 0.25, 0.12);
        clutchPedal = travel(clutchPedal, clutchTarget, 0.09, 0.11);
    }

    // ---- gearbox: what the driver's hand, foot and the gearbox do during a shift ----------
    void beginShift(int to) {
        shiftFrom = gear; shiftTo = to; shifting = true; swapped = false; shiftT = matchedT = 0;
        quick = spec.shiftTime < 0.1 && gear > 0 && to > gear;
        if (gear == 0) { bite = 0; locked = false; }
    }
    void swapGear() {
        gear = shiftTo; swapped = true; twist = 0;
        clunk = 6.0 + 9.0 * clampd(std::fabs(shaftT) / peakTorque, 0, 1);              // dogs / synchros engaging
    }
    void finishShift() {
        shifting = false; autoWait = std::max(0.30, userHold); userHold = 0;
        if (queued) { const int q = queued; queued = 0; shift(q); }
    }
    void gearbox() {
        alpha += ((omega - lastOmega) / DT - alpha) * DT * 70; lastOmega = omega;          // crank acceleration
        want = pedal; cutSpark = false;
        if (externalDrive) { launchHold=false; tcCut=tcHeld=0; return; }
        double biteTo = 1, open = 0.045, close = 0.12;
        launchHold = spec.launchEnabled && spec.crackle >= 0.3 && !spec.diesel && ignition && gear == 1 && !shifting
                     && brake > 0.35 && pedal > 0.75 && vel < 0.7;

        if (shifting) {
            shiftT += DT;
            const double S = spec.shiftTime, idleW = spec.idle * 2 * PI / 60, redW = spec.redline * 2 * PI / 60;
            const double wt = std::max(wheel * ratio(shiftTo), idleW);                     // crank speed the new gear needs
            if (shiftTo == 0) {                                                            // out of gear
                biteTo = 0; open = 0.025;
                if (bite < 0.05 || gear == 0) { swapGear(); bite = 1; locked = false; finishShift(); }
            } else if (quick) {                                                            // sequential / dual clutch, foot stays down
                cutSpark = !(swapped && omega < wt * 1.05) && shiftT < S * 1.2 + 0.15;
                open = S * 0.3; close = S * 0.6;
                biteTo = swapped ? 1 : 0;
                if (!swapped && bite < 0.1 && shiftT > S * 0.5) { swapGear(); locked = true; }
                if (swapped && bite > 0.99 && !cutSpark) finishShift();
            } else if (shiftTo > shiftFrom && shiftFrom > 0) {                              // foot lifts, clutch, lever, clutch, foot down
                want = swapped ? pedal * smooth01((bite - 0.25) / 0.6) : 0;
                biteTo = swapped || shiftT < 0.03 ? 1 : 0;
                close = S * 0.8;
                if (!swapped && bite < 0.05 && shiftT > S * 0.6) { swapGear(); locked = wt > idleW * 1.1; }
                if (swapped && bite > 0.99) finishShift();
            } else {                                                                       // down: blip the gas to match revs
                if (!swapped && bite < 0.05 && shiftT > S * 0.5) { swapGear(); locked = wt > idleW * 1.1; bite = 0; }
                const double ahead = omega + alpha * 0.050;                                 // where the revs are heading
                if (std::fabs(omega - wt) < 0.030 * redW) matchedT += DT;
                const bool ready = swapped && (matchedT > 0.012 || shiftT > S + 0.50);
                biteTo = ready ? 1 : 0; close = 0.10;
                const double blip = clampd(9.0 * (wt * 1.01 - ahead) / redW + 0.05, 0, 0.95);
                want = ready ? std::max(pedal * smooth01((bite - 0.2) / 0.6), blip * (1 - bite) * 0.4) : blip;
                if (ready && bite > 0.99) finishShift();
            }
        } else if (automatic) automaticShifts();
        bite = travel(bite, biteTo, close, open);

        // Traction control: closes the throttle a little and drops the odd spark.
        if (tcOn && gear > 0 && !launchHold && pedal > 0.03) {
            const double over = slip - 0.17;                                            // aim for the peak of the tyre's grip
            tcHeld = clampd(tcHeld + over * DT * (over > 0 ? 9 : 14), 0, 0.8);
            tcCut = clampd(tcHeld + 0.6 * over, 0, 0.9) * (tcHeld > 0 ? 1 : 0);
        } else tcHeld = tcCut = 0;
        want *= 1 - 0.8 * tcCut;
    }
    void automaticShifts() {
        if (autoWait > 0) { autoWait -= DT; return; }
        const double red = spec.redline, r = rpm();
        if (!ignition || r < spec.idle * 0.7) return;
        if (gear == 0) { if (pedal > 0.03) shift(+1); return; }
        const double up = std::max(spec.idle * 1.8, red * (0.29 + 0.685 * pedal));
        const double down = red * std::max(0.17 + 0.55 * pedal, brake > 0.1 ? 0.32 + 0.34 * brake : 0.0);
        if (gear < spec.gears && locked && pedal > 0.02 && r > up && std::fabs(slip) < 0.25) shift(+1);
        else if (gear > 1 && gearRpm(gear - 1) < down) shift(-1);
    }

    // ---- idle control, limiter, turbo --------------------------------------------------
    void controls() {
        const double r = rpm(), red = spec.redline;
        thrLP += (want > thrLP ? kOpen : kClose) * (want - thrLP);

        // Idle governor: bleeds in just enough air (diesel: fuel) to keep the engine turning.
        const double err = clampd((spec.idle - r) / spec.idle, -1, 1);
        rateLP += ((r - lastRpm) / (DT * spec.idle) - rateLP) * DT * 12;    // idle speeds gained per second
        lastRpm = r;
        if (ignition && !holdRpm && r < spec.idle * 2.2 && thrLP < 0.03 && catchT <= 0 && !(gear > 0 && locked))
            idleTrim = clampd(idleTrim + clampd(err, -0.3, 0.4) * DT * (spec.diesel ? 0.35 : 0.014), 0.0005, spec.diesel ? 0.45 : 0.08);
        if (spec.diesel) { thr = clampd(std::max(thrLP, clampd(idleTrim + 0.30 * err, 0, 0.5)), 0, 1); idleAir = 0; }
        else             { thr = clampd(thrLP, 0, 1); idleAir = clampd(idleTrim + 0.012 * err - 0.002 * rateLP, 0, 0.12); }
        idleSpark = r < spec.idle * 1.5 && thr < 0.05 ? clampd(1 + 2.5 * err, 0.45, 1.25) : 1;
        if (!ignition) thr = idleAir = 0;

        // Rev limiter: cuts the spark until the revs have dropped a little. Holding the brake
        // and the gas in first gear uses it as launch control, at a lower speed.
        const double lim = launchHold ? spec.idle + 0.42 * (red - spec.idle) : red * (1 + overrevHeadroom);
        if (limiting) { limitHold -= DT; if (limitHold <= 0 && r < lim * 0.978) limiting = false; }
        else if (r > lim && !holdRpm) { limiting = true; limitHold = 0.012; }

        // Overrun: most injected engines stop fuelling when you lift off, and ease it back in near idle.
        overrun = want < 0.02 && thrLP < 0.08 && !spec.diesel && r > spec.idle * (overrun ? 1.5 : 2.0);
        fuelCut = clampd(fuelCut + DT * (overrun ? 7.0 : (want > 0.02 ? -40.0 : -4.0)), 0, 1);
        if (catchT > 0) catchT -= DT;                                   // still cranking, not caught yet
        spark = ignition && !cutSpark && !limiting && catchT <= 0;

        if (starter > 0) { starter -= DT; if (r > spec.idle * 0.7) starter = 0; }
        else if (ignition && !holdRpm && r < spec.idle * 0.35) starter = 2.0;          // about to stall: crank it again

        // Forced induction
        if (spec.blown == Blown::Turbo) {
            double drive = clampd(exFlow / exFlowRef, 0, 1.6);
            double target = std::min(1.0, std::pow(drive, 0.8) * (0.25 + 0.75 * thr));
            double tau = (target > turbo ? 0.55 : 0.85) * spec.spool;
            turbo += (target - turbo) * DT / tau;
            boost = spec.boostBar * 1e5 * turbo * turbo;
            if (lastThr - thrLP > 0.35 && boost > 0.22e5 && bovT <= 0 && spec.bov != Valve::None) {
                bovT = spec.bov == Valve::BlowOff ? 0.55 : 0.95;
                bovAmp = clampd(boost / (spec.boostBar * 1e5), 0, 1); bovPhase = 0;
                if (spec.bov == Valve::BlowOff) turbo *= 0.8;
            }
            lastThr += (thrLP - lastThr) * DT * 9;
        } else if (spec.blown == Blown::Roots) {
            boost = spec.boostBar * 1e5 * smooth01(thr * 1.3) * clampd(r / red * 1.8, 0, 1);
        }
        double load = clampd(exFlow / exFlowRef, 0, 1);
        heat += (load - heat) * DT * 1.2;
    }
    bool spark = false;
    double kOpen = 0, kClose = 0;                                       // throttle plate speed

    // ---- combustion ------------------------------------------------------------
    // Called once per cycle: decides how much heat this charge will release and when.
    void armCombustion(Cylinder& c) {
        const double n = clampd(rpm() / spec.redline, 0, 1);
        const double fresh = clampd(c.mf / std::max(c.m, 1e-9), 0, 1), residual = 1 - fresh;
        const double fuelMix = 2.55e6;                                   // J per kg of mixture
        double eff = 1, late = 0;
        c.burning = false;

        // Manual simulated fuel/ignition faults. Separate RNG keeps the nominal
        // calibration deterministic; starvation worsens under load.
        const double combined = 1 - (1-starvation)*(1-cornerCut);
        const double starving = combined * (0.15 + 0.85 * thr);
        if (ignition && catchT <= 0 && (combined > 0 || misfire > 0)) {
            if (starving > 0 && faultRng.uni() < starving * 0.85) { ++faultCuts; return; }
            if (misfire > 0 && faultRng.uni() < misfire * 0.75) {
                if (!spec.diesel) banks[c.s.bank].fuel += c.mf * 0.25;
                ++faultCuts; return;
            }
        }

        if (spec.diesel) {
            if (!ignition || limiting || catchT > 0) return;
            double full = c.mf * 1.75e6;
            c.Q = full * (1 - 0.55 * starving) * std::min(1.0, thr) * (1 + spec.burnVar * rng.gauss()) * c.trim;
            if (rpm() > spec.redline * 0.97) c.Q *= clampd((spec.redline * 1.03 - rpm()) / (spec.redline * 0.06), 0, 1);
            c.burnStart = -9 - 7 * n; c.burnDur = 62;
            c.burning = c.Q > 0; c.xb = 0;
            c.mf *= 1 - 0.9 * clampd(c.Q / std::max(full, 1e-9), 0, 1);      // oxygen used up
            return;
        }
        // Exhaust gas left in the cylinder slows and sometimes kills the burn -> lumpy idle.
        double dil = clampd((residual - 0.16) / 0.40, 0, 1);
        // Combustion is steadier at full load than at idle.
        const double steady = 1 - 0.65 * clampd(pPlenum / PATM, 0, 1);
        eff = 1 - 0.45 * dil + (spec.burnVar * steady * 1.4 + 0.16 * dil) * rng.gauss();
        bool fire = spark && !(rng.uni() < (dil - 0.62) * 0.9) && !(rng.uni() < tcCut * 0.5);

        if (fire && fuelCut > 0) {
            // On the overrun a crackle tune fires a few cylinders very late, straight into the exhaust.
            if (rng.uni() < spec.crackle * 0.45 * fuelCut) { late = 48 + 25 * rng.uni(); eff *= 0.95; }
            else if (rng.uni() < fuelCut) { banks[c.s.bank].fuel += c.mf * spec.crackle * 0.6; return; }
        }
        if (!fire) {
            if (catchT <= 0) banks[c.s.bank].fuel += c.mf * (0.25 + spec.crackle);        // unburnt mixture leaves
            return;
        }
        c.Q = c.mf * fuelMix * (1 - 0.55 * starving) * clampd(eff, 0.1, 1.25) * c.trim * idleSpark;
        double adv = 9 + 17 * n + 6 * (1 - clampd(pPlenum / PATM, 0, 1)) - 6 * dil;
        if (spec.boostBar > 0) adv -= 5 * boost / (spec.boostBar * 1e5);
        c.burnStart = -adv + late;
        c.burnDur = spec.burnDur * (1 + 0.55 * dil) * (1 + 0.08 * steady * rng.gauss());
        c.burning = true; c.xb = 0;
        c.mf *= 0.02;                                                    // burnt: no longer fresh mixture
    }

    double burnHeat(Cylinder& c, double ph) {                            // ph: -360..360 around TDC
        if (!c.burning || ph < c.burnStart) return 0;
        double u = (ph - c.burnStart) / c.burnDur, x;
        if (u >= 1) { x = 1; c.burning = false; }
        else {
            x = 1 - std::exp(-6 * u * u * u);
            if (spec.diesel) {                                           // premixed "clack", then the slow burn
                double p = clampd(u / 0.085, 0, 1);
                double share = 0.34 - 0.20 * thr;
                x = share * p * p * (3 - 2 * p) + (1 - share) * (1 - std::exp(-4.6 * u));
            }
        }
        double dq = c.Q * std::max(0.0, x - c.xb);
        c.xb = std::max(c.xb, x);
        return dq;
    }

    // Shared by all engine types: compression/expansion, heat release, wall losses, crank torque.
    void compress(Cylinder& c, double Vn, double ph, double dTheta, double under, double& torque, double& knock) {
        const double P0 = c.P, r = (Vn - c.V) / Vn;
        c.P *= 1 - GAM * r + 0.5 * GAM * (GAM - 1) * r * r;
        double dq = burnHeat(c, ph);
        c.T = c.P * Vn / (c.m * RGAS);
        const double hA = 1500 * pistonA * (0.25 + c.P * 4e-7) * (0.4 + omega * 2.2e-3);
        dq -= hA * (c.T - 460) * DT * 2.2;
        c.P += (GAM - 1) * dq / Vn;
        if (c.P < 3000) c.P = 3000;
        if (dTheta > 1e-7) torque += (0.5 * (P0 + c.P) - under) * (Vn - c.V) / dTheta;
        knock += c.P - P0;
        c.V = Vn;
    }

    void exhaustFlow(Cylinder& c, double A) {
        Header& h = headers[c.header];
        if (A <= 1e-9) { c.Ux = 0; return; }
        double Up;
        const double Pp = PATM + 2 * h.pipe.outB + h.pipe.Z * (h.Ulast - c.Ux);
        const double md = valveFlow(c.P, c.T, c.V, Pp, 850, h.pipe.Z, A, Up);
        moveMass(c, md, 850, 0);
        Up *= (1 + 0.04 * spec.exNoise * rng.bi());               // turbulent jet at the valve
        c.Ux = Up; h.U += Up;
        exFlow += std::max(0.0, md) * DT * 6;
    }

    // Move mass across a cylinder boundary (md > 0 leaves). fresh: share of incoming gas that can burn.
    void moveMass(Cylinder& c, double md, double Tin, double fresh) {
        const double dm = md * DT;
        if (dm >= 0) {
            double f = std::min(0.5, dm / c.m);
            c.P -= GAM * RGAS * c.T * dm / c.V;
            // Two-stroke ports aim the fresh charge away from the exhaust, so mostly burnt gas leaves first.
            const double lost = spec.kind == Kind::TwoStroke ? 0.3 : 1.0;
            c.m *= 1 - f; c.mf = std::min(c.mf * (1 - f * lost), c.m * 0.97);
        } else {
            c.P -= GAM * RGAS * Tin * dm / c.V;
            c.m -= dm; c.mf -= dm * fresh;
        }
        c.P = std::max(c.P, 3000.0);
        c.T = c.P * c.V / (c.m * RGAS);
    }

    // ---- four-stroke piston and rotary -------------------------------------------
    void stepFourStroke(Cylinder& c, double dTheta, double& torque, double& knock, double& runnerFlow) {
        double sh = thetaDeg - c.s.fireDeg;
        if (sh < 0) sh += cycle;
        const double a = sh * norm;                                      // 0..720, 0 = firing TDC
        const double ph = a > 360 ? a - 720 : a;
        if (c.lastPh < -75 && ph >= -75) armCombustion(c);
        valveTicks(c, a);
        c.lastPh = ph;

        compress(c, volume(a), ph, dTheta, PATM, torque, knock);
        exhaustFlow(c, Aex * opening(a, spec.evo, spec.evc));

        c.runner.arrive(1.0);
        double Up = 0;
        const double Aiv = Ain * opening(a, spec.ivo, spec.ivc);
        if (Aiv > 1e-9) {
            const double Pp = PATM + 2 * c.runner.outB;
            const double md = valveFlow(c.P, c.T, c.V, Pp, 315, c.runner.Z, Aiv, Up);
            intakeMass(c, md);
        }
        finishRunner(c, Up, runnerFlow);
    }

    void intakeMass(Cylinder& c, double md) {
        if (md >= 0) { c.back += md * DT * (1 - c.mf / c.m); moveMass(c, md, 315, 1); }
        else {
            double burnt = std::min(c.back, -md * DT);                    // re-breathes its own exhaust first
            c.back -= burnt;
            moveMass(c, md, 315 + 250 * burnt / std::max(1e-12, -md * DT), 1 - burnt / std::max(1e-12, -md * DT));
        }
    }
    void finishRunner(Cylinder& c, double Up, double& runnerFlow) {
        const double plen = pPlenum - PATM;
        const double inF = c.runner.outB + c.runner.Z * Up;
        const double inB = plen - c.runner.outF;
        runnerFlow += (c.runner.outF - inB) * c.runner.Y;
        c.runner.send(inF, inB);
    }

    // ---- two-stroke: ports plus crankcase pumping ----------------------------------
    void stepTwoStroke(Cylinder& c, double dTheta, double& torque, double& knock, double& runnerFlow) {
        double a = thetaDeg - c.s.fireDeg;
        if (a < 0) a += 360;
        const double ph = a > 180 ? a - 360 : a;
        if (c.lastPh < -75 && ph >= -75) armCombustion(c);
        c.lastPh = ph;

        const double Vn = volume(a);
        const double Vcc = 2.5 * Vd - (Vn - Vc), VccOld = 2.5 * Vd - (c.V - Vc);
        c.Pcc *= std::pow(VccOld / Vcc, 1.35);
        compress(c, Vn, ph, dTheta, c.Pcc, torque, knock);
        exhaustFlow(c, Aex * 2.3 * opening(a, spec.evo, 360 - spec.evo));

        // transfer ports: crankcase -> cylinder
        const double At = Ain * 1.9 * opening(a, spec.ivo, 360 - spec.ivo);
        if (At > 1e-9) {
            double U;
            const double md = valveFlow(c.P, c.T, c.V, c.Pcc, 330, GAM * c.Pcc * DT / Vcc, At, U);
            intakeMass(c, md);
            c.Pcc += GAM * RGAS * 330 * md * DT / Vcc;
        }
        // reed valve: intake -> crankcase, one way only
        c.runner.arrive(1.0);
        double Up = 0;
        const double Pp = PATM + 2 * c.runner.outB;
        if (Pp > c.Pcc) {
            const double md = valveFlow(c.Pcc, 330, Vcc, Pp, 305, c.runner.Z, Ain * 1.1, Up);
            c.Pcc -= GAM * RGAS * 305 * md * DT / Vcc;
        }
        finishRunner(c, Up, runnerFlow);
    }

    // ---- intake manifold, throttle and air inlet -------------------------------------
    void stepIntake(double runnerFlow, double& in) {
        duct.arrive(1.0);
        // The duct's engine end is at the throttle, its far end is the open inlet.
        const double open = spec.diesel ? 1.0 : std::min(1.0, 0.0004 + idleAir + std::pow(thr, 1.7));
        double volume = Vpl;
        if (spec.vicsSwitchRpm > 0) {
            // The switched resonance chamber is approximated as additional
            // acoustic compliance. Hysteresis and a short actuator response
            // avoid discontinuities; this is not measured manifold geometry.
            if (rpm() >= spec.vicsSwitchRpm + 50) vicsOpen = true;
            if (rpm() <= spec.vicsSwitchRpm - 50) vicsOpen = false;
            vicsFraction += ((vicsOpen ? 1.0 : 0.0) - vicsFraction) * DT / 0.08;
            volume += vicsFraction * spec.vicsExtraLitres * 1e-3;
        }
        double area = Athr * open;
        if (restrictorArea > 0) {
            // Two serial orifice losses: pressure drop is proportional to
            // U^2 / A^2. The equivalent effective area is load dependent.
            const double ratio = area / restrictorArea;
            area /= std::sqrt(1 + ratio * ratio);
        }
        double Ud = 0;
        const double md = valveFlow(pPlenum, 320, volume, PATM + boost + 2 * duct.outB, 310, duct.Z, area, Ud);
        const double Pup = md >= 0 ? pPlenum : PATM + boost + 2 * duct.outB;
        pPlenum += 1.4 * DT / volume * (runnerFlow * pPlenum - md / std::max(1e-3, Pup) * RGAS * 312 * Pup);
        if (omega < 5) pPlenum += (PATM - pPlenum) * DT * 3;
        pPlenum = clampd(pPlenum, 0.12 * PATM, 6 * PATM);
        throttleFlow += 0.02 * (-md - throttleFlow);

        const double hiss = inNoise.lp(rng.bi()) * std::fabs(Ud) * duct.Z * 0.05;
        const double back = -ductTip.lp(duct.outF) * 0.96;
        in = duct.outF + back + hiss;
        duct.send(duct.outB + duct.Z * Ud, back);
    }

    // ---- exhaust system ----------------------------------------------------------------
    void stepExhaust(double& exL, double& exR) {
        exL = exR = 0;
        exFlow -= exFlow * DT * 6;
        for (auto& b : banks) {                                            // headers meet at the collector
            Pipe& p0 = b.pipes[0];
            double num = p0.Y * p0.outB, den = p0.Y;
            for (int h : b.heads) { num += headers[h].pipe.Y * headers[h].pipe.outF; den += headers[h].pipe.Y; }
            b.pj = (2 * num + afterfire(b)) / den;
        }
        const size_t np = banks[0].pipes.size();
        for (auto& b : banks) for (int h : b.heads) {
            Header& H = headers[h];
            H.pipe.send(H.pipe.outB + H.pipe.Z * H.U, b.pj - H.pipe.outF);
            H.Ulast = H.U;
        }
        for (auto& b : banks) b.fIn = b.pj - b.pipes[0].outB;

        for (size_t k = 0; k < np; ++k) {
            if (k + 1 < np) {
                double avg = 0;
                for (auto& b : banks) {
                    Pipe &p = b.pipes[k], &q = b.pipes[k + 1];
                    b.pj = 2 * (p.Y * p.outF + q.Y * q.outB) / (p.Y + q.Y);
                    avg += b.pj;
                }
                avg /= static_cast<double>(banks.size());
                const double mix = static_cast<int>(k) == spec.crossAfter ? spec.crossMix : 0;
                for (auto& b : banks) {
                    Pipe &p = b.pipes[k], &q = b.pipes[k + 1];
                    const double pj = b.pj + mix * (avg - b.pj);
                    const double nextIn = pj - q.outB;
                    p.send(b.fIn, pj - p.outF);
                    b.fIn = nextIn;
                }
            } else {
                for (auto& b : banks) {                                    // the tailpipe tip
                    Pipe& p = b.pipes[k];
                    const double back = -b.tip.lp(p.outF) * 0.88;
                    double rad = p.outF + back;
                    const double flow = std::fabs(p.outF - back);
                    double nz = b.n1.lp(rng.bi()); nz -= b.n2.lp(nz);
                    rad += nz * flow * 0.022 * spec.exNoise;
                    p.send(b.fIn, back);
                    rad = b.air.lp(rad);
                    exL += rad * b.panL; exR += rad * b.panR;
                }
            }
        }
    }

    // Unburnt mixture lighting up in the hot exhaust: the pops and bangs.
    double afterfire(Bank& b) {
        b.fuel -= b.fuel * DT * 1.6;
        if (b.popEnv < 0.02) {
            const double unit = Vd * 1.2;
            const double f = b.fuel / unit;
            if (f > 0.15 && heat > 0.12 && rng.uni() < DT * std::min(f, 6.0) * 7.0 * (0.15 + spec.crackle)) {
                b.popAmp = std::min(f, 4.0) * (0.25 + rng.uni()) * unit * 55000;
                b.popEnv = b.popTail = 1; b.popRise = 0; b.popTau = 0.0010 + 0.0022 * rng.uni();
                b.fuel *= 0.35;
            }
        }
        if (b.popTail <= 1e-4) return 0;
        b.popEnv  -= b.popEnv * DT / b.popTau;
        b.popTail -= b.popTail * DT / (b.popTau * 4);
        b.popRise += (1 - b.popRise) * DT / 0.00012;
        // The burning pocket swells, then shrinks again as it cools: a crack, not a thud.
        // Limited so it never exceeds a strong blowdown pulse.
        const double swell = (b.popEnv - 0.25 * b.popTail) * b.popRise;
        return clampd(b.popAmp * 1.25 * swell, -0.25, 0.60) * (1 + 0.5 * rng.bi());
    }

    // ---- a loose flap ---------------------------------------------------------------------
    // Gas pressure pushes the flap open, the pressure drops, the flap slaps shut, and again.
    // Nothing times it: the pitch comes from its tension, which is never steady.
    double flapSound() {
        const double n = clampd(rpm() / spec.redline, 0, 1);
        tank += DT * (thr > 0.05 ? (0.25 - tank) / 3.0 : (1 - tank) / 1.2);               // a long one runs out of pressure
        if (leak > 0) leak -= DT; else if (thr < 0.05 && rng.uni() < DT * 0.35) leak = 0.05 + 0.15 * rng.uni();
        const double to = std::sqrt(thr) * (1.3 + 1.7 * tank) * (spark ? 1 : 0.3) + (leak > 0 ? 1.25 : 0);
        push += (to - push) * DT / (to > push ? 0.02 : 0.25);

        const double tune = (50 + 45 * n) * (0.45 + 0.35 * std::min(push, 3.0)) * std::exp(30 * sway.lp(rng.bi()));      // Hz
        const double w = 2 * PI * tune, open = 0.1 * std::tanh(25 * std::max(0.0, flapX)), flow = open * std::sqrt(gut);
        gut = std::max(0.0, gut + DT * (90 * (push - gut) - 3500 * flow));
        const bool shut = flapX < 0;
        flapV += DT * (w * w * (gut - grip - flapX * (shut ? 4 : 1)) - w * (shut ? 1.6 : 0.25) * flapV);
        flapX += DT * flapV;
        if (!shut && flapX < 0) grip = 1 + 0.22 * rng.uni() * (rng.uni() < 0.12 * (1.6 - tank) ? 2 : 1);                  // sticks a little differently each time

        const double jet = flow * (1 + 0.10 * wet.lp(rng.bi()));                           // the air is turbulent
        const double y = soft.lp((jet - flowWas) * SR / 2000); flowWas = jet;
        return y + 0.7 * cheeks.run(y);
    }

    // ---- crankshaft, clutch, gearbox, car -----------------------------------------------
    double ratio(int g) const {
        if (g <= 0) return 0;
        if (!spec.ratios.empty()) return spec.ratios.at(static_cast<size_t>(g - 1)) * spec.finalDrive / spec.tyreRadius;
        if (spec.gears == 1) return gTop;
        double u = static_cast<double>(spec.gears - g) / (spec.gears - 1);
        return gTop * std::pow(spec.spread, std::pow(u, 1.12));
    }
    void stepCrank(double gasTorque) {
        const double n = omega * 60 / (2 * PI) / spec.redline;
        const double vol = spec.litres * 1e-3 * (spec.kind == Kind::Rotary ? 2 : 1);
        const double fmep = (0.55 + 0.45 * n + 0.75 * n * n) * 1e5 * spec.friction;
        const double strokes = spec.kind == Kind::TwoStroke ? 2 * PI : 4 * PI;
        double T = gasTorque;
        double drag = fmep * vol / strokes;
        if (spec.blown == Blown::Roots) drag += 0.10 * boost * vol / strokes * 4;
        T -= omega > 0.5 ? drag : drag * omega * 2;

        if (starter > 0) {
            const double cranking = 27.0;                                   // rad/s, about 260 rpm
            T += std::max(0.0, cranking * 1.25 - omega) * peakTorque * 0.09;
        }
        torqueLP += (T - torqueLP) * DT * 14;
        showT += (T - showT) * DT * 5;

        double load = 0;
        if (spec.propeller) {
            const double wr = spec.redline * 0.97 * 2 * PI / 60;
            load = peakTorque * 0.92 * (omega / wr) * (omega / wr);
        } else if (!externalDrive) {
            load = clutchTorque();
            stepCar(load * ratio(gear) * 0.94);
        }
        if (!holdRpm) omega = std::max(0.0, omega + (T - load) / spec.inertia * DT);
        else if(externalDrive && drivenOmegaSlope!=0)
            omega = clampd(omega + drivenOmegaSlope*DT,0,spec.redline*1.12*2*PI/60);
    }

    // The clutch is a friction plate in series with a springy driveline. It locks once both
    // sides turn together, and slips when asked for more torque than it is clamped for.
    double clutchTorque() {
        if (gear == 0) { twist = shaftT = 0; locked = false; return 0; }
        const double idleW = spec.idle * 2 * PI / 60, redW = spec.redline * 2 * PI / 60;
        const double wg = wheel * ratio(gear), d = omega - wg;
        double engage = bite * (1 - smooth01(clutchPedal * 1.15));
        if (locked && !shifting && (wg < idleW * 0.90 || (pedal < 0.03 && wg < idleW * 1.12))) locked = false;
        if (!locked) {                                                    // pulling away: hold the revs up and let it slip
            const double lift = std::pow(pedal, 1.3);
            const double bitePoint = idleW * 1.42 * (1 - lift) + (idleW + 0.34 * (redW - idleW)) * lift;
            engage *= launchHold ? 0 : smooth01((omega - 0.82 * bitePoint) / (0.55 * bitePoint));
            if (std::fabs(d) < 0.012 * redW && wg > idleW * 1.15 && bite > 0.9 && clutchPedal < 0.1) locked = true;
        }
        const double cap = peakTorque * 2.3 * engage * std::sqrt(engage);
        if (cap < 1e-6) { twist = shaftT = 0; return 0; }
        const double wn = 2 * PI * (3.6 + 0.9 * gear), K = spec.inertia * wn * wn, C = 2 * 0.24 * spec.inertia * wn;
        twist += d * DT;
        double Ts = K * twist + C * d;
        if (std::fabs(Ts) > cap) { Ts = Ts > 0 ? cap : -cap; twist = (Ts - C * d) / K; }
        shaftT = Ts;
        return Ts;
    }

    // Driven wheels and car are separate, joined by tyre grip, so the wheels can spin or lock.
    void stepCar(double drive) {
        const double m = spec.mass, mw = m * 0.05;
        slip = (wheel - vel) / std::max(1.5, std::max(wheel, vel));
        tyreF = m * 9.81 * spec.grip * std::sin(1.5 * std::atan(8.5 * slip));
        const double stop = brake * std::min(9.0, spec.grip * 10.5) * m;
        const double top = spec.vmax / 3.6, dragK = peakTorque * 0.85 * gTop / (top * top);
        const double before = vel;
        wheel += DT / mw * (drive - tyreF - 0.35 * stop * clampd(wheel * 8, 0, 1));
        vel   += DT / m * (tyreF - 0.65 * stop * clampd(vel * 8, 0, 1) - 0.12 * m * clampd(vel * 4, 0, 1) - dragK * vel * vel);
        if (wheel < 0) wheel = 0;
        if (vel < 0) vel = 0;
        accel += ((vel - before) / DT - accel) * DT * 12;                  // smoothed for the g-meter
    }

    // ---- valve train, block, starter, gears -----------------------------------------------
    void valveTicks(Cylinder& c, double a) {
        const double prev = c.lastPh < 0 ? c.lastPh + 720 : c.lastPh;
        if (spec.kind != Kind::FourStroke) return;
        const double n = 0.25 + rpm() / spec.redline;
        if (prev < spec.ivc && a >= spec.ivc) tick += n * n * (0.7 + 0.5 * rng.uni());
        if (prev < spec.evc && a >= spec.evc && prev > 90) tick += n * n * (0.5 + 0.5 * rng.uni());
    }
    void stepMechanical(double knock, double& mech) {
        const double k = knockHp.hp(knock) * 2.2e-4;
        clunk -= clunk * DT * 420;
        const double ex = k + tickLp.lp(tick * (0.6 + rng.bi())) * 2.0 + clunk * (0.7 + 0.6 * rng.bi());
        tick -= tick * DT * 2600;
        double y = res[0].run(ex) * 1.2 + res[1].run(ex) + res[2].run(ex) * 0.8;
        mech = mechLp.lp(y) * gMech * spec.mechLevel;
        if (muteExtras) return;

        if (starter > 0 && !spec.flap) {                                    // starter motor pinion whine
            phStart += omega * 11.5 * DT; if (phStart > 2 * PI) phStart -= 2 * PI;
            const double s = std::sin(phStart * 1.0) + 0.6 * std::sin(phStart * 2 + 0.4) + 0.35 * std::sin(phStart * 5) + 0.25 * rng.bi();
            mech += s * 0.05 * clampd(omega / 20, 0, 1);
        }
        if (spec.gearWhine > 0 && gear > 0 && !spec.propeller) {            // straight-cut gears
            phGear += wheel * gTop * (1.6 + 0.12 * gear) * 7.0 * DT;
            if (phGear > 2 * PI) phGear -= 2 * PI * std::floor(phGear / (2 * PI));
            const double l = 0.3 + clampd(std::fabs(shaftT) / peakTorque, 0, 1);
            mech += (std::sin(phGear) + 0.4 * std::sin(2 * phGear)) * spec.gearWhine * l * 0.05 * clampd(vel / 25, 0, 1);
        }
    }
    double roadSound() {
        if (muteExtras || spec.propeller) return 0;
        const double n = rng.bi(), sp = vel / 40;
        double y = roadLp.lp(n) * 3.0 * std::min(1.5, sp) + windHp.hp(windLp.lp(n)) * 0.95 * sp * sp;
        // Tyres past their grip: scrub plus a wavering squeal.
        const double over = clampd((std::fabs(slip) - 0.16) * 4, 0, 1) * clampd(std::fabs(wheel - vel) / 2.0, 0, 1);
        sqEnv += (over - sqEnv) * DT * (over > sqEnv ? 25 : 12);
        if (sqEnv > 0.002) y += sqEnv * ((sq1.run(n) * 17.0 + sq2.run(n) * 9.0) * spec.squeal + scrubLp.lp(n) * 1.3);
        return y;
    }

    // ---- turbo, blow-off valve, supercharger, propeller ----------------------------------------
    double blowerSound() {
        if (muteExtras || spec.blown == Blown::None) return 0;
        wob += 0.0006 * (rng.bi() - wob);
        double y = 0;
        if (spec.blown == Blown::Turbo) {
            const double rps = (250 + 2150 * turbo) / std::sqrt(spec.spool);      // turbo shaft speed
            phTurbo += rps * (1 + 0.05 * wob) * DT; phTurbo -= std::floor(phTurbo);
            const double lvl = std::pow(turbo, 1.6) * (0.35 + 0.65 * thr);
            y += (std::sin(2 * PI * phTurbo) * 0.55 + 0.30 * std::sin(4 * PI * phTurbo)) * lvl * 0.075 * spec.whistle;
            y += whLp.lp(rng.bi()) * lvl * turbo * 0.045 * spec.whistle;            // compressor rush
            if (bovT > 0) {
                bovT -= DT;
                double nz = bovLp.lp(rng.bi()); nz = bovHp.hp(nz);
                if (spec.bov == Valve::BlowOff) {
                    const double t = 0.55 - bovT;
                    y += nz * bovAmp * std::exp(-t * 8.5) * (1 - std::exp(-t * 220)) * 0.95;
                } else {                                                            // compressor surge: "stu-tu-tu"
                    const double t = 0.95 - bovT;
                    bovPhase += (27 - 15 * t) * DT; bovPhase -= std::floor(bovPhase);
                    const double chop = std::exp(-bovPhase * 5.5) * (1 - std::exp(-bovPhase * 60));
                    y += nz * bovAmp * chop * std::exp(-t * 2.6) * 1.5;
                    y += std::sin(2 * PI * phTurbo * 0.5) * chop * bovAmp * std::exp(-t * 3) * 0.10;
                }
            }
        } else {
            // Meshing rotors: pitch locked to the crank, loudness follows boost.
            phBlower += omega / (2 * PI) * 2.15 * 6 * (1 + 0.004 * wob) * DT; phBlower -= std::floor(phBlower);
            const double p = 2 * PI * phBlower;
            const double lvl = (0.10 + 0.9 * boost / (spec.boostBar * 1e5)) * clampd(rpm() / spec.redline * 1.5, 0, 1);
            y += (std::sin(p) + 0.55 * std::sin(2 * p + 0.7) + 0.32 * std::sin(3 * p + 1.9) + 0.15 * std::sin(4 * p)) * lvl * 0.13 * spec.whistle;
        }
        return y;
    }
    double propSound() {
        if (muteExtras) return 0;
        const double n = rpm() / spec.redline;
        phProp += omega / (2 * PI) * spec.propGear * spec.propBlades * DT;
        if (phProp >= 1) { phProp -= std::floor(phProp); wob = 0.18 * rng.bi(); }
        const double w = 0.11 - 0.05 * clampd(n, 0, 1);                              // sharper near sonic tips
        const double x = (phProp - 0.5) / w, bump = -x * std::exp(-0.5 * x * x);
        const double swish = propHp.hp(propLp.lp(rng.bi())) * (0.35 + 1.4 * std::exp(-0.5 * x * x));
        return (bump * (1 + wob) + swish * 1.6) * std::pow(clampd(n, 0, 1.1), 2.1) * spec.propLevel * 1.3;
    }
};
