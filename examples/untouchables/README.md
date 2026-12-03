# Untouchables Break — Ready-to-Load S950 Example (Separate Slices + MIDI)

All artifacts needed to load the Untouchables break (1 bar, native 95.85 BPM) into Atlantis / `Mz950 Headless` at **168 BPM** with separate 8th-note slice WAVs, S950 program JSONs, and standalone MIDI files.

## Files

- `untouchables-break-44k.wav` — Original 1-bar breakbeat (44.1 kHz, 16-bit).
- `slices/slice_01.wav` .. `slices/slice_08.wav` — 8 separate 8th-note mono slice WAVs mapped to MIDI notes 36–43 (kicks on 36 & 41, snares on 38 & 42, hats/ghosts on 37, 39, 40, 43).
- `program-8th-168bpm.json` — Clean 8th-note S950 program (choke group 1, +9.72 st pitch, 12-bit ADC, 2x ZOH DAC).
- `program-goldie-168bpm.json` — 11-keygroup Goldie/Metalheadz S950 program (24 kHz 12-bit +7.5 dB drive, MF6 saturation, plus Akai CYCLIC timestretched snare on MIDI 44, deep sub-kick on MIDI 45, and high roll snare on MIDI 46).
- `midi-twostep-168bpm.json` & `midi-twostep-168bpm.mid` — 4-bar 168 BPM Alex Reece / Pulp Fiction two-step pattern.
- `midi-goldie-168bpm.json` & `midi-goldie-168bpm.mid` — 4-bar 168 BPM Metalheadz / Timeless chopped jungle arrangement.

## Quick Render (from repo root)

```bash
# Alex Reece two-step @ 168 BPM
./Headless/s950_render \
  --program examples/untouchables/program-8th-168bpm.json \
  --midi examples/untouchables/midi-twostep-168bpm.json \
  --out /tmp/untouchables_twostep_168.wav

# Goldie / Metalheadz 4-bar break @ 168 BPM
./Headless/s950_render \
  --program examples/untouchables/program-goldie-168bpm.json \
  --midi examples/untouchables/midi-goldie-168bpm.json \
  --out /tmp/untouchables_goldie_168.wav
```
