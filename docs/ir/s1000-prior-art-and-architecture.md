# Akai S1000 Prior-Art Audit & Atlantis Architecture Specification

**Status:** Engineering Specification (Pre-Implementation)  
**Target Codebase:** `/Users/davidpalaitis/Developer/akai/atlantis`  
**IR Baseline:** `docs/ir/akai-s-series-capabilities.json` (IR v2.0.0)

---

## 1. Open-Source Prior Art Survey

Six primary open-source references anchor S1000 disk parsing, binary header decoding, and DSP emulation:

| Project / Author | Scope | Key Value for Atlantis |
| :--- | :--- | :--- |
| **`akaiutil`** (Klaus Michael Indlekofer, `Midi-In/akaiutil`) | C CLI & filesystem library for S900/S950/S1000/S1100/S3000 floppy, SCSI HD, and CD-ROM ISO | Authoritative C struct definitions (`akai_s1000_sample_s`, `akai_s1000_prg_s`, `akai_s1000_kg_s`, partition/volume/FAT headers), exact magic markers (`0x4000`, `0x8000`, `0xC000`), and AKAII character table. |
| **Paul Kellett — *Akai Sampler Disk and File Formats*** | Canonical reverse-engineered binary specification | Definitive byte-offset reference for S1000 floppy/HD/CD layouts, 150-byte Sample Header, 150-byte Program Header, 150-byte Keygroup Record (4 × 24-byte velocity zones), and Akai SysEx field names (`SHIDENT`, `PRIDENT`, `KIDENT`). |
| **`libakai` / `libgig`** (LinuxSampler project) | C++ STL library for reading Akai S1000/S3000 SCSI/CD-ROM/ISO images | Clean C++ object model (`AkaiDisk` -> `AkaiPartition` -> `AkaiVolume` -> `AkaiProgram` / `AkaiSample`), CD-ROM 2048-byte sector vs 8192-byte Akai block mapping, and stereo `-L`/`-R` sample-pair resolution. |
| **`chlorid/a_file_explorer`** | Web GUI browser for S900/S950/S1000/S1100/S3000 disk images, Gotek/HFE, and CD ISOs | Reference UX for browsing multi-partition/multi-volume Akai images, HFE flux images, and instant sample/program auditioning. |
| **MAME** (`akai/s1000.cpp`, `ns32000`, `l6009`/`l6028`) | Component-level hardware emulation of the S1000 mainboard and custom voice/filter ASICs | Hardware ground truth for NS32000 CPU timing, 16-voice custom digital filter/interpolation ASICs, and 240×64 graphic LCD controller behavior. |
| **`keebz/Z950`** (`src/DeepStretch.cpp`) | MIT-licensed reverse-engineering of Akai S1000 v4.4 ROM timestretch | **Already integrated** in Atlantis `Headless/TimeStretch.h` (`CYCLIC` fixed-cycle + `INTELL` two-pass SAD lag search, expansion & compression). |

---

## 2. Exact S1000 Binary Formats & Byte-Offset Tables

All multi-byte integers in Akai S1000 disk and file headers are **little-endian**.

### 2.1 AKAII Character Encoding (12-Byte Names)

Unlike the S900/S950 (10-byte standard ASCII), the S1000 uses 12-byte space-padded **AKAII** encoding for volume names, file names, sample names, and program names:

| Byte Value (Hex) | Byte Value (Dec) | Character |
| :--- | :--- | :--- |
| `0x00` – `0x09` | 0 – 9 | `'0'` – `'9'` |
| `0x0A` | 10 | `' '` (space) |
| `0x0B` – `0x24` | 11 – 36 | `'A'` – `'Z'` |
| `0x25` | 37 | `'#'` |
| `0x26` | 38 | `'+'` |
| `0x27` | 39 | `'-'` |
| `0x28` | 40 | `'.'` |
| `> 0x28` | > 40 | Treat as `' '` (space) |

### 2.2 Storage Media Layouts (Floppy vs Hard Disk / CD-ROM ISO)

#### A. S1000 Floppy Disk (DD 800 KB / HD 1600 KB)
* **Block size:** `1024` bytes (800 blocks DD = `819,200` bytes; 1600 blocks HD = `1,638,400` bytes).
* **File Directory:** Starts at byte `0x0000`, **64 entries × 24 bytes** (`0x0000..0x05FF`).
* **FAT (File Allocation Table):** Starts at byte `0x0600`, 16-bit LE per block (800 entries DD -> 4 header blocks; 1600 entries HD -> 5 header blocks).
* **FAT Markers:** `0x0000` = free, `0x2000` = bad, `0x4000` = reserved/system, `0x8000` = end-of-chain (EOF), otherwise next block index.
* **S1000 vs S950 Floppy Discrimination:** Directory entry byte `16` (file type) uses **lowercase** ASCII on S1000 (`'s'` = `0x73` sample, `'p'` = `0x70` program) vs **uppercase** on S900/S950 (`'S'` = `0x53`, `'P'` = `0x50`), and filenames are 12-byte AKAII rather than 10-byte ASCII.

#### B. S1000 SCSI Hard Disk & CD-ROM ISO
* **Block size:** `8192` bytes (8 KB = 4 × 2048-byte CD-ROM sectors or 16 × 512-byte SCSI sectors).
* **Disk capacity:** Up to **512 MB** (max 9 partitions **A–I**, each up to **60 MB** = `7680` blocks of 8 KB).
* **Partition Header Layout** (relative to start of each partition; Partition A starts at byte `0x0000` of the image):

| Byte Offset (Hex) | Size (Bytes) | Field / Structure | Notes |
| :--- | :--- | :--- | :--- |
| `0x0000` | 2 | Partition Size (`u16` LE) | Size of this partition in 8 KB blocks (max `0x1E00` = 7680 = 60 MB). |
| `0x0002` | 200 | Reserved / Header padding | Zeroes or internal tags. |
| `0x00CA` | 1600 | **Volume Directory** (100 × 16 bytes) | Up to 100 volumes per partition (see table below). |
| `0x070A` | 15360 | **Partition FAT** (7680 × `u16` LE) | 16-bit block chain table covering blocks `0..7679`. |
| `0x4500` | 20 | **Partition Table** (Partition A only) | Up to 9 × `u16` LE partition sizes (in 8 KB blocks) for Partitions A–I; `0x0000` or `0x0FFF` terminates list. (Subsequent partitions start at `sum(prev_sizes) * 8192`.) |

* **Partition FAT Markers (16-bit LE at `0x070A`):**
  * `0x0000` = Free block
  * `0x4000` = Reserved / system (partition header blocks `0..2` on S1000, `0..4` on S3000)
  * `0x8000` = End-of-chain (EOF) for standard file
  * `0xC000` = End-of-chain (EOF) for S1000 volume directory block (S3000 uses chained volume blocks)
  * `0xFFFF` = Bad block
  * `0x0001..0x1DFF` = Next 8 KB block index in chain

* **Volume Directory Entry (16 bytes, at `0x00CA + volIndex * 16`):**

| Offset | Size | Field | Description |
| :--- | :--- | :--- | :--- |
| `0..11` | 12 | `vname` | Volume name (12-byte AKAII). |
| `12..13` | 2 | `type` | `0x0000` = inactive/deleted, `0x0001` = S1000 volume, `0x0003` = S3000 volume. |
| `14..15` | 2 | `start` | Starting 8 KB block of this volume's File Directory within the partition. |

* **File Directory Entry (24 bytes, inside a Volume's File Directory; up to 126 entries per S1000 volume):**

| Offset | Size | Field | Description |
| :--- | :--- | :--- | :--- |
| `0..11` | 12 | `fname` | File name (12-byte AKAII). |
| `12..15` | 4 | `reserved` | Unused / tags (zeros). |
| `16` | 1 | `type` | `'s'` (`0x73`) S1000 Sample, `'p'` (`0x70`) S1000 Program, `'d'` Drum, `'q'` Cue, `'t'` Take, `'x'` FX, `'c'` OS. (S3000 sets bit 7: `0xF3` sample, `0xF0` program.) |
| `17..19` | 3 | `length` | 24-bit unsigned LE file length in bytes (includes 150-byte header). |
| `20..21` | 2 | `start` | 16-bit LE starting block (1 KB on floppy, 8 KB on HD/CD). |
| `22..23` | 2 | `osver` | Akai OS version / file tags. |

---

### 2.3 S1000 150-Byte Sample Header (`SHIDENT = 3`)

Immediately followed at **byte offset `150`** by `SLNGTH` samples of **16-bit signed little-endian linear PCM** (`2 * SLNGTH` bytes). Stereo samples are stored on disk as two mono sample files sharing a base name with `-L` and `-R` suffixes (e.g., `PIANO     -L` and `PIANO     -R`).

| Offset (Dec) | Size | Field | Type / Range | Description |
| :--- | :--- | :--- | :--- | :--- |
| `0` | 1 | `SHIDENT` | `u8` (`3`) | Sample header block identifier (must be `3`). |
| `1` | 1 | `SBANDW` | `u8` (`0`/`1`) | Bandwidth: `0` = 10 kHz (22.05 kHz SR), `1` = 20 kHz (44.1 kHz SR). |
| `2` | 1 | `SPITCH` | `u8` (`21..127`) | Original root MIDI pitch (e.g., `60` = C3). |
| `3..14` | 12 | `SHNAME` | AKAII | 12-character sample name. |
| `15` | 1 | `SSRVLD` | `u8` (`0x80`) | Sample rate validity flag (`0x80` = `SSRATE` at 138 valid). |
| `16` | 1 | `SLOOPS` | `u8` (`0..8`) | Number of active loops (`0..8`). |
| `17` | 1 | `SFIRST` | `u8` (`0..7`) | Index of first active loop. |
| `18` | 1 | `reserved` | `u8` | Unused (`0`). |
| `19` | 1 | `SPTYPE` | `u8` (`0..3`) | Playback type: `0` = Loop in release, `1` = Loop until release, `2` = No loop, `3` = Play to sample end (one-shot). |
| `20..21` | 2 | `STUNO` | `i8` + `i8` | Sample tune offset: byte `20` = cents (`-50..+50` or signed fraction), byte `21` = semitones (`-50..+50`). |
| `22..25` | 4 | `SLOCAT` | `u32` LE | Internal hardware RAM address (ignore on import). |
| `26..29` | 4 | `SLNGTH` | `u32` LE | Total number of 16-bit sample frames. |
| `30..33` | 4 | `SSTART` | `u32` LE | Play start offset in frames from sample start. |
| `34..37` | 4 | `SMPEND` | `u32` LE | Play end offset in frames from sample start. |
| `38..133` | 96 | `SLOOP[0..7]` | 8 × 12 bytes | 8 loop records. Each 12-byte record: `+0..3` `LOOPAT` (`u32` LE loop end/marker), `+4..5` `LLNGTH_FRAC` (`u16` LE fractional samples), `+6..9` `LLNGTH` (`u32` LE integer loop length), `+10..11` `LDWELL` (`u16` LE dwell time in ms; `0` = off, `9999` = hold indefinitely). |
| `134..137` | 4 | `reserved` | `u8[4]` | Internal / padding. |
| `138..139` | 2 | `SSRATE` | `u16` LE | Sample rate in Hz (e.g., `44100` or `22050`; fallback to `SBANDW` if `SSRVLD != 0x80`). |
| `140` | 1 | `SHLTO` | `i8` | Hold loop tune offset (`-50..+50`). |
| `141..149` | 9 | `reserved` | `u8[9]` | Padding to 150 bytes. |

---

### 2.4 S1000 150-Byte Program Header (`PRIDENT = 1`)

Followed immediately at **byte offset `150`** by `GROUPS` contiguous 150-byte Keygroup Records (`offset = 150 + kgIndex * 150`).

| Offset (Dec) | Size | Field | Type / Range | Description |
| :--- | :--- | :--- | :--- | :--- |
| `0` | 1 | `PRIDENT` | `u8` (`1`) | Program header block identifier (must be `1`). |
| `1..2` | 2 | `KGRP1@` | `u16` LE | Internal RAM pointer to 1st keygroup (ignore on import). |
| `3..14` | 12 | `PRNAME` | AKAII | 12-character program name. |
| `15` | 1 | `PRGNUM` | `u8` (`0..127`) | MIDI Program Change number. |
| `16` | 1 | `PMCHAN` | `u8` (`0..15`, `0xFF`) | MIDI channel (`0..15`, `0xFF` = OMNI). |
| `17` | 1 | `POLYPH` | `u8` (`0..15`) | Polyphony limit (`value + 1` -> 1..16 voices). |
| `18` | 1 | `PRIORT` | `u8` (`0..3`) | Voice steal priority (`0`=Low, `1`=Normal, `2`=High, `3`=Hold). |
| `19` | 1 | `PLAYLO` | `u8` (`21..127`) | Program playable key range low. |
| `20` | 1 | `PLAYHI` | `u8` (`21..127`) | Program playable key range high. |
| `21` | 1 | `OSHIFT` | `i8` (`-50..+50`) | Program transpose / octave shift (semitones). |
| `22` | 1 | `OUTPUT` | `u8` (`0..7`, `0xFF`) | Individual output assignment (`0xFF` = OFF/Stereo only). |
| `23` | 1 | `STEREO` | `u8` (`0..99`) | Stereo bus output level. |
| `24` | 1 | `PANPOS` | `i8` (`-50..+50`) | Program stereo pan position (`-50` L .. `+50` R). |
| `25` | 1 | `PRLOUD` | `u8` (`0..99`) | Basic program loudness. |
| `26` | 1 | `V_LOUD` | `i8` (`-50..+50`) | Velocity -> Loudness modulation depth. |
| `27` | 1 | `K_LOUD` | `i8` (`-50..+50`) | Key -> Loudness modulation depth. |
| `28` | 1 | `P_LOUD` | `i8` (`-50..+50`) | Pressure (aftertouch) -> Loudness depth. |
| `29` | 1 | `PANRAT` | `u8` (`0..99`) | **LFO2 (Pan)** rate. |
| `30` | 1 | `PANDEP` | `u8` (`0..99`) | **LFO2 (Pan)** depth. |
| `31` | 1 | `PANDEL` | `u8` (`0..99`) | **LFO2 (Pan)** delay. |
| `32` | 1 | `K_PANP` | `i8` (`-50..+50`) | Key position -> Pan modulation. |
| `33` | 1 | `LFORAT` | `u8` (`0..99`) | **LFO1** rate. |
| `34` | 1 | `LFODEP` | `u8` (`0..99`) | **LFO1** fixed pitch depth. |
| `35` | 1 | `LFODEL` | `u8` (`0..99`) | **LFO1** delay. |
| `36` | 1 | `MWLDEP` | `u8` (`0..99`) | Modwheel -> LFO1 depth. |
| `37` | 1 | `PRLDEP` | `u8` (`0..99`) | Pressure (aftertouch) -> LFO1 depth. |
| `38` | 1 | `VELDEP` | `u8` (`0..99`) | Velocity -> LFO1 depth. |
| `39` | 1 | `B_PTCH` | `u8` (`0..12`) | Pitch bend wheel range up (semitones). |
| `40` | 1 | `P_PTCH` | `i8` (`-12..+12`) | Pressure (aftertouch) -> Pitch bend (semitones). |
| `41` | 1 | `KXFADE` | `u8` (`0`/`1`) | Keygroup positional crossfade (`0`=OFF, `1`=ON). |
| `42` | 1 | `GROUPS` | `u8` (`1..99`) | Total number of 150-byte keygroup records following this header. |
| `43` | 1 | `TPNUM` | `u8` | Temporary program number (internal). |
| `44..55` | 12 | `TONAL` | `i8[12]` | 12-note temperament fine tune (`-50..+50` cents per pitch class C..B). |
| `56` | 1 | `FXBUS` | `u8` | S1100 FX bus select (0 on S1000). |
| `57` | 1 | `B_MODE` | `u8` (`0`/`1`) | Pitch bend mode (`0`=Normal, `1`=Held notes only). |
| `58` | 1 | `STEREO_PAN` | `u8` | Reserved / stereo pan mode. |
| `59` | 1 | `LFO1DESYNC` | `u8` (`0`/`1`) | LFO1 desync (`0`=Sync/shared, `1`=Desync/per-voice). |
| `60..149` | 90 | `reserved` | `u8[90]` | S1100/S3000 extensions & padding to 150 bytes. |

---

### 2.5 S1000 150-Byte Keygroup Record (`KIDENT = 2`)

Located at `150 + kgIndex * 150` within a `.P` program file.

| Offset (Dec) | Size | Field | Type / Range | Description |
| :--- | :--- | :--- | :--- | :--- |
| `0` | 1 | `KIDENT` | `u8` (`2`) | Keygroup block identifier (must be `2`). |
| `1..2` | 2 | `NXTKG@` | `u16` LE | Internal RAM pointer to next keygroup (ignore on import). |
| `3` | 1 | `LONOTE` | `u8` (`21..127`) | Keygroup low MIDI note. |
| `4` | 1 | `HINOTE` | `u8` (`21..127`) | Keygroup high MIDI note. |
| `5..6` | 2 | `KGTUNO` | `i8` + `i8` | Keygroup tune offset: byte `5` = cents (`-50..+50`), byte `6` = semitones (`-50..+50`). |
| `7` | 1 | `FILFRQ` | `u8` (`0..99`) | Basic digital 18 dB/oct lowpass filter cutoff. |
| `8` | 1 | `K_FREQ` | `i8` (`-12..+12`) | Key -> Filter cutoff tracking (semitones/octave scale). |
| `9` | 1 | `V_FREQ` | `i8` (`-50..+50`) | Velocity -> Filter cutoff depth. |
| `10` | 1 | `P_FREQ` | `i8` (`-50..+50`) | Pressure (aftertouch) -> Filter cutoff depth. |
| `11` | 1 | `E_FREQ` | `i8` (`-50..+50`) | **ENV2** -> Filter cutoff depth. |
| `12` | 1 | `ATTAK1` | `u8` (`0..99`) | **ENV1 (VCA)** Attack. |
| `13` | 1 | `DECAY1` | `u8` (`0..99`) | **ENV1 (VCA)** Decay. |
| `14` | 1 | `SUSTN1` | `u8` (`0..99`) | **ENV1 (VCA)** Sustain. |
| `15` | 1 | `RELSE1` | `u8` (`0..99`) | **ENV1 (VCA)** Release. |
| `16` | 1 | `V_ATT1` | `i8` (`-50..+50`) | Velocity -> ENV1 Attack. |
| `17` | 1 | `V_REL1` | `i8` (`-50..+50`) | Velocity -> ENV1 Release. |
| `18` | 1 | `O_REL1` | `i8` (`-50..+50`) | Off-velocity -> ENV1 Release. |
| `19` | 1 | `K_DAR1` | `i8` (`-50..+50`) | Key -> ENV1 Decay & Release scaling. |
| `20..23` | 4 | `ENV2R1..R4` | `u8[4]` (`0..99`) | **ENV2** Rates 1–4 (Attack, Decay 1, Decay 2, Release). |
| `24..27` | 4 | `ENV2L1..L4` | `u8[4]` (`0..99`) | **ENV2** Levels 1–4 (Peak, Breakpoint, Sustain, End). |
| `28` | 1 | `V_ATT2` | `i8` (`-50..+50`) | Velocity -> ENV2 Rate 1. |
| `29` | 1 | `V_REL2` | `i8` (`-50..+50`) | Velocity -> ENV2 Rate 4. |
| `30` | 1 | `O_REL2` | `i8` (`-50..+50`) | Off-velocity -> ENV2 Rate 4. |
| `31` | 1 | `K_DAR2` | `i8` (`-50..+50`) | Key -> ENV2 Rate 2/4 scaling. |
| `32` | 1 | `V_ENV2` | `i8` (`-50..+50`) | Velocity -> ENV2 overall output level. |
| `33` | 1 | `E_PTCH` | `i8` (`-50..+50`) | **ENV2** -> Pitch modulation depth. |
| `34..57` | 24 | **Velocity Zone 1** | Zone struct | 24-byte zone record (see sub-table below). |
| `58..81` | 24 | **Velocity Zone 2** | Zone struct | 24-byte zone record. |
| `82..105` | 24 | **Velocity Zone 3** | Zone struct | 24-byte zone record. |
| `106..129` | 24 | **Velocity Zone 4** | Zone struct | 24-byte zone record. |
| `130` | 1 | `KBEAT` | `i8` (`-50..+50`) | Fixed-rate beat detune (Hz offset rather than proportional cents). |
| `131` | 1 | `AHOLD` | `u8` (`0`/`1`) | Hold attack until loop (`0`=OFF, `1`=ON). |
| `132..135` | 4 | `CP1..CP4` | `u8[4]` (`0`/`1`) | Per-zone Pitch Tracking (`0`=Track, `1`=Constant Pitch). |
| `136..139` | 4 | `VZOUT1..4` | `u8[4]` (`0..7`, `0xFF`) | Per-zone individual output offset. |
| `140..141` | 2 | `VSS` | `i16` LE | Velocity -> Sample start offset (`-9999..+9999` frames). |
| `142` | 1 | `VXFADE` | `u8` (`0`/`1`) | **Velocity crossfade** across overlapping zones (`0`=OFF, `1`=ON). |
| `143` | 1 | `LKXF` | `u8` | Left keygroup crossfade factor (internal). |
| `144` | 1 | `RKXF` | `u8` | Right keygroup crossfade factor (internal). |
| `145..149` | 5 | `reserved` | `u8[5]` | Padding to 150 bytes. |

#### Velocity Zone Sub-Structure (24 Bytes, at Keygroup Offsets `34`, `58`, `82`, `106`)

| Relative Offset | Size | Field | Type / Range | Description |
| :--- | :--- | :--- | :--- | :--- |
| `+0..11` | 12 | `SNAME` | AKAII | 12-character sample name (all spaces = unused zone). |
| `+12` | 1 | `LOVEL` | `u8` (`0..127`) | Zone velocity range low. |
| `+13` | 1 | `HIVEL` | `u8` (`0..127`) | Zone velocity range high. |
| `+14..15` | 2 | `VTUNO` | `i8` + `i8` | Zone fine (`+14`) & semitone (`+15`) tune offset. |
| `+16` | 1 | `VLOUD` | `i8` (`-50..+50`) | Zone loudness trim. |
| `+17` | 1 | `VFREQ` | `i8` (`-50..+50`) | Zone filter cutoff offset. |
| `+18` | 1 | `VPANO` | `i8` (`-50..+50`) | Zone stereo pan offset. |
| `+19` | 1 | `ZPLAY` | `u8` (`0..4`) | Playback mode: `0`=As Sample, `1`=Loop in release, `2`=Loop until release, `3`=No loop, `4`=Play to sample end. |
| `+20..23` | 4 | `reserved` | `u8[4]` | Internal sample header pointer / flags. |

---

## 3. DSP Architecture Delta: S950 vs S1000

| Subsystem | Akai S950 (Implemented in `Plugin/Source/S950/`) | Akai S1000 (Target Expansion) |
| :--- | :--- | :--- |
| **Sample Format** | 12-bit signed packed PCM, mono only | **16-bit signed LE linear PCM**, mono or linked stereo (`-L`/`-R` pairs) |
| **Sample Rates** | Variable 7.5 kHz – 48 kHz (bandwidth 3–19.2 kHz) | Fixed **44.1 kHz** (20 kHz BW) or **22.05 kHz** (10 kHz BW) |
| **Polyphony** | **8 voices** (`Engine::Polyphony = 8`) | **16 voices** (stereo pair consumes 2 voices or 1 stereo voice = 2 voice slots) |
| **Velocity Zones / Keygroup** | Max **2 mutually exclusive zones** split by `velocitySwitch` (0..128) | Max **4 overlapping velocity zones** (`LOVEL..HIVEL`) with optional linear/equal-power **`VXFADE`** |
| **Filter Topology** | **36 dB/oct (6-pole) analog switched-capacitor MF6CN-50** (`Butterworth`: 1 SVF + 2 biquads, optional saturation) | **18 dB/oct (3-pole) digital IIR lowpass** (1st-order LP + 2nd-order Butterworth biquad cascade; non-resonant, zero analog saturation) |
| **Filter Envelope** | **VCF ADSR** (4 stages, 0..99, bipolar `vcfAmount` -50..+50) | **ENV2: 4-Rate / 4-Level multi-stage envelope** (`R1..R4`, `L1..L4`), routable simultaneously to **Filter (`E_FREQ`)** and **Pitch (`E_PTCH`)**, with velocity-to-level (`V_ENV2`) and key-to-rate (`K_DAR2`) |
| **Amplitude Envelope** | **VCA ADSR** (with `velToAttack`, `velToRelease`, `velocityReleaseOn`) | **ENV1 ADSR** (with `V_ATT1`, `V_REL1`, `O_REL1` off-velocity release, `K_DAR1` key scaling, `AHOLD` attack hold) |
| **LFO Architecture** | Single **LFO** (sine, pitch-only on hardware; shared or per-voice desync) | **Dual LFOs**: **LFO1** (pitch/filter/amp, modwheel/pressure/velocity depth, sync/desync) + **LFO2** (dedicated stereo **Pan** LFO with rate/depth/delay) |
| **Stereo / Panning** | Hard output routing (`ALL`, `MONO 1..8`, `LEFT`, `RIGHT`); no continuous panpot | Continuous **stereo panpot** (`-50..+50`) at Program (`PANPOS`), Zone (`VPANO`), Key (`K_PANP`), and LFO2 (`PANDEP`) levels |
| **Looping** | 1 loop (`O` one-shot, `L` forward, `A` alternating) | Up to **8 loops** per sample with dwell times (`LDWELL`) + per-zone override (`ZPLAY`: As Sample, Loop in Rel, Loop until Rel, No Loop, Play to End) |
| **Pitch Modulation** | Note-on `WARP` (exponential pitch bend) | `ENV2 -> Pitch` (`E_PTCH`), `KBEAT` fixed-Hz beat detune, `P_PTCH` aftertouch pitch, `TONAL` 12-note temperament table |
| **Timestretch** | S950 EDIT SAMPLE p. 14 (`ratio`, `D-time`) | S1000 v4.4 `CYCLIC` / `INTELL` (already in `Headless/TimeStretch.h`) |

### Key S1000 DSP Design Notes
1. **18 dB/oct Digital IIR Lowpass (`Filter18dB`):** Implement as a 3rd-order Butterworth digital lowpass: one bilinear 1-pole section ($H_1(z)$) cascaded with one 2nd-order biquad ($Q = 1.0$, matching the exact 3rd-order Butterworth pole placement at $60^\circ$). Non-resonant natively (`resonance == 0`), zero `tanh` saturation, retuned every 32-sample control block to match `Voice::ControlBlock`.
2. **ENV2 4-Rate / 4-Level State Machine:** Stages: `0 -> L1` at rate `R1`, `L1 -> L2` at rate `R2`, `L2 -> L3` at rate `R3` (holds at `L3` while key is held), and on Note-Off `current -> L4` at rate `R4`. Output is bipolar-scaled by `E_FREQ` (filter octaves) and `E_PTCH` (pitch semitones), modulated by `V_ENV2`.
3. **4-Zone Velocity Crossfade (`VXFADE`):** When `VXFADE == 1` and multiple zones within the same keygroup match `(note, velocity)`, compute overlap bounds `[ovLo, ovHi]` between adjacent overlapping zones and apply linear/cosine crossfade gain $g(v) \in [0, 1]$ across `[ovLo, ovHi]` (matching the S1000's overlap fade rule) rather than playing all overlapping zones at 0 dB.

---

## 4. Atlantis Codebase Audit: S1000-Ready vs New Modules

| File | Current State | S1000 Readiness | Required Action |
| :--- | :--- | :--- | :--- |
| `docs/ir/akai-s-series-capabilities.json` | Defines `model_profiles.s1000` (40×8/240×64 LCD, F1–F8, 16 voices, 16-bit stereo, 4 zones, 18 dB LP) and 6 `S1000_EXTENSIONS` entries. | **85% Ready** | Update capability statuses from `planned` -> `supported` as phases land; add IR paths for `env2`, `lfo2`, `pan`, `zplay`, `vxfade`, and `loops[]`. |
| `Headless/TimeStretch.h` | Implements S1000 v4.4 ROM `CYCLIC` + `INTELL` SAD lag search. | **100% Ready** | Extend helper wrapper for stereo `-L`/`-R` linked buffer stretching (phase-locked lag search on L+R mono sum). |
| `Headless/InputStage.h` | Configurable `bit_depth` (2..24), `sample_rate_hz` (7.5–48 kHz), anti-alias filter, preamp clip. | **95% Ready** | Default S1000 preset to `bit_depth = 16`, `sample_rate_hz = 44100` (or `22050`), bypass 12-bit grit unless enabled. |
| `Headless/ProgramLoader.h` | Already branches on `out.model == "s1000"` (L597) to emit up to 4 velocity zones (`velocity_low`/`velocity_high`). | **45% Ready** | Parse S1000 fields (`hardware.filter_topology`, `samples[].channels`, `samples[].loops[]`, `program.lfo2_pan`, `keygroup.env2`, `keygroup.velocity_crossfade`, `zone.pan`, `zone.play_mode`); update `serializeProgramV2` so it preserves `model: "s1000"` instead of hardcoding `"s950"`. |
| `Plugin/Source/S950/Patch.h` | `Sound` is mono (`std::vector<float> audio`), single loop. `KeygroupPatch` lacks ENV2, LFO2, pan, `VXFADE`, `ZPLAY`, `KBEAT`. | **Needs Extension** | Add optional right-channel buffer `audioR` (empty = mono), multi-loop table `std::vector<Loop>` on `Sound`, and an `S1000Params` sub-struct (or `ModelKind` enum) on `KeygroupPatch` / `Patch` so S950 defaults stay zero-cost and bit-identical. |
| `Plugin/Source/S950/Filter.h` | 6-pole 36 dB/oct `Butterworth` only. | **Needs New Class** | Add `Filter18dB` (3-pole 18 dB/oct digital Butterworth IIR) alongside `Butterworth`, selected by `Patch::filterTopology`. |
| `Plugin/Source/S950/Voice.h` & `Engine.h` | Hardcoded `Polyphony = 8`, single LFO, ADSR VCF, mono `Sound` read, hard L/R port gains. | **Needs Extension** | Expand voice pool to `MaxPolyphony = 16` (default `voiceLimit = 8` for S950, `16` for S1000); add `Env2` 4-rate/4-level generator, `Lfo2` pan modulator, continuous stereo pan law, stereo `audioR` readout, and `VXFADE` gain in `Engine::startNote`. Keep S950 mode bit-identical to `Tests/ConformanceCheck.cpp`. |
| `Plugin/Source/S950/Disk.h` & `.cpp` | Strictly S900/S950 800K/1600K floppy (1 KB blocks, ASCII 10-char, 60B sample header, 12-bit packed PCM, 70B keygroup). | **0% Ready (S950-only)** | Create new **`Plugin/Source/S1000/Disk.h` & `Disk.cpp`** (`s1000::Disk`) supporting S1000 floppies (`.img`/`.hfe`), SCSI HD images (`.hda`/`.img`), and CD-ROM `.iso`/`.bin` images, plus `buildPatch()` targeting Atlantis `PatchPtr`. |
| `Plugin/Source/PluginProcessor.h` | Holds one `s950::Disk` and `s950::Engine` (8 voices). | **Partial** | Add `std::unique_ptr<s1000::Disk>` (or polymorphic `AkaiMedia`), partition/volume selector API for S1000 HD/ISO, and `activeModelName` switching between `"s950"` and `"s1000"`. |
| `Plugin/Source/PluginEditor.h` | Hardcoded 40×2 text LCD + S950 numbered quick-ref chart faceplate. | **S950-only** | Add S1000 faceplate renderer (`40×8` / `240×64` graphic LCD, `F1..F8` softkey bar, waveform/ENV2 canvas, Partition/Volume browser) toggled by `processor.getActiveModelName()`. |

---

## 5. IR v2 Schema Delta (S1000 Additions)

All additions are **strictly additive and backward-compatible** with existing S950 IR v2 documents:

```json
{
  "schema_version": "2.1.0",
  "model": "s1000",
  "hardware": {
    "sample_rate_hz": 44100,
    "bit_depth": 16,
    "polyphony": 16,
    "filter_topology": "digital_18db_lowpass"
  },
  "samples": [
    {
      "id": "PIANO_C3",
      "name": "PIANO C3",
      "channels": "stereo",
      "source": { "type": "file", "uri": "piano_c3_L.wav", "uri_right": "piano_c3_R.wav" },
      "bandwidth_mode": "20khz",
      "play_type": "loop_in_release",
      "loops": [
        { "end_frame": 44100, "length_frames": 22050, "length_frac": 0, "dwell_ms": 9999 }
      ]
    }
  ],
  "program": {
    "name": "GRAND PIANO ",
    "polyphony": 16,
    "priority": "normal",
    "stereo_level": 99,
    "pan": 0,
    "loudness": 99,
    "lfo1": { "rate": 50, "depth": 0, "delay": 0, "desync": true, "modwheel_depth": 30, "pressure_depth": 0, "vel_depth": 0 },
    "lfo2_pan": { "rate": 0, "depth": 0, "delay": 0, "key_to_pan": 0 },
    "temperament_cents": [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0],
    "keygroups": [
      {
        "low_key": 21,
        "high_key": 127,
        "velocity_crossfade": true,
        "beat_detune": 0,
        "attack_hold": false,
        "vel_to_sample_start": 0,
        "env1": { "attack": 0, "decay": 30, "sustain": 99, "release": 25, "vel_to_attack": 0, "vel_to_release": 0, "off_vel_to_release": 0, "key_to_dr": 0 },
        "env2": { "rates": [0, 50, 50, 45], "levels": [99, 70, 40, 0], "vel_to_rate1": 0, "vel_to_rate4": 0, "key_to_dr": 0, "vel_to_level": 0, "to_filter": 30, "to_pitch": 0 },
        "zones": [
          { "sample_id": "PIANO_C3", "velocity_low": 0, "velocity_high": 79, "transpose_semitones": 0, "fine_cents": 0, "loudness": 0, "filter": 0, "pan": -10, "play_mode": "as_sample", "constant_pitch": false }
        ]
      }
    ]
  }
}
```

---

## 6. Phased Milestone Plan

### Phase 1: S1000 Disk, Hard Disk & CD-ROM ISO Loader
* **Deliverables:**
  1. `Plugin/Source/S1000/Akaii.h`: AKAII <-> ASCII codec.
  2. `Plugin/Source/S1000/Disk.h` & `Disk.cpp`: Auto-detect & parse S1000 DD/HD floppy (`.img`/`.hfe` via existing `Hfe.cpp`), SCSI HD (`.hda`/`.img`), and CD-ROM `.iso`/`.bin` (8 KB blocks, Partition Table `0x4500`, Volume Directory `0x00CA`, 16-bit FAT `0x070A`).
  3. Binary parsers for 150-byte Sample Header (16-bit LE PCM + stereo `-L`/`-R` auto-pairing + 8-loop table), 150-byte Program Header, and 150-byte Keygroup Record (4 × 24-byte zones).
  4. Headless CLI subcommand (`s1000-inspect` / `s1000-export-ir`) to dump any S1000 disk/ISO volume into IR v2.1 JSON + WAVs for deterministic golden-file unit tests.
* **Verification Gate:** Unit tests verifying AKAII codec, FAT cycle protection, 150-byte struct field offsets, stereo `-L`/`-R` pairing, and zero regressions on existing S950 floppy tests.

### Phase 2: 16-Bit Stereo 4-Zone 16-Voice S1000 DSP Engine
* **Deliverables:**
  1. `Filter18dB` (3-pole 18 dB/oct digital Butterworth lowpass) in `Plugin/Source/S950/Filter.h` (or `Plugin/Source/S1000/Filter18dB.h`).
  2. `Env2` 4-rate/4-level envelope generator (routed to filter & pitch) + `Lfo2` stereo pan LFO.
  3. Engine & Voice expansion to `MaxPolyphony = 16`, stereo `Sound::audioR` playback, continuous stereo pan law (`PANPOS + VPANO + K_PANP + LFO2`), and 4-zone `VXFADE` crossfade gain.
  4. Full IR v2.1 load & `serializeProgramV2` round-trip in `Headless/ProgramLoader.h` (shared by both Headless CLI and `PluginProcessor`).
* **Verification Gate:** Existing `Tests/ConformanceCheck.cpp` passes bit-identically for S950; new `Tests/S1000DspCheck.cpp` validates 18 dB/oct filter slope (-18.0 dB/oct ± 0.5 dB), 16-voice polyphony, 4-zone `VXFADE` power continuity, ENV2 4-stage trajectory, and stereo L/R phase alignment.

### Phase 3: 40×8 / 240×64 Graphic LCD S1000 UI
* **Deliverables:**
  1. Model switcher (`S950` / `S1000`) in `PluginProcessor` & `PluginEditor` (auto-switches on loading an S1000 disk/ISO or IR v2 `"model": "s1000"` JSON).
  2. Flat-vector S1000 faceplate in `PluginEditor` matching Atlantis V1/V2 themes: **240×64 / 40×8 graphic LCD**, **F1–F8 softkey tab bar** (`SINGLE`, `EDIT PROG`, `EDIT SMPL`, `LOAD`, `SAVE`), interactive 4-zone velocity matrix, live waveform + loop marker canvas, and ENV2 4-rate/4-level graph.
  3. Partition/Volume/Program browser drawer for S1000 SCSI HD and CD-ROM ISO libraries.
* **Verification Gate:** AU/VST3/Standalone build + `auval` pass, live load of S1000 CD-ROM ISO & IR v2.1 program, and verified round-trip state save/restore in DAW host.
