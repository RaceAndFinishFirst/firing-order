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
    for (const auto& kv : values) {
        const auto& k = kv.first; const auto& v = kv.second;
        if (k == "base") continue;
        if (k == "name") {
            if (v.size() > 48 || v.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 _-") != std::string::npos)
                return fail("name must use 1-48 letters, numbers, spaces, underscores or hyphens");
            s.name = v; continue;
        }
        double* dest = nullptr; double lo = 0, hi = 0;
        if (k == "idle") { dest = &s.idle; lo = 500; hi = 2500; }
        else if (k == "redline") { dest = &s.redline; lo = 2000; hi = 12000; }
        else if (k == "mass") { dest = &s.mass; lo = 100; hi = 25000; }
        else if (k == "inertia") { dest = &s.inertia; lo = 0.01; hi = 12; }
        else if (k == "exhaust_level") { dest = &s.exLevel; lo = 0; hi = 2; }
        else if (k == "intake_level") { dest = &s.inLevel; lo = 0; hi = 2; }
        else if (k == "mechanical_level") { dest = &s.mechLevel; lo = 0; hi = 2; }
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
    if (s.redline < 1.5 * s.idle) return fail("redline must exceed idle by at least 50%");
    for (const auto& p : specs) if (p.name == s.name) return fail("profile name already exists");
    s.blurb = "Custom calibration from " + path;
    specs.push_back(std::move(s)); return true;
}
