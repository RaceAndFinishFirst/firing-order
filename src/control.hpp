// SPDX-License-Identifier: MIT
#pragma once

// Line-oriented local subprocess protocol for the optional graphical dashboard.
// Only the audio worker and the command thread share engine state (under mx).
static int runControl(const EngineSpec& spec, bool headless) {
    Engine engine(spec); Studio studio; AutoDriver driver;
    std::mutex mx; bool autoDrive = false;
    engine.start();
    AudioOut audio; std::string err;
    FillFn fill = [&](float* out, int frames) {
        std::lock_guard<std::mutex> lock(mx);
        if (autoDrive) driver.drive(engine, frames / static_cast<double>(RATE));
        studio.render(engine, out, frames);
    };
    if (!headless && !audio.start(fill, err)) { std::cerr << err << '\n'; return 1; }
    std::cout << "READY 1" << std::endl;
    std::string line;
    while (std::getline(std::cin,line)) {
        if (line == "quit") break;
        if (line.size() > 128) { std::cout << "ERR command too long" << std::endl; continue; }
        std::istringstream input(line); std::string cmd, arg, extra, surplus; input >> cmd >> arg >> extra >> surplus;
        double x = 0;
        std::string reply = "OK";
        {
            std::lock_guard<std::mutex> lock(mx);
            if (!surplus.empty()) reply="ERR too many arguments";
            else if(cmd=="sound" && !arg.empty() && !extra.empty()) {
                if(!setSoundField(engine.spec,arg,extra)) reply="ERR invalid sound setting";
            } else if (!extra.empty()) reply="ERR too many arguments";
            else if(cmd=="sound-settings" && arg.empty()) reply=soundSettings(engine.spec);
            else if(cmd=="reset-sound" && arg.empty()) { resetSoundFields(engine.spec,spec); reply=soundSettings(engine.spec); }
            else if(cmd=="clear-faults" && arg.empty()) {
                engine.setStarvation(0); engine.setMisfire(0); engine.setOverrev(0);
            }
            else if (cmd == "status" && arg.empty()) {
                const auto t = engine.telemetry();
                std::ostringstream o;
                o << "STATUS " << t.rpm << ' ' << t.kmh << ' ' << t.gear << ' '
                  << t.kw << ' ' << t.nm << ' ' << t.g << ' ' << t.throttle << ' '
                  << t.brake << ' ' << t.running << ' ' << t.limiter << ' ' << t.overrev << ' ' << t.faultCuts;
                reply = o.str();
            } else if (cmd == "step" && headless && number(arg,x,1,128) && std::floor(x) == x) {
                float buf[BLOCK*2];
                for (int i=0;i<static_cast<int>(x);++i) {
                    if (autoDrive) driver.drive(engine, BLOCK/static_cast<double>(RATE));
                    studio.render(engine,buf,BLOCK);
                    for (float v:buf) if (!std::isfinite(v) || std::fabs(v)>1) reply="ERR nonfinite audio";
                }
            } else if (cmd == "throttle" && number(arg,x,0,1)) { autoDrive = false; engine.setThrottle(x); }
            else if (cmd == "brake" && number(arg,x,0,1)) { autoDrive = false; engine.setBrake(x); }
            else if (cmd == "clutch" && number(arg,x,0,1)) { autoDrive = false; engine.setClutch(x); }
            else if (cmd == "starvation" && number(arg,x,0,1)) engine.setStarvation(x);
            else if (cmd == "misfire" && number(arg,x,0,1)) engine.setMisfire(x);
            else if (cmd == "overrev" && number(arg,x,0,0.08)) engine.setOverrev(x);
            else if (cmd == "volume" && number(arg,x,0,1)) studio.volume = x;
            else if (cmd == "mic" && number(arg,x,0,2) && std::floor(x)==x) studio.mic=static_cast<int>(x);
            else if (cmd == "shift" && (arg=="1" || arg=="-1")) { if (engine.userShift(arg=="1"?1:-1)==Engine::Shift::TooFast) reply="ERR overrev"; }
            else if (cmd == "neutral" && arg.empty()) engine.neutral();
            else if (cmd == "ignition" && arg.empty()) engine.toggleIgnition();
            else if (cmd == "automatic" && (arg=="0" || arg=="1")) engine.setAutomatic(arg=="1");
            else if (cmd == "traction" && (arg=="0" || arg=="1")) engine.setTraction(arg=="1");
            else if (cmd == "autodrive" && (arg=="0" || arg=="1")) {
                autoDrive=arg=="1"; driver.reset(); if(!autoDrive) { engine.setThrottle(0); engine.setBrake(0); engine.neutral(); }
            } else reply="ERR invalid command or argument";
        }
        // Never hold the audio mutex while waiting on GUI stdout.
        std::cout << reply << std::endl;
    }
    audio.stop();
    return 0;
}
