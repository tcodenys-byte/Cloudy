// E352 Cloud Terrarium emulation - parameter table shared by DSP and UI
#pragma once
#include <cstdint>

namespace e352 {

enum ParamId : uint32_t {
    // panel
    pCoarse, pFine, pX, pY, pZ, pXAtt, pYAtt, pZAtt, pFmAtt, pLevel,
    // "jacks" (what is patched into the CV inputs)
    pXSrc, pYSrc, pZSrc, pFmSrc, pFmRatio, pSyncSrc,
    // settings menu
    pMode, pBank, pWave1, pWave2, pWaveNum, pRange, pPhsInterp, pGlitch,
    pCloudVoices, pDetuneType, pLoop, pFmType, pFmHpf,
    // frequency page
    pQuantize, pQuantOffset, pFmQuantize,
    // plugin extras (MIDI / VCA / internal LFOs)
    pKeyTrack, pBendRange, pVcaMode, pAttack, pDecay, pSustain, pRelease,
    pLfo1Rate, pLfo1Shape, pLfo2Rate, pLfo2Shape, pOutMode,
    // added in 1.1 (appended so saved projects keep their parameter indices)
    pOctShift, pChordYMode,
    kNumParams
};

enum Mode { mMorph, mMorphPhs, mMorphWfld, mMorphChord, mMorphBlend, mCloud, mMorphCloud, mFM2op, mNoise, mDetune, mSampler, kNumModes };

enum PType { tFloat, tChoice, tBool, tLog };

struct ParamSpec {
    const char* name;
    const char* symbol;
    float min, max, def;
    PType type;
    const char* unit;
    const char* const* choices;   // for tChoice
};

static const char* const kModeNames[] = { "Morph", "Morph+Phs", "Morph+WFld", "Morph+Chord", "Morph+Blend",
                                          "Cloud", "Morph Cloud", "2op FM", "Noise", "Detune", "Sample Player" };
static const char* const kBankNames[] = { "ROM A", "ROM B", "ROM C", "VCO",
    "USR A","USR B","USR C","USR D","USR E","USR F","USR G","USR H","USR I","USR J","USR K","USR L","USR M",
    "USR N","USR O","USR P","USR Q","USR R","USR S","USR T","USR U","USR V","USR W","USR X","USR Y","USR Z" };
static const char* const kWaveNames[] = { "Morph", "Sine", "Triangle", "Saw", "Ramp", "Square", "Pulse 25%", "Pulse 10%" };
static const char* const kRangeNames[] = { "High", "Mid", "Low" };
static const char* const kGlitchNames[] = { "Off", "1", "2", "3" };
static const char* const kCloudNames[] = { "2", "4", "8" };
static const char* const kDetuneNames[] = { "Smooth Wide", "Smooth Narrow", "4th-5th-Oct", "12 Tone", "Harmonics", "Unison+Phase" };
static const char* const kFmTypeNames[] = { "Expo", "TZFM Low", "TZFM Mid", "TZFM High" };
static const char* const kCvSrcNames[] = { "Unpatched", "Mod Wheel", "Velocity", "Aftertouch", "Envelope", "LFO 1", "LFO 2" };
static const char* const kFmSrcNames[] = { "Unpatched", "Sidechain L", "Internal Sine" };
static const char* const kFmRatioNames[] = { "1/4", "1/2", "1", "3/2", "2", "3", "4", "5", "7", "8" };
static const float kFmRatios[] = { 0.25f, 0.5f, 1.f, 1.5f, 2.f, 3.f, 4.f, 5.f, 7.f, 8.f };
static const char* const kSyncSrcNames[] = { "Unpatched", "Sidechain R", "MIDI Note On", "Sidechain+Note" };
static const char* const kVcaNames[] = { "Drone (no VCA)", "Gate", "Envelope" };
static const char* const kLfoShapeNames[] = { "Sine", "Triangle", "Saw", "Square", "S&H" };
static const char* const kOutModeNames[] = { "OUT1 L / OUT2 R", "Mono OUT1", "Mono OUT2", "Mono Mix" };
static const char* const kChordYNames[] = { "Z1", "Spread", "Chord 2", "GridXY" };
static const char* const kOffOn[] = { "Off", "On" };

static const ParamSpec kParams[kNumParams] = {
    { "Coarse",        "coarse",   -48.f, 48.f,  0.f,   tFloat,  "st", nullptr },
    { "Fine",          "fine",      -6.f,  6.f,  0.f,   tFloat,  "st", nullptr },
    { "PARM X",        "x",          0.f,  1.f,  0.f,   tFloat,  "",   nullptr },
    { "PARM Y",        "y",          0.f,  1.f,  0.f,   tFloat,  "",   nullptr },
    { "PARM Z",        "z",          0.f,  1.f,  0.f,   tFloat,  "",   nullptr },
    { "X CV Atten",    "xatt",       0.f,  1.f,  1.f,   tFloat,  "",   nullptr },
    { "Y CV Atten",    "yatt",       0.f,  1.f,  1.f,   tFloat,  "",   nullptr },
    { "Z CV Atten",    "zatt",       0.f,  1.f,  1.f,   tFloat,  "",   nullptr },
    { "FM Atten",      "fmatt",      0.f,  1.f,  0.5f,  tFloat,  "",   nullptr },
    { "Level",         "level",      0.f,  1.f,  0.5f,  tFloat,  "",   nullptr },

    { "X CV In",       "xsrc",       0.f,  6.f,  0.f,   tChoice, "", kCvSrcNames },
    { "Y CV In",       "ysrc",       0.f,  6.f,  0.f,   tChoice, "", kCvSrcNames },
    { "Z CV In",       "zsrc",       0.f,  6.f,  0.f,   tChoice, "", kCvSrcNames },
    { "FM In",         "fmsrc",      0.f,  2.f,  0.f,   tChoice, "", kFmSrcNames },
    { "Int FM Ratio",  "fmratio",    0.f,  9.f,  2.f,   tChoice, "", kFmRatioNames },
    { "SYNC In",       "syncsrc",    0.f,  3.f,  0.f,   tChoice, "", kSyncSrcNames },

    { "VCO Mode",      "mode",       0.f, 10.f,  0.f,   tChoice, "", kModeNames },
    { "Bank",          "bank",       0.f, 29.f,  0.f,   tChoice, "", kBankNames },
    { "Wave 1",        "wave1",      0.f,  7.f,  0.f,   tChoice, "", kWaveNames },
    { "Wave 2",        "wave2",      0.f,  7.f,  0.f,   tChoice, "", kWaveNames },
    { "Wv #",          "wavenum",    0.f, 63.f,  0.f,   tFloat,  "",   nullptr },
    { "Freq Range",    "range",      0.f,  2.f,  0.f,   tChoice, "", kRangeNames },
    { "Phs Interp",    "phsinterp",  0.f,  1.f,  1.f,   tChoice, "", kOffOn },
    { "Glitch",        "glitch",     0.f,  3.f,  0.f,   tChoice, "", kGlitchNames },
    { "Cloud VCOs",    "cloudn",     0.f,  2.f,  2.f,   tChoice, "", kCloudNames },
    { "Detune Type",   "detune",     0.f,  5.f,  0.f,   tChoice, "", kDetuneNames },
    { "Loop",          "loop",       0.f,  1.f,  1.f,   tChoice, "", kOffOn },
    { "FM Type",       "fmtype",     0.f,  3.f,  0.f,   tChoice, "", kFmTypeNames },
    { "FM In HPF",     "fmhpf",      0.f,  1.f,  0.f,   tChoice, "", kOffOn },

    { "Quantize",      "quant",      0.f,  1.f,  0.f,   tChoice, "", kOffOn },
    { "Quant Offset",  "qoffset", -103.f, 102.f, 0.f,   tFloat,  "ct", nullptr },
    { "FM Quantize",   "fmquant",    0.f,  1.f,  0.f,   tChoice, "", kOffOn },

    { "MIDI 1V/Oct",   "keytrack",   0.f,  1.f,  1.f,   tChoice, "", kOffOn },
    { "Bend Range",    "bend",       0.f, 24.f,  2.f,   tFloat,  "st", nullptr },
    { "VCA",           "vca",        0.f,  2.f,  2.f,   tChoice, "", kVcaNames },
    { "Attack",        "attack",   0.001f, 10.f, 0.005f, tLog,   "s",  nullptr },
    { "Decay",         "decay",    0.005f, 10.f, 0.4f,  tLog,    "s",  nullptr },
    { "Sustain",       "sustain",    0.f,  1.f,  0.8f,  tFloat,  "",   nullptr },
    { "Release",       "release",  0.005f, 10.f, 0.3f,  tLog,    "s",  nullptr },
    { "LFO 1 Rate",    "lfo1rate",  0.01f, 40.f, 0.25f, tLog,    "Hz", nullptr },
    { "LFO 1 Shape",   "lfo1shape",  0.f,  4.f,  1.f,   tChoice, "", kLfoShapeNames },
    { "LFO 2 Rate",    "lfo2rate",  0.01f, 40.f, 0.07f, tLog,    "Hz", nullptr },
    { "LFO 2 Shape",   "lfo2shape",  0.f,  4.f,  0.f,   tChoice, "", kLfoShapeNames },
    { "Output",        "outmode",    0.f,  3.f,  0.f,   tChoice, "", kOutModeNames },
    { "Octave Shift",  "octshift",  -3.f,  3.f,  0.f,   tFloat,  "oct", nullptr },
    { "Chord Y Mode",  "chordy",     0.f,  3.f,  0.f,   tChoice, "", kChordYNames },
};

inline int choiceCount(uint32_t p) { return (int)(kParams[p].max - kParams[p].min) + 1; }

} // namespace e352
