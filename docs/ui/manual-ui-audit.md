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

### Pass 1: Strict Cleanup + Full `PLAY`, `EDIT PROGRAM (01-17)`, `MIDI (01-05)`, `MASTER TUNE`, Keypad — COMPLETED
- [x] **PLAY:** Horizontal program list, `CONTROL` wheel & numeric keypad program switching across all programs on loaded disk.
- [x] **EDIT PROGRAM p. 01:** Program Select readout.
- [x] **EDIT PROGRAM p. 02:** MIDI Program #, Key-Loudness, Positional Crossfade `ON/OFF`.
- [x] **EDIT PROGRAM p. 03:** Keygroup Select (`1..N` or `ALL`).
- [x] **EDIT PROGRAM p. 04:** Velocity Switch Threshold (`000..128`).
- [x] **EDIT PROGRAM p. 05:** Soft Sample Name + Low Key / High Key (`0..127`).
- [x] **EDIT PROGRAM p. 06:** Soft Sample Loudness (`-50..+50`), Filter (`00..99`), Transpose (`-50..+50`), Fine (`-50..+50`).
- [x] **EDIT PROGRAM p. 07:** Loud (Zone 2) Sample Name + Key Range.
- [x] **EDIT PROGRAM p. 08:** Loud (Zone 2) Loudness, Filter, Transpose, Fine.
- [x] **EDIT PROGRAM p. 09:** VCF ADSR (`00..99`) + Amount (`-50..+50`).
- [x] **EDIT PROGRAM p. 10:** VCA (ENV) ADSR (`00..99`).
- [x] **EDIT PROGRAM p. 11:** Velocity Sensitivity: Loudness (`00..99`), Filter (`00..99`), Attack (`00..99`), Attack-Vel-Release (`ON/OFF`), Release (`-50..+50`).
- [x] **EDIT PROGRAM p. 12:** WARP (Velocity `00..99`, Time `00..99`, Attack Offset `-50..+50`).
- [x] **EDIT PROGRAM p. 13:** LFO Depth (`00..99`), Rate (`00..99`), Delay (`00..99`), Desync (`ON/OFF`).
- [x] **EDIT PROGRAM p. 14:** LFO Depth Modulators: Aftertouch (`00..99`), Mod Wheel (`00..99`).
- [x] **EDIT PROGRAM p. 15:** Key-Filter (`00..99`), Constant Pitch (`ON/OFF`), One-Shot (`ON/OFF`).
- [x] **EDIT PROGRAM p. 16:** Keygroup MIDI Channel (`1..16`).
- [x] **EDIT PROGRAM p. 17:** Output Assignment (`00` All, `01..08` Mono, `09` Left, `10` Right).
- [x] **MIDI p. 01:** Basic MIDI Channel (`1..16`), Omni (`ON/OFF`).
- [x] **MIDI p. 02:** MIDI TEST (`P.B` audition Channel, Key, Velocity).
- [x] **MIDI p. 03:** Receive Monitor (live last received Ch / Key / Vel).
- [x] **MIDI p. 04:** Program Change (`ON/OFF`), Loudness CC07 (`ON/OFF`), Pitch Wheel Range (`0..12` st).
- [x] **MASTER TUNE:** Real global fine-tune (`-50..+50` cents) via `CONTROL` wheel / rear bar.
- [x] **Front Keypad:** 2-digit direct page jump (`01`..`17`) and `SPACE` 2-position page bookmark toggle.

### Pass 2: Full `EDIT SAMPLE` DSP & UI (S950 `01-14` & S1000 `TRIM/LOOP/REV/TIME/RATE`) — COMPLETED
- [x] **S950 p. 01-03:** Sample Select, Sample Loudness / Nominal Pitch / Fine Pitch.
- [x] **S950 p. 04-05:** Replay Mode (`One-Shot` / `Looping` / `Alternating`), Time Direction (`Reverse` DSP in place).
- [x] **S950 p. 06-08:** Start Point, End Point (`ENT` Trim/Discard), Loop Length + `AUTO` zero-crossing loop search.
- [x] **S950 p. 09:** Crossfade Loop (`X-fade length` + `ENT` execute).
- [x] **S950 p. 10:** Resample at Half Bandwidth / Preset Ratios (`ENT` execute).
- [x] **S950 p. 14:** **TIMESTRETCH** (`Stretch %`, `D-time`, `CYCLIC/INTELL`, `Width`, `Qual`, `Do (ENT)`) wired to `TimeStretch.h`.
- [x] **S1000 `EDIT SAMPLE` (`F1-F8`):** Live graphic `TRIM` (`CUT`), `LOOP` (`FIND`), `REV` (instant), `TIME` (`CYCLIC`/`INTELL`, `%`, `Cycle`, `Width`, `Qual`, `F8=GO`), `RATE` (`1/2`, `2/3`, `3/4`, `F8=GO`). On these pages `F8` is the action key (`CUT`, `FIND`, `X-FD`, `GO`) and `ENT/PLAY` only plays the sample, at its recorded pitch, as the manual has it (v2.0, pp. 38-48).

### Pass 3: Full Akai S1000 `F1-F8` Program, Response, Disk, and Master Tune Pages — COMPLETED
- [x] **SELECT PROG (`SLCT`, `RESP`, `DISK`, `VOL-`, `VOL+`, `PLAY`):** Live `RESP` overrides (MIDI ch, Omni, polyphony 1..16, stereo pan, program #).
- [x] **EDIT PROG (`KGRP`, `SPAN`, `FILT`, `ENV-1`, `ENV2`, `SMP1`, `OUT`, `PTCH`):**
  - `SMP1`: Velocity switch, `VXFADE` toggle, Constant Pitch, One-Shot.
  - `FILT`: 18 dB/oct cutoff, key follow, vel->freq, ENV2->freq, **ENV2->pitch**.
  - `OUT`: Loudness, stereo pan (`L50..MID..R50`), **Pan LFO2** (speed, depth, delay).
  - `PTCH`: **Pitch LFO1** (speed, depth, delay, desync), bend range.
- [x] **MASTER TUNE:** Global transpose (`±9` st) and fine tune (`±50` cents).
