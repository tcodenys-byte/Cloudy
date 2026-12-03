// Cloudy (byte) - E352 Cloud Terrarium VCO emulation, DPF plugin wrapper
#include "DistrhoPlugin.hpp"
#include "extra/Base64.hpp"
#include "Engine.hpp"
#include "Shared.hpp"

START_NAMESPACE_DISTRHO
using namespace e352;

class CloudyPlugin : public Plugin {
public:
    CloudyPlugin() : Plugin(kNumParamsTotal, 0, kNumStates) {
        engine_.reset(new Engine());
        sampleRateChanged(getSampleRate());
    }

protected:
    const char* getLabel() const override { return "Cloudy"; }
    const char* getDescription() const override { return "Morphing wavetable / cloud VCO modelled on the Synthesis Technology E352 Cloud Terrarium"; }
    const char* getMaker() const override { return "byte"; }
    const char* getHomePage() const override { return "https://github.com/tcodenys-byte/Cloudy"; }
    const char* getLicense() const override { return "GPL-3.0"; }
    uint32_t getVersion() const override { return d_version(1, 0, 0); }

    void initAudioPort(bool input, uint32_t index, AudioPort& port) override {
        if (input) {
            port.hints = kAudioPortIsSidechain;
            port.name = index == 0 ? "FM In (sidechain L)" : "SYNC In (sidechain R)";
            port.symbol = index == 0 ? "fm_in" : "sync_in";
            port.groupId = kPortGroupNone;
        } else {
            port.name = index == 0 ? "OUT1" : "OUT2";
            port.symbol = index == 0 ? "out1" : "out2";
            port.groupId = kPortGroupStereo;
        }
    }

    void initParameter(uint32_t index, Parameter& p) override {
        if (index == kParamFreqOut) {
            p.hints = kParameterIsOutput; p.name = "Frequency"; p.symbol = "freq_out"; p.unit = "Hz";
            p.ranges.min = 0; p.ranges.max = 20000; p.ranges.def = 0; return;
        }
        const ParamSpec& s = kParams[index];
        p.name = s.name; p.symbol = s.symbol; p.unit = s.unit;
        p.ranges.min = s.min; p.ranges.max = s.max; p.ranges.def = s.def;
        p.hints = kParameterIsAutomatable;
        if (s.type == tLog) p.hints |= kParameterIsLogarithmic;
        if (s.type == tChoice || index == pWaveNum || index == pOctShift) p.hints |= kParameterIsInteger;
        if (s.type == tChoice) {
            const int n = choiceCount(index);
            ParameterEnumerationValue* ev = new ParameterEnumerationValue[n];
            for (int i = 0; i < n; ++i) { ev[i].value = (float)i; ev[i].label = s.choices[i]; }
            p.enumValues.count = (uint8_t)n; p.enumValues.restrictedMode = true; p.enumValues.values = ev;
        }
    }

    void initState(uint32_t index, State& state) override {
        state.hints = kStateIsHostReadable;
        state.key = stateKey(index);
        state.defaultValue = "";
        state.label = index < kNumUsr ? kBankNames[4 + index] : "USR bank names";
    }

    float getParameterValue(uint32_t index) const override {
        if (index == kParamFreqOut) return freqOut_;
        return engine_->getParam(index);
    }
    void setParameterValue(uint32_t index, float value) override { engine_->setParam(index, value); }

    String getState(const char* key) const override {
        const int slot = slotFromKey(key);
        if (slot >= 0) return String(usrData_[slot]);
        if (!std::strcmp(key, "usrnames")) return String(usrNames_);
        return String();
    }

    void setState(const char* key, const char* value) override {
        const int slot = slotFromKey(key);
        if (slot >= 0) {
            usrData_[slot] = value ? value : "";
            std::vector<float> f;
            if (decodeBank(usrData_[slot].c_str(), f)) engine_->setUserBank(slot, f.data());
            else engine_->setUserBank(slot, nullptr);
        } else if (!std::strcmp(key, "usrnames")) usrNames_ = value ? value : "";
    }

    void activate() override { rs_.reset(); }

    void sampleRateChanged(double sr) override {
        rs_.setup(sr > 0 ? sr : 48000.0);
        setLatency((uint32_t)rs_.latencyHostSamples());
    }

    void run(const float** inputs, float** outputs, uint32_t frames, const MidiEvent* midi, uint32_t midiCount) override {
        const float* fmIn = inputs[0];
        const float* syncIn = inputs[1];
        float* o1 = outputs[0]; float* o2 = outputs[1];
        const int outMode = (int)engine_->getParam(pOutMode);
        const uint64_t blockStart = rs_.outCount();
        const double invRatio = 1.0 / rs_.ratio();
        uint32_t mi = 0;

        for (uint32_t n = 0; n < frames; ++n) {
            while (mi < midiCount && midi[mi].frame <= n) handleMidi(midi[mi++]);
            float a, b;
            if (rs_.bypass()) {
                engine_->process(fmIn[n], syncIn[n], a, b);
            } else {
                while (rs_.engineCount() <= rs_.neededEngineIndex()) {
                    // sidechain CV sampled at the matching host time (linear interpolation)
                    double p = (double)rs_.engineCount() * invRatio - (double)blockStart;
                    if (p < 0) p = 0; if (p > frames - 1) p = frames - 1;
                    const uint32_t i0 = (uint32_t)p; const uint32_t i1 = i0 + 1 < frames ? i0 + 1 : i0;
                    const float fr = (float)(p - i0);
                    float e1, e2;
                    engine_->process(fmIn[i0] + (fmIn[i1] - fmIn[i0]) * fr, syncIn[i0] + (syncIn[i1] - syncIn[i0]) * fr, e1, e2);
                    rs_.push(e1, e2);
                }
                rs_.pull(a, b);
            }
            switch (outMode) {
            case 1: o1[n] = o2[n] = a; break;
            case 2: o1[n] = o2[n] = b; break;
            case 3: o1[n] = o2[n] = 0.5f * (a + b); break;
            default: o1[n] = a; o2[n] = b;
            }
        }
        while (mi < midiCount) handleMidi(midi[mi++]);
        freqOut_ = (float)engine_->curHz_;
    }

private:
    void handleMidi(const MidiEvent& ev) {
        if (ev.size < 1 || ev.size > 3) return;
        const uint8_t st = ev.data[0] & 0xF0, d1 = ev.size > 1 ? ev.data[1] : 0, d2 = ev.size > 2 ? ev.data[2] : 0;
        switch (st) {
        case 0x90: if (d2) engine_->noteOn(d1, d2); else engine_->noteOff(d1); break;
        case 0x80: engine_->noteOff(d1); break;
        case 0xE0: engine_->pitchBend(((d2 << 7 | d1) - 8192) / 8192.f); break;
        case 0xD0: engine_->aftertouch(d1 / 127.f); break;
        case 0xA0: engine_->aftertouch(d2 / 127.f); break;
        case 0xB0:
            if (d1 == 1) engine_->modWheel(d2 / 127.f);
            else if (d1 == 120 || d1 == 123) engine_->allNotesOff();
            break;
        }
    }

    std::unique_ptr<Engine> engine_;
    Resampler96 rs_;
    std::string usrData_[kNumUsr];
    std::string usrNames_;
    float freqOut_ = 0.f;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CloudyPlugin)
};

Plugin* createPlugin() { return new CloudyPlugin(); }

END_NAMESPACE_DISTRHO
