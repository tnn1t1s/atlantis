# Atlantis — Engineering Agent Guide

Read this file first before modifying code, running tests, or debugging. It is designed so a fast model (`flash` / `flash_lite`) can navigate the repo, respect every invariant, and verify changes in minimal turns.

---

## 1. Repository & Codebase Map

| Path | Role |
|---|---|
| `Plugin/Source/S950/Engine.h`, `Engine.cpp` | Lock-free real-time 16-voice audio engine (S950 defaults to 8, S1000 to 16), SPSC event ring, C1 soft-knee ceiling above ±0.92, CC 64 sustain & CC 67 soft pedal |
| `Plugin/Source/S950/Voice.h`, `Voice.cpp` | Per-voice playback: Linear & ZOH oversampled DAC, 36 dB/oct MF6 Butterworth (`Filter.h`) & 18 dB/oct digital Butterworth (`Filter18dB`), ADSR/ENV2, WARP, LFO1/LFO2, stereo `audioR` |
| `Plugin/Source/S950/Filter.h` | `Butterworth` (36 dB/oct S950) and `Filter18dB` (18 dB/oct S1000) |
| `Plugin/Source/S950/Patch.h` | Shared `Sound`, `KeygroupPatch`, `Patch`, `FilterTopology` data model |
| `Plugin/Source/S950/Disk.h`, `Disk.cpp`, `Hfe.cpp` | Akai S900/S950 DD/HD floppy & HFE parser, S900 OS 4.0 compressed sample decoder |
| `Plugin/Source/S950/AkaiSysEx.h` | Header-only Akai S1000 (`48h`), S950 (`03h`), and MIDI SDS (`7Eh`) SysEx codec, bidirectional handler, and zero-alloc audio-thread fast-path inspector |
| `Plugin/Source/S1000/Disk.h`, `Disk.cpp` | Akai S1000 floppy & 8 KB multi-partition (A–R) HD/CD-ROM ISO parser, 12-byte AKAII codec, 150B Sample/Program/Keygroup headers, `-L`/`-R` stereo pairing |
| `Plugin/Source/PluginProcessor.h`, `PluginProcessor.cpp` | JUCE AudioProcessor: APVTS, lock-free `previewQueue`, Standalone CoreMIDI virtual port (`Atlantis MIDI In`), `ATLANTIS_AUTOLOAD`, real `EDIT SAMPLE` DSP (Trim, Loop, Reverse, Resample, Timestretch), S1000/S950 disk & IR v2 JSON load/save |
| `Plugin/Source/PluginEditor.h`, `PluginEditor.cpp` | Pure 1200x380 V1: FLAT vector UI (no top bar), S950 40x2 LCD + keypad, S1000 40x8 graphic LCD + F1–F8 softkeys, rear parameter panel, right-click Settings menu |
| `Headless/ProgramLoader.h` | Shared IR v2 / v2.1 JSON loader & serializer (used by both Headless and PluginProcessor) |
| `Headless/TimeStretch.h` | Header-only Akai S950/S1000 ROM `CYCLIC` and `INTELL` (two-pass SAD) timestretch |
| `Headless/S950Headless.cpp` | C shared library (`libs950_headless.dylib`) exposing `s950_render_json` / `s950_render_memory` |
| `Headless/disk_inspect.cpp` | CLI inspector & `--render-midi` / `--render` renderer for S900/S950 `.img`/`.akai`/`.hfe` |
| `Headless/s1000_disk_inspect.cpp` | CLI inspector, IR v2.1 exporter, & audition renderer for S1000 `.iso`/`.hda`/floppies |
| `Headless/test_headless.cpp` | 50-assertion C++ headless regression suite (`make -C Headless test`) |
| `Headless/test_midi_sysex.cpp` | 28-assertion C++ Akai MIDI & SysEx spec suite (100% coverage) |
| `Headless/verify_pedalboard_sysex.py` | End-to-end Spotify Pedalboard AU & VST3 MIDI + SysEx audio verifier |
| `Headless/live_midi_player.py` | Live CoreMIDI + Akai SysEx sequencer targeting `Atlantis MIDI In` |

---

## 2. Non-Negotiable Engineering Invariants

1. **Strict Hardware Fidelity in UI:**
   - Do **not** add features the real Akai S950 or S1000 did not have (no filter resonance on UI, no S950 LFO-to-filter, no wide detune/spread, no top bar, no V2 theme toggle—ship **V1: FLAT** only).
   - Model toggle (`Akai S950` / `Akai S1000`) lives in the **Settings** menu (right-click anywhere, rear panel `SETTINGS` button, or S1000 `OPTION` key).
2. **Real-Time Audio Thread Safety:**
   - `processBlock()`, `Engine::render()`, and `Voice::render()` must **never allocate, lock, or block**.
   - GUI -> Audio notes go through lock-free SPSC `previewQueue`.
   - CoreMIDI -> Audio raw bytes go through lock-free SPSC `extMidiQueue`.
   - Real-time SysEx parameter writes use zero-alloc `akai::sysex::inspectFastRealtimeEdit()`.
3. **Cross-Topology Safety:**
   - S950 defaults to `FilterTopology::Analog36dB` + `dacMode = 1` (ZOH 2x).
   - S1000 defaults to `FilterTopology::Digital18dB` + `dacMode = 0` (16-bit VLSI linear).
   - **Both** filter topologies must produce valid audio in **both** Linear and ZOH paths in `Voice.cpp`.
4. **Git & Corpus Hygiene:**
   - Repo-local `user.email` is already configured (`3397401+tnn1t1s@users.noreply.github.com`).
   - Never commit binary disk images in `test_disks/images/` or manual PDFs/OCR in `docs/manual/` (all gitignored).
   - Always run `make -C Headless test`, `s950_midi_sysex_test`, and `auval -v aumu At95 Tnn1` before pushing plugin changes.

---

## 3. Next Steps for Fast Agents
- See `docs/agents/BUILD_AND_TEST.md` for copy-paste build, test, and live playback commands.
- See `docs/agents/KNOWN_GOTCHAS.md` before touching `Voice.cpp`, `S1000/Disk.cpp`, `PluginEditor.cpp`, or Pedalboard scripts.
- See `docs/agents/MESA_HANDOFF.md` and `docs/mesa/mesa-ii-spec.md` when working on or testing the native **MESA II** companion editor (`MESA.app`) and its Virtual SCSI / Akai `48h` SysEx bridge with Ableton Live, Logic Pro, or `Atlantis.app`.
