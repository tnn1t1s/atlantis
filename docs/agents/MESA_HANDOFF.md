# Atlantis MESA II — Agent Handoff & Live Ableton Verification Guide

Written **2026-12-23** on branch `feature/s1000-cursor-as-manual` after building the native macOS **MESA II** companion application (`MESA.app`) and wiring up full 150-byte Akai S1000 (`48h`) SysEx + Virtual SCSI between `Atlantis` and `MESA.app`.

Read `docs/agents/README.md`, `docs/agents/KNOWN_GOTCHAS.md`, and `docs/mesa/mesa-ii-spec.md` alongside this handoff.

---

## 1. Current State Summary

### Built, Installed, and Verified (`[done]`)
- **Installed Bundles on This Mac:**
  - `/Applications/MESA.app` (native C++17 / JUCE MESA II desktop suite, auto-installed by CMake `POST_BUILD`)
  - `~/Library/Audio/Plug-Ins/Components/Atlantis.component` (`auval -v aumu At95 Tnn1` -> `AU VALIDATION SUCCEEDED`)
  - `~/Library/Audio/Plug-Ins/VST3/Atlantis.vst3`
  - `Plugin/build/VirtualS950_artefacts/Release/Standalone/Atlantis.app`
- **Automated Regression Suites:**
  - `make -C Headless test` -> **50 / 50 PASS**
  - `Headless/s950_midi_sysex_test` -> **30 / 30 (100.0%) PASS** (includes `MESA-KG` keygroup append / `SNAME1` sample bind / `KGMUTE` choke group and `MESA-PCM` `RSMP`/`ASMP` 16-bit waveform transfer)
  - Live Standalone `Atlantis.app` <-> `MESA.app` Virtual SCSI discovery, 11-keygroup patch load, real-time Akai `KDATA` filter cutoff SysEx round-trip, 16-bit PCM fetch into **Audio Editor**, and composite UI rendering (`--screenshot`) all verified end-to-end.
- **Ableton Live Set Processing:**
  - Track `funky_drummer_v3_n5` in the user's open Ableton Live 12 Standard session has `Atlantis` -> `EQ Eight` (+4 dB @ ~70 Hz, -2.5 dB @ ~320 Hz, +3.2 dB @ ~3.5 kHz, +2.2 dB air shelf, ~32 Hz low-cut) -> `Glue Compressor` (`10:1`, `Threshold -22 dB`, `Attack 3 ms`, `Release 0.1 s`, `Output +9.0 dB`, `Peak Clip In: On`).

### Immediate Next Step to Try (`[pending user DAW restart]`)
At the end of the 2026-12-23 session, **Ableton Live 12 Standard** had been running continuously since `12:50 PM` (prior to the MESA / Virtual SCSI build), so macOS still had the old 12:50 PM `Atlantis.component` dylib mapped in Live's process memory (`Find Sampler...` in `MESA.app` therefore showed `(No running Atlantis instances found)`).

Once the user saves (`Cmd+S`), quits (`Cmd+Q`), and reopens Ableton Live:
1. Confirm the restarted `Live` process loaded the new `Atlantis.component` and opened a Virtual SCSI listener on `127.0.0.1:49200..49450`:
   ```bash
   lsof -iTCP -sTCP:LISTEN -P -n | grep -E "492|Live|Atlantis"
   ls -la ~/Library/Application\ Support/Atlantis/scsi/
   ```
2. Open `/Applications/MESA.app` (or right-click the Atlantis faceplate inside Live and choose **Open MESA II Editor...**).
3. Confirm the status indicator in the top-right of MESA's **Control Center** turns green (`SCSI ID 6 | Atlantis S10000 (AudioUnit)` or `(VST3)`), and verify live bidirectional editing while `funky_drummer_v3_n5` plays in Live:
   - Turn knobs in **Control Center** (e.g. `Filter 1` cutoff, `Envelope 1`, `Velocity Zone 1` pitch/pan) with `∞` (all keygroups) or single keygroups `1..N` selected.
   - Drag key spans or click the top audition keyboard in **Sample Assign & Key Span**.
   - Assign choke groups in **Mute Groups** (`Windows -> Mute Groups`).
   - Double-click any slice in **Memory** to pull its 16-bit PCM waveform into MESA's **Audio Editor**, run a DSP operation (such as `DSP -> Analyse...` 3D waterfall FFT or `DSP -> Time Stretch...` S1000 ROM stretch), and click **Send -> Sampler Memory** to hear it update live in Ableton!

---

## 2. Codebase Map for MESA II

| Path | Responsibility |
|---|---|
| `docs/mesa/mesa-ii-spec.md` | Complete MESA II window architecture, 150-byte S1000 `PDATA`/`KDATA`/`SDATA` offset table (cross-checked against MESA 1.3 `.sit` `MDOB` resources), and Virtual SCSI wire format |
| `Plugin/Source/S950/AkaiSysEx.h` | Bidirectional Akai `48h` (S1000), `03h` (S950), and `7Eh` (SDS) SysEx codec + full 150B encoders (`encodeS1000ProgramHeader`, `encodeS1000KeygroupHeader`, `encodeS1000SampleHeader`) + `RSMP`/`ASMP` 16-bit PCM packets |
| `Plugin/Source/Mesa/MesaScsiProtocol.h` | Shared `MESA` binary packet framing (`Ping`, `SysEx`, `ShortMidi`, `GetSnapshot`, `GetSamplePcm`, `PutSamplePcm`, `SamplerAction`), beacon discovery (`discoverSamplers()`), and single-threaded non-blocking `mesa::scsi::Server` |
| `Plugin/Source/PluginProcessor.h`, `PluginProcessor.cpp` | `residentPrograms` & `residentSamples` in-memory bank (`syncResidentBank()`), `handleMesaScsiRequest()` polled in `timerCallback()` on the message thread (zero audio-thread allocations/locks), and `launchMesaCompanion()` |
| `Plugin/Source/PluginEditor.cpp` | Right-click / `OPTION` Settings menu item `"Open MESA II Editor..."` |
| `Plugin/Source/Mesa/MesaLookAndFeel.h` | Classic Mac OS 8 Platinum + Akai MESA II speckled slate-grey `LookAndFeel`, 3D rotary `MesaKnob` with 6 section pointer colors, interactive red-curve `MesaEnvelopeCanvas`, and pinstriped `MesaWindow` |
| `Plugin/Source/Mesa/MesaClient.h`, `MesaClient.cpp` | Dual-transport client (`TransportMode::Scsi` + `TransportMode::Midi` CoreMIDI), keygroup batch targeting (`∞` / Shift-multi / single), Akai `48h` SysEx writers, WAV/AIFF import/export, and disk mounting |
| `Plugin/Source/Mesa/SamplerWindows.h`, `SamplerWindows.cpp` | `ProgramSelectorBar`, 7-slot swappable `ControlCenterContent`, `SampleAssignKeySpanContent`, `MemoryContent`, `DiskContent`, `QuickAccessContent`, and `MuteGroupsContent` |
| `Plugin/Source/Mesa/AudioEditorWindows.h`, `AudioEditorWindows.cpp` | `AudioEditorContent` (Overview + stereo/mono yellow-on-teal Edit Area, Red Start/End & Blue Loop markers, local Mac playback, Undo, 3D Waterfall FFT, 7-band EQ, Fade, Filters, Akai S1000 ROM Time Stretch), `AudioToolBarContent`, `AudioInfoBarContent`, `RecordWindowContent`, and `MidiKeyboardContent` |
| `Plugin/Source/Mesa/MesaMain.cpp` | `JUCEApplication` entry point (`--scsi-port <port>`, `--screenshot <out.png>`), multi-window workspace, `Find Sampler...` dialog, and dynamic top-of-screen macOS `MenuBarModel` |

---

## 3. Copy-Paste Build, Test & Diagnostic Commands

### Fast Incremental Rebuild of `MESA.app` Only (auto-signs & installs `/Applications/MESA.app`)
```bash
cmake --build /Users/palaitis/Development/atlantis/Plugin/build --config Release --target AtlantisMESA -j 8
```

### Full Rebuild of `Atlantis` (Standalone, AU, VST3) + `MESA.app`
```bash
cmake --build /Users/palaitis/Development/atlantis/Plugin/build --config Release -j 8
```

### Automated Headless, SysEx & AudioUnit Verification
```bash
make -C /Users/palaitis/Development/atlantis/Headless test
c++ -std=c++17 -O3 -Wall -Wextra \
  -o /Users/palaitis/Development/atlantis/Headless/s950_midi_sysex_test \
  /Users/palaitis/Development/atlantis/Headless/test_midi_sysex.cpp \
  /Users/palaitis/Development/atlantis/Plugin/Source/S950/Engine.cpp \
  /Users/palaitis/Development/atlantis/Plugin/Source/S950/Voice.cpp \
  /Users/palaitis/Development/atlantis/Plugin/Source/S950/Disk.cpp \
  /Users/palaitis/Development/atlantis/Plugin/Source/S950/Hfe.cpp \
  /Users/palaitis/Development/atlantis/Plugin/Source/S1000/Disk.cpp \
&& /Users/palaitis/Development/atlantis/Headless/s950_midi_sysex_test
/usr/bin/auval -v aumu At95 Tnn1
```

### Headless Visual Snapshot of `MESA.app` Desktop Suite
```bash
/Applications/MESA.app/Contents/MacOS/MESA --screenshot /tmp/mesa_snapshot.png
```
*(Captures a 1500×980 composite PNG of Control Center, Memory, Sample Assign & Key Span, Audio Editor, Tools, and MIDI Keyboard via `Component::createComponentSnapshot()` without requiring macOS Screen Recording permissions.)*

### Quick CLI Probe of Live Virtual SCSI Instances
```bash
python3 -c '
import json, socket, struct
for port in range(49200, 49220):
    try:
        s = socket.create_connection(("127.0.0.1", port), timeout=0.2)
        s.sendall(struct.pack("<IB3xI", 0x4153454D, 1, 0))
        _, _, n = struct.unpack("<IB3xI", s.recv(12))
        print(port, json.loads(s.recv(n).decode()))
    except OSError:
        pass
'
```

---

## 4. Gotchas & Hard-Won Lessons

1. **DAW Plugin Binary Caching on macOS:**
   - Replacing `~/Library/Audio/Plug-Ins/Components/Atlantis.component` or `VST3/Atlantis.vst3` while Ableton Live or Logic Pro is open does **not** swap the dylib already mapped into the running DAW process. Always check `ps -axo pid,lstart,command` vs. the build timestamp if a new protocol feature seems invisible.
2. **AUv2 Sandboxed Hosting Fallback Already Built In:**
   - In Ableton Live 12 on this machine, `Atlantis.component` maps directly into the `Live` process (`lsof -p <live_pid>` confirmed direct mapping) so `~/Library/Application Support/Atlantis/scsi/` and `127.0.0.1:49200..49450` are shared directly. In case a host (such as Logic Pro) runs `Atlantis.component` inside a containerised `AUHostingService` whose `userApplicationDataDirectory` differs, `discoverSamplers()` in `Plugin/Source/Mesa/MesaScsiProtocol.h` automatically falls back to probing `127.0.0.1:49200..49209` directly when no beacon JSON files are found.
3. **Apple Silicon Code Signing:**
   - Re-linked arm64 `.app` bundles are killed immediately (`SIGKILL`) by macOS `AMFI` if their code signature becomes invalid. `Plugin/CMakeLists.txt` now runs `codesign --force --deep --sign -` automatically in `POST_BUILD` for both `Atlantis.app` and `MESA.app`.
4. **JUCE String Literals:**
   - Never pass raw UTF-8 non-ASCII characters (like `"·"` or `"—"`) directly to `juce::String(const char*)`—it interprets raw `char*` as Latin-1 and renders mojibake (`Â·`). Always use `juce::String::fromUTF8(...)` or plain ASCII (`" | "`, `" - "`).
5. **Ableton Live `Glue Compressor` Parameter Names (via `AbletonLiveMCP`):**
   - Makeup gain is named `"Output"` (in dB), Soft Clip is `"Peak Clip In"` (`0.0` / `1.0`), Ratio index `2.0` = `10:1`, Attack index `4.0` = `3 ms`, and Release index `0.0` = `0.1 s`.
