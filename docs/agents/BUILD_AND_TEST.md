# Atlantis — Build, Verification, and Live Testing Runbook

All commands assume the repo root is `/Users/davidpalaitis/Developer/akai/atlantis` (and JUCE 8 is at `/Users/davidpalaitis/Developer/akai/JUCE`).

---

## 1. Build Commands

### Full Release Build (Standalone + AU + VST3, auto-installs AU & VST3)
```bash
cmake --build /Users/davidpalaitis/Developer/akai/atlantis/Plugin/build --config Release -j 8
```

### Fast Standalone-Only Rebuild (iterating on UI or Processor)
```bash
cmake --build /Users/davidpalaitis/Developer/akai/atlantis/Plugin/build --config Release --target VirtualS950_Standalone -j 8
```

### Headless Shared Library, CLI Inspectors, and Regression Suite
```bash
make -C /Users/davidpalaitis/Developer/akai/atlantis/Headless all test
```

---

## 2. Automated Verification Suites

### A. 50-Test Headless Engine & Disk Regression Suite (must be 50/50 PASS)
```bash
make -C /Users/davidpalaitis/Developer/akai/atlantis/Headless test
```

### B. 26-Test Akai MIDI & SysEx Spec Suite (must be 26/26, 100.0%)
```bash
c++ -std=c++17 -O3 -Wall -Wextra \
  -o /Users/davidpalaitis/Developer/akai/atlantis/Headless/s950_midi_sysex_test \
  /Users/davidpalaitis/Developer/akai/atlantis/Headless/test_midi_sysex.cpp \
  /Users/davidpalaitis/Developer/akai/atlantis/Plugin/Source/S950/Engine.cpp \
  /Users/davidpalaitis/Developer/akai/atlantis/Plugin/Source/S950/Voice.cpp \
  /Users/davidpalaitis/Developer/akai/atlantis/Plugin/Source/S950/Disk.cpp \
  /Users/davidpalaitis/Developer/akai/atlantis/Plugin/Source/S950/Hfe.cpp \
  /Users/davidpalaitis/Developer/akai/atlantis/Plugin/Source/S1000/Disk.cpp \
&& /Users/davidpalaitis/Developer/akai/atlantis/Headless/s950_midi_sysex_test
```

### C. Apple AudioUnit Validation (must end with `AU VALIDATION SUCCEEDED`)
```bash
auval -v aumu At95 Tnn1
```

### D. End-to-End Spotify Pedalboard AU & VST3 MIDI/SysEx Verification
```bash
uv run --with pedalboard --with numpy python3 /Users/davidpalaitis/Developer/akai/atlantis/Headless/verify_pedalboard_sysex.py
```
- **Expected:** AU (`Atlantis.component`) = `6/6 (100.0%)` including raw `F0 47 ... F7` Akai S1000 & S950 SysEx. VST3 (`Atlantis.vst3`) = `3/6 (50.0%)` because Pedalboard's VST3 host layer drops inbound raw SysEx frames (Channel Voice MIDI passes 3/3).

---

## 3. Disk & ISO Inspection / Offline Rendering

### Inspect & Render an S900/S950 Floppy Image with MIDI + Trim Automation
```bash
/Users/davidpalaitis/Developer/akai/atlantis/Headless/s950_disk_inspect \
  /Users/davidpalaitis/Developer/akai/atlantis/test_disks/images/polynominal/808.img \
  --render-midi /tmp/pattern.json \
  --render /tmp/out.wav
```

### Inspect & Audition a Multi-Partition S1000 CD-ROM ISO
```bash
/Users/davidpalaitis/Developer/akai/atlantis/Headless/s1000_disk_inspect \
  /Users/davidpalaitis/Developer/akai/atlantis/test_disks/images/s1000/Best_Service_XX_Large_1500_Classic_Drumloops.iso \
  --render /tmp/s1000_out.wav
```
- **Baseline:** 13 partitions, 63 volumes, 63 programs, 2,548 samples, `chain=OK` = 2,611, `BROKEN` = 0.

---

## 4. Live CoreMIDI Playback into Standalone (Zero WAV Rendering)

1. Launch `Atlantis.app` detached with an optional autoloaded disk/ISO/JSON:
```bash
pkill -f "Atlantis.app/Contents/MacOS/Atlantis" || true
open --env ATLANTIS_AUTOLOAD=/Users/davidpalaitis/Developer/akai/atlantis/test_disks/images/polynominal/808.img \
  -a /Users/davidpalaitis/Developer/akai/atlantis/Plugin/build/VirtualS950_artefacts/Release/Standalone/Atlantis.app
```
*(Wait ~2s for a floppy/JSON, or ~5–6s for a 497 MB S1000 ISO to finish loading into RAM.)*

2. Stream live MIDI + Akai SysEx directly into `Atlantis MIDI In`:
```bash
uv run --with mido --with python-rtmidi python3 \
  /Users/davidpalaitis/Developer/akai/atlantis/Headless/live_midi_player.py \
  --pattern 808-sysex --bars 4 --bpm 120
```
Available patterns: `808`, `808-sysex`, `chords`, `s1000-loops`.
