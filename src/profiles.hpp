// SPDX-License-Identifier: MIT
#pragma once

// Strict, bounded, dependency-free preset overrides. Profile files are data, not code.
static bool number(const std::string& text, double& value, double lo, double hi) {
    char* end = nullptr; errno = 0;
    value = std::strtod(text.c_str(), &end);
    return end != text.c_str() && *end == '\0' && errno != ERANGE
        && std::isfinite(value) && value >= lo && value <= hi;
}
static std::string trim(std::string s) {
    const auto a = s.find_first_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}
// Validate a comma-separated list before applying it to an engine.
static bool numbers(const std::string& value, std::vector<double>& out, double lo, double hi) {
    std::istringstream in(value); std::string token;
    if (value.empty() || value.back()==',') return false;
    while (std::getline(in,token,',')) {
        double x;
        if (!number(trim(token),x,lo,hi) || out.size()>=16) return false;
        out.push_back(x);
    }
    return !out.empty();
}
// The dashboard and native protocol use the same bounded sound fields.
struct SoundField { const char* key; double EngineSpec::*member; double lo,hi; };
static constexpr SoundField soundFields[] = {
    {"exhaust_level",&EngineSpec::exLevel,0,2},
    {"intake_level",&EngineSpec::inLevel,0,2},
    {"mechanical_level",&EngineSpec::mechLevel,0,2},
    {"exterior_mechanical",&EngineSpec::exteriorMechanical,0,1.5},
    {"exterior_ground",&EngineSpec::exteriorGround,0,0.6},
    {"exterior_wet",&EngineSpec::exteriorWet,0,0.4},
    {"exterior_cutoff_hz",&EngineSpec::exteriorCutoff,0,12000},
};
static bool setSoundField(EngineSpec& spec,const std::string& key,const std::string& value) {
    for(const auto& f:soundFields) if(key==f.key) {
        double x;
        if(!number(value,x,f.lo,f.hi)||(key=="exterior_cutoff_hz"&&x>0&&x<500)) return false;
        spec.*(f.member)=x; return true;
    }
    return false;
}
static std::string soundSettings(const EngineSpec& spec) {
    std::ostringstream o;
    o<<"SOUND";
    for(const auto& f:soundFields) o<<' '<<f.key<<'='<<spec.*(f.member);
    return o.str();
}
static void resetSoundFields(EngineSpec& dest,const EngineSpec& base) {
    for(const auto& f:soundFields) dest.*(f.member)=base.*(f.member);
}
static bool loadProfile(const std::string& path, std::vector<EngineSpec>& specs, std::string& error) {
    std::ifstream f(path);
    if (!f) { error = "Cannot open profile: " + path; return false; }
    std::vector<std::pair<std::string,std::string>> values;
    std::set<std::string> seen;
    std::string line; int count = 0;
    auto fail = [&](const std::string& why) { error = path + ":" + std::to_string(count) + ": " + why; return false; };
    while (std::getline(f, line)) {
        ++count;
        if (count > 128 || line.size() > 256) return fail("profile too large");
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        auto pos = line.find('=');
        if (pos == std::string::npos) return fail("expected key=value");
        auto key = trim(line.substr(0,pos)), value = trim(line.substr(pos+1));
        if (!seen.insert(key).second || value.empty()) return fail("duplicate or empty value: " + key);
        values.emplace_back(key,value);
    }
    if (f.bad()) return fail("read error");
    EngineSpec s; bool base = false;
    for (const auto& kv : values) if (kv.first == "base") {
        auto it = std::find_if(specs.begin(), specs.end(), [&](const EngineSpec& p) { return p.name == kv.second; });
        if (it == specs.end()) return fail("unknown base: " + kv.second);
        s = *it; base = true;
    }
    if (!base) return fail("base is required");
    s.name += " Custom";
    double bore=0,stroke=0; bool litresSet=false;
    for (const auto& kv : values) {
        const auto& k = kv.first; const auto& v = kv.second;
        if (k == "base") continue;
        if (k == "name") {
            if (v.size() > 48 || v.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 _-") != std::string::npos)
                return fail("name must use 1-48 letters, numbers, spaces, underscores or hyphens");
            s.name = v; continue;
        }
        bool isSound=false;
        for(const auto& f:soundFields) if(k==f.key) { isSound=true; break; }
        if(isSound) {
            if(!setSoundField(s,k,v)) return fail("invalid or out-of-range "+k);
            continue;
        }
        double* dest = nullptr; double lo = 0, hi = 0;
        if (k == "idle") { dest = &s.idle; lo = 500; hi = 2500; }
        else if (k == "redline") { dest = &s.redline; lo = 2000; hi = 12000; }
        else if (k == "litres") { dest = &s.litres; lo = 0.1; hi = 30; litresSet=true; }
        else if (k == "bore_mm") { dest = &bore; lo = 40; hi = 180; }
        else if (k == "stroke_mm") { dest = &stroke; lo = 40; hi = 200; }
        else if (k == "compression") { dest = &s.compression; lo = 5; hi = 20; }
        else if (k == "breath") { dest = &s.breath; lo = 0.65; hi = 1.8; }
        else if (k == "friction") { dest = &s.friction; lo = 0.6; hi = 2; }
        else if (k == "evo") { dest = &s.evo; lo = 90; hi = 155; }
        else if (k == "evc") { dest = &s.evc; lo = 345; hi = 410; }
        else if (k == "ivo") { dest = &s.ivo; lo = 315; hi = 395; }
        else if (k == "ivc") { dest = &s.ivc; lo = 535; hi = 635; }
        else if (k == "burn_variation") { dest = &s.burnVar; lo = 0; hi = 0.2; }
        else if (k == "final_drive") { dest = &s.finalDrive; lo = 2; hi = 6; }
        else if (k == "tyre_radius") { dest = &s.tyreRadius; lo = 0.18; hi = 0.8; }
        else if (k == "shift_time") { dest = &s.shiftTime; lo = 0.06; hi = 1.2; }
        else if (k == "cabin_cutoff") { dest = &s.cabinCutoff; lo = 300; hi = 3000; }
        else if (k == "cabin_direct") { dest = &s.cabinDirect; lo = 0; hi = 0.4; }
        else if (k == "cabin_road") { dest = &s.cabinRoad; lo = 0; hi = 1; }
        else if (k == "intake_restrictor_mm") { dest = &s.intakeRestrictorMm; lo = 0; hi = 80; }
        else if (k == "restrictor_cd") { dest = &s.restrictorCd; lo = 0.5; hi = 1; }
        else if (k == "vics_switch_rpm") { dest = &s.vicsSwitchRpm; lo = 0; hi = 12000; }
        else if (k == "vics_extra_litres") { dest = &s.vicsExtraLitres; lo = 0; hi = 3; }
        else if (k == "corner_starvation") { dest = &s.cornerStarvation; lo = 0; hi = 1; }
        else if (k == "cabin_eq_db" || k == "exterior_eq_db") {
            std::vector<double> x; if(!numbers(v,x,-8,8)||x.size()!=s.cabinEQ.size())
                return fail("expected 8 microphone EQ gains (-8 to +8 dB)");
            auto& eq = k=="cabin_eq_db" ? s.cabinEQ : s.exteriorEQ;
            std::copy(x.begin(),x.end(),eq.begin()); continue;
        }
        else if (k == "gear_ratios") {
            std::vector<double> x;
            if (s.propeller || !numbers(v,x,0.35,6) || x.size()>9 || x.size()<2)
                return fail("expected 2-9 forward gear ratios");
            for (size_t i=1;i<x.size();++i) if(x[i]>=x[i-1]) return fail("gear ratios must decrease");
            s.ratios=x; s.gears=static_cast<int>(x.size()); continue;
        }
        else if (k == "header_lengths" || k == "cylinder_trims") {
            std::vector<double> x;
            if (!numbers(v,x,k=="header_lengths"?0.05:0.6,k=="header_lengths"?3.0:1.4) || x.size()!=s.cyl.size())
                return fail("expected one value per firing event");
            for(size_t i=0;i<x.size();++i) {
                if(k=="header_lengths") s.cyl[i].headerLen=x[i]; else s.cyl[i].trim=x[i];
            }
            continue;
        }
        else if (k == "exhaust_lengths" || k == "exhaust_diameters" || k == "exhaust_loss_hz" || k == "exhaust_gains") {
            std::vector<double> x;
            double low=k=="exhaust_lengths"?0.05:k=="exhaust_diameters"?0.025:k=="exhaust_loss_hz"?500:0.65;
            double high=k=="exhaust_lengths"?3.0:k=="exhaust_diameters"?0.30:k=="exhaust_loss_hz"?18000:0.999;
            if(!numbers(v,x,low,high)||x.size()!=s.exhaust.size()) return fail("expected one value per exhaust section");
            for(size_t i=0;i<x.size();++i) {
                if(k=="exhaust_lengths") s.exhaust[i].len=x[i];
                else if(k=="exhaust_diameters") s.exhaust[i].dia=x[i];
                else if(k=="exhaust_loss_hz") s.exhaust[i].lossHz=x[i];
                else s.exhaust[i].gain=x[i];
            } continue;
        }
        else if (k == "mass") { dest = &s.mass; lo = 100; hi = 25000; }
        else if (k == "inertia") { dest = &s.inertia; lo = 0.01; hi = 12; }
        else if (k == "gear_whine") { dest = &s.gearWhine; lo = 0; hi = 1.5; }
        else if (k == "fuel_starvation") { dest = &s.starvation; lo = 0; hi = 1; }
        else if (k == "misfire") { dest = &s.misfire; lo = 0; hi = 1; }
        else if (k == "overrev_headroom") { dest = &s.overrevHeadroom; lo = 0; hi = 0.08; }
        else if (k == "crackle") { dest = &s.crackle; lo = 0; hi = 1; }
        else if (k == "rasp") { dest = &s.steep; lo = 0; hi = 1.5; }
        else if (k == "header_diameter") { dest = &s.headerDia; lo = 0.025; hi = 0.10; }
        else if (k == "runner_length") { dest = &s.runnerLen; lo = 0.10; hi = 1.0; }
        else if (k == "exhaust_length_scale" || k == "header_length_scale" || k == "exhaust_diameter_scale") {
            double x;
            if (!number(v,x,0.6,1.5)) return fail("scale must be between 0.6 and 1.5");
            if (k == "header_length_scale") for (auto& c : s.cyl) c.headerLen *= x;
            else for (auto& p : s.exhaust) { if (k == "exhaust_length_scale") p.len *= x; else p.dia *= x; }
            continue;
        } else return fail("unknown key: " + k);
        if (!number(v,*dest,lo,hi)) return fail("invalid or out-of-range " + k);
    }
    if ((bore>0)!=(stroke>0)) return fail("bore_mm and stroke_mm must be paired");
    if (bore>0) {
        if (s.kind==Kind::Rotary) return fail("bore and stroke do not apply to rotaries");
        const double litres=PI/4*bore*bore*stroke*s.cyl.size()/1e6;
        if (litresSet && std::fabs(litres-s.litres)>0.01*s.litres) return fail("displacement conflicts with bore and stroke");
        s.litres=litres; s.boreStroke=bore/stroke;
    }
    if ((!s.ratios.empty()||s.finalDrive>0||s.tyreRadius>0) && (s.ratios.empty()||s.finalDrive<=0||s.tyreRadius<=0))
        return fail("explicit gearing requires gear_ratios, final_drive and tyre_radius");
    if (s.kind!=Kind::FourStroke && (seen.count("evo")||seen.count("evc")||seen.count("ivo")||seen.count("ivc")))
        return fail("custom cam timing requires a four-stroke engine");
    if (s.exteriorCutoff>0 && s.exteriorCutoff<500) return fail("exterior cutoff must be zero or at least 500 Hz");
    if (s.intakeRestrictorMm>0 && s.intakeRestrictorMm<15) return fail("restrictor must be zero or at least 15 mm");
    if ((s.vicsSwitchRpm>0)!=(s.vicsExtraLitres>0)) return fail("VICS switch RPM and extra volume must be paired");
    if (s.vicsSwitchRpm>0 && (s.kind!=Kind::FourStroke || s.vicsSwitchRpm<=s.idle || s.vicsSwitchRpm>=s.redline))
        return fail("VICS switch must be between idle and redline on four-stroke engines");
    if (s.evc<=s.evo||s.ivc<=s.ivo) return fail("valve close must follow opening");
    if (s.redline < 1.5 * s.idle) return fail("redline must exceed idle by at least 50%");
    for (const auto& p : specs) if (p.name == s.name) return fail("profile name already exists");
    s.blurb = "Custom calibration";
    specs.push_back(std::move(s)); return true;
}
