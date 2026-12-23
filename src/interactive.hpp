// SPDX-License-Identifier: MIT
#pragma once

// =============================================================================
//  11. THE INTERACTIVE PROGRAM
// =============================================================================

static std::atomic<bool> g_quit{false};

static int runInteractive(const std::vector<EngineSpec>& specs) {
    Studio studio;

    // The audio thread owns the running engine. The screen thread hands it commands.
    std::mutex mx;                                       // protects the block below, held only briefly
    std::unique_ptr<Engine> incoming, outgoing;
    int cmdShift = 0; bool cmdIgnition = false, cmdAuto = false;
    Telemetry shown; std::vector<float> recorded; bool recording = false;
    std::atomic<double> thrCmd{0}, brakeCmd{0}, clutchCmd{0}, cpu{0};
    std::atomic<bool> autoOn{false}, autoGear{false}, traction{true}, tooFast{false};

    int current = 0;
    auto running = std::make_unique<Engine>(specs[0]);
    running->start();
    AutoDriver driver;
    double level = 0;

    FillFn fill = [&](float* out, int frames) {
        const auto t0 = std::chrono::steady_clock::now();
        std::unique_ptr<Engine> next;
        {
            std::lock_guard<std::mutex> l(mx);
            if (incoming && !outgoing) next = std::move(incoming);
            if (cmdShift) { if (running->userShift(cmdShift) == Engine::Shift::TooFast) tooFast = true; cmdShift = 0; }
            if (cmdIgnition) { running->toggleIgnition(); cmdIgnition = false; }
            if (cmdAuto) { cmdAuto = false; driver.reset(); if (!autoOn) running->neutral(); }
        }
        if (autoOn) driver.drive(*running, frames / static_cast<double>(RATE));
        else { running->setThrottle(thrCmd); running->setBrake(brakeCmd); running->setClutch(clutchCmd); running->setAutomatic(autoGear); }
        running->setTraction(traction);

        if (next) {                                       // fade the old engine out, the new one in
            studio.render(*running, out, frames, 1, 0);
            driver.reset();
            std::swap(running, next);
            std::lock_guard<std::mutex> l(mx);
            outgoing = std::move(next);                   // freed by the screen thread
            level = 0;
        } else {
            const double to = std::min(1.0, level + 0.12);
            studio.render(*running, out, frames, level, to); level = to;
        }
        const double used = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        cpu = cpu * 0.95 + 0.05 * used / (frames / static_cast<double>(RATE));
        std::lock_guard<std::mutex> l(mx);
        shown = running->telemetry();
        if (recording) recorded.insert(recorded.end(), out, out + frames * 2);
    };

    AudioOut audio; std::string err;
    if (!audio.start(fill, err)) {
        std::fprintf(stderr, "Live sound is not available: %s.\n"
                             "You can still write sound files, for example:\n"
                             "    firing-order --render 1 muscle_v8.wav 30\n", err.c_str());
        return 1;
    }

    Console con; WavWriter wav; std::string note; int recCount = 0;
    double latched = 0, blip = 0; unsigned frame = 0;
    auto last = std::chrono::steady_clock::now(), start = last;
    double noteUntil = 0;

    while (!g_quit) {
        const auto now = std::chrono::steady_clock::now();
        const double dt = std::chrono::duration<double>(now - last).count(), T = std::chrono::duration<double>(now - start).count();
        last = now; blip -= dt;
        auto say = [&](const std::string& s) { note = s; noteUntil = T + 4; };

        int want = current;
        for (int k : con.poll()) {
            if (k >= 'A' && k <= 'Z') k += 32;
            if (k == 'q' || k == 3) g_quit = true;
            else if (k == 'w' || k == 's') { if (autoOn) { autoOn = false; say("Auto-drive off, you have the pedals"); } latched = 0; }
            else if (k >= '0' && k <= '9') { latched = k == '0' ? 0 : (k - '0') / 9.0; autoOn = false; }
            else if (k == ' ') { blip = 0.22; autoOn = false; }
            else if (k == KRight || k == 'n') want = (current + 1) % static_cast<int>(specs.size());
            else if (k == KLeft || k == 'p')  want = (current + static_cast<int>(specs.size()) - 1) % static_cast<int>(specs.size());
            else if (k == 'x') { std::lock_guard<std::mutex> l(mx); cmdShift = 1; }
            else if (k == 'z') { std::lock_guard<std::mutex> l(mx); cmdShift = -1; }
            else if (k == 'e') { std::lock_guard<std::mutex> l(mx); cmdIgnition = true; }
            else if (k == 'a') { autoOn = !autoOn; std::lock_guard<std::mutex> l(mx); cmdAuto = true; }
            else if (k == 'g') { autoGear = !autoGear; say(autoGear ? "Automatic gearbox: just use the gas and brake" : "Manual gearbox: X shifts up, Z shifts down"); }
            else if (k == 't') { traction = !traction; say(traction ? "Traction control on" : "Traction control off: expect wheelspin"); }
            else if (k == 'c') studio.mic = (studio.mic + 1) % 3;
            else if (k == '+' || k == '=') studio.volume = std::min(1.5, studio.volume + 0.1);
            else if (k == '-') studio.volume = std::max(0.0, studio.volume - 0.1);
            else if (k == 'r') {
                if (!wav.active()) {
                    std::string name;
                    do { name = "engine_recording_" + std::to_string(++recCount) + ".wav"; FILE* f = std::fopen(name.c_str(), "rb"); if (!f) break; std::fclose(f); } while (true);
                    if (wav.open(name)) { std::lock_guard<std::mutex> l(mx); recorded.clear(); recording = true; say("Recording to " + name); }
                    else say("Could not create a file in this folder");
                } else {
                    std::vector<float> rest; { std::lock_guard<std::mutex> l(mx); recording = false; rest.swap(recorded); }
                    wav.write(rest.data(), rest.size()); wav.close(); say("Recording saved: engine_recording_" + std::to_string(recCount) + ".wav");
                }
            }
        }
        if (want != current) {
            current = want; latched = 0;
            auto e = std::make_unique<Engine>(specs[current]); e->start();
            std::lock_guard<std::mutex> l(mx); incoming = std::move(e);
        }
        thrCmd = std::max({con.gasLevel(), latched, blip > 0 ? 0.85 : 0.0});
        brakeCmd = con.braking ? 0.85 : 0.0;
        clutchCmd = con.clutch ? 1.0 : 0.0;
        if (tooFast.exchange(false)) say("Too fast for that gear: it would over-rev the engine");

        Telemetry t; std::vector<float> rec; std::unique_ptr<Engine> dead; bool isRec;
        { std::lock_guard<std::mutex> l(mx); t = shown; rec.swap(recorded); dead = std::move(outgoing); isRec = recording; }
        dead.reset();
        if (wav.active() && !rec.empty()) wav.write(rec.data(), rec.size());

        std::this_thread::sleep_for(std::chrono::milliseconds(8));          // read keys often, draw less often
        if (++frame % 4) continue;

        // ---- draw ------------------------------------------------------------
        const EngineSpec& s = specs[current];
        std::string o = "\x1b[H"; char line[320];
        auto put = [&](const std::string& x) { o += x + "\x1b[K\r\n"; };
        put("\x1b[1m  FIRING ORDER\x1b[0m\x1b[38;5;245m   simulated live, no samples\x1b[0m");
        const int rows = (std::min(20, static_cast<int>(specs.size())) + 1) / 2;
        const int first = (current / 20) * 20;
        for (int r = 0; r < rows; ++r) {
            std::string x = "  ";
            for (int c = 0; c < 2; ++c) {
                const int i = first + r + c * rows; if (i >= static_cast<int>(specs.size()) || i >= first + 20) continue;
                std::snprintf(line, sizeof line, i == current ? "\x1b[48;5;25;97m %2d  %-28s\x1b[0m   " : "\x1b[38;5;250m %2d  %-28s\x1b[0m   ", i + 1, specs[i].name.c_str());
                x += line;
            }
            put(x);
        }
        put("");
        put("  \x1b[38;5;245m" + s.blurb + "\x1b[0m");
        const double scale = s.redline * 1.08;
        const bool shiftNow = t.gear > 0 && t.gear < s.gears && t.rpm > s.redline * 0.93;
        std::snprintf(line, sizeof line, "  \x1b[1m%6.0f\x1b[0m rpm  ", t.rpm);
        put(line + bar(t.rpm / scale, 54, 1 / 1.08 - 0.03) +
            (t.limiter ? " \x1b[1;38;5;196mLIMIT\x1b[0m" : shiftNow ? " \x1b[1;38;5;78m\u25B2 SHIFT\x1b[0m" : ""));
        std::snprintf(line, sizeof line, "  %+6.2f g    ", std::fabs(t.g) < 0.005 ? 0.0 : t.g);
        put(line + gMeter(t.g, 54));
        put("  gas   " + bar(t.throttle, 26) + "   brake " + bar(t.brake, 12) + "   clutch " + bar(1 - t.clutch, 8));
        std::string g = s.propeller ? "prop" : (t.gear == 0 ? "N" : std::to_string(t.gear));
        std::snprintf(line, sizeof line, "  gear \x1b[1m%-4s\x1b[0m  %3.0f km/h   %4.0f kW   %5.0f Nm   manifold %4.2f bar", g.c_str(), t.kmh, t.kw, t.nm, t.map * 1.013);
        put(line);
        std::snprintf(line, sizeof line, "  \x1b[38;5;245mgearbox\x1b[0m %s   \x1b[38;5;245mtraction\x1b[0m %s   \x1b[38;5;245mmic\x1b[0m %s   \x1b[38;5;245mvolume\x1b[0m %.0f%%",
                      s.propeller ? "none" : (autoOn ? "auto-drive" : autoGear ? "automatic" : "manual"), traction ? "on" : "off", micName(studio.mic), studio.volume * 100);
        put(line);
        const char* doing = t.launch ? "\x1b[1;38;5;214mlaunch control: let go of the brake\x1b[0m"
                          : std::fabs(t.slip) > 0.3 && t.kmh > 1 ? (t.slip > 0 ? "\x1b[1;38;5;196mwheelspin\x1b[0m" : "\x1b[1;38;5;196mwheels locking\x1b[0m")
                          : t.traction ? "\x1b[38;5;214mtraction control\x1b[0m"
                          : t.clutchSlip ? "\x1b[38;5;245mclutch slipping\x1b[0m" : "";
        std::snprintf(line, sizeof line, "  %s  %s  %s", t.running ? "\x1b[38;5;78mengine running\x1b[0m" : "\x1b[38;5;214mengine off (E to start)\x1b[0m",
                      isRec ? "\x1b[38;5;196m\u25CF recording\x1b[0m " : "", doing);
        put(line);
        put("");
        put("  \x1b[1mW\x1b[0m/\u2191 gas  \x1b[1mS\x1b[0m/\u2193 brake  \x1b[1mV\x1b[0m clutch  \x1b[1mSpace\x1b[0m blip  \x1b[1m0-9\x1b[0m hold throttle  \x1b[1mX\x1b[0m/\x1b[1mZ\x1b[0m gear up/down");
        put("  \x1b[1mG\x1b[0m automatic gearbox  \x1b[1mT\x1b[0m traction control  \x1b[1mE\x1b[0m ignition  \x1b[1mA\x1b[0m auto-drive");
        put("  \x1b[1m\u2190 \u2192\x1b[0m engine  \x1b[1mC\x1b[0m mic  \x1b[1mR\x1b[0m record  \x1b[1m+/-\x1b[0m volume  \x1b[1mQ\x1b[0m quit");
        std::string warn = cpu > 0.9 ? "This computer cannot keep up; build with optimisation (-O2)" : "";
        o += "  \x1b[38;5;214m" + (T < noteUntil ? note : warn) + "\x1b[0m\x1b[K\x1b[J";
        screenWrite(o);
    }
    audio.stop();
    if (wav.active()) { wav.write(recorded.data(), recorded.size()); wav.close(); }
    return 0;
}
