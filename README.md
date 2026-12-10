# Atlantis

A headless, agent-driven **Akai S950** sampler engine, **Spotify Pedalboard VST3/AU plugin**, and **Electron 3D-flipping Front/Back Panel & FFT Visualizer** built for automated jungle breakbeat science and parallel chord sampling (e.g., sampling JD-990 pads into the S950).

![Atlantis — Agentic Akai S950 Front-Panel Visualizer & FFT Analyzer](docs/atlantis-visualizer.png)

## Architecture

- **`Headless/`** — Zero-JUCE, zero-UI pure C++17 S950 core (`libs950_headless.dylib` + `s950_render` CLI + `s950_test`):
  - Hardware-calibrated S950 voice engine (16.3 kHz fixed 36 dB/oct Butterworth filter, 156.25 kHz octave folding, dB-linear envelope rates, integer-quantized VCA attacks, exclusive choke groups)
  - 12-bit variable-bandwidth ADC & analog input drive (`InputStage.h`, 7.5–48 kHz)
  - Oversampled variable-clock ZOH DAC emulation (`Voice.cpp`)
  - MF6CN-50 switched-capacitor filter saturation & analog output stage (`Filter.h`, `Engine.cpp`)
  - Akai S1000/S950 ROM `CYCLIC` and `INTELL` jungle timestretch (`TimeStretch.h`)
  - Pure-C++ radix-2 FFT multi-resolution STFT / onset / per-band audio scorer (`AudioMetrics.h`)
  - Zero-dependency Python hill-climbing harness (`s950_hillclimb.py`) & Pedalboard helper (`s950_pedalboard.py`)
- **`Plugin/`**: JUCE 8 CMake **VST3 + Audio Unit (AU)** (`Atlantis.vst3` / `Atlantis.component`, Apple `auval` verified `aumu At95 Tnn1`) taking its program as **plain UTF-8 JSON** (through Pedalboard with `set_program` in `Headless/s950_pedalboard.py`) for unified Spotify Pedalboard workflows alongside external synths like a JD-990 clone.
- **`Visualizer/`** — Minimal Electron desktop app embedding vector S950 front & back panels (`docs/s950-front-panel.svg`, `docs/s950-back-panel.svg`) with live C++ re-rendering, A/B/C looping playback, waveform, and real-time + static overlay FFT spectrum analysis.

## Quick Start

### 1. Build & test the headless C++17 core (~2 seconds, zero dependencies)
```bash
make -C Headless all test
python3 Headless/s950_hillclimb.py --self-test
```

### 2. External Agent Integration (JD-990 + Atlantis S950)
See [`AGENT_API.md`](AGENT_API.md) and [`Headless/s950_pedalboard.py`](Headless/s950_pedalboard.py) for the exact Spotify Pedalboard VST3/AU `raw_state` JSON schema and parallel-chord / chopped-break recipes.

### 3. Launch the Electron Front/Back Panel & FFT Visualizer
```bash
npm --prefix Visualizer install
npm --prefix Visualizer start
```

## Licence & Attribution

Licensed under **AGPLv3** — see [`LICENSE`](LICENSE) and [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md).

Core S950 voice, filter, and hardware-measured calibration tables (`Plugin/Source/S950/Cal.h`, `Engine`, `Voice`, `Filter`, `Patch`) are derived from [**simozzer/Mz950**](https://github.com/simozzer/Mz950) by Simon Moscrop (AGPLv3). Akai S1000 v4.4 ROM `CYCLIC` and `INTELL` time-stretch geometry (`Headless/TimeStretch.h`) is adapted from [**keebz/Z950**](https://github.com/keebz/Z950) (MIT).

> **Not affiliated with Akai.** Atlantis is an independent project and is not affiliated with, endorsed, or sponsored by Akai Professional or inMusic. Akai, S900, and S950 are trademarks of their respective owners.
