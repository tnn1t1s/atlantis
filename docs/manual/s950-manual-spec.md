# Akai S950 Owner's Manual — Complete Control & UI Specification

**Authoritative Source:** Akai S950 MIDI Digital Sampler Owner's Manual OCR (`S950ownersmanual_djvu.txt`)  
**Machine-Readable Companion:** `s950-control-map.json`

---

## 1. Hardware Architecture & Front-Panel Controls

### Core Specifications (Manual pp. 6, 74–75)
- **Audio Engine:** 12-bit sampling / 16-bit processing; **8-voice polyphony**
- **Sampling Rate / Bandwidth:** Continuously variable **7.5 kHz – 48.0 kHz** sampling rate (**3.0 kHz – 19.2 kHz** audio bandwidth; REC screen prints `3000Hz to 19,000Hz`)
- **Memory:** **750 KB** base RAM (9.89 s at full bandwidth to 63.3 s at min bandwidth); expandable to **2.25 MB** via up to 2× `EXM006` boards (~30 s full bandwidth / >3 min min bandwidth)
- **Capacity:** Up to **99 samples**; **99 programs** (p. 74 specs; p. 6 overview mentions 198 programs)
- **Naming:** Up to **10 uppercase characters** (`A–Z`, `0–9`, `#`, `+`, `-`, space)
- **Storage:** 3.5" DD/HD floppy drive (reads S900, S950, and S1000 disks); optional `IB105` Atari/Supra hard disk & CD/DAT digital interface
- **Form Factor:** 3U EIA rack mount (482.6 × 132.6 × 410 mm, 10.8 kg)

### Physical Front-Panel Controls (Manual pp. 5, 9–10, 13, 15, 18)
1. **POWER** switch (far left) & **CONTRAST** rotary knob (left of LCD).
2. **40×2 Character Backlit LCD** with flashing field cursor, plus red **MIDI RECEIVE** LED to its right.
3. **8 Mode Select Buttons** directly underneath the LCD (left to right):
   - `PLAY` (LED) · `REC` (LED) · `EDIT SAMPLE` (LED) · `EDIT PROGRAM` (LED) · `MIDI` (LED) · `UTILITY` (LED) · `DISK` (LED) · `MASTER TUNE` (no LED)
   - *LED Behavior:* Active mode LED flashes; remains solid during long operations (e.g., Timestretch); **all** red mode LEDs flash on `OOPS!` error banners.
4. **3-Column Quick-Reference Silkscreen Chart** directly below the mode buttons summarizing common numbered pages in `EDIT SAMPLE`, `EDIT PROGRAM`, and `DISK` for 2-digit direct page entry.
5. **Blue Numeric Keypad (`0–9`)** + **Cursor / Entry Block**:
   - `CURSOR <`, `CURSOR >`, `PAGE UP`, `PAGE DOWN`
   - `ON (+)` / `OFF (-)` (boolean toggles, +/- signs, copy/delete keygroups)
   - `LETTER` (typewriter naming mode), `SPACE` (inserts space in naming mode; **outside naming mode acts as a 2-position bookmark toggle** jumping between the last two edited pages, p. 10)
   - `ENT` (enter/confirm/execute) and `PB` (playback audition without MIDI keyboard; triggers configured `MIDI p. 02` note and sends it to MIDI OUT)
6. **Large Grey `CONTROL` Jog Wheel** (scrolls programs, pages, names, alphabet, numeric values, REC threshold, and Master Tune).
7. **Audio Controls & Front Jacks:** `REC LEVEL` knob, `MONITOR LEVEL` (`MONITOR`) knob, `OUTPUT (MIX / PHONES)` knob *(faceplate silkscreen)*; `MIC`, `LINE`, `REC/PB` footswitch trigger jack, and `HEADPHONES` jack *(faceplate silkscreen)*.
8. **3.5" Floppy Disk Drive** with push-tab eject and red activity LED.

*Rear Panel I/O (pp. 4, 6, 46, 69, 74):* `MIX OUT` (all 8 voices + input monitor), `LEFT` (voices 1–4), `RIGHT` (voices 5–8), 8 monophonic `INDIVIDUAL OUTPUTS (1–8)`, `MIDI IN / OUT / THRU`, `RS232` multipin port, optional `IB105` HD & CD/DAT digital optical/phono.

---

## 2. Exact 40×2 LCD Idioms

The real S950's 40×2 LCD follows strict, consistent layout conventions across all modes:

| Idiom | Example | Meaning |
|---|---|---|
| **Page Prefix** | `>06 START POINT ...` | Top-left `>NN` shows current page. When cursor flashes on `NN`, typing 2 digits on the blue keypad or turning `CONTROL` jumps directly to that page. |
| **Keygroup Context** | `#KG#` / `ALL` on line 2 | On `EDIT PROGRAM` pages `04`–`17`, bottom-left shows active keygroup (`KG1`, `KG2`, …, or `ALL` for simultaneous global editing). |
| **Inline Enum** | `One shot (1), Looping (2), Alternating (3) #` | Digit in parentheses is entered directly on the keypad or via `CONTROL`. |
| **Execute Trigger** | `(ENT)` or `#Do_` or `#Execute` | Cursor onto field and press `ENT` to run calculation/destructive action. |
| **RAM / Disk Telemetry** | `Mem 0%` · `Vol 76%` | Right-aligned memory or disk volume fill percentage. |
| **Bar-Graph Meter** | `[bars] T ......` | Line 2 real-time input meter (`REC` & `UTILITY p. 04`). `T` = trigger threshold (changes to `#` while recording); right-hand dots = overload. |
| **Error Alert** | `OOPS! Disk not mounted` | Accompanied by all red mode LEDs flashing. |

### Representative Exact 40×2 Screens (Verbatim from Manual)

```text
EDIT SAMPLE p. 03 (p. 22)
>03 Loudness  Nom pitch  Fine pitch
       +00       C3 60       +00

EDIT SAMPLE p. 08 (p. 26)
>08 LOOP LENGTH  Coarse  Fine  AUTO
    (# - #,###)   *,***       (ENT)

EDIT SAMPLE p. 14 (p. 30)
>14 STRETCH New name NEW SAMPLE   200%
    D-time 1000 Auto D_ Mon1/Pol2 2 Do_

EDIT PROGRAM p. 05 (p. 36)
>05 Soft sample TONE          at C3 60
KG1 Low key C0 24     Hi key G8 127

EDIT PROGRAM p. 09 (p. 37)
>09 VCF  Attk  Dcay  Sstain  Rlse  Amnt
KG1       20    20     20     20    +00

EDIT PROGRAM p. 10 (p. 38)
>10 ENV  Attack  Decay  Sustain  Release
KG1        00      80      90       30

EDIT PROGRAM p. 11 (p. 39)
>11 VLCTY Loudness 30    Attack 00
KG1 SENS  Filter 10  OFF Release +00

EDIT PROGRAM p. 13 (p. 40)
>13 LFO  Depth  Rate  Delay  Desync
KG1        00    42     64     ON

MIDI p. 04 (p. 45)
>04 MIDI: Prog change ON   loudness OFF
    Pitch wheel range (+/- semitones) 7
```

---

## 3. Complete Akai S950 Mode & Page Tree

### `PLAY` Mode (Non-Paged, pp. 14–15)
- Horizontal scrolling list of programs in memory via `CONTROL` wheel.
- Select via numeric keypad (**1 digit** if `<10` programs, **2 digits** if `≥10` programs) or MIDI Program Change. Active program shifts to far left with flashing cursor on its number.

### `REC` Mode (Sequential Unnumbered Screens, pp. 16–18; KWIKREF p. 61)
1. **Sample Name** (`NAME OF SAMPLE TO BE RECORDED`, default `TONE`; must rename or overwrites existing sample)
2. **Monitor Select** (`NAME OF SAMPLE TO BE MONITORED`: `Monitor` or existing program name)
3. **Audio Source** (`Analog input (1)`, `Digital fibre optic (2)`, `Phono (3)`; default `1`)
4. **Digital Audio Rate** *(IB105 option)* (`CD 44kHz (1)`, `DAT 32kHz (2)`, `48kHz (3)`)
5. **Audio Bandwidth** *(KWIKREF p. 04)*: `3000Hz` to `19,000Hz` (19.2 kHz spec; Fs = 2.5× bandwidth, 7.5–48 kHz)
6. **Recording Time** *(KWIKREF p. 05)*: `250mS` to dynamic RAM max (5-digit keypad entry; 6-digit with `EXM006`)
7. **Pitch of Sound Being Recorded** *(KWIKREF p. 06)*: default `C3 (60)` (MIDI key or `CONTROL`; no keypad entry)
8. **Start Sampling Trigger** *(KWIKREF p. 07)*: `Any key (1)`, `Footswitch (2)`, `Audio level (3)` (default `3`)
9. **Trigger Level & Arm** *(KWIKREF p. 08)*: `KNOB SETS TRIG LEVEL. ANY KEY WHEN READY` + bar-graph meter (`T` / `#` + overload dots)
10. **Audition** *(KWIKREF p. 09)*: `HIT ENT TO PLAY`

### `EDIT SAMPLE` Mode (Pages `01`–`14`, pp. 21–31)
| Page | Title | Key Parameters & Ranges / Defaults |
|---|---|---|
| **01** | Select / Copy / Rename / Delete | Sample name (10 chars); `OFF (-)` + `ENT` destructive delete |
| **02** | Select Program (Monitor) | `Monitor` (default) or program name for in-context audition |
| **03** | Loudness / Nom Pitch / Fine Pitch | Loudness `-50..+50` (default `+00`, velocity-based, not dB); Nom pitch `C3 60`; Fine pitch `+00` |
| **04** | Replay Mode | `One shot (1)` (default), `Looping (2)`, `Alternating (3)` |
| **05** | Time Direction | `Normal (1)` (default), `Reverse (2)` |
| **06** | Start Point | `Coarse` (`0`..max), `Fine`, `AUTO` start search threshold `01..99` (default `01`) + `ENT` |
| **07** | End Point | `Coarse` (`100`..sample len), `Fine` |
| **08** | Loop Length & Autoloop | `Coarse` (default `2000`), `Fine`, `AUTO (ENT)` zero-crossing search (repeatable) |
| **09** | Crossfade Loop | `Name` (`NEW SAMPLE`), `X-fade length` (default `32000`), `Execute (ENT)`, `Mem %` |
| **10** | Resample / Discard | `Resample at half bandwidth (ENT)`; `Discard before start, after end (ENT)` (both destructive) |
| **11** | Splice X-Fade Names | `2nd sample name`, `New sample name` |
| **12** | Splice Crossfade Time | Crossfade time in sample points (`0`..max, default `1000`) |
| **13** | Splice Order & Execute | `1st then 2nd (1)`, `2nd then 1st (2)`, `Together (3)`, `Mem %` |
| **14** | Timestretch | `New name`, stretch `%` (up to `999%`, default `200%`), `D-time` (default `1000`), `Auto D`, `Mon1/Pol2` (`1`/`2`, default `2`), `Do (ENT)` |

*Hidden Shortcut (Addendum p. 84):* On `EDIT SAMPLE p. 01`, hold `0 + ON + OFF` simultaneously, then press `PAGE DOWN` to initiate Akai proprietary MIDI Sample Dump.

### `EDIT PROGRAM` Mode (Pages `01`–`17`, pp. 32–43)
| Page | Scope | Title | Key Parameters & Ranges / Defaults |
|---|---|---|---|
| **01** | Program | Select / Copy / Rename / Delete | Program name (10 chars); no Init function (copy existing program) |
| **02** | Program | MIDI Prog / Key-Loudness / Pos X-Fade | `MIDI prog` `1..127` (def `1`); `Key-loudness` `-50..+50` (def `+00`); `Positional crossfade` `OFF`/`ON` (def `OFF`) |
| **03** | Program | Keygroup Management | `Select` (`1..N` or `ALL`), `Put` (clipboard copy), `Get` (clipboard paste), `Copy (+)`, `Delete (-)` |
| **04** | KG | Velocity Switch Threshold | `000..128` (def `128` = Soft only; `000` = Loud only) |
| **05** | KG | Soft Sample & Key Range | `Soft sample` name + base note readout; `Low key` (`C0 24`), `Hi key` (`G8 127`) |
| **06** | KG | Soft Sample Mix / Filter / Pitch | `Loudness` `-50..+50` (`+00`); `Filter` `00..99` (`99`); `Transpose` `-50..+50` (`+00`); `Fine` (`+00`) |
| **07** | KG | Loud Sample & Key Range | Identical to p. 05 for Loud/Hard velocity zone |
| **08** | KG | Loud Sample Mix / Filter / Pitch | Identical to p. 06 for Loud/Hard velocity zone |
| **09** | KG | VCF ADSR Envelope | `Attk` `20`, `Dcay` `20`, `Sstain` `20`, `Rlse` `20` (`00..99`); `Amnt` `-50..+50` (`+00`) |
| **10** | KG | ENV (VCA) ADSR Envelope | `Attack` `00`, `Decay` `80`, `Sustain` `90`, `Release` `30` (`00..99`) |
| **11** | KG | Velocity Sensitivity | `Loudness` `30`, `Filter` `10`, `Attack` `00` (`00..99`); `OFF`/`ON` (attack-vel release); `Release` `-50..+50` (`+00`) |
| **12** | KG | WARP (Attack Pitch Sweep) | `Velocity` `00` (`00..99`), `Time` `99` (`00..99`), `Attack offset` `-50..+50` (`+00`; neg slides up, pos slides down) |
| **13** | KG | LFO (Vibrato) | `Depth` `00`, `Rate` `42`, `Delay` `64` (`00..99`); `Desync` `ON`/`OFF` (def `ON`, 8 per-voice LFOs) |
| **14** | KG | LFO Depth Modulators | `Aftertouch` `00`, `Mod wheel` `50` (`00..99`) |
| **15** | KG | Key-Filter / Const Pitch / One-Shot | `Key-filter` `50` (`00..99`), `Const pitch` `OFF`/`ON`, `One-shot` `OFF`/`ON` |
| **16** | KG | MIDI Channel Offset | `offset (0-15)` added to global MIDI base ch (requires `OMNI OFF`) |
| **17** | KG | Output Assignment | `All (00)`, `Mono (01-08)`, `Left (09)` (voices 1–4), `Right (10)` (voices 5–8) |

### `MIDI` Mode (Pages `01`–`05`, pp. 44–47, 75)
- **01:** `Basic MIDI channel` (`01..16`, def `1`), `Omni on/off` (def `ON`)
- **02:** `MIDI TEST` (PB button config): `Channel` (`1`), `Key` (`C3 60`), `Velocity` (`64`)
- **03:** `RECEIVE MONITOR` (read-only last received `Channel`, `Key`, `Velocity`)
- **04:** `Prog change` (`ON`), `loudness` CC07 (`OFF`), `Pitch wheel range` (`0..12` ± semitones, def `7`, global)
- **05:** `Control by MIDI (1) RS232 (2)` (def `1`), `RS232 Baud rate` (`9600`, `ACTUAL`)

### `UTILITY` Mode — Akai ME35T Trigger-to-MIDI (Pages `01`–`04`, pp. 48–49)
- **01:** `Send Settings` / `Read Settings` (`ENT`)
- **02:** `Input` (`1..8`), `MIDI` (`1..16`), `Pitch` (`C3 60`), `OnTime` (`30`), `V-curve` (`1..8`, def `3`)
- **03:** `Input`, `Capture time` (`3 mS`), `Recovery time` (`20 mS`)
- **04:** `Input`, `Gain` (`50`), `Trig thresh` (`25`) + bar-graph meter

### `DISK` Mode (Pages `01`–`12`, pp. 50–56)
- **01:** `VOLUME` select/create, `S900`/`S1000` disk badge, `Vol %`, IB105 HD controls
- **02:** `Clear mem & load disk (1)`, `Load disk (2)` *(supports load-while-play)*, `Clear prev (3)`, `Mem %` / `Vol %`
- **03:** `LOAD PROGRAM (ENT)` — `PR only` or `PR & samples`
- **04:** `LOAD SAMPLE (ENT)` — single sample or `All samples`
- **05:** `Clear volume and save entire memory (ENT)`
- **06:** `SAVE PROGRAM (ENT)` — `PR only` or `Pr & smpls`
- **07:** `SAVE SAMPLE (ENT)`
- **08:** `ERASE FROM VOLUME (ENT)` — `Sample` or `Progrm`
- **09:** `Format floppy` / `Format SH204/5` / `Wipe hard disk` / `Total free %`
- **10:** `Load drum settings (ENT)` / `Save drum settings (ENT)` (ME35T)
- **11:** `MIDI program changes load hard disk volume` *(IB105)*
- **12:** `Park hard disk (ENT)` *(IB105)*

### `MASTER TUNE` Mode (Non-Paged, p. 57)
- Global pitch fine-tune via `CONTROL` wheel.

---

## 4. Akai S-Series UI Class Hierarchy (`S950` → `S1000`)

Downstream IR and UI builders should model **Akai S-series** as a single unified instrument class with a shared object model (`Sample → Keygroup → Program`) and two display/navigation tiers:

| Capability | Akai S950 (Base Class) | Akai S1000 (Extended Class, OS 2.0+) |
|---|---|---|
| **Display Geometry** | `40×2` character backlit LCD | `40×8` character / `240×64` pixel graphic backlit LCD |
| **Sub-Page Navigation** | Numbered pages (`01..17`) + 3-col faceplate chart + 2-digit keypad jump + `PAGE ▲/▼` | `F1–F8` context-sensitive softkeys directly below LCD bottom row (`TRIM`, `LOOP`, `JOIN`, `SPLC`, `ED.2 → TIME`) |
| **Sample Editing View** | Numeric `Coarse` / `Fine` sample points + `AUTO` search | Graphic waveform display with zoom, visual trim/loop/crossfade markers |
| **Audio Format** | 12-bit mono, variable 7.5–48 kHz | 16-bit mono & stereo (`-L`/`-R` paired channels), 44.1 / 22.05 kHz |
| **Keygroup Velocity Zones** | 2 zones (`Soft` / `Loud`) with single velocity switch (`000..128`) | 4 velocity zones per keygroup with independent velocity ranges & crossfading |
| **Filter** | Analog 36 dB/oct MF6 switched-capacitor lowpass (`00..99`, non-resonant) | Digital 18 dB/oct lowpass per voice (non-resonant on S1000; resonance added in S3000-series) |
| **Envelopes & LFOs** | Per-keygroup VCF ADSR, VCA ADSR, 1 pitch LFO (8-voice desync), WARP pitch sweep | Program-level LFO1/LFO2 (pitch/filter/amp/pan) + per-keygroup ENV1 (amp) & ENV2 (filter/pitch) |
| **Timestretch** | `EDIT SAMPLE p. 14`: `%` (up to 999%), `D-time`, `Auto D`, `Mon1/Pol2` | `EDIT SAMPLE → ED.2 → TIME`: `CYCLIC` (fixed cycle, classic metallic jungle/breakbeat artifact) vs `INTELL` (transient-adaptive), with `Cycle` / `Width` / `Quality` |
