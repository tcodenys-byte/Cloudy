// Offline renderer: renders the engine at a host rate through the resampler, for testing.
// usage: render out.wav mode [param=value ...]   (param names = symbols from Params.hpp)
#include "../src/Engine.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
using namespace e352;
int main(int argc, char** argv) {
    if (argc < 3) { std::printf("usage: render out.wav mode [sym=val ...] [secs=2] [sr=48000] [note=48] [sweep=x|y|z]\n"); return 1; }
    static Engine eng; static Resampler96 rs;
    double secs = 2.0, sr = 48000; int note = 48; std::string sweep;
    eng.setParam(pMode, (float)std::atoi(argv[2]));
    eng.setParam(pVcaMode, 0);
    for (int i = 3; i < argc; ++i) {
        std::string a = argv[i]; auto eq = a.find('='); if (eq == std::string::npos) continue;
        std::string k = a.substr(0, eq); double v = std::atof(a.c_str() + eq + 1);
        if (k == "secs") secs = v; else if (k == "sr") sr = v; else if (k == "note") note = (int)v; else if (k == "sweep") sweep = a.substr(eq + 1);
        else for (uint32_t p = 0; p < kNumParams; ++p) if (k == kParams[p].symbol) eng.setParam(p, (float)v);
    }
    rs.setup(sr);
    eng.noteOn(note, 100);
    const size_t N = (size_t)(secs * sr);
    std::vector<int16_t> pcm(N * 2);
    for (size_t n = 0; n < N; ++n) {
        if (!sweep.empty()) {
            float t = (float)n / N;
            uint32_t p = sweep == "x" ? pX : sweep == "y" ? pY : pZ;
            eng.setParam(p, t);
        }
        float a, b;
        if (rs.bypass()) { eng.process(0, 0, a, b); }
        else { while (rs.engineCount() <= rs.neededEngineIndex()) { float e1, e2; eng.process(0, 0, e1, e2); rs.push(e1, e2); } rs.pull(a, b); }
        pcm[2*n] = (int16_t)std::lround(clampf(a, -1, 1) * 32767); pcm[2*n+1] = (int16_t)std::lround(clampf(b, -1, 1) * 32767);
    }
    FILE* f = std::fopen(argv[1], "wb");
    uint32_t dataLen = (uint32_t)(N * 4), riff = 36 + dataLen, sr32 = (uint32_t)sr, br = sr32 * 4, fmtLen = 16;
    uint16_t fmt = 1, ch = 2, ba = 4, bits = 16;
    std::fwrite("RIFF",1,4,f); std::fwrite(&riff,4,1,f); std::fwrite("WAVEfmt ",1,8,f); std::fwrite(&fmtLen,4,1,f);
    std::fwrite(&fmt,2,1,f); std::fwrite(&ch,2,1,f); std::fwrite(&sr32,4,1,f); std::fwrite(&br,4,1,f); std::fwrite(&ba,2,1,f); std::fwrite(&bits,2,1,f);
    std::fwrite("data",1,4,f); std::fwrite(&dataLen,4,1,f); std::fwrite(pcm.data(), 2, pcm.size(), f); std::fclose(f);
    return 0;
}
