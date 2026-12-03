# Cloudy — by byte

A VST3 / CLAP instrument modelled on the **Synthesis Technology E352 Cloud Terrarium VCO**: a dual-output
morphing-wavetable oscillator that also does detuned "cloud" stacks, 2-op FM, noise and sample playback.
It follows the module's published specs and ships with the module's three factory banks
(**ROM A, ROM B, ROM C**, the 192 E350 wavetables) from WaveEdit's open-source distribution.

> Not affiliated with or endorsed by Synthesis Technology. "E352" is used only to describe what this emulates.

## How close is it?

| Hardware spec (synthtech.com / E352 manual) | Cloudy |
|---|---|
| 96 kHz audio rate, 32-bit DSP, 16-bit output | Engine runs at a fixed **96 kHz** internally in 32-bit float, output quantised to **16 bit**, then resampled to your DAW rate with a 128-tap Kaiser-windowed sinc. The module's own in-band aliasing is kept, which is part of its sound. |
| Wavetables: 256 samples, 16-bit; banks of 64 waves in an 8×8 grid | Same. Each wave is read with linear interpolation (Phs Interp On) or drop-sample (Off). |
| 3 factory banks (192 waves) + 26 USR banks via WaveEdit WAVs | ROM A/B/C bit-exact from WaveEdit's `banks/`; an extra **VCO** bank of analog shapes; **USR A–Z** load WaveEdit WAVs (bank or single wave) on the FILE page and are saved inside your project. |
| X / Y / Z PARMs: knob + attenuated ±5 V CV, CV is *added* (±5 V sweeps end to end at 12:00) | Same maths. The CV "jacks" are patched from Mod Wheel, Velocity, Aftertouch, the envelope or two internal LFOs. |
| Freq ranges: High 10 Hz–10 kHz, Mid 0.1–165 Hz, Low 13 min–0.1 Hz | Same clamps. Coarse covers ±4 octaves (8 total), Fine ±½ octave, as on the E350. |
| FM: Expo, or Thru-Zero linear FM in 3 ranges; optional HPF on FM In | Same. TZFM runs the phase backwards through zero. FM In comes from **sidechain L** or an internal sine at a selectable ratio. |
| SYNC: rising edge through +0.65 V, resets to the wave's lowest point | Same, from **sidechain R** and/or MIDI note-on. |
| Quantizer, ±103/102 ct offset, FM quantize | Same (FREQ page). |
| 2 outputs | OUT1 → left, OUT2 → right (or mono OUT1 / OUT2 / mix). |

### Modes (V1.6 firmware set)

| Mode | X | Y | Z | OUT1 | OUT2 |
|---|---|---|---|---|---|
| Morph | morph along row | morph along column | scan whole bank | XY wave | Z wave |
| Morph+Phs | row | column | phase shift 0–360° | XY wave | XY wave, phase-shifted |
| Morph+WFld | row | column | fold amount | folded XY | dry XY |
| Morph+Chord | chord (64-chord table) | per **Chord Y Mode**: Z1 = Z-morph of OUT2 · Spread = widen chord offsets · Chord 2 = separate chord for OUT2 · GridXY = 8×8 chord grid row (X = column) | morph OUT1 (whole bank) | cloud of up to 4 oscillators on the chord | same, with OUT2's Z1 morph / chord 2 |
| Morph+Blend | mix wave 1 ↔ wave 2 | Z-morph of wave 1 | Z-morph of wave 2 | wave 1 | mix of wave 1 + wave 2 (wave 2 can be shifted ±3 oct with **Octave Shift**) |
| Cloud (2/4/8 VCOs) | spread | chaos amount | chaos bandwidth | cloud of Wave 1 | cloud of Wave 2 |
| Morph Cloud | spread | chaos (amount + BW) | morph whole bank | cloud of Wave 1 | cloud of Wave 2 |
| 2op FM | index 0–314 % | ratio 1/8…8 (quantised) | morph | FM output | carrier |
| Noise (8 types) | type OUT1 | type OUT2 | ladder resonance | noise 1 | noise 2 |
| Detune | detune / interval | – | morph | Wave 1 | Wave 2 detuned (±2.5 / ±1.25 oct, 4th-5th-Oct, 12-tone, harmonics, unison+phase) |
| Sample Player | start 1 | start 2 | length | from start 1 | from start 2 |

Pitch controls the noise filter cutoff in Noise mode (10 Hz–10.3 kHz) and the playback rate in Sample Player.

**Glitch** (Off/1/2/3) switches morphing off for PPG-style stepped wave selection:
1 = clean switching at cycle start, 2 = immediate switching plus 8-bit (E350-era) samples, 3 = 2 plus random wave-jumps.

Morph+Chord and Morph+Blend follow Synthtech's V1.6 release notes. Two details aren't published and are my
choices: the contents of the 64-chord table (22 chord qualities × root/inv1/inv2/open voicings, see
`src/ChordTable.hpp`) and the Spread range (chord intervals scaled ×1 to ×3).

## About the firmware

The E352 firmware (`E352_V16b.zip`) is compiled code for the module's 200 MHz ARM DSP. It drives that chip's DAC,
display and encoder directly, so it can't be "loaded" into a VST. Running it would mean emulating the whole
microcontroller board. Cloudy re-implements the documented behaviour instead and uses the real factory wavetable data.

## Using it in a DAW

* **MIDI** plays the 1V/Oct input (C4 = Coarse 0). It's monophonic with last-note priority, like one VCO.
* **VCA**: the module has none. Cloudy adds an optional Gate or ADSR VCA. Set **VCA = Drone** for the raw, always-running oscillator (e.g. for LFO ranges).
* **Sidechain input** (if your DAW routes audio to instrument sidechains): left = FM In, right = SYNC In; ±1.0 = ±5 V.
* Mouse: drag knobs (Shift = fine), double-click to reset, wheel to nudge. Menu rows: click = next, right-click = previous, wheel = step, drag = continuous values.

## Install

Download a build from **Actions → latest run → Artifacts** (or Releases when a `v*` tag is pushed):

* **Windows:** copy `Cloudy.vst3` to `C:\Program Files\Common Files\VST3\`
* **macOS:** unzip and copy `Cloudy.vst3` to `~/Library/Audio/Plug-Ins/VST3/`. The build is unsigned (ad-hoc signed), so if macOS blocks it run `xattr -cr ~/Library/Audio/Plug-Ins/VST3/Cloudy.vst3`.
* **Linux:** copy `Cloudy.vst3` to `~/.vst3/`

A CLAP build (`Cloudy.clap`) is produced too.

## Build

```sh
git clone --recursive https://github.com/tcodenys-byte/Cloudy.git
cd Cloudy
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target Cloudy-vst3 Cloudy-clap
# Windows from Linux:  -DCMAKE_TOOLCHAIN_FILE=cmake-mingw64.cmake
```

Linux needs `libgl1-mesa-dev libx11-dev libxext-dev libxrandr-dev libxcursor-dev libdbus-1-dev`.
`tools/render.cpp` (`cloudy-render`) renders the engine offline to a WAV for testing, e.g.
`cloudy-render out.wav 6 x=0.3 y=0.4 sweep=z secs=4`.

## License

GPL-3.0. The factory banks come from [WaveEdit](https://github.com/AndrewBelt/WaveEdit) (GPL-3.0).
Built with [DPF](https://github.com/DISTRHO/DPF) (ISC).
