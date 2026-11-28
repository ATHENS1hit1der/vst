# Reverse Riser (VST3)

Tempo-synced reverse-reverb riser effect for FL Studio (and any VST3 host).

## How it works
The input is run through a reverb. The reverb output is recorded in segments locked to the
host's beat position (PPQ) and BPM, then each finished segment is played back **reversed**
during the next one, with a rising swell and a low-pass filter that opens up. The build
therefore peaks exactly on the segment boundary, e.g. on the next bar line.
Wet output is one segment late by design; dry is passed through with no latency.

## Parameters
- **Length (sync)**: 1 beat / 2 beats / 1 bar / 2 bars / 4 bars / 8 bars (bars = 4 beats)
- **Reverb Size / Damping**: character of the tail
- **Swell Curve**: low = gradual, high = late, sudden rise
- **Filter Sweep**: how much the low-pass opens during the rise
- **Dry / Wet**: levels

## Build (Windows)
Option A: local
1. Install Visual Studio 2022 (Desktop development with C++) and CMake.
2. `cmake -B build -G "Visual Studio 17 2022" -A x64`
3. `cmake --build build --config Release`
4. Copy `build/ReverseRiser_artefacts/Release/VST3/Reverse Riser.vst3` to
   `C:\Program Files\Common Files\VST3\`

Option B: no install. Push this folder to a GitHub repo; the included workflow builds it and
you download the `.vst3` from the Actions artifacts.

## FL Studio
Options > Manage plugins > Find installed plugins (verify scan). Load it on a mixer insert or
send. Use it after a sound with a clear ending (vocal, snare, a stab) for a classic reverse swell.
Transport must be playing for beat-locked alignment; when stopped it free-runs.

Note: JUCE is free for open-source/personal use; check its license before selling the plugin.
