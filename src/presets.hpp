// SPDX-License-Identifier: MIT
#pragma once

// =============================================================================
//  5. THE ENGINES       (add your own at the end of the list)
// =============================================================================

// Evenly or unevenly spaced firing: angles in crank degrees, one bank index per cylinder.
static std::vector<CylSpec> layout(const std::vector<double>& deg, const std::vector<int>& bank,
                                   const std::vector<double>& headerLen) {
    std::vector<CylSpec> v;
    for (size_t i = 0; i < deg.size(); ++i)
        v.push_back({deg[i], bank[i % bank.size()], headerLen[i % headerLen.size()], -1});
    return v;
}
static std::vector<double> even(int n, double cycle = 720) {
    std::vector<double> d;
    for (int i = 0; i < n; ++i) d.push_back(i * cycle / n);
    return d;
}

static std::vector<EngineSpec> makeEngines() {
    std::vector<EngineSpec> list;
    auto add = [&](const std::string& name, const std::string& blurb, const std::function<void(EngineSpec&)>& f) {
        EngineSpec s; s.name = name; s.blurb = blurb; f(s); list.push_back(s);
    };

    add("Muscle V8", "6.2 L cross-plane, X-pipe, street mufflers", [](EngineSpec& s) {
        // Firing order 1-8-4-3-6-5-7-2: each bank fires unevenly, and that is the burble.
        s.cyl = layout(even(8), {0, 1, 1, 0, 1, 0, 0, 1}, {0.62, 0.78, 0.55, 0.85, 0.70, 0.60, 0.90, 0.66});
        s.litres = 6.2; s.boreStroke = 1.12; s.idle = 680; s.redline = 6600; s.inertia = 0.38;
        s.evo = 118; s.evc = 384; s.ivo = 338; s.ivc = 598; s.burnVar = 0.05;
        s.headerDia = 0.046;
        s.exhaust = {{1.3, 0.070, 8000, 0.97}, {0.9, 0.068, 7000, 0.97}, {0.50, 0.150, 2600, 0.93}, {0.75, 0.066, 7000, 0.97}};
        s.crossAfter = 0; s.crossMix = 0.45; s.crackle = 0.35; s.steep = 0.9;
        s.mass = 1700; s.vmax = 285; s.gears = 6; s.inLevel = 0.30;
        s.grip = 0.80;
    });

    add("Supercharged V8", "6.6 L drag car, open headers, Roots blower", [](EngineSpec& s) {
        s.cyl = layout(even(8), {0, 1, 1, 0, 1, 0, 0, 1}, {0.75, 0.80, 0.70, 0.85, 0.78, 0.72, 0.88, 0.76});
        s.litres = 6.6; s.boreStroke = 1.15; s.compression = 8.8; s.idle = 950; s.redline = 7200; s.inertia = 0.42;
        s.evo = 108; s.evc = 392; s.ivo = 328; s.ivc = 604; s.burnVar = 0.09;
        s.headerDia = 0.052;
        s.exhaust = {{0.45, 0.089, 12000, 0.99}, {0.35, 0.089, 12000, 0.99}};
        s.steep = 1.25; s.exNoise = 1.3; s.crackle = 0.55;
        s.blown = Blown::Roots; s.boostBar = 0.8; s.inLevel = 0.5; s.whistle = 1.3;
        s.mass = 1450; s.vmax = 300; s.gears = 4; s.spread = 2.9; s.shiftTime = 0.16;
        s.grip = 1.30;                             // drag slicks
    });

    add("Flat-plane V8", "4.5 L exotic, 9000 rpm scream", [](EngineSpec& s) {
        s.cyl = layout(even(8), {0, 1}, {0.620, 0.624, 0.628, 0.618, 0.622, 0.630, 0.625, 0.619});
        s.litres = 4.5; s.boreStroke = 1.16; s.compression = 12.3; s.idle = 950; s.redline = 9000; s.inertia = 0.17;
        s.breath = 1.2; s.evo = 122; s.evc = 380; s.ivo = 340; s.ivc = 600;
        s.headerDia = 0.044;
        s.exhaust = {{0.85, 0.064, 11000, 0.98}, {0.30, 0.115, 5500, 0.95}, {0.45, 0.058, 11000, 0.98}};
        s.crossAfter = 0; s.crossMix = 0.25; s.steep = 1.15; s.crackle = 0.45;
        s.runnerLen = 0.24; s.inLevel = 0.42; s.mass = 1450; s.vmax = 325; s.gears = 7; s.shiftTime = 0.08;
        s.grip = 0.95; s.pedalTime = 0.16;
    });

    add("Exotic V10", "5.2 L, even-firing, two five-cylinder banks", [](EngineSpec& s) {
        s.cyl = layout(even(10), {0, 1}, {0.600, 0.606, 0.612, 0.597, 0.609, 0.603, 0.598, 0.614, 0.607, 0.601});
        s.litres = 5.2; s.boreStroke = 0.91; s.compression = 12.5; s.idle = 900; s.redline = 8700; s.inertia = 0.19;
        s.breath = 1.2; s.evo = 122; s.evc = 380; s.ivo = 342; s.ivc = 600;
        s.headerDia = 0.042;
        s.exhaust = {{1.0, 0.066, 10000, 0.98}, {0.35, 0.125, 4500, 0.94}, {0.5, 0.060, 10000, 0.98}};
        s.crossAfter = 0; s.crossMix = 0.35; s.steep = 1.1; s.crackle = 0.6;
        s.inLevel = 0.42; s.mass = 1500; s.vmax = 325; s.gears = 7; s.shiftTime = 0.08;
        s.grip = 1.15; s.pedalTime = 0.16;           // all-wheel drive
    });

    add("Grand Tourer V12", "6.5 L, silky, six cylinders per side", [](EngineSpec& s) {
        s.cyl = layout(even(12), {0, 1}, {0.575, 0.580, 0.586, 0.572, 0.588, 0.581, 0.577, 0.585, 0.583, 0.574, 0.590, 0.579});
        s.litres = 6.5; s.boreStroke = 1.2; s.compression = 12; s.idle = 850; s.redline = 8500; s.inertia = 0.24;
        s.breath = 1.15; s.evo = 124; s.evc = 378; s.ivo = 344; s.ivc = 596;
        s.headerDia = 0.042;
        s.exhaust = {{1.1, 0.066, 10000, 0.98}, {0.40, 0.130, 4500, 0.94}, {0.55, 0.060, 10000, 0.98}};
        s.crossAfter = 0; s.crossMix = 0.2; s.steep = 1.1; s.crackle = 0.4;
        s.inLevel = 0.45; s.mass = 1600; s.vmax = 340; s.gears = 7; s.shiftTime = 0.10;
        s.grip = 0.95; s.pedalTime = 0.17;
    });

    add("Grand Prix V10", "3.0 L race engine, 18,500 rpm", [](EngineSpec& s) {
        s.cyl = layout(even(10), {0, 1}, {0.420, 0.421, 0.422, 0.419, 0.420, 0.422, 0.421, 0.419, 0.422, 0.420});
        s.litres = 3.0; s.boreStroke = 2.3; s.compression = 13; s.rodRatio = 2.6; s.idle = 4200; s.redline = 18500; s.inertia = 0.036;
        s.breath = 1.35; s.evo = 112; s.evc = 396; s.ivo = 324; s.ivc = 612; s.burnVar = 0.05; s.burnDur = 60; s.friction = 1.7;
        s.headerDia = 0.050;
        s.exhaust = {{0.22, 0.074, 18000, 0.99}, {0.18, 0.078, 18000, 0.99}};
        s.steep = 1.4; s.exNoise = 0.8; s.crackle = 0.5; s.runnerLen = 0.13; s.plenum = 9; s.ductLen = 0.25;
        s.inLevel = 0.40; s.mechLevel = 0.14; s.gearWhine = 0.9; s.mass = 620; s.vmax = 350; s.gears = 7; s.spread = 3.1; s.shiftTime = 0.045;
        s.block = {{1400, 2900, 5200}};
        s.grip = 1.60; s.pedalTime = 0.12;
    });

    add("Air-cooled Flat-six", "3.6 L sports car, raspy, fan and valve clatter", [](EngineSpec& s) {
        s.cyl = layout(even(6), {0, 1}, {0.40, 0.44, 0.52, 0.42, 0.47, 0.50});
        s.litres = 3.6; s.boreStroke = 1.31; s.compression = 11.3; s.idle = 850; s.redline = 7600; s.inertia = 0.15;
        s.evo = 122; s.evc = 380; s.ivo = 342; s.ivc = 596; s.burnVar = 0.045;
        s.headerDia = 0.044;
        s.exhaust = {{0.55, 0.060, 9000, 0.97}, {0.32, 0.130, 3600, 0.93}, {0.35, 0.062, 9000, 0.97}};
        s.crossAfter = 1; s.crossMix = 0.6; s.steep = 1.1; s.crackle = 0.4;
        s.inLevel = 0.45; s.mechLevel = 0.30; s.mass = 1370; s.vmax = 300; s.gears = 6; s.shiftTime = 0.18;
        s.block = {{1100, 2400, 4300}};
        s.grip = 1.00;                             // engine over the driven wheels
    });

    add("Turbo Straight-six", "3.0 L big single turbo, blow-off valve", [](EngineSpec& s) {
        s.cyl = layout(even(6), {0}, {0.45, 0.42, 0.50, 0.44, 0.52, 0.47});
        s.litres = 3.0; s.boreStroke = 1.0; s.compression = 8.8; s.idle = 820; s.redline = 7800; s.inertia = 0.2;
        s.headerDia = 0.044;
        s.exhaust = {{0.18, 0.055, 3500, 0.82}, {1.8, 0.089, 7000, 0.97}, {0.45, 0.170, 3000, 0.94}, {0.55, 0.089, 8000, 0.97}};
        s.steep = 1.0; s.crackle = 0.7; s.exNoise = 1.2;
        s.blown = Blown::Turbo; s.boostBar = 1.4; s.spool = 1.35; s.bov = Valve::BlowOff; s.whistle = 1.2;
        s.inLevel = 0.40; s.mass = 1550; s.vmax = 300; s.gears = 6;
        s.grip = 0.85;
    });

    add("Rally Five-cylinder", "2.2 L turbo, offbeat warble, flutter, bangs", [](EngineSpec& s) {
        s.cyl = layout(even(5), {0}, {0.40, 0.52, 0.46, 0.58, 0.43});
        s.litres = 2.2; s.boreStroke = 0.94; s.compression = 8.0; s.idle = 1050; s.redline = 8000; s.inertia = 0.11;
        s.evo = 116; s.evc = 386; s.ivo = 334; s.ivc = 600; s.burnVar = 0.07;
        s.headerDia = 0.044;
        s.exhaust = {{0.16, 0.055, 5000, 0.86}, {1.7, 0.080, 10000, 0.98}, {0.5, 0.076, 10000, 0.98}};
        s.steep = 1.25; s.crackle = 1.0; s.exNoise = 1.2;
        s.blown = Blown::Turbo; s.boostBar = 1.5; s.spool = 1.2; s.bov = Valve::Flutter; s.whistle = 1.2;
        s.inLevel = 0.45; s.gearWhine = 0.7; s.mass = 1150; s.vmax = 220; s.gears = 6; s.spread = 3.6; s.shiftTime = 0.12;
        s.grip = 0.95; s.squeal = 0.2; s.pedalTime = 0.14;
    });

    add("Hot Hatch Four", "2.0 L naturally aspirated, 8400 rpm", [](EngineSpec& s) {
        s.cyl = layout(even(4), {0}, {0.60, 0.64, 0.62, 0.66});
        s.litres = 2.0; s.boreStroke = 1.0; s.compression = 11.5; s.idle = 850; s.redline = 8400; s.inertia = 0.105;
        s.breath = 1.15; s.evo = 124; s.evc = 378; s.ivo = 344; s.ivc = 598;
        s.headerDia = 0.042;
        s.exhaust = {{1.9, 0.060, 8000, 0.97}, {0.45, 0.150, 3000, 0.93}, {0.40, 0.056, 8000, 0.97}};
        s.steep = 1.0; s.crackle = 0.3; s.inLevel = 0.60; s.mass = 1250; s.vmax = 235; s.gears = 6;
        s.grip = 0.65;                             // front-wheel drive
    });

    add("Boxer Four Turbo", "2.5 L, unequal headers, that off-beat rumble", [](EngineSpec& s) {
        // One side's pulses travel almost a metre further before they reach the collector.
        s.cyl = layout(even(4), {0}, {0.50, 0.58, 1.35, 1.48});
        s.litres = 2.5; s.boreStroke = 1.26; s.compression = 8.4; s.idle = 780; s.redline = 6900; s.inertia = 0.165;
        s.burnVar = 0.06; s.headerDia = 0.044;
        s.exhaust = {{0.22, 0.055, 3500, 0.88}, {1.9, 0.076, 6500, 0.97}, {0.45, 0.165, 2600, 0.94}, {0.45, 0.076, 7000, 0.97}};
        s.steep = 0.9; s.crackle = 0.6;
        s.blown = Blown::Turbo; s.boostBar = 1.0; s.spool = 0.9; s.bov = Valve::BlowOff;
        s.inLevel = 0.32; s.mass = 1450; s.vmax = 250; s.gears = 6;
        s.grip = 1.05;                             // all-wheel drive
    });

    add("Twin-rotor Rotary", "1.3 L peripheral port, brapping idle", [](EngineSpec& s) {
        s.kind = Kind::Rotary;
        // Two rotors, three faces each. All faces of a rotor share one exhaust port.
        for (int r = 0; r < 2; ++r) for (int f = 0; f < 3; ++f)
            s.cyl.push_back({r * 180.0 + f * 360.0, 0, r ? 0.62 : 0.56, r});
        std::sort(s.cyl.begin(), s.cyl.end(), [](const CylSpec& a, const CylSpec& b) { return a.header < b.header; });
        s.litres = 1.3; s.compression = 9.4; s.idle = 1150; s.redline = 9200; s.inertia = 0.082; s.breath = 1.1;
        s.evo = 112; s.evc = 380; s.ivo = 338; s.ivc = 592; s.burnVar = 0.08; s.burnDur = 66;
        s.headerDia = 0.050;
        s.exhaust = {{1.7, 0.070, 11000, 0.98}, {0.35, 0.120, 6000, 0.95}, {0.35, 0.070, 11000, 0.98}};
        s.steep = 1.4; s.crackle = 0.8; s.exNoise = 1.2; s.inLevel = 0.45; s.mechLevel = 0.08;
        s.mass = 1200; s.vmax = 260; s.gears = 5; s.spread = 3.6;
        s.grip = 0.85; s.pedalTime = 0.16;
    });

    add("Cruiser V-twin", "1.8 L, 45 degree, uneven potato-potato beat", [](EngineSpec& s) {
        // A shared crankpin gives firing gaps of 315 and 405 degrees.
        s.cyl = layout({0, 315}, {0, 0}, {0.45, 0.62});
        s.litres = 1.8; s.boreStroke = 0.9; s.compression = 9.6; s.idle = 780; s.redline = 5600; s.inertia = 0.18;
        s.evo = 116; s.evc = 388; s.ivo = 332; s.ivc = 604; s.burnVar = 0.09;
        s.headerDia = 0.046;
        s.exhaust = {{0.50, 0.050, 12000, 0.98}, {0.45, 0.070, 9000, 0.96}, {0.08, 0.054, 12000, 0.99}};
        s.steep = 1.4; s.exNoise = 1.5; s.crackle = 0.35; s.inLevel = 0.35; s.mechLevel = 0.22;
        s.runnerLen = 0.16; s.plenum = 0.7; s.mass = 400; s.vmax = 185; s.gears = 6; s.spread = 3.3;
        s.block = {{700, 1500, 3100}};
        s.grip = 0.85; s.squeal = 0.7;
    });

    add("Superbike Four", "1.0 L, 14,000 rpm, race can", [](EngineSpec& s) {
        s.cyl = layout(even(4), {0}, {0.480, 0.484, 0.478, 0.486});
        s.litres = 1.0; s.boreStroke = 1.55; s.compression = 13; s.rodRatio = 2.0; s.idle = 1300; s.redline = 14000; s.inertia = 0.023;
        s.breath = 1.3; s.evo = 118; s.evc = 386; s.ivo = 334; s.ivc = 606; s.friction = 1.4;
        s.headerDia = 0.036;
        s.exhaust = {{0.70, 0.052, 13000, 0.98}, {0.30, 0.085, 6500, 0.95}, {0.08, 0.052, 13000, 0.99}};
        s.steep = 1.25; s.crackle = 0.6; s.runnerLen = 0.15; s.plenum = 2.2; s.ductLen = 0.3;
        s.inLevel = 0.55; s.mass = 270; s.vmax = 299; s.gears = 6; s.spread = 2.6; s.shiftTime = 0.055;
        s.block = {{1300, 2700, 4800}};
        s.grip = 1.00; s.squeal = 0.7; s.pedalTime = 0.13;
    });

    add("Two-stroke Dirt Bike", "200 cc single with an expansion chamber", [](EngineSpec& s) {
        s.kind = Kind::TwoStroke;
        s.cyl = layout({0}, {0}, {0.18});
        s.litres = 0.20; s.friction = 1.5; s.boreStroke = 0.92; s.compression = 8.5; s.idle = 1700; s.redline = 9200; s.inertia = 0.011;
        s.breath = 1.6; s.evo = 86; s.ivo = 116; s.burnVar = 0.10; s.burnDur = 46;
        s.headerDia = 0.040;
        // header, diffuser, belly, baffle cone, stinger, silencer
        s.exhaust = {{0.20, 0.052, 12000, 0.99}, {0.16, 0.078, 12000, 0.99}, {0.22, 0.110, 12000, 0.99},
                     {0.10, 0.060, 12000, 0.99}, {0.22, 0.026, 12000, 0.98}, {0.24, 0.036, 6500, 0.95}};
        s.steep = 1.2; s.crackle = 0.25; s.runnerLen = 0.12; s.plenum = 0.6; s.ductLen = 0.25;
        s.inLevel = 0.40; s.mechLevel = 0.20; s.mass = 180; s.vmax = 125; s.gears = 5; s.spread = 2.7; s.shiftTime = 0.09;
        s.block = {{1300, 2800, 5000}};
        s.grip = 0.60; s.squeal = 0; s.pedalTime = 0.12;
    });

    add("Semi-truck Diesel", "13 L turbo six, clatter and whistle", [](EngineSpec& s) {
        s.diesel = true;
        s.cyl = layout(even(6), {0}, {0.40, 0.45, 0.50, 0.42, 0.48, 0.52});
        s.litres = 13; s.boreStroke = 0.81; s.compression = 16.5; s.idle = 600; s.redline = 2150; s.inertia = 3.4;
        s.evo = 126; s.evc = 372; s.ivo = 348; s.ivc = 580; s.burnVar = 0.05; s.friction = 1.3;
        s.headerDia = 0.055;
        s.exhaust = {{0.25, 0.080, 2600, 0.85}, {2.2, 0.127, 5000, 0.97}, {0.9, 0.260, 2200, 0.93}, {1.6, 0.127, 5000, 0.97}};
        s.steep = 0.8; s.blown = Blown::Turbo; s.boostBar = 1.9; s.spool = 1.9; s.whistle = 1.8; s.plenum = 12;
        s.inLevel = 0.30; s.mechLevel = 0.62; s.mass = 17000; s.vmax = 105; s.gears = 9; s.spread = 7.5; s.shiftTime = 0.45;
        s.block = {{620, 1450, 2700}};
        s.grip = 0.35; s.pedalTime = 0.30;
    });

    add("Radial Aircraft", "30 L nine-cylinder and a big propeller", [](EngineSpec& s) {
        // Fires every second cylinder around the circle: 1-3-5-7-9-2-4-6-8.
        s.cyl = layout(even(9), {0}, {0.35, 0.48, 0.62, 0.75, 0.90, 0.42, 0.55, 0.70, 0.82});
        s.litres = 30; s.boreStroke = 0.89; s.compression = 6.7; s.idle = 520; s.redline = 2400; s.inertia = 11;
        s.evo = 112; s.evc = 390; s.ivo = 338; s.ivc = 600; s.burnVar = 0.13;
        s.headerDia = 0.072;
        s.exhaust = {{0.60, 0.120, 9000, 0.98}, {0.40, 0.120, 9000, 0.98}};
        s.steep = 1.1; s.crackle = 0.3; s.exNoise = 0.7; s.airHz = 3200; s.plenum = 14; s.runnerLen = 0.6;
        s.inLevel = 0.2; s.mechLevel = 0.22; s.propeller = true; s.propGear = 0.5625; s.propBlades = 3; s.propLevel = 0.75;
        s.block = {{520, 1200, 2400}};
        s.pedalTime = 0.9;                            // a big lever, moved with care
    });

    add("Fighter-plane V12", "27 L supercharged, twelve open stub exhausts", [](EngineSpec& s) {
        // Every cylinder exhales through its own short stack: twelve separate "banks".
        s.cyl = layout(even(12), {0, 11, 4, 7, 2, 9, 5, 6, 1, 10, 3, 8}, {0.16});
        s.litres = 27; s.boreStroke = 0.9; s.compression = 6.0; s.idle = 600; s.redline = 3000; s.inertia = 8;
        s.evo = 114; s.evc = 384; s.ivo = 340; s.ivc = 598; s.burnVar = 0.10;
        s.headerDia = 0.062;
        s.exhaust = {{0.16, 0.066, 14000, 0.99}};
        s.steep = 1.3; s.crackle = 0.35; s.exNoise = 0.35; s.airHz = 1600; s.plenum = 14; s.runnerLen = 0.4;
        s.blown = Blown::Roots; s.boostBar = 0.6; s.whistle = 0.35;
        s.inLevel = 0.25; s.mechLevel = 0.20; s.propeller = true; s.propGear = 0.477; s.propBlades = 4; s.propLevel = 0.5;
        s.block = {{600, 1300, 2600}};
        s.pedalTime = 0.8;
    });

    add("Fart Engine", "100 cc natural gas single, one loose valve, no muffler", [](EngineSpec& s) {
        s.kind = Kind::TwoStroke;
        s.cyl = layout({0}, {0}, {0.05});
        s.litres = 0.10; s.compression = 7; s.idle = 1500; s.redline = 8000; s.inertia = 0.006; s.friction = 1.5;
        s.breath = 1.6; s.evo = 86; s.ivo = 116; s.burnVar = 0.25; s.burnDur = 60; s.flap = true;
        s.headerDia = 0.040;
        s.exhaust = {{0.10, 0.034, 2600, 0.90}, {0.05, 0.045, 2600, 0.90}};
        s.crackle = 0.4;
        s.runnerLen = 0.12; s.plenum = 0.6; s.ductLen = 0.25; s.inLevel = 0; s.mechLevel = 0;
        s.mass = 80; s.vmax = 40; s.gears = 3; s.spread = 3.4; s.shiftTime = 0.15; s.grip = 0.70; s.squeal = 0; s.pedalTime = 0.10;
    });

    // Stock US-market NB reference profiles. Acoustic dimensions and tuning are
    // provisional estimates; see docs/miata-calibration.md for provenance.
    auto miata = [](EngineSpec& s, bool vvt) {
        // Layout is indexed in firing order 1-3-4-2, 180 crank degrees apart.
        s.cyl = layout({0, 180, 360, 540}, {0}, {0.48, 0.51, 0.50, 0.49});
        s.litres = 1.839; s.boreStroke = 83.0 / 85.0;
        s.compression = vvt ? 10.0 : 9.5;
        s.idle = 850; s.redline = 7000; s.inertia = 0.115;
        s.breath = vvt ? 1.03 : 1.0; s.burnVar = 0.035;
        s.evo = 128; s.evc = 374; s.ivo = 346; s.ivc = 588;
        s.headerDia = 0.037;
        s.exhaust = {{0.55, 0.048, 4000, 0.91}, {1.55, 0.050, 6800, 0.97},
                     {0.38, 0.115, 2600, 0.92}, {0.34, 0.048, 7000, 0.97}};
        s.steep = 0.85; s.crackle = 0.08; s.exNoise = 0.80;
        s.runnerLen = 0.33; s.plenum = 2.2; s.ductLen = 0.48;
        s.inLevel = 0.40; s.mechLevel = 0.20; s.gearWhine = 0.06;
        s.mass = 1060; s.vmax = 205; s.gears = 5;
        s.spread = 3.136 / 0.814; s.shiftTime = 0.25;
        s.ratios = {3.136, 1.888, 1.330, 1.000, 0.814};
        s.finalDrive = 4.300; s.tyreRadius = 0.285;
        s.grip = 0.83; s.pedalTime = 0.20;
        // NB has no factory launch control or traction control in this baseline.
        s.launchEnabled = false; s.tractionAvailable = false;
    };
    add("Miata NB1 1.8", "1999-2000 US stock baseline (provisional)", [&](EngineSpec& s) { miata(s, false); });
    add("Miata NB2 1.8", "2001-2005 US stock VVT baseline (provisional)", [&](EngineSpec& s) { miata(s, true); });

    // 1990-1993 1.6 reference: physical dimensions are nominal; acoustic
    // geometry and engine breathing remain model calibration parameters.
    add("Miata NA 1.6", "1990-1993 US stock baseline (provisional)", [&](EngineSpec& s) {
        miata(s, false);
        s.litres = 1.597; s.boreStroke=78.0/83.6; s.compression=9.4;
        s.breath=1.4; s.ivc=575; s.friction=0.8;
        s.mass=1040; s.tyreRadius=0.2835;
    });
    return list;
}
