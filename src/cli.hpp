// SPDX-License-Identifier: MIT
#pragma once

// =============================================================================
//  12. MAIN
// =============================================================================

// Runs every engine through a start, an idle and full throttle, and checks the results.
static int selfTest(const std::vector<EngineSpec>& specs) {
    int failed = 0;
    for (const EngineSpec& s : specs) {
        Engine e(s); Studio st; e.setStarvation(0); e.setMisfire(0); e.setOverrev(0); e.start();
        std::vector<float> buf(512 * 2);
        double idle = 0, top = 0, power = 0; int idleBlocks = 0; bool finite = true;
        const int perSecond = RATE / 512;
        for (int b = 0; b < 15 * perSecond; ++b) {
            if (b == 11 * perSecond) e.setThrottle(1);
            st.render(e, buf.data(), 512);
            if (b >= 7 * perSecond && b < 11 * perSecond) { idle += e.rpm(); ++idleBlocks; }
            if (b >= 11 * perSecond) for (float x : buf) power += static_cast<double>(x) * x;
            top = std::max(top, e.rpm());
            for (float x : buf) if (!std::isfinite(x) || std::fabs(x) > 1.0f) finite = false;
        }
        idle /= idleBlocks;
        const double rms = std::sqrt(power / (4.0 * perSecond * 512 * 2));
        const bool ok = finite && std::fabs(idle - s.idle) < 0.12 * s.idle && rms > 0.03
                        && top > s.redline * (s.propeller ? 0.80 : 0.95) && top < s.redline * 1.05;
        if (!ok) ++failed;
        std::printf("%-4s %-22s idle %5.0f (target %5.0f)   top %6.0f (redline %6.0f)   loudness %.2f\n",
                    ok ? "ok" : "FAIL", s.name.c_str(), idle, s.idle, top, s.redline, rms);
    }
    std::printf("%s\n", failed ? "Some engines failed." : "All engines passed.");
    return failed ? 1 : 0;
}

static int usage(int code) {
    std::puts("firing-order [--profile FILE] [command]\n"
              "  --list / --list-tsv                   list engines\n"
              "  --render N FILE [sec] [mic]           write engine WAV (mic 0-2)\n"
              "  --render-all DIR [sec]                write every engine\n"
              "  --hold N RPM THROTTLE MIC WAV [sec] [fixed]  dyno render\n"
              "  --replay N CSV WAV [mic] [fixed]     telemetry render\n"
              "  --test [N]                            check all engines or one\n"
              "  --control N                           local dashboard protocol\n"
              "  --sound-settings N                    list live mixer values\n"
              "  --version");
    return code;
}

int main(int argc, char** argv) {
    flushDenormals();
#if defined(_WIN32)
    SetConsoleOutputCP(65001);
#else
    signal(SIGINT, [](int) { g_quit = true; }); signal(SIGTERM, [](int) { g_quit = true; });
#endif
    auto specs = makeEngines();
    int a=1;
    if (a < argc && std::string(argv[a])=="--profile") {
        if (++a >= argc) return usage(1);
        std::string error;
        if (!loadProfile(argv[a++],specs,error)) { std::cerr << error << '\n'; return 1; }
    }
    if (a >= argc) return runInteractive(specs);
    const std::string cmd = argv[a++];
    const int remaining=argc-a;
    auto engineIndex = [&](const std::string& raw) -> int {
        double value;
        return number(raw,value,1,static_cast<double>(specs.size())) && std::floor(value)==value ? static_cast<int>(value)-1 : -1;
    };
    auto invalid = [] { std::cerr << "Invalid numeric value or argument count. See --help.\n"; return 1; };
    if ((cmd == "--list" || cmd == "--list-tsv") && remaining==0) {
        for (size_t i = 0; i < specs.size(); ++i) {
            if (cmd=="--list-tsv") std::printf("%zu\t%s\t%.0f\t%.0f\t%.3f\t%.3f\t%.3f\n",i+1,specs[i].name.c_str(),specs[i].idle,specs[i].redline,specs[i].starvation,specs[i].misfire,specs[i].overrevHeadroom);
            else std::printf("%2zu  %-22s %s\n", i + 1, specs[i].name.c_str(), specs[i].blurb.c_str());
        }
        return 0;
    }
    if ((cmd == "--render" || cmd == "--trace") && remaining>=2 && remaining<=4) {
        const int n=engineIndex(argv[a]); double sec=30, mic=0;
        if (n<0 || (remaining>2 && !number(argv[a+2],sec,0.5,3600))
            || (remaining>3 && (!number(argv[a+3],mic,0,2) || std::floor(mic)!=mic))) return invalid();
        return renderFile(specs[n],argv[a+1],sec,static_cast<int>(mic),cmd=="--trace")?0:1;
    }
    if (cmd == "--render-all" && remaining>=1 && remaining<=2) {
        double sec=30;
        if (remaining>1 && !number(argv[a+1],sec,0.5,3600)) return invalid();
        std::error_code ec; std::filesystem::create_directories(argv[a],ec);
        if (ec) { std::cerr << ec.message() << '\n'; return 1; }
        for (size_t i=0;i<specs.size();++i) {
            char num[24]; std::snprintf(num,sizeof num,"%02d_",static_cast<int>(i+1));
            std::string f=specs[i].name; for (char& c:f) if(c==' ') c='_';
            if (!renderFile(specs[i],std::string(argv[a])+"/"+num+f+".wav",sec)) return 1;
        }
        return 0;
    }
    if(cmd=="--hold" && remaining>=5 && remaining<=7) {
        const int n=engineIndex(argv[a]); double rp=0,t=0,m=0,sec=2;
        if(n<0||!number(argv[a+1],rp,100,specs[n].redline*1.12)||
           !number(argv[a+2],t,0,1)||!number(argv[a+3],m,0,2)||std::floor(m)!=m||
           (remaining>=6&&!number(argv[a+5],sec,0.5,60))||
           (remaining==7&&std::string(argv[a+6])!="fixed")) return invalid();
        return holdRender(specs[n],rp,t,static_cast<int>(m),argv[a+4],sec,remaining==7)?0:1;
    }
    if(cmd=="--replay" && remaining>=3 && remaining<=5) {
        const int n=engineIndex(argv[a]); double m=2;
        if(n<0||(remaining>=4&&(!number(argv[a+3],m,0,2)||std::floor(m)!=m))||
           (remaining==5&&std::string(argv[a+4])!="fixed")) return invalid();
        return replayRender(specs[n],argv[a+1],argv[a+2],static_cast<int>(m),remaining==5)?0:1;
    }
    if (cmd=="--sound-settings" && remaining==1) {
        int n=engineIndex(argv[a]); if(n<0) return invalid();
        std::cout<<soundSettings(specs[n])<<'\n'; return 0;
    }
    if (cmd == "--test" && remaining==0) return selfTest(specs);
    if (cmd == "--test" && remaining==1) { int n=engineIndex(argv[a]); return n<0?invalid():selfTest({specs[n]}); }
    if ((cmd=="--control" || cmd=="--control-headless") && remaining==1) {
        int n=engineIndex(argv[a]); return n<0?invalid():runControl(specs[n],cmd=="--control-headless");
    }
    if (cmd=="--version" && remaining==0) { std::puts("firing-order 1.2.0-dev"); return 0; }
    return usage((cmd=="--help" || cmd=="-h") && remaining==0 ? 0 : 1);
}
