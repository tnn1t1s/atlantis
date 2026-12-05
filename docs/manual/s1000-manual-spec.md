# Akai S1000 Operator's Manual (v2.0) — Complete Control & UI Specification

**Authoritative Source:** Akai S1000 Series Software Version 2.0 Manual (`akais1000ownersmanualv2.0_djvu.txt`, `akais1000ownersmanualv2.0.pdf`, dated 89/11)  
**Machine-Readable Companion:** `s1000-control-map.json`

---

## 1. Hardware Architecture & Front-Panel Controls

### Core Specifications (Manual pp. 7–8, 81–82)
- **Models:** `S1000` (standard floppy), `S1000HD` (integral 40 MB SCSI hard disk), `S1000PB` (playback-only; no recording/editing hardware, `CURSOR`/`DATA` rotary knobs replaced by `<=`/`=>` button pairs, front-panel headphones jack)
- **Audio Engine:** **16-bit linear** sampling, **16-voice polyphony**, 24-bit VLSI pitch interpolation (32 octaves, 1-cent steps)
- **Sampling Rates / Bandwidth:** **44.1 kHz** (20 Hz – 20 kHz) and **22.05 kHz** (20 Hz – 10 kHz); up to **48 kHz** via optional `IB-104` digital interface
- **Memory:** **2 MB** standard (23.76 s mono / 11.88 s stereo @ 44.1 kHz; 47.52 s mono / 23.76 s stereo @ 22.05 kHz); expandable to **8 MB** via `EXM005` 2 MB boards
- **Capacity:** Up to **200 samples**, **100 programs**, or **400** combined objects (samples + programs + keygroups); **99 keygroups** per program; **4 velocity zones** per keygroup; **8 loops** per sample
- **Filter & Envelopes:** **-18 dB/octave digital moving low-pass filter** (non-resonant) + **2 digital ADSR envelope generators** (`ENV-1` amplitude, `ENV-2` filter/pitch) per keygroup
- **Naming:** Up to **12 uppercase characters** for mono samples; **10 characters** for stereo samples (`-L` and `-R` auto-appended by OS)
- **Form Factor:** 3U EIA rack mount (483 × 133 × 425 mm, 9.5 kg)

### Physical Front-Panel Controls (Manual pp. 13–21)
1. **POWER** switch & **3.5" Floppy Disk Drive** (vertical slot, label facing right; MF2DD 1 MB / 796 blocks, MF2HD 2 MB / 1595 blocks).
2. **40×8 Backlit Graphic LCD** (`240×64` pixels, white-on-blue; *note: p. 81 contains a print typo "240 x 640"*) with **LCD CONTRAST** knob at bottom-right.
   - Bottom row displays up to 8 dynamic softkey legends with 3 visual states:
     * **Selected** (white on blue): currently active sub-page
     * **Function** (blue on white): switches to another sub-page
     * **Action** (white on blue, boxed): executes an in-page command (`GO`, `CUT`, `FIND`, `X-FD`, `REV`)
3. **8 Softkeys (`F1`–`F8`)** directly underneath the LCD bottom line.
4. **8 Mode Select Buttons (with LEDs)** along the bottom row beneath the softkeys:
   - `SELECT PROG` · `EDIT SAMPLE` *(or `SELECT SAMPLE` on S1000PB)* · `EDIT PROG` · `MIDI` · `DISK` · `MASTER TUNE` · `DRUM` · `OPTION` *(unimplemented in v2.0)*
   - *Note:* There is **no** separate `REC` front-panel button — recording is entered via `EDIT SAMPLE` → `REC1` / `REC2`.
5. **Dual Rotary Encoders:**
   - **`CURSOR` knob:** moves reversed-box highlight across editable fields and **digit-by-digit** across large numbers for decade-scaled editing.
   - **`DATA` knob:** increments/decrements the highlighted field or rightmost highlighted digit (immediately committed to RAM).
6. **Numeric Keypad (`0–9`, `+/<`, `-/>`) & Utility Buttons:**
   - `+/<` and `-/>`: shift cursor left/right inside numbers, backspace/space in `NAME` letter mode, `+`/`-` in number mode, and add/remove keygroups in `KGRP`.
   - **`MARK` & `JUMP`** (grey buttons): bookmark and toggle back/forth between any two pages/fields (`#` and `.` in number mode).
   - **`NAME`**: toggles front-panel buttons between primary/numeric functions and uppercase letters `A–Z` printed as secondary legends (e.g. `F1/A`, `F2/B`, `DISK/M`, `2/X`, `9/S`).
   - **`ENT/PLAY`**: confirms names/selections or auditions active sample/program using `MIDI TRAN` test note (default `C3`, velocity `127`).
7. **Audio Controls & Inputs (not on S1000PB):**
   - `MAIN VOLUME` rotary knob (controls `LEFT/MONO`, `RIGHT`, and `HEADPHONES`).
   - `REC GAIN` 3-position slider (`LOW` -18 dBm, `MID` -38 dBm, `HIGH` -58 dBm) & `REC LEVEL` rotary knob.
   - `REC IN` stereo inputs: 2× balanced XLR-31F + 2× unbalanced 1/4" phone (inserting 1/4" disables XLR).

*Rear Panel I/O (pp. 22–23, 81):* `STEREO OUT` (`LEFT/MONO`, `RIGHT`), 8× `ASSIGNABLE OUTS` (`CH1`–`CH8`), mono `EFFECT SEND` + stereo `EFFECT RETURNS (L, R)`, `FOOT SW` (recording start), `HEADPHONES OUT` (rear on S1000/HD, front on S1000PB), `MIDI IN / OUT / THRU`, optional `IB-103` SCSI / `IB-102` Atari HD / `IB-104` AES-EBU optical & coaxial digital I/O.

---

## 2. Complete Akai S1000 Mode & Softkey Tree

### `SELECT PROG` (pp. 26–31)
| Softkey | Page | Key Parameters & Actions |
|---|---|---|
| `SLCT` | Select Program | Program list (`1..128`); `*` marks active program. **Multiple programs may share the same number** for simultaneous multi-timbral/split recall; sustained notes continue across Program Changes. |
| `RNUM` | Renumber | Reassign program number `1..128` + `GO` (auto-sorts list). |
| `RESP` | Play Response | Instant live overrides: `MIDI channel` (`OM`/`1..16`), `polyphony` (`1..16`), `priority` (`LOW`/`NORM`/`HIGH`/`HOLD`), `keyrange`, `octave shift` (`±2`), `mono output` (`OFF`/`1..8`), `effect output` (`ON`/`OFF`), `stereo level` (`00..99`), `pan position` (`L50..MID..R50`), `basic loudness` (`00..99`). |
| `DEL` | Delete | `PROG` (single), `PNUM` (all sharing program number), `ALL!` (leaves `TEST PROGRAM`). |
| `DISK` (`F5`) | Quick Load | `P+S` (load program + samples), `VOL` (wipe RAM & load entire disk volume). |

### `EDIT SAMPLE` (pp. 32–48; `SELECT SAMPLE` on S1000PB pp. 49–50)
| Softkey | Page | Key Parameters & Actions |
|---|---|---|
| `SLCT` | Sample Select | Sample name (12-char mono / 10-char stereo `-L`/`-R`, default `NEW SAMPLE`), `monitoring program` (`MONITOR` or program); actions `COPY`, `REN`, `DEL`; child pages `REC1`, `REC2`, `ED.1`, `ED.2`. |
| `REC1` | Record Setup | `mode` (`MONO`/`STEREO`), `(V)iew` (`LEFT`/`RIGHT`), `start` (`INPUT LEVEL`/`MIDI NOTE`/`FOOTSWITCH`), `monitor` (`OFF`/`ON`/`AUTO`), `bandwidth` (`10kHz` = 22.05 kHz / `20kHz` = 44.1 kHz), `orig. pitch` (def `C_3`), `record tim` (`0.01 s` precision); child `DIGI` (IB-104 up to 48 kHz). |
| `REC2` | Record Arm & PPM | Trigger level (def `-20dB`), live graphic PPM (`METR`/`MOFF`), `ARM` → `GO` / `EXIT`, live dB-vs-time waveform plot. |
| `ED.1` (`TRIM`) | Graphic Trim | Linked `STEREO`/`MONO` mode, `start` & `end` (1-sample precision), graphic waveform with `ZIN`/`ZOUT`, `>`/`<` view toggle, destructive `CUT`. |
| `LOOP` | 8-Loop Editor | Whole-sample overview + zoomed splice-join window; up to **8 loops** (`LOOP 1..8`), `time` (`0`=OFF, `1..9999 mS`, `≥10s`=HOLD), `at:` (loop jump-back point), `lgth:` (loop length), `Xfd:` (crossfade samples); actions `FIND` (autoloop), `X-FD` (destructive crossfade). |
| `JOIN` | Join / Splice / Mix | Sources `A` + `B` → `J`, `first`/`last` bounds, `X-fade over`, `scale` (up to `+25dB`); actions `A->J` (extract), `SPLI` (splice), `MIX` (mix). |
| `ED.2` (`PARA`) | Parameters & Reverse | `orig. pitch`, `fine tune` (semitones/cents), playback mode (`LOOP IN RELEASE`, `LOOP UNTIL RELEASE`, `NO LOOPING`, `PLAY TO SAMPLE END`), `loop tune offset` (`±50` cents on first HOLD loop), `REV` (in-place reverse). |
| `TIME` | Time-Stretch | From `ED.2`: `stretch zone` (`from`/`to`), `stretch mode` (`CYCLIC` fixed cycle + `Cycle length` + `autC` + `ZONE` preview; or `INTELL` adaptive + `quality` `01..99` + `width` `01..99`), stretch factor **`25%` – `2000%`**, `GO` (hold `F8` to abort), `PLAY`. |
| `RATE` | Resample | From `ED.2`/`TIME`: `new sample rate` (def half original), `filter` (`Filter 1..4`, `autoF`), preset softkeys `3/4` (-5 st) and `2/3` (-7 st), `GO`, `PLAY`. |

### `EDIT PROG` (pp. 51–63)
*Shortcut:* Hold `EDIT PROG` + press any MIDI key to select/cycle keygroups covering that key.

| Softkey | Scope | Key Parameters & Ranges |
|---|---|---|
| `SLCT` | Program | Select program; `COPY`, `REN`, `DEL`; child pages `KGRP`, `MIDI`, `OUT`, `PTCH`. |
| `KGRP` | Program | Active keygroup (`1..99`), keygroup count (`+/<`, `-/>` only), `ONE`/`ALL` edit scope, `overlapping group CROSSFADE` (`ON`/`OFF`), `note-on sample COHERENCE` (`ON`/`OFF`). |
| `SPAN` | Keygroup | 4 graphic keyboard span bars, `LOW`/`HIGH` keyspan (toggle note name/number via `SPAN`), `TUNE` (st/cents), `BEAT` (fixed Hz chorus detune offset). |
| `FILT` | Keygroup | **-18 dB/oct digital LPF** (non-resonant): `cutoff` (`00..99`), `key follow` (`-24..+24`), `velocity > freq` (`-99..+99`), `pressure > freq` (`-50..+50`), `envelope-2 > freq` (`-50..+50`), `vel> loud offset` (`-50..+50`), `env-2 >pitch` (`-50..+50`). |
| `ENV-1` | Keygroup | Amplitude ADSR (`00..99`) with graphic curve + `vel.> Att`, `vel.> Rel`, `off vel.> Rel` (Note-Off vel), `key >DEC&REL` (all `-50..+50`), `attack hold` (`ON`/`OFF`). |
| `ENV2` | Keygroup | Filter/Pitch ADSR (`00..99`) — identical to `ENV-1` in v2.0 except `attack hold` is replaced by `vel.>env.out` (`-50..+50`). *(Multi-stage rate/level L1–L4/R1–R4 was added in later OS 3.x / S1100+.)* |
| `SMP1` | Keygroup | **4 velocity zones per keygroup**: `xfd` (velocity crossfade `ON`/`OFF`), Zone 1–4 sample name (default `SINE`; factory `SQUARE`, `SAWTOOTH`, `PULSE`), `v-lo` / `v-hi` (`0..127`), `CONST`/`TRACK`. |
| `SMP2` | Keygroup | Per-zone `sem.cnt` (tune), `loud` (`-50..+50`), `filt` (relative cutoff), `pan` (`L50..MID..R50`), `out` (offset `0..+7` wrapping mod 8 around program `mono out`), playback override (`AS SAMPLE`, `LP in R`, `LP til R`, `NO LOOPS`, `TO END`). |
| `SMP3` | Keygroup | From `SMP2`: per-zone `vel > start` (`-9999..+9999` samples). |
| `MIDI` | Program | Program number (`1..128`), `MIDI channel` (`OMN`/`1..16`), `polyphony` (`1..16`), `PRIORITY` (`LOW`/`NORM`/`HIGH`/`HOLD`), `reassignment` (`OLDEST`/`QUIETEST`), `keyboard range`, `octave shift` (`±2`). |
| `OUT` | Program | `loudness` (`00..99`), `vel>loud`, `key>loud`, `prs>loud` (`-50..+50`), `mono out` (`OFF`/`1..8`), `efct out` (`ON`/`OFF`), `ster.lev` (`00..99`), `ster.pan` (`L50..MID..R50`), `key>pan` (`-50..+50`), **Pan LFO** (`speed`, `depth`, `delay` `00..99`, `modwhl` CC01 `-50..+50`). |
| `PTCH` | Program | **Pitch LFO** (`speed`, `depth`, `delay` `00..99` + `key` mod for each; `modwheel`, `pressure`, `velocity` → depth `00..99`), `bendwheel` (`0..12` st), `pressure > pitch` (`-12..+12` st), `tuning` (`±50` st), `LFO desync` (`ON`/`OFF`). |

### `MIDI` (pp. 64–68, 82)
- **`BASIC MIDI`:** `program select enable` (`ON`/`OFF`), Program Change channel (`1..16`), Program Change `OMNI` (`ON`/`OFF`), active program number, `OMNI override for play input` (`ON`/`OFF`).
- **`FILT`:** 16-channel × 4-row filter matrix (`ON`, `WHLS`, `PRES`, `LOUD` [CC07]) + `all` column (`+`/`-`).
- **`PPMs`:** 16-channel real-time graphic MIDI Note-On velocity bar meters.
- **`RCVE`:** Incoming MIDI event monitor with channel filter (`OMNI` / `1..16`).
- **`TRAN`:** Test note transmit (`channel`, `key` def `C3`, `velocity` def `127`, `SEND ON`/`OFF`) — also defines `ENT/PLAY` audition note.
- **`DUMP`:** SysEx/SDS bulk dump (`STANDARD` MIDI SDS or `S1000` superset; `ALL PROGRAMS`, `ALL SAMPLES`, `SINGLE PROGRAM`, `SINGLE SAMPLE`, `DRUM SETTINGS`).
- **`SCSI`:** Bulk data transfer over `IB-103` SCSI bus (IDs `0..7`).
- **`KBD`:** S1000KB-only (inactive on rack models).

### `DISK` (pp. 69–76)
- **Media:** `FLOPPYH` (1595 blocks), `FLOPPYL` (796 blocks), `HARD` (up to 510 MB formatted in `30`/`40`/`50`/`60 MB` partitions `A, B, C…`, up to 128 volumes/partition, 64 files/volume). *(SCSI CD-ROM support was added in later OS updates beyond v2.0.)*
- **S900/S950 Compatibility:** Read-only auto-conversion of 12-bit S900 samples (`9` badge, `"unscrambling S900 sample"` → 16-bit) and programs (`*` badge).
- **Softkeys:**
  - `LOAD`: `CLR` (wipe+load) / `GO` (merge-load) across `ENTIRE VOLUME`, `ALL PROGS+SAMPLES`, `ALL PROGRAMS ONLY`, `ALL SAMPLES`, `CURSOR PROG+SAMPS`, `CURSOR ITEM ONLY`, `OPERATING SYSTEM`.
  - `SAVE`: `WIPE` / `GO` (multi-disk spanning supported).
  - `REN`: rename `VOL` or `FILE`, plus `vol load number` (`OFF` / `1..128`) for MIDI Program Change auto-loading of hard disk volumes.
  - `DEL`: delete item, all programs, all samples, entire volume, or OS.
  - `HDSK`: SCSI/Atari IDs (`0..7`), `BACK` (`IB-104` DAT backup/restore at 44.1/48 kHz), `PARK` (park hard disk heads).
  - `FORM`: `HIGH`/`LOW` floppy format; `FORM`/`ARR`/`SKIP` hard disk partition & format.

### `MASTER TUNE` (pp. 77–78)
- **Main (`TUNE`):** Global transpose (`±9` st via `CURSOR` knob), fine tune (`±50` cents via `DATA` knob), output `ON`/`OFF` softkeys.
- **`TEMP`:** Per-program 12-note user temperament (`±25` cents per pitch class `C..B`).
- **`SOFT`:** Global Soft Pedal (MIDI CC 67) response: volume reduction (`0..99`) and attack stretch (`0..99`).

### `DRUM` (pp. 79–80) & `OPTION` (pp. 21, 80)
- **`DRUM` (`EDIT` / `CONT`):** Programs 1 or 2 external Akai ME-35T trigger units (`ALL` or inputs `1..8`, `chan` `1..16`, `note` `C0..G8`, `sensitivity` `0..99`, `trigger` `0..99` + bar graph, `capture`/`recovery` `0..20 mS`, `on-time` `0..999 mS`, `v-curve` `1..8`; `CONT` sets `operation`, SysEx ch, `MIDI THRU`).
- **`OPTION`:** Unimplemented in OS v2.0.
