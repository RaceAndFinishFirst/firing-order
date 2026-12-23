// SPDX-License-Identifier: MIT
#pragma once

// =============================================================================
//  7. AUTO-DRIVER: works the pedals for the demo mode and for WAV rendering
// =============================================================================

class AutoDriver {
public:
    void reset() { tp = 0; phase = 0; top = 0; }
    void drive(Engine& e, double dt) {
        const Telemetry tm = e.telemetry();
        const EngineSpec& s = e.spec;
        tp += dt;
        double gas = 0, brk = 0;
        auto next = [&] { ++phase; tp = 0; };
        e.setClutch(0); e.setAutomatic(false);
        if (s.propeller) {                                                       // aircraft run-up
            switch (phase) {
                case 0: gas = 0;                              if (tp > 5)  next(); break;
                case 1: gas = 0.40 * smooth01(tp / 3);        if (tp > 5)  next(); break;
                case 2: gas = 0.40 * (1 - tp);                if (tp > 3)  next(); break;
                case 3: gas = smooth01(tp / 4);               if (tp > 10) next(); break;
                case 4: gas = 0.55;                           if (tp > 4)  next(); break;
                default: gas = 0;                             if (tp > 5) { phase = 0; tp = 0; } break;
            }
            e.setThrottle(gas); e.setBrake(0);
            return;
        }
        if (s.flap) {                                                            // gas, seconds
            static const double act[][2] = {{0, 1.6}, {0.7, 0.25}, {0, 1.1}, {1, 1.3}, {0, 1.4}, {0.45, 0.6}, {0, 0.35}, {0.5, 0.12}, {0, 0.16},
                                            {0.5, 0.12}, {0, 0.16}, {0.6, 0.2}, {0, 1.6}, {1, 3.6}, {0, 1.0}, {0.4, 0.9}, {0, 1.5}};
            const int steps = static_cast<int>(sizeof act / sizeof act[0]);
            if (tp > act[phase % steps][1]) next();
            e.setThrottle(act[phase % steps][0]); e.setBrake(0);
            return;
        }
        const bool canShift = !tm.shifting && tp > 0.35;
        const int  last = std::min(s.diesel ? 6 : 4, s.gears);
        switch (phase) {
            case 0: if (tp > 3.2) next(); break;                                 // start and settle
            case 1: gas = tp < 0.22 ? 0.40 : 0; if (tp > 1.3) next(); break;     // a small blip, then a bigger one
            case 2: gas = tp < 0.34 ? 0.80 : 0; if (tp > 1.6) next(); break;
            case 3:                                                              // up to the limiter and hold it there
                if (top == 0 && (tm.limiter || tp > 3)) top = tp;
                gas = top == 0 || tp < top + 0.65 ? 1.0 : 0;
                if (top > 0 && tp > top + 2.3) { top = 0; next(); e.shift(+1); }
                break;
            case 4:                                                              // brake and gas together: launch control
                gas = tp > 0.35 ? 1.0 : 0; brk = 1.0;
                if (tp > (tm.launch ? 1.5 : 0.55)) next();
                break;
            case 5:                                                              // flat out through the gears
                gas = 1.0;
                if (canShift && tm.gear > 0 && tm.rpm > s.redline * 0.975 && std::fabs(tm.slip) < 0.3) {
                    if (tm.gear < last) { e.shift(+1); tp = 0.36 + 0.001 * tm.gear; } else next();
                }
                if (tp > 9) next();
                break;
            case 6: gas = 0; if (tp > 1.0) { next(); if (tm.gear < s.gears) e.shift(+1); } break;     // lift
            case 7: gas = 0.25; if (tp > 1.8) { next(); e.shift(-1); } break;    // cruise
            case 8:                                                              // drop a gear and go again
                gas = 1.0;
                if (tp > 1.9 || (tp > 0.5 && tm.rpm > s.redline * 0.985)) next();
                break;
            case 9:                                                              // brake hard, down through the gears
                brk = 0.75;
                if (canShift && tm.gear > 1 && e.gearRpm(tm.gear - 1) < s.redline * 0.80) { e.shift(-1); tp = 0.01; }
                if (tm.kmh < 2) { e.neutral(); next(); }
                if (tp > 10) { e.neutral(); next(); }
                break;
            default: brk = 0.5; if (tp > 2.2) { phase = 1; tp = 0; } break;
        }
        e.setThrottle(gas); e.setBrake(brk);
    }
private:
    double tp = 0, top = 0; int phase = 0;
};
