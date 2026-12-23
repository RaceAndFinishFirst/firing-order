// SPDX-License-Identifier: MIT
#pragma once

// Offline, deterministic measurement/replay. No recorded audio or measured telemetry is bundled.
static bool holdRender(const EngineSpec& spec, double rpm, double throttle, int mic,
                       const std::string& path, double seconds, bool fixedGain) {
    Engine e(spec); Studio st; WavWriter w;
    st.mic=mic; st.volume=0.9; st.autoGain=!fixedGain;
    e.setDrivenState(rpm,throttle);
    constexpr int block=480;
    float buf[block*2];
    // Discard the first simulated second so pipe and filter states can settle.
    for(int i=0;i<RATE/block;++i) st.render(e,buf,block);
    if(!w.open(path)) { std::cerr<<"Cannot write WAV\n"; return false; }
    long frames=static_cast<long>(seconds*RATE);
    double torque=0, aud=0, map=0;
    for(long done=0;done<frames;) {
        int n=static_cast<int>(std::min<long>(block,frames-done));
        st.render(e,buf,n);
        w.write(buf,n*2);
        const auto sample=e.telemetry();
        torque+=sample.nm*n; map+=sample.map*n;
        for(int j=0;j<2*n;++j) aud+=buf[j]*buf[j];
        done+=n;
    }
    torque/=frames; map/=frames;
    const auto t=e.telemetry();
    if(!w.close()||!std::isfinite(torque)||!std::isfinite(aud)||!std::isfinite(map)) return false;
    std::printf("HOLD rpm=%.0f throttle=%.3f torque_nm=%.3f power_kw=%.3f rms=%.6f map_ratio=%.4f vics_fraction=%.3f fault_cuts=%u\n",
                rpm,throttle,torque,torque*rpm*2*PI/60/1000,std::sqrt(aud/(frames*2)),map,t.vicsFraction,t.faultCuts);
    return true;
}

struct ReplayFrame {
    double time,rpm,throttle,speed,lateral=0,fuel=1;
    int gear;
};
static bool readReplay(const EngineSpec& spec,const std::string& path,
                       std::vector<ReplayFrame>& frames,std::string& error) {
    std::ifstream f(path); std::string line;
    if(!f||!std::getline(f,line)) { error="Cannot open replay CSV"; return false; }
    line=trim(line);
    const bool withFuel=line=="time,rpm,throttle,gear,speed_kmh,lateral_g,fuel_fraction";
    if(!withFuel&&line!="time,rpm,throttle,gear,speed_kmh") {
        error="Expected time,rpm,throttle,gear,speed_kmh[,lateral_g,fuel_fraction]"; return false;
    }
    int row=1;
    while(std::getline(f,line)) {
        ++row;
        if(line.size()>256||frames.size()>=220000) { error="Replay exceeds input limits"; return false; }
        std::vector<double> x;
        if(!numbers(trim(line),x,-5,200000)||x.size()!=(withFuel?7u:5u)) { error="Invalid replay row "+std::to_string(row); return false; }
        if(x[0]<0||x[0]>3600||x[1]<0||x[1]>spec.redline*1.12||x[2]<0||x[2]>1||
           x[3]<0||x[3]>spec.gears||std::floor(x[3])!=x[3]||x[4]<0||x[4]>600||
           (withFuel&&(std::fabs(x[5])>5||x[6]<0||x[6]>1))||
           (frames.empty()?x[0]!=0:x[0]<=frames.back().time||x[0]-frames.back().time>1)) {
            error="Out-of-range/nonmonotonic replay row "+std::to_string(row); return false;
        }
        ReplayFrame q{x[0],x[1],x[2],x[4],withFuel?x[5]:0,withFuel?x[6]:1,static_cast<int>(x[3])};
        frames.push_back(q);
    }
    if(f.bad()||frames.size()<2||frames.back().time<0.5) { error="Replay needs at least two rows and 0.5 seconds"; return false; }
    return true;
}
static bool replayRender(const EngineSpec& spec,const std::string& input,
                         const std::string& output,int mic,bool fixedGain) {
    std::vector<ReplayFrame> f; std::string error;
    if(!readReplay(spec,input,f,error)) { std::cerr<<error<<'\n';return false; }
    std::error_code ec;
    if(std::filesystem::equivalent(input,output,ec)) { std::cerr<<"Input and output must differ\n";return false; }
    Engine e(spec); Studio st; WavWriter w; st.mic=mic; st.volume=0.9; st.autoGain=!fixedGain;
    float buf[96*2]; size_t j=0;
    const long total=static_cast<long>(f.back().time*RATE);
    // Warm at the first telemetry point, without writing those samples.
    e.setDrivenState(f[0].rpm,f[0].throttle,f[0].gear,f[0].speed,f[0].lateral,f[0].fuel);
    for(int n=0;n<RATE/96;++n) st.render(e,buf,96);
    if(!w.open(output)) { std::cerr<<"Cannot write replay WAV\n";return false; }
    double peak=e.rpm();
    for(long n=0;n<total;) {
        const double time=static_cast<double>(n)/RATE;
        while(j+1<f.size()-1 && f[j+1].time<=time) ++j;
        const auto& a=f[j]; const auto& b=f[j+1];
        const double u=clampd((time-a.time)/(b.time-a.time),0,1);
        auto lerp=[&](double x,double y){return x+(y-x)*u;};
        const int count=static_cast<int>(std::min<long>(96,total-n)); // update other inputs every 2 ms
        const double endTime=static_cast<double>(n+count)/RATE;
        size_t next=j;
        while(next+1<f.size()-1 && f[next+1].time<=endTime) ++next;
        const double endFraction=clampd((endTime-f[next].time)/(f[next+1].time-f[next].time),0,1);
        const double startRpm=lerp(a.rpm,b.rpm);
        const double endRpm=f[next].rpm+(f[next+1].rpm-f[next].rpm)*endFraction;
        // Linear crank speed within each block avoids tiny speed steps in the
        // generated exhaust cadence, without changing the telemetry trajectory.
        const double slope=(endRpm-startRpm)*RATE/count;
        e.setDrivenState(startRpm,lerp(a.throttle,b.throttle),a.gear,
                         lerp(a.speed,b.speed),lerp(a.lateral,b.lateral),lerp(a.fuel,b.fuel),slope);
        st.render(e,buf,count);
        w.write(buf,count*2); n+=count;
        peak=std::max(peak,std::max(startRpm,endRpm));
    }
    if(!w.close()) return false;
    std::printf("REPLAY frames=%ld peak_rpm=%.0f fault_cuts=%u\n",total,peak,e.telemetry().faultCuts);
    return true;
}
