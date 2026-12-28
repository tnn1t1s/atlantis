# Atlantis MESA II — Native macOS Companion Specification

**Authoritative Sources:**
- **Akai MESA II for Macintosh Operator's Manual** (Rev. 2, 4/20/2000, 64 pp.)
- **Akai MESA v1.3 Classic Mac Archive** (`Modular-Editing-System-by-akai-M-E-S-a-1.0-f.sit`, October 1995 — extracted `MDOB` 315-parameter offset table, 34 `.LAYO` declarative layouts, `Buttons & Faders` sprite templates, and 53-page `eDOC` manual)
- **Akai S1000 v2.0 Operator's Manual & Official SysEx Specification** (`F0 47 cc ff 48 ... F7`)

---

## 1. Purpose & Design Invariants

1. **Authentic MESA II Desktop Experience:**
   - Built natively in C++17 and JUCE (`MESA.app`) inside `Plugin/CMakeLists.txt` with zero external runtime or build dependencies (no Node/Electron).
   - Faithful to MESA II's Classic Mac Platinum & brushed-slate aesthetic: speckled slate-grey metal panels, beveled Platinum buttons and section popups, crisp white/recessed numeric readouts, interactive red-curve ADSR breakpoint editors, and color-coded rotary knob pointers:
     - **Red:** Output & Levels, Temperament
     - **Cyan:** MIDI Setup, Tuning & Bend
     - **Emerald Green:** Filter 1 (18 dB/oct S1000 low-pass)
     - **Lavender / Periwinkle:** LFO 1 (Pitch) & LFO 2 (Pan)
     - **Amber / Orange:** Velocity Zones 1–4
     - **Gold / Yellow:** Envelope 1, Envelope 2, Modulation
2. **Strict S1000 / S10000 Hardware Fidelity:**
   - Following MESA II's hardware-capability gating (Manual pp. 20, 27, 32), S3000XL-only expansions (`EB16` multi-FX, `IB-304F` 2nd Filter / Envelope 3, `Filter Q` resonance knob, and XL `Multi` window) are omitted when connected to an S1000 / Atlantis S10000.
   - All exposed controls map 1:1 to real S1000 / Atlantis engine capabilities.
3. **Real-Time Audio Thread Safety in Atlantis:**
   - All Virtual SCSI and full 150-byte SysEx transfers run strictly on the **message thread** in `VirtualS950Processor`, swapping `std::shared_ptr<const s950::Patch>` atomically via `sendPatch()` and queuing preview notes via lock-free SPSC `previewQueue` / `extMidiQueue`. `processBlock()` never allocates, locks, or blocks.

---

## 2. Dynamic macOS Menu Bar & Window Suite

Just like MESA II on Classic Mac OS (Manual pp. 7, 16, 18–20, 41–46), `MESA.app` swaps its top-level menus dynamically based on the active editor context (`Sampler Editor`, `Audio Editor`, or `MIDI Keyboard`), while keeping the `Editors` menu available everywhere:

| Active Editor | Top Menu Bar | Windows & Keyboard Shortcuts |
|---|---|---|
| **Sampler Editor** | `File` · `Edit` · `Editors` · `Sampler` · `Windows` | **Control Center** (`Cmd+1`) + **Program Selector**, **Sample Assign & Key Span** (`Cmd+2`), **Memory** (`Cmd+3`), **Disk** (`Cmd+4`), **Quick Access** (`Cmd+5`), **Mute Groups** (`Cmd+6`) |
| **Audio Editor** | `File` · `Edit` · `Editors` · `View` · `DSP` | **Audio Editor Waveform Window(s)**, **Tool Bar** (14 tools), **Info Bar**, **Record Window** |
| **MIDI Keyboard** | `File` · `Editors` | **MIDI Keyboard Window** (`Cmd+K`: C1–C5 keys, MIDI Ch 1–16, Velocity, All Notes Off `!`, Sustain, Rand) |

### Core Windows

1. **Program Selector Bar (Manual p. 21):**
   - `Program` popup selector, `Solo` toggle, `Keygroups` `-` / count / `+` buttons, and `Keygroups to Edit` strip: **`∞`** (batch-edit all keygroups simultaneously) plus numbered buttons `1..N` (click for single keygroup, Shift-click for multi-keygroup batch selection).
2. **Control Center (`Cmd+1`, Manual pp. 22–27):**
   - Multi-slot modular rack panel where each slot header has a popup menu to choose which section card it displays (or `Blank`), persisted across launches:
     - **Output & Levels:** `Gain` (Loudness 0..99), `Pan` (-50..+50), `Vel` (-50..+50), Out routing buttons (`L+R`, `1..8`), `L+R` Stereo Level fader, Individual level fader.
     - **MIDI Setup:** `Program` (1..128), `Channel` (`OMNI` / 1..16), `Polyphony` (1..16), `Transpose` (-50..+50), `Lo Note` / `Hi Note` (21..127), `Priority` (`Low`, `Normal`, `High`, `Hold`), `KG XFade` (Positional Crossfade).
     - **Tuning & Bend:** Master/Program `Semi` (-50..+50), `Cent` (-50..+50), Bend `Up` (0..24), `Down` (0..24), `Normal` / `Held` bend mode.
     - **Filter 1 (S1000 18 dB/oct LPF):** Cutoff `f` (0..99), `Vel` (-50..+50), `Env 2` (-50..+50), `Press` (-50..+50), `Key` (-24..+24).
     - **Modulation:** `LFO1 -> Pitch`, `Press -> Pitch`, `Vel -> Loud`, `Key -> Pan`.
     - **LFO 1 (Pitch):** `Rate` (0..99), `Depth` (0..99), `Delay` (0..99), `Wheel` (0..99), `Vel` (0..99), `Pres` (0..99), `Desync` toggle.
     - **LFO 2 (Pan):** `Rate` (0..99), `Depth` (0..99), `Delay` (0..99), `Retrig` toggle.
     - **Velocity Zone 1–4:** `Lo V` (0..127), `Hi V` (0..127), `Semi` (-50..+50), `Cent` (-50..+50), `Filter` (-50..+50), `Loud` (-50..+50), `Pan` (-50..+50), `Sample` popup, `Output Offset` (`0..8`), `Looping` (`As Samp`, `Lp in R`, `To End`, `No Loops`), `Playback` (`Track` / `Constant`).
     - **Envelope 1 (Amplitude ADSR):** Interactive red breakpoint graph + numeric `A`, `D`, `S`, `R` (0..99) + `Template` presets + `A Hold` toggle + `V-A`, `V-R`, `Off-R`, `Key` (-50..+50) knobs.
     - **Envelope 2 (Filter / Pitch ADSR):** Interactive red breakpoint graph + numeric `A`, `D`, `S`, `R` (0..99) + `Template` presets + `Env2->Filt`, `Env2->Pitch`, `V-A`, `V-R`, `Key` (-50..+50) knobs.
     - **Temperament:** 12 chromatic cent-offset knobs (`C` through `B`, -50..+50).
3. **Sample Assign & Key Span (`Cmd+2`, Manual p. 28):**
   - Clickable top audition piano (`C0–G8`) + per-keygroup table (`kg | lo | hi | zn 1..4 sample popup | draggable blue key-span bar | vel lo/hi | track/const`) + `VXFADE` toggle.
4. **Memory Window (`Cmd+3`, Manual p. 29):**
   - Header readout (`Programs in memory`, `Samples in memory`, `Free memory`, `Program being edited`), speaker audition button, two-column `Programs (name, pnum, chan)` and `Samples` list (with `•` bullet on samples referenced by active program). Double-click sample or drag to Audio Editor to edit; drag WAV/AIFF from Finder or Disk Window items to load.
5. **Disk Window (`Cmd+4`, Manual p. 30):**
   - Floppy / SCSI HD & CD-ROM toggle icons, Partition (`A–R`) & Volume selector, 3-column `Programs | Samples | Files` browser powered directly by `s1000::Disk` and `s950::Disk`. Double-click or drag to Memory Window to load into the connected Atlantis sampler.
6. **Quick Access (`Cmd+5`) & Mute Groups (`Cmd+6`, Manual p. 31):**
   - Spreadsheet overview of programs and keygroups with direct numeric cell editing and `+`/`-` nudging.
   - 32-group dot-matrix choke/mute group grid mapping directly to Atlantis `KeygroupPatch::chokeGroup` (`KDATA` byte 146: `0xFF` = off, `0..31` = Mute Group 1..32).
7. **Audio Editor + Tool Bar + Info Bar + Record (Manual pp. 41–52):**
   - Top overview waveform + main stereo/mono yellow-on-dark-teal waveform canvas with draggable **Red** Start/End markers (`playFrom`/`playTo`) and **Blue** Loop Start/End markers (`loopFrom`/`loopTo`), I-beam selection highlight, Pencil sample-point draw, Zoom, Hand drag-to-Memory/WAV, and Spacebar/Speaker audition.
   - Floating 14-button **Tool Bar** & editable **Info Bar** (`Name`, `Rate`, `Note`, `Length`, `Start`, `End`, `Lp st`, `Lp end`, `Sel st`, `Sel end`, `Cursor`).
   - **DSP Menu:** `+3dB` / `-3dB`, `Analyse...` (3D waterfall FFT), `EQ Filter...` (7-band), `Fade...` (Log/Lin Up/Down), `High Pass Filter...`, `Low Pass Filter...`, `Quick Filter...`, `Invert`, `Noise`, `Normalise`, `Reverse`, and **`Time Stretch...`** (powered by authentic S1000 ROM `CYCLIC`/`INTELL` in `Headless/TimeStretch.h`), plus **Record Window** (triggering local input capture or Atlantis's built-in sampler/resampler).

---

## 3. Complete Akai S1000 150-Byte Header Mapping (Cross-Checked Against MESA `MDOB`)

### Program Header (`PDATA` / `RPDATA`, 150 bytes, `hdr[0] == 1`)

| Offset | MESA `MDOB` Name | Range | Atlantis Mapping |
|---|---|---|---|
| `0` | `PRIDENT` | `1` | Fixed `1` |
| `3..14` | `PRNAME` | 12B AKAII | `Patch::name` |
| `15` | `PRGNUM` | `0..127` | MIDI Program Number |
| `16` | `PMCHAN` | `0..15`, `255`=OMNI | `midiBaseChannel - 1` / `midiOmni` |
| `17` | `POLYPH` | `0..15` (`1..16` voices) | `Patch::defaultPolyphony - 1` (also accepts `18` legacy alias) |
| `18` | `PRIORT` | `0..3` (Low/Norm/High/Hold) | Voice priority |
| `19..20` | `PLAYLO` / `PLAYHI` | `21..127` | Program play range |
| `22` | `OUTPUT` | `0..7`, `255`=L+R | Keygroup `outputPort` |
| `23` | `STEREO` | `0..99` | Program stereo level |
| `24` | `PANPOS` | `-50..+50` | Keygroup stereo `pan` (also accepts `26` alias) |
| `25` | `PRLOUD` | `0..99` | Program loudness (also accepts `27` alias) |
| `26` | `V_LOUD` | `-50..+50` | Keygroup `velToLoudness` |
| `29..31` | `P_RATE` / `P_DEPT` / `P_DEL` | `0..99` | Keygroup `panLfoRate`, `panLfoDepth`, `panLfoDelay` (LFO 2) |
| `33..35` | `LFORAT` / `LFODEP` / `LFODEL` | `0..99` | Keygroup `lfoRate`, `lfoDepth`, `lfoDelay` (LFO 1) |
| `36..38` | `MWLFO` / `PRSDEP` / `VELLFO` | `0..99` | `lfoModwheelDepth`, `lfoAftertouchDepth`, vel->LFO1 |
| `39` | `B_PTCH` | `0..24` | Pitch bend up range |
| `41` | `K_XFAD` | `0..1` | `Patch::positionalCrossfade` (also accepts `56` alias) |
| `42` | `GROUPS` | `1..99` | `Patch::keygroups.size()` |
| `44..55` | `TEMPER[0..11]` | `-50..+50` | 12-note temperament cents (`C..B`) |
| `59` | `LDESYN` | `0..1` | `lfoDesync` |
| `62..64` | `S_PEDAL` | `0..99` | Soft pedal reduction / attack / filter |
| `73` | `B_PTCHD` | `0..24` | Pitch bend down range |
| `75` | `TRANSPOSE` | `-50..+50` | Program transpose semitones |

### Keygroup Header (`KDATA` / `RKDATA`, 150 bytes, `hdr[0] == 2`)

*(Note: In Atlantis `Patch`, velocity zones within an S1000 keygroup expand into `KeygroupPatch` entries sharing `keygroupIndex`. `AkaiSysEx` groups by logical `keygroupIndex` so 1–4 velocity zones per keygroup round-trip cleanly! Sending `KDATA` with `kgIdx >= numLogicalKeygroups` appends a new keygroup; `DELK` deletes a logical keygroup.)*

| Offset | MESA `MDOB` Name | Range | Atlantis Mapping |
|---|---|---|---|
| `0` | `KIDENT` | `2` | Fixed `2` |
| `3..4` | `LONOTE` / `HINOTE` | `0..127` | `lowKey` / `highKey` |
| `5..6` | `KGTUNO` (fine, coarse) | `0..255` / `-50..+50` | `zoneTranspose` (semitones + fine/256) |
| `7` | `FILFRQ` | `0..99` | `zoneFilter` |
| `8` | `K_FREQ` | `-50..+50` | `keyToFilter` |
| `9` | `V_FREQ` | `-50..+50` | `velToFilter` |
| `10` | `P_FREQ` | `-50..+50` | Pressure -> Filter |
| `11` | `E_FREQ` | `-50..+50` | `vcfAmount` (ENV2 -> Filter; also accepts `28` alias) |
| `12..15` | `ATTAK1..RELSE1` | `0..99` | `vcaAttack`, `vcaDecay`, `vcaSustain`, `vcaRelease` |
| `16..19` | `V_ATT1`, `V_REL1`, `O_REL1`, `K_DAR1` | `-50..+50` | `velToAttack`, `velToRelease`, offVel, keyToDR |
| `20..23` | `ENV2 A/D/S/R` | `0..99` | `vcfAttack`, `vcfDecay`, `vcfSustain`, `vcfRelease` |
| `29` / `33` | `E2_PCH` | `-50..+50` | `env2ToPitch` |
| `30` / `142` | `VXFADE` | `0..1` | `velocityCrossfade` |
| `34 + z*24` (`z=0..3`) | `SNAME1..4` | 12B AKAII | Zone `z` sample name (resolves against resident `Sound` list) |
| `46 + z*24` | `LOVEL1..4` | `0..127` | Zone `z` `velocityFrom` |
| `47 + z*24` | `HIVEL1..4` | `0..127` | Zone `z` `velocityTo` |
| `48..49 + z*24` | `VTUNO1..4` (cents, semis) | `-50..+50` | Per-zone fine/coarse transpose |
| `50 + z*24` | `VLOUD1..4` | `-50..+50` | Per-zone `zoneLoudness` |
| `51 + z*24` | `VFREQ1..4` | `-50..+50` | Per-zone filter offset |
| `52 + z*24` | `VPANO1..4` | `-50..+50` | Per-zone `pan` (`usePan = true`) |
| `53 + z*24` | `ZPLAY1..4` | `0..4` | Zone loop/one-shot playback mode |
| `131` | `ATHOLD` | `0..1` | Attack hold |
| `132 + z` | `CPITCH1..4` | `0..1` | Zone `z` `constantPitch` |
| `136 + z` | `ZOUT1..4` | `0..8` | Zone `z` `outputPort` |
| `146` | `KGMUTE` | `0..31`, `255`=OFF | `chokeGroup` (`0` = off, `1..32` = mute group) |

### Sample Header (`SDATA` / `RSDATA`, 150 bytes, `hdr[0] == 3`) & Sample Audio (`RSMP` `0Ch` / `ASMP` `0Dh`)

| Offset | Field | Range | Atlantis `Sound` Mapping |
|---|---|---|---|
| `0` | `SHIDENT` | `3` | Fixed `3` |
| `1` | `SBANDW` | `0` (10k), `1` (20k) | `sourceRate < 30000 ? 0 : 1` |
| `2` | `SPITCH` | `21..127` | `std::floor(rootPitch)` |
| `3..14` | `SHNAME` | 12B AKAII | `Sound::name` |
| `19` | `SPTYPE` | `0..3` | `loops` / `alternates` (`0`=LoopInRel, `1`=LoopTilRel, `2`=NoLoop, `3`=PlayToEnd) |
| `20..21` | `STUNO` (cents, semis) | `-50..+50` | Fractional pitch offset on `rootPitch` |
| `26..29` | `SLNGTH` | uint32 LE | `Sound::audio.size()` |
| `30..33` | `SSTART` | uint32 LE | `Sound::playFrom` |
| `34..37` | `SMPEND` | uint32 LE | `Sound::playEnd()` |
| `38..41` | `LOOPAT1` | uint32 LE | `Sound::loopFrom` (or S1000 `loopTo`, with `LLNGTH1` at `44..47` = `loopTo - loopFrom`) |
| `138..139` | `SSRATE` | uint16 LE | `Sound::sourceRate` |

---

## 4. Dual Transport Architecture (`Use MIDI` vs. `Use SCSI`)

1. **`Use MIDI` (Pure CoreMIDI SysEx + Channel Voice MIDI):**
   - Connects to `Atlantis MIDI In` & `Atlantis MIDI Out` (or any hardware MIDI interface selected in `Find Sampler...`).
   - Uses standard Akai `48h` SysEx frames (`F0 47 cc ff 48 ... F7`) for all status, program/sample lists, and 150-byte header reads/writes, plus standard MIDI Note On/Off and CCs (`CC 1`, `CC 7`, `CC 64`, `CC 67`, Pitch Bend, Program Change, `CC 123`).
   - When `Send Continuous Data` is checked (Manual p. 20), rotary knobs stream throttled partial-offset `PDATA`/`KDATA`/`SDATA`/`MDATA` writes while dragging; when unchecked, writes transmit on mouse release.
2. **`Use SCSI` (Message-Thread Local Loopback "Virtual SCSI"):**
   - Every running `VirtualS950Processor` instance (Standalone `Atlantis.app`, AU inside Logic Pro, or VST3 inside Ableton Live) binds an ephemeral `127.0.0.1` TCP listener on a dedicated background I/O thread (marshaling commands onto the JUCE message thread—never touching the audio thread) and writes a tiny JSON discovery beacon in `~/Library/Application Support/Atlantis/scsi/id_<pid>_<ptr>.json` (assigned Virtual SCSI IDs `0..6`).
   - `Find Sampler...` in `MESA.app` scans active beacons, pings them, and presents live Atlantis instances by SCSI ID, host name (Standalone / Logic Pro / Ableton Live), model (`S10000` / `S9500`), and loaded patch!
   - All parameter edits over Virtual SCSI tunnel **exact Akai `48h` SysEx frames** (`SYSEX` packet type) so both transports exercise the identical `akai::sysex::handleMessage` code path, while bulk operations (`GET_PCM`, `PUT_PCM`, `LOAD_DISK`, `SELECT_PROG`, `NEW_PROG`, `DUP_PROG`, `MIDI_SHORT`) execute at native memory speed with zero MIDI baud bottlenecks.
