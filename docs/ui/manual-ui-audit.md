# Akai S950 & S1000 Manual-to-UI Bidirectional Audit

Authoritative references:
- `docs/manual/s950-manual-spec.md` & `docs/manual/s950-control-map.json` (Akai S950 Owner's Manual)
- `docs/manual/s1000-manual-spec.md` & `docs/manual/s1000-control-map.json` (Akai S1000 v2.0 Operator's Manual)

Guiding principles:
1. **Zero non-hardware extras:** Do not expose controls or features in the UI that the real Akai S950 or S1000 hardware did not have.
2. **Complete manual parity:** Every real capability documented in the S950 and S1000 manuals must be afforded through the authentic front-panel LCD, keypad/softkeys, and rear parameter panel.

---

## 1. Non-Hardware Extras to Remove (Pass 1)

| Item Currently in UI | Why It Violates Hardware Fidelity | Action |
|---|---|---|
| Filter Resonance (`PLAY` & S1000 `F6 RESO`) | Neither S950 (MF6CN-50 36 dB/oct LPF) nor S1000 (18 dB/oct digital LPF) had filter resonance (added in S3000). | Remove from UI; keep resonance at `0` in engine. |
| LFO -> Filter (`EDIT PROG p. 13`) | Real S950 LFO is pitch-only; real S1000 LFO1 is pitch and LFO2 is pan. | Remove from UI; keep `lfoToFilter` at `0`. |
| Wide Detune / Wide Spread (`MASTER TUNE` / `REC`) | Not on S950 or S1000 hardware. | Remove from UI. |
| `REC LEVEL` / `MONITOR` mapped to MF6 Saturation & Output Drive | Real hardware knobs are analog record input gain and input monitor level; neither machine had saturation/drive controls. | Remove fake saturation/drive mapping; restore authentic REC/MONITOR metering & gain semantics. |
| S950 `PLAY` global trim offsets & polyphony | Real S950 `PLAY` is strictly program selection (fixed 8 voices). | Replace with real multi-program selector. |
| Top-bar `DAC: LIN/ZOH` toggle | Not a real hardware control. | Remove from top bar; tie DAC mode automatically to hardware model (`S950` = ZOH 2x, `S1000` = 16-bit linear). |

---

## 2. Akai S950 Manual Coverage Checklist

### Pass 1: Strict Cleanup + Full `PLAY`, `EDIT PROGRAM (01-17)`, `MIDI (01-05)`, `MASTER TUNE`, Keypad
- [ ] **PLAY:** Horizontal program list, `CONTROL` wheel & numeric keypad program switching across all programs on loaded disk.
- [ ] **EDIT PROGRAM p. 01:** Program Select / Rename / Copy / Delete readout.
- [ ] **EDIT PROGRAM p. 02:** MIDI Program #, Key-Loudness, Positional Crossfade `ON/OFF`.
- [ ] **EDIT PROGRAM p. 03:** Keygroup Select (`1..N` or `ALL`), Copy (`+`), Delete (`-`).
- [ ] **EDIT PROGRAM p. 04:** Velocity Switch Threshold (`000..128`).
- [ ] **EDIT PROGRAM p. 05:** Soft Sample Name + Low Key / High Key (`0..127`).
- [ ] **EDIT PROGRAM p. 06:** Soft Sample Loudness (`-50..+50`), Filter (`00..99`), Transpose (`-50..+50`), Fine (`-50..+50`).
- [ ] **EDIT PROGRAM p. 07:** Loud (Zone 2) Sample Name + Key Range.
- [ ] **EDIT PROGRAM p. 08:** Loud (Zone 2) Loudness, Filter, Transpose, Fine.
- [ ] **EDIT PROGRAM p. 09:** VCF ADSR (`00..99`) + Amount (`-50..+50`).
- [ ] **EDIT PROGRAM p. 10:** VCA (ENV) ADSR (`00..99`).
- [ ] **EDIT PROGRAM p. 11:** Velocity Sensitivity: Loudness (`00..99`), Filter (`00..99`), Attack (`00..99`), Attack-Vel-Release (`ON/OFF`), Release (`-50..+50`).
- [ ] **EDIT PROGRAM p. 12:** WARP (Velocity `00..99`, Time `00..99`, Attack Offset `-50..+50`).
- [ ] **EDIT PROGRAM p. 13:** LFO Depth (`00..99`), Rate (`00..99`), Delay (`00..99`), Desync (`ON/OFF`).
- [ ] **EDIT PROGRAM p. 14:** LFO Depth Modulators: Aftertouch (`00..99`), Mod Wheel (`00..99`).
- [ ] **EDIT PROGRAM p. 15:** Key-Filter (`00..99`), Constant Pitch (`ON/OFF`), One-Shot (`ON/OFF`).
- [ ] **EDIT PROGRAM p. 16:** Keygroup MIDI Channel Offset (`0..15`).
- [ ] **EDIT PROGRAM p. 17:** Output Assignment (`00` All, `01..08` Mono, `09` Left, `10` Right).
- [ ] **MIDI p. 01:** Basic MIDI Channel (`1..16`), Omni (`ON/OFF`).
- [ ] **MIDI p. 02:** MIDI TEST (`P.B` audition Channel, Key, Velocity).
- [ ] **MIDI p. 03:** Receive Monitor (live last received Ch / Key / Vel).
- [ ] **MIDI p. 04:** Program Change (`ON/OFF`), Loudness CC07 (`ON/OFF`), Pitch Wheel Range (`0..12` st).
- [ ] **MASTER TUNE:** Real global fine-tune (`-50..+50` cents) via `CONTROL` wheel / rear bar.
- [ ] **Front Keypad:** 2-digit direct page jump (`01`..`17`) and `SPACE` 2-position page bookmark toggle.

### Pass 2: Full `EDIT SAMPLE` DSP & UI (S950 `01-14` & S1000 `TRIM/LOOP/JOIN/REV/TIME/RATE`)
- [ ] **S950 p. 01-03:** Sample Select, Monitor Program, Sample Loudness / Nominal Pitch / Fine Pitch.
- [ ] **S950 p. 04-05:** Replay Mode (`One-Shot` / `Looping` / `Alternating`), Time Direction (`Normal` / `Reverse` DSP).
- [ ] **S950 p. 06-08:** Start Point, End Point, Loop Length + `AUTO` zero-crossing loop search.
- [ ] **S950 p. 09:** Crossfade Loop (`X-fade length` + `ENT` execute).
- [ ] **S950 p. 10:** Resample at Half Bandwidth + Discard outside Start/End.
- [ ] **S950 p. 11-13:** Splice / Crossfade two samples.
- [ ] **S950 p. 14:** **TIMESTRETCH** (`Stretch %`, `D-time`, `Auto D`, `Mon1/Pol2`, `Do (ENT)`) wired to `TimeStretch.h`.
- [ ] **S1000 `EDIT SAMPLE` (`F1-F8`):** Live graphic `TRIM` (`CUT`), `LOOP` (`FIND`/`X-FD`), `JOIN`, `REV`, `TIME` (`CYCLIC`/`INTELL`, `%`, `Cycle`, `Width`, `Qual`, `GO`), `RATE` (`3/4`, `2/3`, `GO`).

### Pass 3: Full Akai S1000 `F1-F8` Program, Response, Disk, and Master Tune Pages
- [ ] **SELECT PROG (`SLCT`, `RESP`, `DEL`, `DISK`):** Live `RESP` overrides (MIDI ch, polyphony 1..16, octave shift, stereo level, pan).
- [ ] **EDIT PROG (`KGRP`, `SPAN`, `FILT`, `ENV-1`, `ENV2`, `SMP1`, `SMP2`, `OUT`, `PTCH`):**
  - `SMP1`/`SMP2`: 4 velocity zones, `VXFADE` toggle, per-zone tune/loud/filt/pan/out.
  - `FILT`: 18 dB/oct cutoff, key follow, vel->freq, pressure->freq, ENV2->freq, **ENV2->pitch**.
  - `OUT`: Program stereo level, pan (`L50..MID..R50`), **Pan LFO2** (speed, depth, delay, modwheel).
  - `PTCH`: **Pitch LFO1** (speed, depth, delay, desync, modwheel/pressure/vel), bend range, pressure->pitch.
- [ ] **MASTER TUNE (`TUNE`, `TEMP`, `SOFT`):** Global transpose (`±9` st), fine tune (`±50` cents), Soft Pedal CC67.
- [ ] **Smooth Choke Group Cut (`Engine.cpp`):** Replace hard `killPair` on choke with click-free micro-fade `handOver`.
