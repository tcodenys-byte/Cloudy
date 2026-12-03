// Cloudy (byte) - panel UI. A 26HP-style panel: colour "TFT" display with the shallow menu,
// COARSE / FINE / FM / LEVEL knobs, PARM X/Y/Z knobs with CV attenuators.
#include "DistrhoUI.hpp"
#include "Shared.hpp"
#include "RomBanks.h"
#include "ChordTable.hpp"
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

START_NAMESPACE_DISTRHO
using namespace e352;

namespace {

struct Col { float r, g, b; };
static const Col kPanelTop  { 0.13f, 0.135f, 0.145f };
static const Col kPanelBot  { 0.07f, 0.072f, 0.08f };
static const Col kInk       { 0.90f, 0.90f, 0.88f };
static const Col kInkDim    { 0.55f, 0.56f, 0.58f };
static const Col kLcdBg     { 0.035f, 0.07f, 0.16f };
static const Col kLcdText   { 0.98f, 0.84f, 0.36f };
static const Col kLcdHi     { 0.35f, 0.92f, 0.98f };
static const Col kLcdDim    { 0.45f, 0.55f, 0.72f };
static const Col kOut1      { 0.40f, 0.98f, 0.55f };
static const Col kOut2      { 1.00f, 0.55f, 0.25f };

enum Page { pgSettings, pgFreq, pgCv, pgFile, kNumPages };
static const char* const kPageNames[kNumPages] = { "SETTINGS", "FREQ", "CV / MIDI", "FILE" };

struct ModeHelp { const char *x, *y, *z, *o1, *o2; };
static const ModeHelp kHelp[kNumModes] = {
    { "X morph (row)", "Y morph (column)", "Z morph (whole bank)", "XY wave", "Z wave" },
    { "X morph (row)", "Y morph (column)", "Z phase 0-360 deg", "XY wave", "XY wave, phase shifted" },
    { "X morph (row)", "Y morph (column)", "Z fold amount", "XY wave, folded", "XY wave, dry" },
    { "X chord", "Y (Chord Y Mode)", "Z morph OUT1 (whole bank)", "Chord cloud", "Chord cloud" },
    { "X mix wave 1 <-> wave 2", "Y Z-morph of wave 1", "Z Z-morph of wave 2", "Wave 1", "Mix of wave 1 + wave 2" },
    { "X spread", "Y chaos amount", "Z chaos bandwidth", "Cloud of Wave 1", "Cloud of Wave 2" },
    { "X spread", "Y chaos (amt + BW)", "Z morph (whole bank)", "Cloud of Wave 1", "Cloud of Wave 2" },
    { "X FM index 0-314%", "Y ratio 1/8 - 8", "Z morph (Morph waves)", "FM output", "Carrier wave" },
    { "X noise type OUT1", "Y noise type OUT2", "Z resonance", "Noise 1 (pitch = cutoff)", "Noise 2 (pitch = cutoff)" },
    { "X detune / interval", "Y -", "Z morph (Morph waves)", "Wave 1", "Wave 2, detuned" },
    { "X start 1", "Y start 2", "Z length 0-100%", "Sample from start 1", "Sample from start 2" },
};
static const char* const kNoiseNames[8] = { "White", "Pink", "Clocked", "Crackle", "Filt White", "Filt Pink", "Filt Clocked", "Filt Crackle" };
static const char* const kFmRatioY[15] = { "1/8","1/7","1/6","1/5","1/4","1/3","1/2","1","2","3","4","5","6","7","8" };

struct Knob { uint32_t param; float cx, cy, r; const char* label; };

struct Row { int param; float x, y, w, h; const char* labelOverride; };

} // namespace

class CloudyUI : public UI {
public:
    CloudyUI() : UI(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT) {
        loadSharedResources();
        for (uint32_t p = 0; p < kNumParams; ++p) values_[p] = kParams[p].def;
        banks_.reset(new Bank[kNumBanks]);
        for (int b = 0; b < 3; ++b) banks_[b].fromInt16(kRomBanks[b]);
        makeVcoBank(banks_[3]);
        for (int u = 0; u < kNumUsr; ++u) { banks_[4 + u].clear(); usrFlat_[u].assign(kBankLen, 0.f); }
        for (int s = 0; s < kNumStd; ++s) makeStdWave(s, std_[s]);

        knobs_ = {
            { pCoarse, 120, 500, 38, "COARSE" }, { pFine, 262, 500, 28, "FINE" },
            { pFmAtt, 400, 500, 22, "FM" },      { pLevel, 530, 500, 22, "LEVEL" },
            { pX, 135, 625, 32, "PARM X" },      { pY, 320, 625, 32, "PARM Y" }, { pZ, 505, 625, 32, "PARM Z" },
            { pXAtt, 135, 728, 18, "X CV" },     { pYAtt, 320, 728, 18, "Y CV" }, { pZAtt, 505, 728, 18, "Z CV" },
        };
        layoutRows();
    }

protected:
    // ------------------------------------------------------------------ host -> UI
    void parameterChanged(uint32_t index, float value) override {
        if (index == kParamFreqOut) { freqHz_ = value; if (page_ == pgFreq) repaint(); return; }
        if (index >= kNumParams) return;
        values_[index] = value;
        if (index == pMode) layoutRows();
        repaint();
    }

    void stateChanged(const char* key, const char* value) override {
        const int slot = slotFromKey(key);
        if (slot >= 0) {
            std::vector<float> f;
            if (decodeBank(value, f)) { usrFlat_[slot] = f; banks_[4 + slot].fromFloat(f.data()); usrLoaded_[slot] = true; }
            else { usrFlat_[slot].assign(kBankLen, 0.f); banks_[4 + slot].clear(); usrLoaded_[slot] = false; }
        } else if (!std::strcmp(key, "usrnames")) {
            std::string s = value ? value : ""; size_t start = 0;
            for (int i = 0; i < kNumUsr; ++i) {
                size_t e = s.find('|', start);
                usrNames_[i] = s.substr(start, e == std::string::npos ? std::string::npos : e - start);
                if (e == std::string::npos) { for (int j = i + 1; j < kNumUsr; ++j) usrNames_[j].clear(); break; }
                start = e + 1;
            }
        }
        repaint();
    }

    void uiFileBrowserSelected(const char* filename) override {
        if (!filename) return;
        WavData w = readWavFile(filename);
        if (!w.ok) { status_ = std::string("Load failed: ") + w.error; repaint(); return; }
        const int slot = fileSlot_;
        std::vector<float>& dst = usrFlat_[slot];
        std::string base = filename;
        size_t sl = base.find_last_of("/\\"); if (sl != std::string::npos) base = base.substr(sl + 1);
        for (auto& ch : base) if (ch == '|') ch = '_';
        if (w.samples.size() <= 1024) {   // a single wavetable -> one position in the USR bank
            std::vector<float> one = (w.samples.size() == (size_t)kWaveLen) ? w.samples : resampleLinear(w.samples, kWaveLen);
            for (int i = 0; i < kWaveLen; ++i) dst[filePos_ * kWaveLen + i] = one[i];
            if (usrNames_[slot].empty()) usrNames_[slot] = "(waves)";
            status_ = "Loaded wave " + base + " -> " + kBankNames[4 + slot] + " #" + std::to_string(filePos_ + 1);
        } else {                          // a bank (16384 samples; others are resampled to fit)
            dst = (w.samples.size() == (size_t)kBankLen) ? w.samples : resampleLinear(w.samples, kBankLen);
            usrNames_[slot] = base;
            status_ = "Loaded bank " + base + " -> " + kBankNames[4 + slot];
        }
        banks_[4 + slot].fromFloat(dst.data()); usrLoaded_[slot] = true;
        setState(stateKey(slot), encodeBank(dst).c_str());
        sendNames();
        setParam(pBank, (float)(4 + slot));
        repaint();
    }

    // ------------------------------------------------------------------ drawing
    void onNanoDisplay() override {
        const float W = getWidth(), H = getHeight();
        beginPath(); rect(0, 0, W, H);
        fillPaint(linearGradient(0, 0, 0, H, rgb(kPanelTop), rgb(kPanelBot))); fill();
        // rack rails / screws
        for (float sx : { 14.f, W - 14.f }) for (float sy : { 14.f, H - 14.f }) {
            beginPath(); circle(sx, sy, 5); fillColor(Color(70, 72, 76)); fill();
            beginPath(); moveTo(sx - 3, sy); lineTo(sx + 3, sy); strokeColor(Color(30, 30, 32)); strokeWidth(1.5f); stroke();
        }
        fontFace(NANOVG_DEJAVU_SANS_TTF);
        // header
        fontSize(30); fillColor(rgb(kInk)); textAlign(ALIGN_LEFT | ALIGN_BASELINE); text(32, 46, "Cloudy", nullptr);
        fontSize(11); fillColor(rgb(kInkDim)); text(150, 44, "CLOUD TERRARIUM VCO", nullptr);
        textAlign(ALIGN_RIGHT | ALIGN_BASELINE); fontSize(18); fillColor(rgb(kInk)); text(W - 32, 44, "byte", nullptr);

        drawDisplay();

        // section labels
        fontSize(10); fillColor(rgb(kInkDim)); textAlign(ALIGN_CENTER | ALIGN_BASELINE);
        beginPath(); moveTo(40, 572); lineTo(W - 40, 572); strokeColor(Color(255, 255, 255, 0.10f)); strokeWidth(1); stroke();
        for (const Knob& k : knobs_) drawKnob(k);

        // CV "jack" source selectors under the attenuators
        for (int i = 0; i < 3; ++i) {
            const Knob& k = knobs_[7 + i];
            const uint32_t sp = pXSrc + i;
            const bool patched = values_[sp] > 0.5f;
            const float x = k.cx - 58, y = 770, w = 116, h = 20;
            beginPath(); roundedRect(x, y, w, h, 4);
            fillColor(patched ? Color(40, 70, 90) : Color(30, 31, 34)); fill();
            strokeColor(patched ? rgb(kLcdHi) : Color(80, 80, 85)); strokeWidth(1); stroke();
            fontSize(11); fillColor(patched ? rgb(kLcdHi) : rgb(kInkDim)); textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
            text(k.cx, y + h / 2, kCvSrcNames[(int)values_[sp]], nullptr);
        }
        fontSize(9.5f); fillColor(rgb(kInkDim)); textAlign(ALIGN_CENTER | ALIGN_BASELINE);
        text(W / 2, H - 14, "MIDI -> 1V/OCT    sidechain L -> FM IN    sidechain R -> SYNC    OUT1 = L   OUT2 = R", nullptr);
    }

    void drawDisplay() {
        const float x = dX_, y = dY_, w = dW_, h = dH_;
        // bezel
        beginPath(); roundedRect(x - 8, y - 8, w + 16, h + 16, 8); fillColor(Color(8, 8, 10)); fill();
        beginPath(); rect(x, y, w, h); fillColor(rgb(kLcdBg)); fill();
        // tabs
        const float tw = w / kNumPages;
        for (int i = 0; i < kNumPages; ++i) {
            beginPath(); rect(x + i * tw + 1, y + 1, tw - 2, 24);
            fillColor(i == page_ ? Color(30, 70, 140) : Color(14, 28, 60)); fill();
            fontSize(12); fillColor(i == page_ ? rgb(kLcdHi) : rgb(kLcdDim));
            textAlign(ALIGN_CENTER | ALIGN_MIDDLE); text(x + i * tw + tw / 2, y + 13, kPageNames[i], nullptr);
        }
        for (const Row& r : rows_) drawRow(r);

        if (page_ == pgSettings) drawWavePane();
        else if (page_ == pgFreq) {
            char buf[64];
            const float f = freqHz_;
            if (f >= 1000.f) std::snprintf(buf, sizeof buf, "%.3f kHz", f / 1000.f);
            else if (f >= 1.f) std::snprintf(buf, sizeof buf, "%.2f Hz", f);
            else if (f > 0.f) std::snprintf(buf, sizeof buf, "%.1f s period", 1.f / f);
            else std::snprintf(buf, sizeof buf, "-- Hz");
            fontSize(34); fillColor(rgb(kLcdHi)); textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
            text(x + w * 0.73f, y + 110, buf, nullptr);
            fontSize(12); fillColor(rgb(kLcdDim));
            text(x + w * 0.73f, y + 145, "OUT1 frequency (single-cycle)", nullptr);
            static const char* const rng[3] = { "High: 10 Hz - 10 kHz", "Mid: 0.1 Hz - 165 Hz", "Low: 13 min - 0.1 Hz" };
            text(x + w * 0.73f, y + 170, rng[(int)values_[pRange]], nullptr);
        } else if (page_ == pgFile) drawFilePane();

        // footer: mode + range letter, like the module
        fontSize(11); fillColor(rgb(kLcdDim)); textAlign(ALIGN_LEFT | ALIGN_BASELINE);
        static const char hml[3] = { 'H', 'M', 'L' };
        char foot[96];
        std::snprintf(foot, sizeof foot, "%c   %s   %s", hml[(int)values_[pRange]], kModeNames[(int)values_[pMode]], kBankNames[(int)values_[pBank]]);
        text(x + 8, y + h - 8, foot, nullptr);
        textAlign(ALIGN_RIGHT | ALIGN_BASELINE); text(x + w - 8, y + h - 8, "V1.6 model", nullptr);
    }

    void drawRow(const Row& r) {
        const bool hot = (r.param == hoverRow_);
        if (hot) { beginPath(); rect(r.x, r.y, r.w, r.h); fillColor(Color(255, 255, 255, 0.07f)); fill(); }
        fontSize(13); textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        fillColor(rgb(kLcdDim));
        const char* label = r.labelOverride ? r.labelOverride : (r.param >= 1000 ? "" : kParams[r.param].name);
        if (r.param >= 1000) label = r.param == 1000 ? "Target bank" : (r.param == 1001 ? "Wave position" : "");
        text(r.x + 6, r.y + r.h / 2, label, nullptr);
        fillColor(rgb(kLcdText)); textAlign(ALIGN_RIGHT | ALIGN_MIDDLE);
        text(r.x + r.w - 6, r.y + r.h / 2, valueText(r.param).c_str(), nullptr);
    }

    std::string valueText(int param) const {
        char buf[64];
        if (param == 1000) return kBankNames[4 + fileSlot_];
        if (param == 1001) { std::snprintf(buf, sizeof buf, "%d", filePos_ + 1); return buf; }
        if (param < 0 || param >= (int)kNumParams) return "";
        const ParamSpec& s = kParams[param];
        const float v = values_[param];
        if (s.type == tChoice) return s.choices[(int)std::lround(v)];
        if (param == pWaveNum) { const int t = (int)v; std::snprintf(buf, sizeof buf, "%d (r%d c%d)", t, t / 8, t % 8); return buf; }
        if (param == pQuantOffset) { std::snprintf(buf, sizeof buf, "%+d ct", (int)std::lround(v)); return buf; }
        if (param == pOctShift) { std::snprintf(buf, sizeof buf, "%+d oct", (int)std::lround(v)); return buf; }
        if (param == pBendRange) { std::snprintf(buf, sizeof buf, "%d st", (int)std::lround(v)); return buf; }
        if (param == pSustain) { std::snprintf(buf, sizeof buf, "%d %%", (int)std::lround(v * 100)); return buf; }
        if (s.type == tLog && !std::strcmp(s.unit, "s")) { if (v < 1.f) std::snprintf(buf, sizeof buf, "%d ms", (int)std::lround(v * 1000)); else std::snprintf(buf, sizeof buf, "%.2f s", v); return buf; }
        if (!std::strcmp(s.unit, "Hz")) { std::snprintf(buf, sizeof buf, v < 1.f ? "%.3f Hz" : "%.2f Hz", v); return buf; }
        std::snprintf(buf, sizeof buf, "%.2f", v); return buf;
    }

    // live "Waves" view: the wavetable data each output is reading (knob positions, no CV), like the module's display
    void drawWavePane() {
        const float px = dX_ + dW_ * 0.53f, py = dY_ + 36, pw = dW_ * 0.45f, ph = 150;
        beginPath(); rect(px, py, pw, ph); fillColor(Color(0, 0, 0, 0.35f)); fill();
        beginPath(); moveTo(px, py + ph / 2); lineTo(px + pw, py + ph / 2); strokeColor(Color(255, 255, 255, 0.12f)); strokeWidth(1); stroke();
        float w1[kWaveLen], w2[kWaveLen];
        computePreview(w1, w2);
        const int mode = (int)values_[pMode];
        auto plot = [&](const float* w, Col c) {
            beginPath();
            for (int i = 0; i < kWaveLen; ++i) {
                const float xx = px + pw * i / (kWaveLen - 1), yy = py + ph / 2 - w[i] * (ph * 0.46f);
                if (i == 0) moveTo(xx, yy); else lineTo(xx, yy);
            }
            strokeColor(rgba(c, 0.95f)); strokeWidth(1.6f); stroke();
        };
        plot(w2, kOut2); plot(w1, kOut1);
        if (mode == mSampler) {   // start / length markers
            const float s1 = values_[pX], s2 = values_[pY], len = values_[pZ];
            auto mark = [&](float s, Col c) {
                beginPath(); rect(px + pw * s, py, std::max(1.f, pw * std::min(len, 1.f - s)), 4); fillColor(rgba(c, 0.8f)); fill();
            };
            mark(s1, kOut1); mark(s2, kOut2);
        }
        fontSize(11); textAlign(ALIGN_LEFT | ALIGN_TOP);
        fillColor(rgb(kOut1)); text(px + 4, py + 3, "OUT1", nullptr);
        fillColor(rgb(kOut2)); text(px + 40, py + 3, "OUT2", nullptr);

        // mode help
        const ModeHelp& hp = kHelp[mode];
        float ty = py + ph + 14;
        fontSize(12); textAlign(ALIGN_LEFT | ALIGN_TOP);
        std::string extra;
        if (mode == mFM2op) extra = std::string("  [") + kFmRatioY[std::min(14, (int)(values_[pY] * 15))] + "]";
        std::string lines[5] = { hp.x, hp.y, hp.z, std::string("OUT1: ") + hp.o1, std::string("OUT2: ") + hp.o2 };
        if (mode == mMorphChord) {
            const ChordTable& T = ChordTable::get();
            const int ym = (int)values_[pChordYMode];
            const float X = values_[pX], Y = values_[pY];
            int c1 = std::min(T.count - 1, (int)(X * T.count)), c2 = c1;
            if (ym == 2) c2 = std::min(T.count - 1, (int)(Y * T.count));
            if (ym == 3) c1 = c2 = std::min(T.count - 1, std::min(7, (int)(Y * 8)) * 8 + std::min(7, (int)(X * 8)));
            static const char* const yh[4] = { "Y Z-morph of OUT2", "Y chord spread", "Y chord 2 (OUT2)", "Y chord grid row" };
            lines[0] = std::string(ym == 3 ? "X chord grid column" : "X chord") + "  [" + T.c[c1].name + "]";
            lines[1] = std::string(yh[ym]) + (ym == 2 ? std::string("  [") + T.c[c2].name + "]" : "");
            if (ym == 1) { char b[32]; std::snprintf(b, sizeof b, "  [x%.2f]", 1.f + 2.f * Y); lines[1] += b; }
        }
        for (int i = 0; i < 5; ++i) {
            std::string s = lines[i];
            if (i == 1 && mode == mFM2op) s += extra;
            if (mode == mNoise && i < 2) s += std::string("  [") + kNoiseNames[std::min(7, (int)(values_[i == 0 ? pX : pY] * 8))] + "]";
            fillColor(i < 3 ? rgb(kLcdHi) : (i == 3 ? rgb(kOut1) : rgb(kOut2)));
            text(px, ty, s.c_str(), nullptr); ty += 17;
        }
    }

    void drawFilePane() {
        const float x = dX_ + 12, y0 = dY_ + 150;
        // buttons
        drawButton(btnLoad_, "Load WAV...");
        drawButton(btnClear_, "Clear slot");
        fontSize(11); fillColor(rgb(kLcdDim)); textAlign(ALIGN_LEFT | ALIGN_TOP);
        text(x + 270, dY_ + 36, "WaveEdit banks (64 x 256) load a whole slot;", nullptr);
        text(x + 270, dY_ + 50, "single 256-sample waves go to the position.", nullptr);
        text(x + 270, dY_ + 64, "Other lengths are resampled to fit.", nullptr);
        fillColor(rgb(kLcdText)); text(x, dY_ + 128, status_.c_str(), nullptr);
        // slot list
        fontSize(11);
        for (int i = 0; i < kNumUsr; ++i) {
            const float cx = x + (i / 9) * 190, cy = y0 + (i % 9) * 17;
            fillColor(i == fileSlot_ ? rgb(kLcdHi) : rgb(kLcdDim));
            std::string s = std::string(kBankNames[4 + i]) + "  " + (usrLoaded_[i] ? (usrNames_[i].empty() ? "(loaded)" : usrNames_[i]) : "-");
            if (s.size() > 28) s = s.substr(0, 27) + "~";
            text(cx, cy, s.c_str(), nullptr);
        }
    }

    struct Btn { float x, y, w, h; };
    void drawButton(const Btn& b, const char* label) {
        beginPath(); roundedRect(b.x, b.y, b.w, b.h, 4); fillColor(Color(30, 70, 140)); fill();
        strokeColor(rgb(kLcdHi)); strokeWidth(1); stroke();
        fontSize(13); fillColor(rgb(kLcdHi)); textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        text(b.x + b.w / 2, b.y + b.h / 2, label, nullptr);
    }

    void drawKnob(const Knob& k) {
        const ParamSpec& s = kParams[k.param];
        const float norm = toNorm(k.param, values_[k.param]);
        const float a0 = (float)M_PI * 0.75f, a1 = (float)M_PI * 2.25f, a = a0 + (a1 - a0) * norm;
        // track
        beginPath(); arc(k.cx, k.cy, k.r + 6, a0, a1, CW); strokeColor(Color(255, 255, 255, 0.12f)); strokeWidth(3); stroke();
        const bool bipolar = (s.min < 0.f);
        const float as = bipolar ? (float)M_PI * 1.5f : a0;
        beginPath(); arc(k.cx, k.cy, k.r + 6, std::min(as, a), std::max(as, a), CW); strokeColor(rgb(kLcdHi)); strokeWidth(3); stroke();
        // body
        beginPath(); circle(k.cx, k.cy, k.r);
        fillPaint(radialGradient(k.cx - k.r * 0.3f, k.cy - k.r * 0.4f, k.r * 0.1f, k.r * 1.2f, Color(95, 97, 102), Color(25, 26, 29))); fill();
        strokeColor(Color(0, 0, 0, 0.8f)); strokeWidth(1.5f); stroke();
        // pointer
        beginPath(); moveTo(k.cx + std::cos(a) * k.r * 0.25f, k.cy + std::sin(a) * k.r * 0.25f);
        lineTo(k.cx + std::cos(a) * k.r * 0.9f, k.cy + std::sin(a) * k.r * 0.9f);
        strokeColor(Color(240, 240, 235)); strokeWidth(2.5f); stroke();
        // label / value
        fontSize(11); textAlign(ALIGN_CENTER | ALIGN_TOP);
        fillColor(rgb(kInk)); text(k.cx, k.cy + k.r + 10, k.label, nullptr);
        if (dragKnob_ == (int)k.param || hoverKnob_ == (int)k.param) {
            char buf[48];
            const float v = values_[k.param];
            if (k.param == pCoarse || k.param == pFine) std::snprintf(buf, sizeof buf, "%+.2f st", v);
            else std::snprintf(buf, sizeof buf, "%d %%", (int)std::lround(v * 100));
            fillColor(rgb(kLcdHi)); text(k.cx, k.cy + k.r + 24, buf, nullptr);
        }
    }

    // ------------------------------------------------------------------ interaction
    bool onMouse(const MouseEvent& ev) override {
        const float mx = ev.pos.getX(), my = ev.pos.getY();
        if (!ev.press) {
            if (dragKnob_ >= 0) { editParameter(dragKnob_, false); dragKnob_ = -1; repaint(); }
            if (dragRow_ >= 0) { editParameter(dragRow_, false); dragRow_ = -1; }
            return true;
        }
        // tabs
        if (my >= dY_ && my <= dY_ + 25 && mx >= dX_ && mx <= dX_ + dW_) {
            page_ = std::min(kNumPages - 1, (int)((mx - dX_) / (dW_ / kNumPages)));
            layoutRows(); repaint(); return true;
        }
        // knobs
        for (const Knob& k : knobs_) {
            const float dx = mx - k.cx, dy = my - k.cy;
            if (dx * dx + dy * dy <= (k.r + 6) * (k.r + 6)) {
                if (ev.time - lastClickTime_ < 350 && lastClickKnob_ == (int)k.param) {   // double-click = default
                    setParam(k.param, kParams[k.param].def); lastClickTime_ = 0; return true;
                }
                lastClickTime_ = ev.time; lastClickKnob_ = (int)k.param;
                dragKnob_ = (int)k.param; dragY_ = my; dragStart_ = toNorm(k.param, values_[k.param]);
                editParameter(k.param, true); repaint(); return true;
            }
        }
        // CV source "jacks"
        for (int i = 0; i < 3; ++i) {
            const Knob& k = knobs_[7 + i];
            if (mx >= k.cx - 58 && mx <= k.cx + 58 && my >= 770 && my <= 790) { stepParam(pXSrc + i, ev.button == 3 ? -1 : 1); return true; }
        }
        // menu rows
        for (const Row& r : rows_) {
            if (mx >= r.x && mx <= r.x + r.w && my >= r.y && my <= r.y + r.h) {
                if (r.param >= 1000) { stepUi(r.param, ev.button == 3 ? -1 : 1); return true; }
                if (kParams[r.param].type == tChoice) stepParam(r.param, ev.button == 3 ? -1 : 1);
                else { dragRow_ = r.param; dragY_ = my; dragStart_ = toNorm(r.param, values_[r.param]); editParameter(r.param, true); }
                return true;
            }
        }
        if (page_ == pgFile) {
            if (hit(btnLoad_, mx, my)) {
                FileBrowserOptions opts; opts.title = "Load WaveEdit bank or single wave (.wav)";
                openFileBrowser(opts); return true;
            }
            if (hit(btnClear_, mx, my)) {
                usrFlat_[fileSlot_].assign(kBankLen, 0.f); usrNames_[fileSlot_].clear(); usrLoaded_[fileSlot_] = false;
                banks_[4 + fileSlot_].clear();
                setState(stateKey(fileSlot_), ""); sendNames();
                status_ = std::string("Cleared ") + kBankNames[4 + fileSlot_]; repaint(); return true;
            }
            // click a slot in the list to target it
            const float x = dX_ + 12, y0 = dY_ + 150;
            for (int i = 0; i < kNumUsr; ++i) {
                const float cx = x + (i / 9) * 190, cy = y0 + (i % 9) * 17;
                if (mx >= cx && mx <= cx + 185 && my >= cy && my <= cy + 16) { fileSlot_ = i; repaint(); return true; }
            }
        }
        return false;
    }

    bool onMotion(const MotionEvent& ev) override {
        const float mx = ev.pos.getX(), my = ev.pos.getY();
        const bool fine = (ev.mod & kModifierShift) != 0;
        if (dragKnob_ >= 0) {
            float n = dragStart_ + (dragY_ - my) / (fine ? 1200.f : 220.f);
            if (fine) { dragStart_ = n; dragY_ = my; }
            setParamValueOnly(dragKnob_, fromNorm(dragKnob_, std::fmin(1.f, std::fmax(0.f, n))));
            return true;
        }
        if (dragRow_ >= 0) {
            float n = dragStart_ + (dragY_ - my) / (fine ? 1500.f : 300.f);
            setParamValueOnly(dragRow_, fromNorm(dragRow_, std::fmin(1.f, std::fmax(0.f, n))));
            return true;
        }
        int hk = -1, hr = -1;
        for (const Knob& k : knobs_) { const float dx = mx - k.cx, dy = my - k.cy; if (dx * dx + dy * dy <= (k.r + 6) * (k.r + 6)) hk = (int)k.param; }
        for (const Row& r : rows_) if (mx >= r.x && mx <= r.x + r.w && my >= r.y && my <= r.y + r.h) hr = r.param;
        if (hk != hoverKnob_ || hr != hoverRow_) { hoverKnob_ = hk; hoverRow_ = hr; repaint(); }
        return false;
    }

    bool onScroll(const ScrollEvent& ev) override {
        const float mx = ev.pos.getX(), my = ev.pos.getY();
        const int dir = ev.delta.getY() > 0 ? 1 : -1;
        for (const Knob& k : knobs_) {
            const float dx = mx - k.cx, dy = my - k.cy;
            if (dx * dx + dy * dy <= (k.r + 6) * (k.r + 6)) {
                setParam(k.param, fromNorm(k.param, std::fmin(1.f, std::fmax(0.f, toNorm(k.param, values_[k.param]) + dir * 0.01f)))); return true;
            }
        }
        for (const Row& r : rows_) {
            if (mx >= r.x && mx <= r.x + r.w && my >= r.y && my <= r.y + r.h) {
                if (r.param >= 1000) { stepUi(r.param, dir); return true; }
                if (kParams[r.param].type == tChoice || r.param == pWaveNum || r.param == pBendRange || r.param == pQuantOffset || r.param == pOctShift) stepParam(r.param, dir);
                else setParam(r.param, fromNorm(r.param, std::fmin(1.f, std::fmax(0.f, toNorm(r.param, values_[r.param]) + dir * 0.01f))));
                return true;
            }
        }
        return false;
    }

private:
    static Color rgb(Col c) { return Color(c.r, c.g, c.b); }
    static Color rgba(Col c, float a) { return Color(c.r, c.g, c.b, a); }
    static bool hit(const Btn& b, float x, float y) { return x >= b.x && x <= b.x + b.w && y >= b.y && y <= b.y + b.h; }

    float toNorm(uint32_t p, float v) const {
        const ParamSpec& s = kParams[p];
        if (s.type == tLog) return std::log(v / s.min) / std::log(s.max / s.min);
        return (v - s.min) / (s.max - s.min);
    }
    float fromNorm(uint32_t p, float n) const {
        const ParamSpec& s = kParams[p];
        float v = (s.type == tLog) ? s.min * std::pow(s.max / s.min, n) : s.min + n * (s.max - s.min);
        if (s.type == tChoice || p == pWaveNum || p == pBendRange || p == pQuantOffset || p == pOctShift) v = std::round(v);
        return v;
    }
    void setParamValueOnly(uint32_t p, float v) {
        if (values_[p] == v) return;
        values_[p] = v; setParameterValue(p, v);
        if (p == pMode) layoutRows();
        repaint();
    }
    void setParam(uint32_t p, float v) { editParameter(p, true); setParamValueOnly(p, v); editParameter(p, false); }
    void stepParam(uint32_t p, int dir) {
        const ParamSpec& s = kParams[p];
        float v = values_[p] + dir;
        if (s.type == tChoice) { const int n = choiceCount(p); v = (float)(((int)std::lround(v) % n + n) % n); }
        else v = std::fmin(s.max, std::fmax(s.min, v));
        setParam(p, v);
    }
    void stepUi(int id, int dir) {
        if (id == 1000) fileSlot_ = (fileSlot_ + dir + kNumUsr) % kNumUsr;
        else filePos_ = (filePos_ + dir + 64) % 64;
        repaint();
    }
    void sendNames() {
        std::string s;
        for (int i = 0; i < kNumUsr; ++i) { if (i) s += '|'; s += usrLoaded_[i] ? usrNames_[i] : ""; }
        setState("usrnames", s.c_str());
    }

    void layoutRows() {
        rows_.clear();
        std::vector<std::pair<int, const char*>> L;
        const int mode = (int)values_[pMode];
        auto add = [&](int p, const char* lbl = nullptr) { L.push_back({ p, lbl }); };
        float colW = dW_ * 0.5f - 16;
        int perCol = 13;
        if (page_ == pgSettings) {
            add(pMode); add(pBank);
            switch (mode) {
            case mCloud: add(pWave1); add(pWave2); add(pWaveNum); add(pCloudVoices); add(pPhsInterp); break;
            case mMorphCloud: add(pWave1); add(pWave2); add(pCloudVoices); add(pPhsInterp); add(pGlitch); break;
            case mFM2op: add(pWave1, "Car Wave"); add(pWave2, "Mod Wave"); add(pPhsInterp); add(pGlitch); break;
            case mNoise: break;
            case mDetune: add(pDetuneType); add(pWave1); add(pWave2); add(pPhsInterp); add(pGlitch); break;
            case mSampler: add(pLoop); add(pPhsInterp); break;
            case mMorphChord: add(pChordYMode); add(pPhsInterp); add(pGlitch); break;
            case mMorphBlend: add(pOctShift); add(pPhsInterp); add(pGlitch); break;
            default: add(pPhsInterp); add(pGlitch); break;
            }
            if (mode != mNoise) add(pRange);
            add(pSyncSrc); add(pFmSrc); add(pFmType); add(pVcaMode); add(pOutMode);
            colW = dW_ * 0.5f - 16; perCol = 14;
        } else if (page_ == pgFreq) {
            add(pRange); add(pQuantize); add(pQuantOffset); add(pFmType); add(pFmQuantize); add(pFmHpf);
            add(pKeyTrack); add(pBendRange);
            colW = dW_ * 0.45f;
        } else if (page_ == pgCv) {
            add(pXSrc); add(pYSrc); add(pZSrc); add(pFmSrc); add(pFmRatio); add(pSyncSrc); add(pLfo1Rate); add(pLfo1Shape);
            add(pLfo2Rate); add(pLfo2Shape); add(pVcaMode); add(pAttack); add(pDecay); add(pSustain); add(pRelease); add(pOutMode);
            perCol = 8; colW = dW_ * 0.5f - 16;
        } else if (page_ == pgFile) {
            add(1000); add(1001);
            colW = 250;
            btnLoad_ = { dX_ + 12, dY_ + 86, 120, 26 };
            btnClear_ = { dX_ + 142, dY_ + 86, 120, 26 };
        }
        for (size_t i = 0; i < L.size(); ++i) {
            const int col = (int)i / perCol, row = (int)i % perCol;
            rows_.push_back({ L[i].first, dX_ + 8 + col * (colW + 16), dY_ + 34 + row * 21.f, colW, 20, L[i].second });
        }
    }

    // ---- preview computation (UI-side copy of the read-out, knob positions only)
    float tbl(const float* t, float ph) const {
        ph -= std::floor(ph); const float idx = ph * kWaveLen; const int i0 = std::min(kWaveLen - 1, (int)idx); const float fr = idx - i0;
        return t[i0] + (t[(i0 + 1) & 255] - t[i0]) * fr;
    }
    float xy(const Bank& B, float x, float y, float ph) const {
        const float cx = x * 7, cy = y * 7;
        if (values_[pGlitch] > 0.5f) return tbl(B.w[(int)std::lround(cy) * 8 + (int)std::lround(cx)], ph);
        int c0 = std::min(6, (int)cx), r0 = std::min(6, (int)cy); const float fx = cx - c0, fy = cy - r0;
        const float a = tbl(B.w[r0 * 8 + c0], ph), b = tbl(B.w[r0 * 8 + c0 + 1], ph), c = tbl(B.w[(r0 + 1) * 8 + c0], ph), d = tbl(B.w[(r0 + 1) * 8 + c0 + 1], ph);
        const float t = a + (b - a) * fx, u = c + (d - c) * fx; return t + (u - t) * fy;
    }
    float zz(const Bank& B, float z, float ph) const {
        const float cz = z * 63;
        if (values_[pGlitch] > 0.5f) return tbl(B.w[(int)std::lround(cz)], ph);
        const int i0 = std::min(62, (int)cz); const float f = cz - i0;
        return tbl(B.w[i0], ph) * (1 - f) + tbl(B.w[i0 + 1], ph) * f;
    }
    float sel(int s, const Bank& B, float z, float ph) const { return s <= 0 ? zz(B, z, ph) : tbl(std_[s - 1], ph); }

    void computePreview(float* w1, float* w2) {
        const Bank& B = banks_[std::min(kNumBanks - 1, std::max(0, (int)values_[pBank]))];
        const float X = values_[pX], Y = values_[pY], Z = values_[pZ];
        const int mode = (int)values_[pMode], s1 = (int)values_[pWave1], s2 = (int)values_[pWave2];
        uint32_t seed = 1234;
        for (int i = 0; i < kWaveLen; ++i) {
            const float ph = i / (float)kWaveLen;
            float a = 0, b = 0;
            switch (mode) {
            case mMorph: a = xy(B, X, Y, ph); b = zz(B, Z, ph); break;
            case mMorphPhs: a = xy(B, X, Y, ph); b = xy(B, X, Y, ph + Z); break;
            case mMorphWfld: { b = xy(B, X, Y, ph); float v = (b * (1 + Z * Z * 9) + 1) * 0.25f; v -= std::floor(v); a = 1 - std::fabs(v * 4 - 2); break; }
            case mMorphChord: a = zz(B, Z, ph); b = zz(B, values_[pChordYMode] < 0.5f ? Y : Z, ph); break;
            case mMorphBlend: { const float A = zz(B, Y, ph), Bv = zz(B, Z, ph * std::exp2(std::round(values_[pOctShift]))); a = A; b = A + (Bv - A) * X; break; }
            case mCloud: { const int t = (int)values_[pWaveNum]; a = s1 > 0 ? tbl(std_[s1 - 1], ph) : tbl(B.w[t], ph); b = s2 > 0 ? tbl(std_[s2 - 1], ph) : tbl(B.w[t], ph); break; }
            case mMorphCloud: case mDetune: a = sel(s1, B, Z, ph); b = sel(s2, B, Z, ph); break;
            case mFM2op: {
                static const float r[15] = { 1.f/8, 1.f/7, 1.f/6, 1.f/5, 1.f/4, 1.f/3, 1.f/2, 1, 2, 3, 4, 5, 6, 7, 8 };
                const float m = sel(s2, B, Z, ph * r[std::min(14, (int)(Y * 15))]);
                a = sel(s1, B, Z, ph + X * 3.14f * m / (2 * (float)M_PI)); b = sel(s1, B, Z, ph); break;
            }
            case mNoise: seed = seed * 1664525u + 1013904223u; a = ((seed >> 9) / 4194304.f - 1) * 0.8f;
                         seed = seed * 1664525u + 1013904223u; b = ((seed >> 9) / 4194304.f - 1) * 0.8f; break;
            case mSampler: { const float* d = B.flat(); a = b = d[i * (kBankLen / kWaveLen)]; break; }
            }
            w1[i] = a; w2[i] = b;
        }
    }

    float values_[kNumParams];
    std::unique_ptr<Bank[]> banks_;
    std::vector<float> usrFlat_[kNumUsr];
    std::string usrNames_[kNumUsr];
    bool usrLoaded_[kNumUsr] = {};
    float std_[kNumStd][kWaveLen];

    std::vector<Knob> knobs_;
    std::vector<Row> rows_;
    Btn btnLoad_ {0, 0, 0, 0}, btnClear_ {0, 0, 0, 0};
    const float dX_ = 40, dY_ = 70, dW_ = 560, dH_ = 350;
    int page_ = pgSettings;
    int dragKnob_ = -1, dragRow_ = -1, hoverKnob_ = -1, hoverRow_ = -1, lastClickKnob_ = -1;
    uint lastClickTime_ = 0;
    float dragY_ = 0, dragStart_ = 0, freqHz_ = 0;
    int fileSlot_ = 0, filePos_ = 0;
    std::string status_ = "Select a target USR bank, then Load WAV...";

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CloudyUI)
};

UI* createUI() { return new CloudyUI(); }

END_NAMESPACE_DISTRHO
