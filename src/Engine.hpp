// Cloudy - emulation of the Synthesis Technology E352 Cloud Terrarium VCO
// DSP core. Runs at the module's fixed 96 kHz rate; one call = one 96 kHz sample, two outputs.
#pragma once
#include "Params.hpp"
#include "Wavetables.hpp"
#include "RomBanks.h"
#include "ChordTable.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>

namespace e352 {

static constexpr double kEngineRate = 96000.0;
static constexpr double kC4 = 261.6255653;

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline double wrap01(double p) { p -= std::floor(p); return p; }

struct Rng {
    uint32_t s = 0x12345678u;
    inline uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    inline float uni() { return (float)(next() >> 8) * (1.f / 8388608.f) - 1.f; }  // [-1,1)
    inline float u01() { return (float)(next() >> 8) * (1.f / 16777216.f); }        // [0,1)
};

// ---------------------------------------------------------------- helpers
struct OnePole {   // parameter smoother
    float y = 0.f, a = 0.f;
    void setTime(float sec) { a = std::exp(-1.f / (sec * (float)kEngineRate)); }
    inline float tick(float x) { y = x + (y - x) * a; return y; }
};

struct Adsr {
    enum Stage { Idle, Att, Dec, Sus, Rel } st = Idle;
    float v = 0.f, a = 0.01f, d = 0.3f, s = 0.8f, r = 0.3f;
    void gate(bool on) { st = on ? Att : (st == Idle ? Idle : Rel); }
    inline float tick() {
        const float sr = (float)kEngineRate;
        switch (st) {
        case Att: v += 1.f / (a * sr); if (v >= 1.f) { v = 1.f; st = Dec; } break;
        case Dec: v = s + (v - s) * std::exp(-4.6f / (d * sr)); if (v - s < 1e-4f) { v = s; st = Sus; } break;
        case Sus: v = s; break;
        case Rel: v *= std::exp(-4.6f / (r * sr)); if (v < 1e-5f) { v = 0.f; st = Idle; } break;
        default: v = 0.f;
        }
        return v;
    }
};

struct Lfo {
    double ph = 0.0; float hold = 0.f; Rng rng;
    inline float tick(float hz, int shape) {
        ph += hz / kEngineRate;
        if (ph >= 1.0) { ph -= 1.0; hold = rng.uni(); }
        const float p = (float)ph;
        switch (shape) {
        case 0: return std::sin(2.f * (float)M_PI * p);
        case 1: return p < 0.5f ? 4.f * p - 1.f : 3.f - 4.f * p;
        case 2: return 2.f * p - 1.f;
        case 3: return p < 0.5f ? 1.f : -1.f;
        default: return hold;
        }
    }
};

// Moog-style 4-pole resonant ladder (Huovilainen-style, tanh stages), used in Noise mode
struct Ladder {
    float s[4] = {0, 0, 0, 0}, last = 0.f;
    inline float tick(float in, float cutoffHz, float res) {
        const float g = 1.f - std::exp(-2.f * (float)M_PI * cutoffHz / (float)kEngineRate);
        const float k = res * 4.1f;
        float x = std::tanh(in - k * last);
        for (int i = 0; i < 4; ++i) { s[i] += g * (std::tanh(x) - std::tanh(s[i])); x = s[i]; }
        last = s[3];
        return s[3] * (1.f + res * 0.7f);   // partial passband-loss compensation
    }
    void reset() { s[0] = s[1] = s[2] = s[3] = last = 0.f; }
};

struct NoiseGen {
    Rng rng; float b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
    uint16_t lfsr = 0xACE1u; double clk = 0.0; float held = 0.f;
    float crackleEnv = 0.f, crackleSign = 1.f;
    Ladder lp;
    inline float white() { return rng.uni(); }
    inline float pink() {  // Paul Kellet's refined pink filter
        const float w = rng.uni();
        b0 = 0.99886f * b0 + w * 0.0555179f; b1 = 0.99332f * b1 + w * 0.0750759f;
        b2 = 0.96900f * b2 + w * 0.1538520f; b3 = 0.86650f * b3 + w * 0.3104856f;
        b4 = 0.55000f * b4 + w * 0.5329522f; b5 = -0.7616f * b5 - w * 0.0168980f;
        const float p = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362f; b6 = w * 0.115926f;
        return p * 0.2f;
    }
    inline float clocked(float clockHz) {  // 15-bit LFSR, as in old game-console noise channels
        clk += clockHz / kEngineRate;
        while (clk >= 1.0) {
            clk -= 1.0;
            const uint16_t bit = (uint16_t)((lfsr ^ (lfsr >> 1)) & 1u);
            lfsr = (uint16_t)((lfsr >> 1) | (bit << 14));
            held = (lfsr & 1u) ? 1.f : -1.f;
        }
        return held;
    }
    inline float crackle(float density) {  // narrow random pulses spaced infrequently
        if (rng.u01() < density / (float)kEngineRate) { crackleEnv = 1.f; crackleSign = rng.uni() < 0.f ? -1.f : 1.f; }
        const float o = crackleEnv * crackleSign * (0.5f + 0.5f * rng.u01());
        crackleEnv *= 0.6f;   // ~ a few samples wide at 96 kHz
        return o;
    }
    // type: 0 White 1 Pink 2 Clocked 3 Crackle 4..7 = same, through the ladder filter
    inline float tick(int type, float freqHz, float res) {
        const int base = type & 3;
        float v;
        switch (base) {
        case 0: v = white(); break;
        case 1: v = pink(); break;
        case 2: v = clocked(type >= 4 ? 4.f * freqHz : freqHz * 4.f); break;
        default: v = crackle(type >= 4 ? 400.f : clampf(freqHz * 0.25f, 0.5f, 3000.f)); break;
        }
        if (type >= 4) v = lp.tick(v, clampf(freqHz, 10.f, 10300.f), res);
        return v;
    }
};

// ---------------------------------------------------------------- engine
class Engine {
public:
    Engine() {
        for (int b = 0; b < 3; ++b) rom_[b].fromInt16(kRomBanks[b]);
        makeVcoBank(vco_);
        usr_.reset(new Bank[kNumUsr]);
        for (int u = 0; u < kNumUsr; ++u) { usr_[u].clear(); usrLoaded_[u] = false; }
        for (int s = 0; s < kNumStd; ++s) {
            makeStdWave(s, std_[s]);
            int mi = 0; for (int i = 1; i < kWaveLen; ++i) if (std_[s][i] < std_[s][mi]) mi = i;
            stdMin_[s] = (uint8_t)mi;
        }
        for (uint32_t p = 0; p < kNumParams; ++p) param_[p] = kParams[p].def;
        for (auto* sm : { &sCoarse_, &sFine_, &sX_, &sY_, &sZ_, &sXA_, &sYA_, &sZA_, &sFmA_, &sLevel_ }) sm->setTime(0.008f);
        sCoarse_.y = 0; sFine_.y = 0; sXA_.y = sYA_.y = sZA_.y = 1.f; sFmA_.y = 0.5f; sLevel_.y = 0.5f;
        for (int i = 0; i < 8; ++i) { cloudPh_[i] = rng_.u01(); chaos_[i] = 0; chaosT_[i] = 0; }
        noise_[1].rng.s = 0xBADC0DEu; noise_[1].lfsr = 0x1D3Bu;
        modSmooth_.setTime(0.005f);
    }

    // ---- parameters
    void setParam(uint32_t id, float v) { if (id < kNumParams) param_[id] = v; }
    float getParam(uint32_t id) const { return id < kNumParams ? param_[id] : 0.f; }

    // ---- user banks (USR A..Z). Data: 16384 floats in [-1,1].
    void setUserBank(int slot, const float* data) {
        if (slot < 0 || slot >= kNumUsr) return;
        if (data) { usr_[slot].fromFloat(data); usrLoaded_[slot] = true; }
        else { usr_[slot].clear(); usrLoaded_[slot] = false; }
    }
    bool userBankLoaded(int slot) const { return slot >= 0 && slot < kNumUsr && usrLoaded_[slot]; }

    const Bank& bank(int idx) const {
        if (idx < 3) return rom_[idx < 0 ? 0 : idx];
        if (idx == 3) return vco_;
        return usr_[idx - 4 < kNumUsr ? idx - 4 : 0];
    }

    // ---- MIDI
    void noteOn(int note, int vel) {
        if (heldCount_ < 16) held_[heldCount_++] = (uint8_t)note;
        note_ = note; velocity_ = vel / 127.f;
        if (heldCount_ == 1 || !legato_) { env_.gate(true); gateEnv_.gate(true); }
        const int ss = (int)param_[pSyncSrc];
        if (ss == 2 || ss == 3) syncPending_ = true;
    }
    void noteOff(int note) {
        int w = 0;
        for (int i = 0; i < heldCount_; ++i) if (held_[i] != note) held_[w++] = held_[i];
        heldCount_ = w;
        if (heldCount_ > 0) note_ = held_[heldCount_ - 1];
        else { env_.gate(false); gateEnv_.gate(false); }
    }
    void allNotesOff() { heldCount_ = 0; env_.gate(false); gateEnv_.gate(false); }
    void pitchBend(float v) { bend_ = v; }
    void modWheel(float v) { wheel_ = v; }
    void aftertouch(float v) { aftertouch_ = v; }

    // ---- one 96 kHz sample. fmIn/syncIn: sidechain, +-1.0 == +-5 V
    void process(float fmIn, float syncIn, float& out1, float& out2) {
        // smoothed panel knobs
        const float coarse = sCoarse_.tick(param_[pCoarse]);
        const float fine   = sFine_.tick(param_[pFine]);
        const float kx = sX_.tick(param_[pX]), ky = sY_.tick(param_[pY]), kz = sZ_.tick(param_[pZ]);
        const float ax = sXA_.tick(param_[pXAtt]), ay = sYA_.tick(param_[pYAtt]), az = sZA_.tick(param_[pZAtt]);
        const float fmAtt = sFmA_.tick(param_[pFmAtt]);
        const float level = sLevel_.tick(param_[pLevel]);

        // modulation "patch cables"
        env_.a = param_[pAttack]; env_.d = param_[pDecay]; env_.s = param_[pSustain]; env_.r = param_[pRelease];
        gateEnv_.a = 0.002f; gateEnv_.d = 0.01f; gateEnv_.s = 1.f; gateEnv_.r = 0.005f;
        const float envV = env_.tick();
        const float gateV = gateEnv_.tick();
        lfoV_[0] = lfo_[0].tick(param_[pLfo1Rate], (int)param_[pLfo1Shape]);
        lfoV_[1] = lfo_[1].tick(param_[pLfo2Rate], (int)param_[pLfo2Shape]);
        envV_ = envV;

        // PARM = knob + attenuated CV; +-5 V unattenuated sweeps end to end with the knob at 12:00
        const float X = clampf(kx + ax * cv((int)param_[pXSrc]) * 0.5f, 0.f, 1.f);
        const float Y = clampf(ky + ay * cv((int)param_[pYSrc]) * 0.5f, 0.f, 1.f);
        const float Z = clampf(kz + az * cv((int)param_[pZSrc]) * 0.5f, 0.f, 1.f);
        curX_ = X; curY_ = Y; curZ_ = Z;

        const int mode = (int)param_[pMode];
        const int range = (int)param_[pRange];

        // ---- pitch (1V/Oct summing)
        float semis = coarse + fine;
        if (param_[pKeyTrack] > 0.5f) semis += (float)(note_ - 60) + bend_ * param_[pBendRange];
        const double baseHz = (mode == mNoise) ? kC4 : (range == 0 ? kC4 : (range == 1 ? kC4 / 128.0 : kC4 / 16384.0));
        const double preFmHz = baseHz * std::exp2(semis / 12.0);

        // ---- FM input
        float fmv = 0.f;
        const int fmSrc = (int)param_[pFmSrc];
        if (fmSrc == 1) fmv = fmIn;
        else if (fmSrc == 2) {
            fmPh_ = wrap01(fmPh_ + preFmHz * kFmRatios[(int)param_[pFmRatio]] / kEngineRate);
            fmv = std::sin(2.0 * M_PI * fmPh_);
        }
        if (param_[pFmHpf] > 0.5f) { fmHp_ += (fmv - fmHp_) * 0.000327f; fmv -= fmHp_; }   // ~5 Hz DC blocker
        fmv *= fmAtt;
        const int fmType = (int)param_[pFmType];

        double semisTot = semis;
        const bool expoFm = (fmType == 0);
        if (expoFm && param_[pFmQuantize] > 0.5f) semisTot += fmv * 60.0;    // +-5 V * 12 st/V
        double hz = baseHz * std::exp2(semisTot / 12.0);
        if (param_[pQuantize] > 0.5f && hz > 0.0) {
            const double n = std::round(12.0 * std::log2(hz / 440.0));
            hz = 440.0 * std::exp2((n + param_[pQuantOffset] / 100.0) / 12.0);
        }
        if (expoFm && param_[pFmQuantize] <= 0.5f) hz *= std::exp2(fmv * 5.0);
        // Range clamps (manual: High 10 Hz-10 kHz, Mid 0.1-165 Hz, Low 1 cycle/13 min - 0.1 Hz)
        if (mode != mNoise) {
            if (range == 0) hz = std::fmin(std::fmax(hz, 10.0), 10000.0);
            else if (range == 1) hz = std::fmin(std::fmax(hz, 0.1), 165.0);
            else hz = std::fmin(std::fmax(hz, 1.0 / 780.0), 0.1);
        }
        double tz = 1.0;   // thru-zero linear FM multiplier (may go negative -> phase runs backwards)
        if (!expoFm) { static const float depth[4] = { 0, 0.25f, 1.f, 4.f }; tz = 1.0 + depth[fmType] * fmv; }
        const double inc = hz * tz / kEngineRate;
        curHz_ = hz;

        // ---- SYNC: rising edge through +0.65 V
        const int ss = (int)param_[pSyncSrc];
        bool sync = false;
        if (ss == 1 || ss == 3) {
            if (!syncHigh_ && syncIn > 0.13f) { syncHigh_ = true; sync = true; }
            else if (syncHigh_ && syncIn < 0.05f) syncHigh_ = false;
        }
        if (syncPending_) { sync = true; syncPending_ = false; }

        const Bank& B = bank((int)param_[pBank]);
        interp_ = param_[pPhsInterp] > 0.5f;
        glitch_ = (int)param_[pGlitch];

        if (sync) doSync(mode, B, X, Y, Z);

        float o1 = 0.f, o2 = 0.f;
        const bool wrapped = advance(ph1_, inc);

        switch (mode) {
        case mMorph:
            o1 = readXY(B, X, Y, ph1_, latch_[0], wrapped);
            o2 = readZ(B, Z, ph1_, latch_[1], wrapped);
            break;
        case mMorphPhs:
            o1 = readXY(B, X, Y, ph1_, latch_[0], wrapped);
            o2 = readXY(B, X, Y, wrap01(ph1_ + Z), latch_[0], false);
            break;
        case mMorphWfld: {
            const float dry = readXY(B, X, Y, ph1_, latch_[0], wrapped);
            o1 = fold(dry * (1.f + Z * Z * 9.f));
            o2 = dry;
            break;
        }
        case mMorphChord: {
            // Synthtech V1.6 notes: a cloud of up to 4 oscillators tuned to a chord picked by X from a
            // 64-chord table; Z morphs OUT1. Y depends on Chord Y Mode: Z1 (separate Z-morph for OUT2),
            // Spread (widens the chord offsets), Chord 2 (separate chord for OUT2), GridXY (8x8 chord index).
            const ChordTable& T = ChordTable::get();
            const int ymode = (int)param_[pChordYMode];
            int c1 = std::min(T.count - 1, (int)(X * T.count)), c2 = c1;
            if (ymode == 2) c2 = std::min(T.count - 1, (int)(Y * T.count));
            if (ymode == 3) c1 = c2 = std::min(T.count - 1, std::min(7, (int)(Y * 8.f)) * 8 + std::min(7, (int)(X * 8.f)));
            const float spread = (ymode == 1) ? 1.f + 2.f * Y : 1.f;
            const float z2 = (ymode == 0) ? Y : Z;
            const Chord& A = T.c[c1];
            float s1 = 0.f, s2 = 0.f;
            for (int v = 0; v < A.n; ++v) {
                const bool w = advance(chordPh_[v], inc * std::exp2(A.note[v] * spread / 12.0));
                s1 += readZ(B, Z, chordPh_[v], cloudLatch_[v], w);
                if (ymode != 2) s2 += readZ(B, z2, chordPh_[v], cloudLatch_[4 + v], w);
            }
            const Chord& C2 = T.c[c2];
            if (ymode == 2)
                for (int v = 0; v < C2.n; ++v) {
                    const bool w = advance(chordPh2_[v], inc * std::exp2(C2.note[v] / 12.0));
                    s2 += readZ(B, z2, chordPh2_[v], cloudLatch_[4 + v], w);
                }
            o1 = softKnee(s1 * 2.f / (float)(A.n + 1));
            o2 = softKnee(s2 * 2.f / (float)((ymode == 2 ? C2.n : A.n) + 1));
            break;
        }
        case mMorphBlend: {
            // Synthtech V1.6 notes: X = mix, Y = Z-morph of wave 1, Z = Z-morph of wave 2.
            // OUT1 = wave 1, OUT2 = mix of wave 1 and wave 2. Octave Shift (+-3, quantized) offsets wave 2.
            const double oct = std::round(param_[pOctShift]);
            const bool w2 = (oct == 0.0) ? wrapped : advance(ph2_, inc * std::exp2(oct));
            const float a = readZ(B, Y, ph1_, latch_[0], wrapped);
            const float b = readZ(B, Z, oct == 0.0 ? ph1_ : ph2_, latch_[1], w2);
            o1 = a;
            o2 = a + (b - a) * X;
            break;
        }
        case mCloud:
        case mMorphCloud:
            cloud(mode, B, X, Y, Z, hz, tz, o1, o2);
            break;
        case mFM2op: {
            static const float ratios[15] = { 1.f/8, 1.f/7, 1.f/6, 1.f/5, 1.f/4, 1.f/3, 1.f/2, 1.f, 2.f, 3.f, 4.f, 5.f, 6.f, 7.f, 8.f };
            const float ratio = ratios[std::min(14, (int)(Y * 15.f))];
            const bool mw = advance(modPh_, inc * ratio);
            const float m = readSel((int)param_[pWave2], B, Z, modPh_, latch_[2], mw);
            const float index = X * 3.14f;                       // 0..314 %
            const double pm = index * m / (2.0 * M_PI);           // phase modulation, in cycles
            o1 = readSel((int)param_[pWave1], B, Z, wrap01(ph1_ + pm), latch_[0], wrapped);
            o2 = readSel((int)param_[pWave1], B, Z, ph1_, latch_[0], false);
            break;
        }
        case mNoise: {
            const float cut = (float)std::fmin(std::fmax(hz, 10.0), 10300.0);
            o1 = noise_[0].tick(std::min(7, (int)(X * 8.f)), cut, Z);
            o2 = noise_[1].tick(std::min(7, (int)(Y * 8.f)), cut, Z);
            break;
        }
        case mDetune: {
            const int dt = (int)param_[pDetuneType];
            double ratio = 1.0; double phOff = 0.0;
            switch (dt) {
            case 0: ratio = std::exp2((X * 2.f - 1.f) * 2.5f); break;               // +-2.5 oct
            case 1: ratio = std::exp2((X * 2.f - 1.f) * 1.25f); break;              // +-1.25 oct
            case 2: { static const int iv[13] = { -24,-19,-17,-12,-7,-5,0,5,7,12,17,19,24 };
                      ratio = std::exp2(iv[std::min(12, (int)(X * 13.f))] / 12.0); break; }
            case 3: ratio = std::exp2((std::min(24, (int)(X * 25.f)) - 12) / 12.0); break;
            case 4: ratio = 1.0 + std::min(7, (int)(X * 8.f)); break;              // harmonics 1..8
            default: phOff = X; break;                                              // unison + phase
            }
            const bool w2 = (dt == 5) ? wrapped : advance(ph2_, inc * ratio);
            o1 = readSel((int)param_[pWave1], B, Z, ph1_, latch_[0], wrapped);
            o2 = readSel((int)param_[pWave2], B, Z, dt == 5 ? wrap01(ph1_ + phOff) : ph2_, latch_[1], w2);
            break;
        }
        case mSampler:
            sampler(B, X, Y, Z, hz * tz, o1, o2);
            break;
        }

        // 16-bit DAC, 10 Vpp (+-1.0 full scale)
        o1 = std::round(clampf(o1, -1.f, 1.f) * 32767.f) / 32768.f;
        o2 = std::round(clampf(o2, -1.f, 1.f) * 32767.f) / 32768.f;

        // plugin-side VCA + level (not part of the module; set VCA to Drone for the raw VCO)
        const int vca = (int)param_[pVcaMode];
        const float g = level * (vca == 0 ? 1.f : (vca == 1 ? gateV : envV));
        out1 = o1 * g; out2 = o2 * g;
        lastOut1_ = o1; lastOut2_ = o2;
    }

    // state for UI / tests
    float curX_ = 0, curY_ = 0, curZ_ = 0; double curHz_ = 0;
    float lastOut1_ = 0, lastOut2_ = 0;

private:
    struct Latch { int idx = 0; int jitter = 0; bool init = false; };

    inline float cv(int src) const {
        switch (src) {
        case 1: return wheel_;
        case 2: return velocity_;
        case 3: return aftertouch_;
        case 4: return envV_;
        case 5: return lfoV_[0];
        case 6: return lfoV_[1];
        default: return 0.f;
        }
    }

    static inline bool advance(double& ph, double inc) {
        ph += inc;
        if (ph >= 1.0) { ph -= std::floor(ph); return true; }
        if (ph < 0.0) { ph -= std::floor(ph); return true; }
        return false;
    }

    static inline float softKnee(float x) {   // keeps summed clouds/chords out of hard DAC clipping
        const float a = std::fabs(x);
        if (a <= 0.8f) return x;
        const float y = 0.8f + 0.2f * std::tanh((a - 0.8f) * 5.f);
        return x < 0.f ? -y : y;
    }

    static inline float fold(float x) {   // reflective wavefolder into [-1,1]
        x = (x + 1.f) * 0.25f;
        x -= std::floor(x);
        return 1.f - std::fabs(x * 4.f - 2.f);
    }

    inline float tableRead(const float* t, double ph) const {
        const double idx = ph * kWaveLen;
        int i0 = (int)idx; if (i0 >= kWaveLen) i0 = kWaveLen - 1;
        float v;
        if (interp_ && glitch_ < 3) {
            const float fr = (float)(idx - i0);
            v = t[i0] + (t[(i0 + 1) & (kWaveLen - 1)] - t[i0]) * fr;
        } else v = t[i0];
        if (glitch_ >= 2) v = std::round(v * 127.f) / 128.f;   // E350-era 8-bit tables
        return v;
    }

    // Stepped table selection used when Glitch is on (no morphing, PPG-like)
    inline int stepped(int target, Latch& L, bool wrapped) {
        if (!L.init) { L.idx = target; L.init = true; }
        if (glitch_ == 1) { if (wrapped) L.idx = target; }            // switch cleanly at cycle start
        else L.idx = target;                                          // switch immediately (mid-cycle clicks)
        if (glitch_ == 3 && wrapped) {
            L.jitter = (rng_.u01() < 0.3f) ? (int)(rng_.uni() * 2.5f) : 0;
        }
        int i = L.idx + (glitch_ == 3 ? L.jitter : 0);
        return i < 0 ? 0 : (i > 63 ? 63 : i);
    }

    inline float readXY(const Bank& B, float x, float y, double ph, Latch& L, bool wrapped) {
        const float cx = x * 7.f, cy = y * 7.f;
        if (glitch_ > 0) {
            const int t = stepped((int)std::lround(cy) * 8 + (int)std::lround(cx), L, wrapped);
            return tableRead(B.w[t], ph);
        }
        int c0 = (int)cx; if (c0 > 6) c0 = 6; const float fx = cx - c0;
        int r0 = (int)cy; if (r0 > 6) r0 = 6; const float fy = cy - r0;
        const float a = tableRead(B.w[r0 * 8 + c0], ph), b = tableRead(B.w[r0 * 8 + c0 + 1], ph);
        const float c = tableRead(B.w[(r0 + 1) * 8 + c0], ph), d = tableRead(B.w[(r0 + 1) * 8 + c0 + 1], ph);
        const float top = a + (b - a) * fx, bot = c + (d - c) * fx;
        return top + (bot - top) * fy;
    }

    inline float readZ(const Bank& B, float z, double ph, Latch& L, bool wrapped) {
        const float cz = z * 63.f;
        if (glitch_ > 0) return tableRead(B.w[stepped((int)std::lround(cz), L, wrapped)], ph);
        int i0 = (int)cz; if (i0 > 62) i0 = 62; const float f = cz - i0;
        const float a = tableRead(B.w[i0], ph), b = tableRead(B.w[i0 + 1], ph);
        return a + (b - a) * f;
    }

    // wave selection menu: 0 = Morph (Z-scan of the bank), 1..7 = standard shapes
    inline float readSel(int sel, const Bank& B, float z, double ph, Latch& L, bool wrapped) {
        if (sel <= 0) return readZ(B, z, ph, L, wrapped);
        return tableRead(std_[sel - 1], ph);
    }

    void doSync(int mode, const Bank& B, float X, float Y, float Z) {
        // reset to the lowest voltage point of the current OUT1 wave
        int t = 0; int sel = (int)param_[pWave1];
        double minPh;
        if ((mode == mCloud || mode == mDetune || mode == mFM2op || mode == mMorphCloud) && sel > 0) minPh = stdMin_[sel - 1] / 256.0;
        else {
            if (mode == mMorph || mode == mMorphPhs || mode == mMorphWfld)
                t = (int)std::lround(Y * 7.f) * 8 + (int)std::lround(X * 7.f);
            else if (mode == mCloud) t = (int)param_[pWaveNum];
            else if (mode == mMorphBlend) t = (int)std::lround(Y * 63.f);
            else t = (int)std::lround(Z * 63.f);
            minPh = B.minIdx[t < 0 ? 0 : (t > 63 ? 63 : t)] / 256.0;
        }
        ph1_ = ph2_ = modPh_ = minPh;
        for (int i = 0; i < 4; ++i) chordPh_[i] = chordPh2_[i] = minPh;
        for (int i = 0; i < 8; ++i) cloudPh_[i] = minPh;
        samplePos_ = 0.0; samplePlaying_ = true;
    }

    // Cloud: 2/4/8 detuned copies. X spread, Y chaos (filtered noise on the spread), Z noise bandwidth.
    // Morph Cloud: X spread, Y chaos amount+BW combined, Z morphs the whole bank.
    void cloud(int mode, const Bank& B, float X, float Y, float Z, double hz, double tz, float& o1, float& o2) {
        static const int counts[3] = { 2, 4, 8 };
        const int n = counts[std::min(2, std::max(0, (int)param_[pCloudVoices]))];
        const float spread = 12.f * X * X;                       // outer voices up to +-1 octave
        float chaosAmt, bw;
        if (mode == mCloud) { chaosAmt = Y * Y * 12.f; bw = 0.05f * std::exp2(Z * 11.f); }       // 0.05..100 Hz
        else { chaosAmt = Y * Y * 12.f; bw = 0.1f * std::exp2(Y * 10.f); }
        const float a = 1.f - std::exp(-2.f * (float)M_PI * bw / (float)kEngineRate);
        const int w1 = (int)param_[pWave1], w2 = (int)param_[pWave2];
        const int fixedT = std::min(63, std::max(0, (int)param_[pWaveNum]));
        float s1 = 0.f, s2 = 0.f;
        for (int v = 0; v < n; ++v) {
            // chaos: random target picked at ~BW rate, then low-pass smoothed at BW
            if (rng_.u01() < bw / (float)kEngineRate) chaosT_[v] = rng_.uni();
            chaos_[v] += (chaosT_[v] - chaos_[v]) * a;
            const float pos = (n > 1) ? (v / (float)(n - 1)) * 2.f - 1.f : 0.f;
            const double vhz = hz * std::exp2((pos * spread + chaos_[v] * chaosAmt) / 12.f);
            const bool w = advance(cloudPh_[v], vhz * tz / kEngineRate);
            const double ph = cloudPh_[v];
            if (mode == mCloud) {
                s1 += w1 > 0 ? tableRead(std_[w1 - 1], ph) : tableRead(B.w[fixedT], ph);
                s2 += w2 > 0 ? tableRead(std_[w2 - 1], ph) : tableRead(B.w[fixedT], ph);
            } else {
                s1 += readSel(w1, B, Z, ph, cloudLatch_[v], w);
                s2 += readSel(w2, B, Z, ph, cloudLatch_[v], false);
            }
        }
        const float g = 2.f / (float)(n + 1);
        o1 = softKnee(s1 * g); o2 = softKnee(s2 * g);
    }

    // Sample Player: the bank is one 16384-sample sound. X start 1, Y start 2, Z length.
    void sampler(const Bank& B, float X, float Y, float Z, double hz, float& o1, float& o2) {
        const float* d = B.flat();
        const double len = std::max(1.0, (double)Z * kBankLen);
        const double s1 = X * (kBankLen - 1), s2 = Y * (kBankLen - 1);
        if (!samplePlaying_) { o1 = o2 = 0.f; return; }
        const double rate = hz * kWaveLen / kEngineRate;          // one 256-sample segment per cycle
        samplePos_ += std::fabs(rate);
        if (samplePos_ >= len) {
            if (param_[pLoop] > 0.5f) samplePos_ = std::fmod(samplePos_, len);
            else { samplePlaying_ = false; o1 = o2 = 0.f; return; }
        }
        auto rd = [&](double p) {
            int i0 = (int)p; const float fr = (float)(p - i0);
            const int i1 = (i0 + 1) % kBankLen; i0 %= kBankLen;
            return interp_ ? d[i0] + (d[i1] - d[i0]) * fr : d[i0];
        };
        o1 = rd(std::fmod(s1 + samplePos_, (double)kBankLen));      // Start 1 wraps to the file start
        const double p2 = s2 + samplePos_;
        o2 = (p2 < kBankLen - 1) ? rd(p2) : 0.f;                    // Start 2 past the end -> 0 V
    }

    // ---- state
    float param_[kNumParams];
    Bank rom_[3], vco_;
    std::unique_ptr<Bank[]> usr_;
    bool usrLoaded_[kNumUsr];
    float std_[kNumStd][kWaveLen]; uint8_t stdMin_[kNumStd];

    OnePole sCoarse_, sFine_, sX_, sY_, sZ_, sXA_, sYA_, sZA_, sFmA_, sLevel_, modSmooth_;
    Adsr env_, gateEnv_;
    Lfo lfo_[2]; float lfoV_[2] = {0, 0}; float envV_ = 0.f;
    Rng rng_;
    NoiseGen noise_[2];

    double ph1_ = 0, ph2_ = 0, modPh_ = 0, fmPh_ = 0, chordPh_[4] = {0, 0, 0, 0}, chordPh2_[4] = {0, 0, 0, 0};
    double cloudPh_[8]; float chaos_[8], chaosT_[8];
    Latch latch_[4], cloudLatch_[8];
    double samplePos_ = 0; bool samplePlaying_ = true;
    float fmHp_ = 0.f;
    bool syncHigh_ = false, syncPending_ = false;
    bool interp_ = true; int glitch_ = 0;

    uint8_t held_[16]; int heldCount_ = 0; int note_ = 60; bool legato_ = true;
    float velocity_ = 0.f, bend_ = 0.f, wheel_ = 0.f, aftertouch_ = 0.f;
};

// ---------------------------------------------------------------- 96 kHz -> host-rate resampler
// Windowed-sinc (Kaiser), 128 taps at 96 kHz. Removes everything above the host Nyquist the same
// way the module's DAC reconstruction filter removes everything above 48 kHz, so in-band aliasing
// generated by the 96 kHz table read-out is kept (that is part of the module's sound).
class Resampler96 {
public:
    static constexpr int kHalf = 64;
    static constexpr int kPhases = 512;

    void setup(double hostRate) {
        hostRate_ = hostRate;
        ratio_ = kEngineRate / hostRate;
        bypass_ = std::fabs(hostRate - kEngineRate) < 0.5;
        const double fc = 0.5 * std::fmin(hostRate, kEngineRate) * 0.91 / kEngineRate;   // cycles / engine sample
        const double beta = 9.0;
        auto bessel0 = [](double x) { double s = 1, t = 1; for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
        const double i0b = bessel0(beta);
        for (int i = 0; i <= kHalf * kPhases; ++i) {
            const double x = (double)i / kPhases;
            const double sinc = x == 0 ? 2 * fc : std::sin(2 * M_PI * fc * x) / (M_PI * x);
            const double r = x / kHalf;
            const double w = r >= 1.0 ? 0.0 : bessel0(beta * std::sqrt(1 - r * r)) / i0b;
            table_[i] = (float)(sinc * w);
        }
        table_[kHalf * kPhases + 1] = 0.f;
        reset();
    }
    void reset() {
        for (auto& c : buf_) for (auto& v : c) v = 0.f;
        engineCount_ = 0; outCount_ = 0;
    }
    bool bypass() const { return bypass_; }
    double ratio() const { return ratio_; }
    int latencyHostSamples() const { return bypass_ ? 0 : (int)std::lround(kHalf / ratio_); }

    // engine samples are pushed as needed: returns the engine index needed for the next output
    uint64_t neededEngineIndex() const { return (uint64_t)std::floor(outCount_ * ratio_) + kHalf; }
    uint64_t engineCount() const { return engineCount_; }
    uint64_t outCount() const { return outCount_; }
    void push(float a, float b) {
        buf_[0][engineCount_ & kMask] = a; buf_[1][engineCount_ & kMask] = b; ++engineCount_;
    }
    void pull(float& a, float& b) {
        const double c = outCount_ * ratio_;
        const int64_t ci = (int64_t)std::floor(c);
        const double frac = c - ci;
        float sa = 0.f, sb = 0.f;
        for (int k = -kHalf + 1; k <= kHalf; ++k) {
            const int64_t idx = ci + k;
            if (idx < 0) continue;
            const double dx = std::fabs((double)k - frac) * kPhases;
            const int i = (int)dx; const float f = (float)(dx - i);
            if (i >= kHalf * kPhases) continue;
            const float h = table_[i] + (table_[i + 1] - table_[i]) * f;
            sa += h * buf_[0][idx & kMask]; sb += h * buf_[1][idx & kMask];
        }
        a = sa; b = sb; ++outCount_;
    }
private:
    static constexpr int kSize = 1024, kMask = kSize - 1;
    float buf_[2][kSize];
    float table_[kHalf * kPhases + 2];
    double hostRate_ = 48000, ratio_ = 2.0; bool bypass_ = false;
    uint64_t engineCount_ = 0, outCount_ = 0;
};

} // namespace e352
