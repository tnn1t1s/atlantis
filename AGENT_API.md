# Atlantis: Agent Integration Guide (JD-990 + S950 Jungle Workflow)

This document is the exact contract for external agents (such as the **JD-990 agent**) to load, program, and render **Atlantis** via **Spotify Pedalboard** (VST3/AU) or the direct C++ C ABI.

## 1. Installed Plugin Paths (macOS)

- **VST3 (recommended for Pedalboard):** `~/Library/Audio/Plug-Ins/VST3/Atlantis.vst3`
- **Audio Unit (AU, `auval` validated `aumu At95 Tnn1`):** `~/Library/Audio/Plug-Ins/Components/Atlantis.component`
- **Direct Headless C ABI (1,200x realtime, zero JUCE):** `Headless/libs950_headless.dylib`
- **Python Pedalboard Helper:** `Headless/s950_pedalboard.py`

## 2. Pedalboard Interface (a plain UTF-8 JSON program, via `set_program`)

Unlike commercial samplers with opaque binary state chunks, `Atlantis` takes its whole program as **plain UTF-8 JSON** as its plugin state (`setStateInformation` / `getStateInformation`).

Pedalboard's `plugin.raw_state` is the *host's* state, not the plugin's: the VST3 host wraps the plugin's chunk in `VC2!` + XML (`IComponent`), the AU host in a binary plist (`jucePluginState`). **Assigning bare JSON to `raw_state` is silently ignored** and the plugin keeps its default program (issue #21). Use `set_program`, which puts the JSON inside the host's envelope and raises if the plugin did not adopt it:

```python
from Headless.s950_pedalboard import load_s950_vst3, set_program

s950 = load_s950_vst3()                 # VST3, or the AU when the VST3 is absent
set_program(s950, program_dict)         # raises RuntimeError if not adopted (e.g. a bad sample path)
audio = s950(midi_messages, duration=5.714, sample_rate=44100, num_channels=2)
```

`Headless/test_pedalboard_state.py` checks this for both builds.

## 3. Recipe A: JD-990 Pad Chord -> S950 Parallel Chromatic Chords

Sample a single lush chord rendered by the JD-990 (e.g., C minor 9th WAV) into the S950's 12-bit variable-bandwidth ADC, map it across the full keyboard with `constant_pitch: false` and `root_pitch: 60`, and play single MIDI notes to get authentic 90s parallel chord movement with hardware ZOH aliasing and 36 dB/octave Butterworth filtering:

```python
from Headless.s950_pedalboard import load_s950_vst3, make_parallel_chord_program, render_midi
from mido import Message

s950 = load_s950_vst3()
prog = make_parallel_chord_program(
    chord_wav_path="/path/to/jd990_cm9_pad.wav",
    root_pitch=60,          # C4 = original JD-990 chord pitch
    adc_sample_rate=24000,  # 12-bit S950 warmth + ZOH imaging when pitched down
    input_gain_db=4.0,
    zone_filter=78,         # 36 dB/oct Butterworth cutoff (0..99)
    filter_saturation=0.25,
    vca_attack=12,
    vca_release=45,
    loops=True,             # optional sustain loop
)

# Play classic parallel jungle chord progression (C -> Eb -> F -> Db) with single notes:
midi = [
    Message("note_on",  note=60, velocity=110, time=0.00),
    Message("note_off", note=60, velocity=0,   time=1.35),
    Message("note_on",  note=63, velocity=105, time=1.43),
    Message("note_off", note=63, velocity=0,   time=2.78),
    Message("note_on",  note=65, velocity=112, time=2.86),
    Message("note_off", note=65, velocity=0,   time=4.20),
    Message("note_on",  note=61, velocity=108, time=4.29),
    Message("note_off", note=61, velocity=0,   time=5.65),
]
chord_audio = render_midi(s950, prog, midi, duration=5.714, sample_rate=44100)
```

## 4. Recipe B: Chopped 168 BPM Breakbeat + Layered Parallel Chords

Instantiate two `Mz950 Headless.vst3` plugins (one for the 8th-note sliced break with `choke_group: 1`, one for the JD-990 parallel chords), render both over the same 168 BPM timeline, and sum them cleanly in NumPy.

## 5. Complete JSON Program Schema

Top-level object:
- `name` (string): Program name
- `sample_rate` (number, default `44100`): Host render rate
- `gain` (number, `0.0..2.0`, default `0.7`): Master gain
- `dac_mode` (`"linear"` | `"zoh"`, default `"linear"`): Hardware Burr-Brown PCM54HP staircase DAC (`"zoh"`) or linear
- `dac_oversample` (`1` | `2` | `4`, default `2`): Oversampling factor for ZOH + Butterworth filter
- `filter_saturation` (`0.0..1.0`, default `0.0`): MF6CN-50 switched-capacitor saturation
- `output_drive` (`0.0..1.0`, default `0.0`): Analog M5238P/M5220P summing bus headroom saturation
- `input_stage` (object, optional program default, overridable per keygroup):
  - `enabled` (bool), `sample_rate` (`7500..48000` Hz), `input_gain_db` (`-24..+36`), `clip_knee` (`0.0..1.0`), `asymmetry` (`-0.25..0.25`), `anti_alias` (bool), `bit_depth` (`2..16`, default `12`), `noise_floor_db` (default `-140`)
- `timestretch` (object, optional program default, overridable per keygroup):
  - `enabled` (bool), `mode` (`"cyclic"` | `"intell"`), `ratio` (`0.25..4.0`), `cycle_samples` (`40..4000`), `width` (`0..100`), `qual` (`0..100`), `clean` (bool)
- `trims` (object, optional global offsets applied across all keygroups):
  - `cutoff` (`-99..+99`), `amount` (`-50..+50`), `resonance` (`0..100`), `vca_attack`, `vca_decay`, `vca_sustain`, `vca_release` (`-99..+99`)
- `keygroups` (array of objects):
  - `sample` (string): Absolute path to mono/stereo 16/24/32-bit WAV file
  - `low_key`, `high_key` (`0..127`), `velocity_from`, `velocity_to` (`0..127`), `root_pitch` (number, default `60.0`)
  - `start_frame`, `end_frame`, `loops` (bool), `alternates` (bool), `loop_from`, `loop_to`
  - `constant_pitch` (bool: `true` for drum chops, `false` for parallel chords/melodic playback), `one_shot` (bool), `choke_group` (`0..8`, `0` = off)
  - `end_fade` (bool, default `false`; also accepted once at the top of the program as the default for every keygroup): the end-of-sample fade measured on a real S2800 (issue #28). A sample that is not looping falls away over its last 61 ms, 1.08 dB per ms, whatever pitch it is played at. Off by default so earlier renders do not change
  - `zone_filter` (`0..99`), `zone_transpose` (semitones), `zone_loudness` (dB), `vel_to_filter`, `key_to_filter`, `vel_to_loudness` (`0..99`)
  - `vca_attack`, `vca_decay`, `vca_sustain`, `vca_release` (`0..99`), `vcf_attack`, `vcf_decay`, `vcf_sustain`, `vcf_release` (`0..99`), `vcf_amount` (`-50..+50`)

## 6. Recording and resampling

A `raw_state` that is a JSON object with the single key `record` sets up the recorder and arms it. It does not change the loaded program. If audio is not running yet, the recorder arms the next time the plugin is prepared, so the command can come before the first `process()` call.

```json
{"record": {"model": "s1000", "source": "input", "start": "at_once", "seconds": 2.0, "bandwidth_hz": 20000}}
```

All fields are optional. A field that is left out keeps its current value.

- `source`: `"input"` records the audio passed to `process()`. `"output"` records what the sampler itself plays, for resampling.
- `start`: `"level"` starts at the first sample at or above `trigger_db`, `"note"` starts at the first MIDI note-on, and `"at_once"` starts at once.
- `seconds`: the take's length, from 0.25 to 60.
- `trigger_db`: the level trigger in dBFS. The default is -20.
- `bandwidth_hz`:
  - S950: 3000 to 19000. The take is sampled at 2.5 times this rate, in 12 bits.
  - S1000: below 12000 gives 22.05 kHz, otherwise 44.1 kHz, in 16 bits.
- `root_note`: the MIDI note that plays the take at its recorded pitch. The default is 60.
- `stereo`: S1000 only. The S950 records mono.
- `model`: `"s950"` or `"s1000"`. This also switches the machine.

When the take is full, it becomes the newest take (`TAKE 01`, `TAKE 02`, ...) and plays across the keyboard as the `MONITOR` program. Earlier takes are kept.

Reading `raw_state` afterwards returns the plugin's XML state. Each take is a `<TAKE>` element inside `<TAKES>`, with these attributes: `name`, `rate`, `root`, `frames`, `channels`, `loops`, `loopFrom` and `loopTo`. Its text is the audio as base64 of zlib-compressed little-endian 16-bit samples, interleaved when stereo. Setting that state on another instance restores the takes. `Headless/test_pedalboard_recording.py` does all of this end to end.

## Sample paths in a program file

A sample path in a program may be relative to the folder the program file is in, and SAVE writes it that way.
A program passed as text (Pedalboard `raw_state`, the C API) has no file, so its relative paths are read from
the working directory.
