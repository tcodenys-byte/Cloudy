// E352 emulation - wavetable storage, factory banks, WaveEdit-compatible WAV import
#pragma once
#define _USE_MATH_DEFINES
#include <cmath>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#include <cstdint>
#include <cstring>
#include <vector>
#include <string>
#include <cstdio>

namespace e352 {

static constexpr int kWaveLen   = 256;   // samples per wavetable (hardware spec)
static constexpr int kBankWaves = 64;    // 8 x 8 grid
static constexpr int kBankLen   = kWaveLen * kBankWaves; // 16384 samples
static constexpr int kNumUsr    = 26;
static constexpr int kNumBanks  = 4 + kNumUsr;
static constexpr int kNumStd    = 7;     // Sine..Pulse10

struct Bank {
    float w[kBankWaves][kWaveLen];
    uint8_t minIdx[kBankWaves];   // index of lowest sample, for SYNC "reset to lowest voltage point"

    void fromInt16(const int16_t* s) {
        for (int t = 0; t < kBankWaves; ++t)
            for (int i = 0; i < kWaveLen; ++i)
                w[t][i] = s[t * kWaveLen + i] / 32768.f;
        computeMins();
    }
    void fromFloat(const float* s) {
        for (int t = 0; t < kBankWaves; ++t)
            for (int i = 0; i < kWaveLen; ++i) {
                // stored at 16-bit resolution, like the hardware
                float v = s[t * kWaveLen + i];
                v = v > 1.f ? 1.f : (v < -1.f ? -1.f : v);
                w[t][i] = std::round(v * 32767.f) / 32768.f;
            }
        computeMins();
    }
    void clear() { std::memset(w, 0, sizeof(w)); std::memset(minIdx, 0, sizeof(minIdx)); }
    void computeMins() {
        for (int t = 0; t < kBankWaves; ++t) {
            int mi = 0;
            for (int i = 1; i < kWaveLen; ++i) if (w[t][i] < w[t][mi]) mi = i;
            minIdx[t] = (uint8_t)mi;
        }
    }
    const float* flat() const { return &w[0][0]; }
};

// Standard "analog VCO" single-cycle shapes, stored as naive 256-sample 16-bit tables (as the module does)
inline void makeStdWave(int type, float* out) {
    for (int i = 0; i < kWaveLen; ++i) {
        const float p = i / (float)kWaveLen;
        float v = 0.f;
        switch (type) {
        case 0: v = -std::cos(2.f * (float)M_PI * p); break;                       // Sine (starts at its low point)
        case 1: v = p < 0.5f ? (4.f * p - 1.f) : (3.f - 4.f * p); break;           // Triangle
        case 2: v = 2.f * p - 1.f; break;                                          // Saw (rising)
        case 3: v = 1.f - 2.f * p; break;                                          // Ramp (falling)
        case 4: v = p < 0.5f ? -1.f : 1.f; break;                                  // Square
        case 5: v = p < 0.75f ? -1.f : 1.f; break;                                 // Pulse 25%
        case 6: v = p < 0.90f ? -1.f : 1.f; break;                                 // Pulse 10%
        }
        out[i] = std::round(v * 32767.f) / 32768.f;
    }
}

// "VCO" bank: 64 waves morphing through classic analog shapes
inline void makeVcoBank(Bank& b) {
    float key[8][kWaveLen];
    makeStdWave(0, key[0]); makeStdWave(1, key[1]); makeStdWave(2, key[2]); makeStdWave(3, key[3]);
    makeStdWave(4, key[4]); makeStdWave(5, key[5]); makeStdWave(6, key[6]);
    for (int i = 0; i < kWaveLen; ++i) key[7][i] = (i < 248) ? -1.f : 1.f;   // ~3% pulse
    std::vector<float> flat(kBankLen);
    for (int t = 0; t < kBankWaves; ++t) {
        const float pos = t * 7.f / 63.f;
        int k0 = (int)pos; if (k0 > 6) k0 = 6;
        const float f = pos - k0;
        for (int i = 0; i < kWaveLen; ++i) flat[t * kWaveLen + i] = key[k0][i] * (1.f - f) + key[k0 + 1][i] * f;
    }
    b.fromFloat(flat.data());
}

// --------------------------------------------------------------------------------------------
// WAV import, same rules as the module's File menu: a 256-sample file is one wavetable,
// a 16384-sample file is a full bank. Other lengths are resampled to fit (as WaveEdit would).
// Supports PCM 8/16/24/32 and float32, any channel count (first channel used).
struct WavData { std::vector<float> samples; bool ok = false; std::string error; };

inline WavData readWavFile(const char* path) {
    WavData r;
    FILE* f = std::fopen(path, "rb");
    if (!f) { r.error = "cannot open file"; return r; }
    std::vector<uint8_t> buf;
    uint8_t tmp[65536]; size_t n;
    while ((n = std::fread(tmp, 1, sizeof(tmp), f)) > 0) {
        buf.insert(buf.end(), tmp, tmp + n);
        if (buf.size() > 64u * 1024u * 1024u) break;
    }
    std::fclose(f);
    auto rd16 = [&](size_t o) { return (uint32_t)buf[o] | ((uint32_t)buf[o + 1] << 8); };
    auto rd32 = [&](size_t o) { return rd16(o) | (rd16(o + 2) << 16); };
    if (buf.size() < 12 || std::memcmp(buf.data(), "RIFF", 4) || std::memcmp(buf.data() + 8, "WAVE", 4)) { r.error = "not a WAV file"; return r; }
    int fmt = 0, ch = 0, bits = 0; size_t dataOff = 0, dataLen = 0;
    size_t o = 12;
    while (o + 8 <= buf.size()) {
        const uint32_t len = rd32(o + 4);
        if (!std::memcmp(buf.data() + o, "fmt ", 4) && o + 8 + 16 <= buf.size()) {
            fmt = (int)rd16(o + 8); ch = (int)rd16(o + 10); bits = (int)rd16(o + 22);
            if (fmt == 0xFFFE && len >= 26) fmt = (int)rd16(o + 8 + 24);
        } else if (!std::memcmp(buf.data() + o, "data", 4)) {
            dataOff = o + 8; dataLen = len;
            if (dataOff + dataLen > buf.size()) dataLen = buf.size() - dataOff;
        }
        o += 8 + len + (len & 1);
    }
    if (!dataOff || ch < 1 || !(fmt == 1 || fmt == 3)) { r.error = "unsupported WAV format"; return r; }
    const int bps = bits / 8; if (bps < 1) { r.error = "bad bit depth"; return r; }
    const size_t frames = dataLen / (size_t)(bps * ch);
    r.samples.resize(frames);
    for (size_t i = 0; i < frames; ++i) {
        const size_t p = dataOff + i * (size_t)(bps * ch);
        float v = 0.f;
        if (fmt == 3 && bits == 32) { uint32_t u = rd32(p); std::memcpy(&v, &u, 4); }
        else if (bits == 8)  v = (buf[p] - 128) / 128.f;
        else if (bits == 16) v = (int16_t)rd16(p) / 32768.f;
        else if (bits == 24) { int32_t s = (int32_t)((buf[p] << 8) | (buf[p + 1] << 16) | (buf[p + 2] << 24)); v = s / 2147483648.f; }
        else if (bits == 32) v = (int32_t)rd32(p) / 2147483648.f;
        r.samples[i] = v;
    }
    r.ok = frames > 0;
    if (!r.ok) r.error = "empty WAV";
    return r;
}

inline std::vector<float> resampleLinear(const std::vector<float>& in, size_t outLen) {
    std::vector<float> out(outLen);
    if (in.empty()) return out;
    for (size_t i = 0; i < outLen; ++i) {
        const double pos = (double)i * (double)in.size() / (double)outLen;
        size_t i0 = (size_t)pos; double fr = pos - (double)i0;
        size_t i1 = i0 + 1 < in.size() ? i0 + 1 : i0;
        out[i] = (float)(in[i0] * (1.0 - fr) + in[i1] * fr);
    }
    return out;
}

} // namespace e352
