// Shared between plugin and UI: state keys and USR bank encoding (base64 of 16384 int16 LE samples)
#pragma once
#include "Params.hpp"
#include "Wavetables.hpp"
#include "extra/Base64.hpp"
#include "extra/String.hpp"
#include <cstring>
#include <string>
#include <vector>

namespace e352 {
static constexpr uint32_t kParamFreqOut = kNumParams;      // output-only parameter
static constexpr uint32_t kNumParamsTotal = kNumParams + 1;
static constexpr uint32_t kNumStates = kNumUsr + 1;        // usrA..usrZ + usrnames

inline const char* stateKey(uint32_t i) {
    static const char* const keys[] = { "usrA","usrB","usrC","usrD","usrE","usrF","usrG","usrH","usrI","usrJ","usrK","usrL","usrM",
        "usrN","usrO","usrP","usrQ","usrR","usrS","usrT","usrU","usrV","usrW","usrX","usrY","usrZ","usrnames" };
    return i < kNumStates ? keys[i] : "";
}
inline int slotFromKey(const char* key) {
    if (std::strlen(key) == 4 && !std::strncmp(key, "usr", 3) && key[3] >= 'A' && key[3] <= 'Z') return key[3] - 'A';
    return -1;
}
inline bool decodeBank(const char* b64, std::vector<float>& out) {
    if (!b64 || !*b64) return false;
    std::vector<uint8_t> raw = d_getChunkFromBase64String(b64);
    if (raw.size() != (size_t)kBankLen * 2) return false;
    out.resize(kBankLen);
    for (int i = 0; i < kBankLen; ++i) out[i] = (int16_t)(raw[2 * i] | (raw[2 * i + 1] << 8)) / 32768.f;
    return true;
}
inline std::string encodeBank(const std::vector<float>& in) {
    std::vector<uint8_t> raw((size_t)kBankLen * 2);
    for (int i = 0; i < kBankLen; ++i) {
        float v = in[i]; v = v > 1.f ? 1.f : (v < -1.f ? -1.f : v);
        const int16_t s = (int16_t)std::lround(v * 32767.f);
        raw[2 * i] = (uint8_t)(s & 0xFF); raw[2 * i + 1] = (uint8_t)((s >> 8) & 0xFF);
    }
    DISTRHO_NAMESPACE::String s = DISTRHO_NAMESPACE::String::asBase64(raw.data(), raw.size());
    return std::string(s.buffer());
}
} // namespace e352
