// SPDX-License-Identifier: MIT
#pragma once

// =============================================================================
//  6. MICROPHONES, SPACE AND MASTERING
// =============================================================================

enum class Mic { Outside = 0, EngineBay = 1, Cabin = 2 };
static const char* micName(int m) { return m == 0 ? "Outside" : (m == 1 ? "Engine bay" : "Cabin"); }

class Studio {
public:
    std::atomic<int> mic{0};
    std::atomic<double> volume{0.8};
    bool autoGain = true; // set before starting an offline render
    double fixedGain = 0.24;

    Studio() {
        const double len[4] = {0.0297, 0.0371, 0.0411, 0.0437};
        for (int i = 0; i < 4; ++i) { fdn[i].init(len[i] * RATE); fl[i] = len[i] * RATE; fdLp[i].set(2600, RATE); }
        ground[0].init(400); ground[1].init(400);
        for (int c = 0; c < 2; ++c) {
            dcOut[c].set(30, RATE); boom[c].bandpass(95, 0.9, RATE); wall[c].lowpass(620, 0.6, RATE); exLp[c].lowpass(1500, 0.6, RATE);
        }
        inLp.lowpass(1500, 0.6, RATE); meLp.lowpass(1400, 0.6, RATE);
        // half-band low-pass that takes the 96 kHz simulation down to 48 kHz
        double sum = 0;
        for (int i = 0; i < TAPS; ++i) {
            double x = i - (TAPS - 1) / 2.0;
            double h = x == 0 ? 0.46 : std::sin(PI * 0.46 * x) / (PI * x);
            h *= 0.42 - 0.5 * std::cos(2 * PI * i / (TAPS - 1)) + 0.08 * std::cos(4 * PI * i / (TAPS - 1));
            fir[i] = h; sum += h;
        }
        for (double& h : fir) h /= sum;
    }

    void render(Engine& e, float* out, int frames, double fade0 = 1, double fade1 = 1) {
        const int m = mic.load();
        if (e.spec.cabinCutoff != wallCutoff) {
            wallCutoff=e.spec.cabinCutoff; for(auto& w:wall) w.lowpass(wallCutoff,0.6,RATE);
        }
        if (e.spec.cabinEQ != eqGains) {
            eqGains=e.spec.cabinEQ; eqActive=false;
            const double hz[8]={125,200,315,500,800,1250,2000,3150};
            for(int i=0;i<8;++i) {
                if(eqGains[i]!=0) eqActive=true;
                for(auto& channel:eq) channel[i].peaking(hz[i],1.15,eqGains[i],RATE);
            }
        }
        if (e.spec.exteriorCutoff != exteriorCutoff) {
            exteriorCutoff=e.spec.exteriorCutoff;
            if(exteriorCutoff>0) for(auto& filter:exteriorLp) filter.lowpass(exteriorCutoff,0.707,RATE);
        }
        if (e.spec.exteriorEQ != exteriorGains) {
            exteriorGains=e.spec.exteriorEQ; exteriorActive=false;
            const double hz[8]={125,200,315,500,800,1250,2000,3150};
            for(int i=0;i<8;++i) {
                if(exteriorGains[i]!=0) exteriorActive=true;
                for(auto& channel:exteriorEq) channel[i].peaking(hz[i],1.15,exteriorGains[i],RATE);
            }
        }
        const double vol = volume.load();
        for (int n = 0; n < frames; ++n) {
            for (int k = 0; k < 2; ++k) {
                double a, b, c, d; e.step(a, b, c, d);
                hist[0][pos] = a; hist[1][pos] = b; hist[2][pos] = c; hist[3][pos] = d; hist[4][pos] = e.road;
                pos = (pos + 1) % TAPS;
            }
            double s[5] = {0, 0, 0, 0, 0};
            for (int i = 0; i < TAPS; ++i) {
                int j = pos + i; if (j >= TAPS) j -= TAPS;
                for (int q = 0; q < 5; ++q) s[q] += fir[i] * hist[q][j];
            }
            double L, R, wet;
            if (m == 0)      { L = s[0] + 0.55 * s[2] + e.spec.exteriorMechanical * s[3]; R = s[1] + 0.55 * s[2] + e.spec.exteriorMechanical * s[3]; L += 0.6 * s[4]; R += 0.6 * s[4]; wet = e.spec.exteriorWet; }
            else if (m == 1) { double x = 1.5 * s[2] + 2.6 * s[3] + 0.3 * s[4]; L = 0.45 * exLp[0].run(s[0]) + x; R = 0.45 * exLp[1].run(s[1]) + x; wet = 0.10; }
            else {
                double x = 1.2 * inLp.run(s[2]) + 1.2 * meLp.run(s[3]) + 0.10 * s[2] + e.spec.cabinRoad * s[4];
                L = wall[0].run(s[0]) * 0.85 + e.spec.cabinDirect * s[0] + x; R = wall[1].run(s[1]) * 0.85 + e.spec.cabinDirect * s[1] + x;
                L += 0.9 * boom[0].run(L); R += 0.9 * boom[1].run(R); wet = 0.05;
            }
            // reflection off the ground, then a small diffuse space
            ground[0].write(L); ground[1].write(R);
            if (m == 0) { L += e.spec.exteriorGround * ground[0].read(173); R += e.spec.exteriorGround * ground[1].read(191); }
            double f[4], sum = 0;
            for (int i = 0; i < 4; ++i) { f[i] = fdLp[i].lp(fdn[i].read(fl[i])) * 0.80; sum += f[i]; }
            for (int i = 0; i < 4; ++i) fdn[i].write((i & 1 ? R : L) * 0.5 + f[i] - 0.5 * sum);
            L += wet * (f[0] + f[2] - f[3]) * 1.4; R += wet * (f[1] + f[3] - f[2]) * 1.4;
            L = dcOut[0].hp(L); R = dcOut[1].hp(R);
            if(m==2 && eqActive) for(int i=0;i<8;++i) {
                L=eq[0][i].run(L); R=eq[1][i].run(R);
            }

            if(m==0) {
                if(exteriorActive) for(int i=0;i<8;++i) {
                    L=exteriorEq[0][i].run(L); R=exteriorEq[1][i].run(R);
                }
                if(exteriorCutoff>0) { L=exteriorLp[0].run(L); R=exteriorLp[1].run(R); }
            }

            // A recorder's level control: idle stays audible, full throttle does not clip.
            const double pk = 0.5 * (L * L + R * R);
            env += (pk > env ? 0.0009 : 0.00010) * (pk - env);
            const double lvl = std::sqrt(env) + 1e-4;
            const double g = std::pow(lvl / 0.9, -0.55) * 0.24;
            gain += 0.002 * (std::min(g, 1.6) - gain);
            const double fade = fade0 + (fade1 - fade0) * n / frames;
            const double mastering = autoGain ? gain : fixedGain;
            L *= mastering * vol * fade * 1.15; R *= mastering * vol * fade * 1.15;
            out[2 * n]     = static_cast<float>(limit(L));
            out[2 * n + 1] = static_cast<float>(limit(R));
        }
    }

private:
    static constexpr int TAPS = 47;
    double fir[TAPS]{}, hist[5][TAPS]{};
    int pos = 0;
    Delay fdn[4], ground[2];
    double fl[4]{};
    OnePole fdLp[4], dcOut[2];
    Biquad boom[2], wall[2], exLp[2], inLp, meLp;
    double env = 0.0, gain = 0.3, wallCutoff = 620;
    bool eqActive=false; std::array<double,8> eqGains{}; Biquad eq[2][8];
    double exteriorCutoff=0;
    bool exteriorActive=false; std::array<double,8> exteriorGains{};
    Biquad exteriorEq[2][8], exteriorLp[2];
    static double limit(double x) {                                           // clean to 0.6, then rounds off
        const double a = std::fabs(x);
        if (a <= 0.6) return x;
        const double y = 0.6 + 0.38 * std::tanh((a - 0.6) / 0.38);
        return x < 0 ? -y : y;
    }
};
