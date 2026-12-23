// SPDX-License-Identifier: MIT
#pragma once

// =============================================================================
//  8. WAV FILES
// =============================================================================

class WavWriter {
public:
    bool open(const std::string& path) {
        f = std::fopen(path.c_str(), "wb");
        if (!f) return false;
        n = 0; failed = false; header(); return true;
    }
    void write(const float* x, size_t samples) {
        if (!f || failed) return;
        if (samples > (UINT32_MAX - 36u - n) / 2u) { failed = true; return; }
        std::vector<unsigned char> b(samples * 2);
        for (size_t i = 0; i < samples; ++i) {
            if (!std::isfinite(x[i])) { failed=true; return; }
            int v = static_cast<int>(std::lround(clampd(x[i], -1, 1) * 32767));
            b[2 * i] = static_cast<unsigned char>(v & 255); b[2 * i + 1] = static_cast<unsigned char>((v >> 8) & 255);
        }
        const size_t wrote = std::fwrite(b.data(), 1, b.size(), f);
        n += static_cast<uint32_t>(wrote); failed = wrote != b.size();
    }
    bool close() {
        if (f) {
            if (std::fseek(f, 0, SEEK_SET) != 0) failed = true;
            else header();
            if (std::ferror(f)) failed = true;
            if (std::fclose(f) != 0) failed = true;
            f = nullptr;
        }
        return !failed;
    }
    bool active() const { return f != nullptr; }
    ~WavWriter() { close(); }
private:
    FILE* f = nullptr; uint32_t n = 0; bool failed = false;
    void u32(uint32_t v) { unsigned char b[4] = {(unsigned char)v, (unsigned char)(v >> 8), (unsigned char)(v >> 16), (unsigned char)(v >> 24)}; std::fwrite(b, 1, 4, f); }
    void u16(uint16_t v) { unsigned char b[2] = {(unsigned char)v, (unsigned char)(v >> 8)}; std::fwrite(b, 1, 2, f); }
    void header() {
        std::fwrite("RIFF", 1, 4, f); u32(36 + n); std::fwrite("WAVEfmt ", 1, 8, f);
        u32(16); u16(1); u16(2); u32(RATE); u32(RATE * 4); u16(4); u16(16);
        std::fwrite("data", 1, 4, f); u32(n);
    }
};

static bool renderFile(const EngineSpec& spec, const std::string& path, double seconds, int mic = 0, bool log = false) {
    Engine e(spec); Studio st; AutoDriver d; WavWriter w;
    st.mic = mic; st.volume = 0.9;
    if (!w.open(path)) { std::fprintf(stderr, "Cannot write %s\n", path.c_str()); return false; }
    e.start();
    const int block = 256; std::vector<float> buf(block * 2);
    const long total = static_cast<long>(seconds * RATE); double peakRpm = 0, peakKw = 0;
    for (long i = 0, k = 0; i < total; i += block, ++k) {
        d.drive(e, std::min<long>(block,total-i) / static_cast<double>(RATE));
        const double left = static_cast<double>(total - i) / RATE;
        const int frames = static_cast<int>(std::min<long>(block,total-i));
        st.render(e, buf.data(), frames, clampd(left / 0.6, 0, 1), clampd((left - frames / (double)RATE) / 0.6, 0, 1));
        w.write(buf.data(), static_cast<size_t>(frames)*2);
        const Telemetry t = e.telemetry();
        peakRpm = std::max(peakRpm, t.rpm); peakKw = std::max(peakKw, t.kw);
        if (log && k % 19 == 0)
            std::printf("%6.2f rpm %6.0f gear %d v %5.1f thr %.2f map %.2f boost %.2f kW %5.0f\n",
                        static_cast<double>(i) / RATE, t.rpm, t.gear, t.kmh, t.throttle, t.map, t.boost, t.kw);
    }
    if (!w.close()) { std::fprintf(stderr,"WAV write failed: %s\n",path.c_str()); return false; }
    std::printf("%-22s -> %s   (peak %.0f rpm, %.0f kW)\n", spec.name.c_str(), path.c_str(), peakRpm, peakKw);
    return true;
}
