# Atlantis — User Guide & Documentation Hub

Atlantis is a hardware-faithful Akai S950 (12-bit mono, 36 dB/oct MF6 switched-capacitor low-pass filter, 8 voices) and Akai S1000 (16-bit stereo, 18 dB/oct digital Butterworth low-pass filter, 16 voices) sampler available as macOS Standalone (`Atlantis.app`), AudioUnit (`Atlantis.component`), and VST3 (`Atlantis.vst3`).

---

## Quick Start

### 1. Navigating the Interface
- **Pure V1: FLAT Rackmount Chassis:** The plugin opens as a 1200x380 flat Akai faceplate with no extra top-bar chrome.
- **Flip Front / Rear Panel:** Double-click any empty grey space on the faceplate to flip to the rear parameter & keygroup editor. Double-click empty grey space on the rear panel to flip back.
- **Settings Menu (Switch S950 / S1000):**
  - Right-click anywhere on the chassis, OR
  - Click **SETTINGS** in the top-right corner of the rear panel, OR
  - Click the **OPTION** button on the S1000 front panel.
- **Power Switch:** Clicking the front-left **POWER** rocker switch silences and bypasses the unit and shuts off the LCD and LEDs.

### 2. Loading Disks, CD-ROM ISOs, WAVs, and IR v2 JSON
Click the **Floppy / SCSI / CD-ROM** slot on the front panel (or **DISK -> 02 LOAD**) to load:
- **Akai S900 / S950 floppy images:** `.img`, `.akai`, `.hfe` (DD 800 KB and HD 1600 KB, including S900 OS 4.0 compressed samples).
- **Akai S1000 hard disk & CD-ROM ISOs:** `.iso`, `.hda`, `.bin` (raw 8 KB multi-partition / multi-volume Akai images, up to 18 partitions). In S1000 `DISK` mode, use **F3 VOL-** and **F4 VOL+** to browse across volumes.
- **Standard WAV files:** `.wav` (imported directly into a playable keygroup).
- **Atlantis IR v2 / v2.1 JSON:** `.json` (use **DISK -> 05 SAVE** to export the active program).

### 3. Front-Panel Workflows

#### Akai S950 Mode (40x2 LCD + Numeric Keypad)
- **Direct 2-Digit Page Jump:** Press a mode button (`EDIT SAMPLE`, `EDIT PRGRM`, `MIDI`, `DISK`) and type two digits on the blue keypad (e.g., `1` then `4` for Timestretch, `0` then `9` for VCF ADSR).
- **2-Page Bookmark Toggle:** Press **SPACE** to jump back and forth between your last two visited pages.
- **Audition:** Press **P.B** (or **ENT** outside sample-edit action pages) to trigger the active keygroup or MIDI TEST note.
- **S1000 panel:** **ENT/PLAY** always plays and never changes the sample. In EDIT SAMPLE it plays the sample at its recorded pitch. The page's action is on **F8**, named as the S1000 names it: `CUT` (trim), `FIND` (loop), `X-FD` (crossfade), `GO` (time-stretch, resample). `REV` reverses at once, as before. The `ENT` executes notes below describe the S950 panel.
- **EDIT SAMPLE (Pages 01–14):**
  - `03` Loudness / Nominal Pitch / Fine Pitch
  - `04` Replay Mode (One-Shot, Looping, Alternating)
  - `05` Reverse (`ENT` reverses in place)
  - `06–07` Trim Start / End (`ENT` cuts/discards)
  - `08–09` Loop Length (`ENT` auto zero-crossing snap) & Crossfade Loop
  - `10` Resample (1/2 bandwidth, 2/3, 3/4)
  - `14` **Timestretch** (`Stretch %`, `D-time`, `CYCLIC`/`INTELL`, `Width`, `Quality`, `ENT` executes)
- **EDIT PROGRAM (Pages 01–17):** Full coverage of Program Select, Positional Crossfade, Keygroup Select/All Scope, Velocity Switch, Soft & Loud Zones (Loudness, Filter, Transpose, Fine), VCF ADSR + Amount, VCA ADSR, Velocity Sensitivity, WARP, LFO + Desync, LFO Aftertouch/Mod Wheel, Key-Filter / Const Pitch / One-Shot, MIDI Channel, and Output Assignment.

#### Akai S1000 Mode (40x8 Graphic LCD + F1–F8 Softkeys)
- **EDIT SAMPLE (`F1–F8`):** Live waveform display with visual trim (`F2 TRIM`) and loop (`F3 LOOP`) markers, instant reverse (`F4 REV`), Akai ROM Timestretch (`F5 TIME`: `CYCLIC` and `INTELL`), Resample (`F6 RATE`), Load (`F7`), and Play (`F8`). Press **ENT / PLAY** to execute the active sample operation.
- **EDIT PROG (`F1–F8`):** `KGRP`, `SPAN`, `FILT` (18 dB/oct LPF + `ENV2->Pitch`), `ENV-1`, `ENV2`, `SMP1` (`VXFADE`), `OUT` (Stereo Pan + Pan LFO2), and `PTCH` (Pitch LFO1 + Bend).
- **SELECT PROG (`F3 RESP`):** Live Polyphony (1–16), MIDI Channel, Omni, and Stereo Pan.

### 4. Live MIDI & Akai SysEx
- **Live MIDI, Akai SysEx & MESA II Editor (`MESA.app`):**
  - When running **Atlantis.app** (Standalone on macOS), Atlantis automatically creates CoreMIDI ports named **Atlantis MIDI In** and **Atlantis MIDI Out**. Any DAW, hardware controller, or script (see `Headless/live_midi_player.py`) can send notes, CCs (Mod Wheel CC 1, Volume CC 7, Pan CC 10, Sustain CC 64, Soft Pedal CC 67, Program Change), and raw Akai SysEx (`F0 47 ... F7`) directly into it with zero setup.
  - **MESA II Companion App (`MESA.app`):** Right-click anywhere on Atlantis and choose **Open MESA II Editor...** (or launch `MESA.app` directly) to edit S10000 programs, keygroups, key spans, mute groups, disks/ISOs, and sample waveforms on a full-screen Classic Mac MESA II desktop workspace over Virtual SCSI (works with both Standalone and DAW AU/VST3 instances) or CoreMIDI Akai `48h` SysEx.

---

## Documentation Index

| Document | Audience | Contents |
|---|---|---|
| `docs/GETTING_STARTED.md` | Users | Installing, opening Atlantis in a DAW, first sound, troubleshooting |
| `docs/agents/README.md` | Engineering Agents | Architecture map, invariants, and file ownership for fast models |
| `docs/agents/BUILD_AND_TEST.md` | Engineering Agents | Copy-paste build, test, Pedalboard, and live CoreMIDI runbook |
| `docs/agents/KNOWN_GOTCHAS.md` | Engineering Agents | Hard-won bug fixes and non-obvious hardware/JUCE/Pedalboard traps |
| `docs/manual/s950-manual-spec.md` | Both | Complete Akai S950 Owner's Manual control & LCD specification |
| `docs/manual/s1000-manual-spec.md` | Both | Complete Akai S1000 v2.0 Operator's Manual control & softkey spec |
| `docs/ui/manual-ui-audit.md` | Both | Bidirectional manual-to-UI parity checklist (Passes 1–3) |
| `docs/midi/akai-midi-sysex-spec-and-test-plan.md` | Both | Akai S950/S1000 MIDI & SysEx wire spec, test matrix, and coverage % |
| `docs/mesa/mesa-ii-spec.md` | Both | Native MESA II macOS editor window suite, 150-byte header map, and Virtual SCSI / SysEx transport spec |
| `docs/ir/akai-s-series-ir-spec.md` | Developers | Akai S-Series IR v2 / v2.1 JSON schema specification |
| `test_disks/README.md` | Both | Pinned 86-disk S900/S950 validation corpus & S1000 ISO inventory |
