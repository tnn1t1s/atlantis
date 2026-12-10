# Akai S-Series JSON IR v2 & Capability-Driven UI Specification

**Companion Manifest:** `/Users/davidpalaitis/Developer/akai/atlantis/docs/ir/akai-s-series-capabilities.json`  
**Authoritative Hardware Reference:** `docs/manual/s950-control-map.json`, `docs/manual/s950-manual-spec.md`  
**Engine Sources Audited:** `Headless/S950Headless.cpp`, `Plugin/Source/PluginProcessor.cpp`, `Plugin/Source/S950/Patch.h`, `Plugin/Source/S950/Engine.h`, `AGENT_API.md`

---

## 1. Audit of Current v1 JSON IR Legibility & Capability Gaps

### 1.1 What Works Cleanly Today
- **Plain UTF-8 JSON state transport:** Both `Headless/S950Headless.cpp` and `PluginProcessor::setStateInformation` accept plain UTF-8 JSON, eliminating opaque binary chunks for Spotify Pedalboard and agent workflows. Through Pedalboard the JSON must sit inside the host's state envelope; `set_program` in `Headless/s950_pedalboard.py` does that (issue #21).
- **Core S950 DSP fidelity:** The C++ engine (`Patch.h`, `Engine.h`) accurately models measured S950 envelopes (`0..99`), 36 dB/oct MF6 Butterworth lowpass (`0..99`), variable-rate 12-bit ADC (`input_stage`), ZOH staircase DAC (`dac_mode: "zoh"` + `dac_oversample`), MF6 filter saturation, analog output drive, alternating (`2N`-period) loops, and cyclic/intelligent timestretch.
- **WAV read caching:** Disk WAVs are cached per load so slicing a breakbeat across multiple keygroups does not re-read the file from disk.

### 1.2 Structural Flaws in v1 JSON

#### Flaw A — Conflation of `Sample` vs. `Keygroup`
On a real Akai S950 (and S1000), **Samples** (up to 99 in RAM) and **Programs / Keygroups** are strictly separate objects. Multiple keygroups—or both the Soft and Loud velocity zones of the same keygroup—reference the same Sample by name/ID.

In v1 JSON, every object in `keygroups[]` embeds sample-level fields (`sample`, `start_frame`, `end_frame`, `root_pitch`, `source_rate`, `loops`, `alternates`, `loop_from`, `loop_to`, `input_stage`, `timestretch`). Both `S950Headless.cpp` and `PluginProcessor.cpp::loadProgramJson` allocate a brand-new `s950::Sound` per keygroup and re-run `processInputStage` and `processTimeStretch` per keygroup. This prevents sample sharing, bloats memory, and forces humans and agents to duplicate sample parameters across every keygroup that reuses a sample.

#### Flaw B — Flattening of Dual Velocity Zones (`Soft` / `Loud`)
In `Patch.h`, `KeygroupPatch` is a flattened audio-thread lookup entry carrying `keygroupIndex`, `velocityFrom`, and `velocityTo`. Its header comment explicitly warns that a real S950 keygroup holds up to two **mutually exclusive** velocity zones governed by a single `Velocity switch threshold` (`EDIT PROGRAM 04`, `000..128`), and that two entries from the same keygroup must never sound on one strike.

In v1 JSON, there is no `zones[]` array and no `velocity_switch_threshold`. Each JSON keygroup entry can only describe one sample, one `zone_filter`, one `zone_loudness`, and one `zone_transpose`, and the parser unconditionally increments `kg.keygroupIndex = kgIdx++`. As a result, v1 cannot represent a real S950 two-zone keygroup without faking two separate keygroups—breaking `KG#` identity, `KG#` vs `ALL` editing, and the S1000 extension path to 4 velocity zones.

#### Flaw C — Headless vs. PluginProcessor Parsing Drift (and APVTS Bug)
Auditing `Headless/S950Headless.cpp` against `Plugin/Source/PluginProcessor.cpp::loadProgramJson` reveals severe parity drift:

| Feature / Field | `Headless/S950Headless.cpp` | `PluginProcessor.cpp::loadProgramJson` | Impact |
|---|---|---|---|
| LFO (`lfo_depth/rate/delay/desync/modwheel/aftertouch`) | Parsed | **Dropped** | Audible mismatch between headless render & VST3/AU |
| WARP (`warp_velocity/depth/time`) | Parsed | **Dropped** | Pitch-sweep patches play flat in VST3/AU |
| Velocity attack/release (`vel_to_attack/release`, `velocity_release_on`) | Parsed | **Dropped** | Ignored in VST3/AU |
| `output_port` (`0..10`, L/R/Mono) | Parsed | **Dropped** | L/R panning lost in VST3/AU |
| `bend_range`, `voice_limit` | Parsed | **Dropped** | Global pitch bend / mono mode ignored in VST3/AU |
| `trims.cutoff`, `trims.amount` | Parsed | **Bugged** (`setTrim("cutoff", "cutoff")` instead of APVTS IDs `"vcfCutoff"`, `"vcfAmount"`) | Filter cutoff/amount trims silently ignored in VST3/AU JSON load |
| 11 other `trims.*` (VCF ADSR, LFO, Vel) | Parsed | **Dropped** | Only 5 of 18 trims actually work in VST3/AU JSON load |

**Fix requirement:** Both `S950Headless.cpp` and `PluginProcessor.cpp` must share a single IR v2 parser/compiler module (`SSeriesIrLoader`) so headless and plugin runtimes can never diverge again.

### 1.3 Missing S950 Hardware Controls
1. **`EDIT SAMPLE 03`:** Sample-level `Loudness` (`-50..+50`) and `Fine pitch` (separate from `Nom pitch`).
2. **`EDIT SAMPLE 05`:** `Time Direction` (`Normal (1)` / `Reverse (2)`) — not yet in `s950::Sound` or `Voice`.
3. **`EDIT SAMPLE 06 / 08`:** `AUTO` start threshold (`01..99`) and `AUTOLOOP` zero-crossing search actions; hardware stores `loop_length` (anchored to `end_point`), whereas v1 uses `loop_from`/`loop_to`.
4. **`EDIT SAMPLE 09`:** `Crossfade Loop` — `s950::Sound::loopSmoothed` already exists in `Patch.h`, but `S950Headless.cpp` hardcodes `sound->loopSmoothed = 0` and never parses it.
5. **`EDIT SAMPLE 10`:** Destructive `Resample at half bandwidth` and `Discard before start, after end` actions.
6. **`EDIT SAMPLE 11–13`:** `Splice X-Fade` (`1st then 2nd`, `2nd then 1st`, `Together` + crossfade points).
7. **`EDIT SAMPLE 14`:** S950 `D-time` / `Auto D` / `Mon1/Pol2` labels (currently exposed only under S1000-style `cyclic`/`intell` + `cycle_samples`/`width`/`qual`).
8. **`EDIT PROGRAM 02`:** `MIDI prog` (`1..127`) and `Key-loudness` (`-50..+50`).
9. **`EDIT PROGRAM 03`:** `KG#` vs `ALL` editing scope and `Put`/`Get`/`Copy(+)`/`Delete(-)` keygroup management.
10. **`EDIT PROGRAM 16`:** Per-keygroup `MIDI Channel offset` (`0..15`).
11. **`MIDI 01–04`:** `Basic MIDI channel` (`1..16`), `Omni on/off`, `MIDI TEST` (`PB` button channel/key/velocity), `RECEIVE MONITOR` telemetry, `Prog change` enable, `loudness` (CC07) enable, and `Pitch wheel range` (`0..12`, hardware default `7` vs engine default `2`).
12. **`MASTER TUNE`:** Global fine tuning in cents (not yet in `Engine.h`).

### 1.4 Deliberately Omitted by Design (`omitted_by_design`)
These hardware-specific legacy pages are explicitly recorded in `akai-s-series-capabilities.json` as `omitted_by_design` so the UI never renders dead screens and never invents fake behavior:
- **`DISK 01–12`:** 3.5" DD/HD floppy formatting, write-protect alerts, IB105 Atari/Supra hard disk volume management and head parking. Replaced by host preset/JSON state and `.hfe`/`.img` disk import.
- **`UTILITY 01–04`:** Programming the external Akai ME35T drum-pad-to-MIDI converter.
- **`MIDI 05`:** RS232 serial port and baud rate selection.
- **`REC 03b (IB105)`:** Optical/phono digital input clock selector (replaced by DAW/file/in-memory audio sources).

---

## 2. Clean Akai S-Series IR v2 Schema

### 2.1 Design Principles
1. **Hardware-authentic hierarchy:** `samples[]` (first-class audio objects) are strictly separated from `program.keygroups[].zones[]` (which reference samples via `sample_id`).
2. **Manual-exact terminology:** Field names and comments map 1:1 to `manual_label` and `manual_page` in `akai-s-series-capabilities.json`. No foreign LLM idioms.
3. **Explicit separation of hardware vs. extensions:** Authentic Akai circuit emulation lives under `hardware`; DAW-modern performance conveniences (`glide`, `wide`, `voice_limit`, `choke_group`, `global_trims`) live under `extensions` / `global_trims` so an S950 purist or an agent can tell at a glance what is native hardware vs. an Atlantis extension.
4. **S950-today, S1000-ready:** `model: "s950" | "s1000"` governs validation and UI rendering. `zones[]` holds 1–2 zones (`Soft`/`Loud` + `velocity_switch_threshold`) on S950 and up to 4 zones (explicit `velocity_low`/`velocity_high` + `velocity_crossfade`) on S1000.

### 2.2 Canonical IR v2 JSON Structure (Example)

```json
{
  "schema_version": "2.0.0",
  "model": "s950",
  "capabilities_ref": "docs/ir/akai-s-series-capabilities.json",

  "hardware": {
    "sample_rate_hz": 44100,
    "output_gain": 0.7,
    "filter_topology": "mf6_analog_36db_lowpass",
    "dac_mode": "zoh",
    "dac_oversample": 2,
    "filter_saturation": 0.25,
    "output_drive": 0.10
  },

  "midi": {
    "basic_channel": 1,
    "omni": true,
    "program_change_enabled": true,
    "cc07_volume_enabled": false,
    "pitch_bend_range_semitones": 7,
    "test_note": { "channel": 1, "key": 60, "velocity": 64 }
  },

  "global": {
    "master_tune_cents": 0.0
  },

  "samples": [
    {
      "id": "AMEN_CHOP",
      "name": "AMEN CHOP",
      "channels": "mono",
      "source": {
        "type": "file",
        "uri": "/abs/path/to/amen_break.wav"
      },
      "nominal_pitch": 60,
      "fine_pitch_cents": 0.0,
      "loudness": 0,
      "replay_mode": "one_shot",
      "time_direction": "normal",
      "start_frame": 0,
      "end_frame": 22050,
      "loop": {
        "length_frames": 2000,
        "crossfade_frames": 0
      },
      "input_stage": {
        "enabled": true,
        "sample_rate_hz": 24000,
        "input_gain_db": 4.0,
        "clip_knee": 0.2,
        "asymmetry": 0.05,
        "anti_alias": true,
        "bit_depth": 12,
        "noise_floor_db": -140.0
      },
      "timestretch": {
        "enabled": false,
        "mode": "cyclic",
        "ratio": 1.0,
        "cycle_samples": 1000,
        "width": 50,
        "qual": 50,
        "clean": false
      }
    }
  ],

  "program": {
    "name": "JUNGLE KIT",
    "midi_program_number": 1,
    "key_loudness": 0,
    "positional_crossfade": false,
    "keygroups": [
      {
        "index": 1,
        "low_key": 36,
        "high_key": 36,
        "velocity_switch_threshold": 100,
        "zones": [
          {
            "role": "soft",
            "sample_id": "AMEN_CHOP",
            "loudness": 0,
            "filter": 82,
            "transpose_semitones": 0,
            "fine_cents": 0.0
          },
          {
            "role": "loud",
            "sample_id": "AMEN_CHOP",
            "loudness": 8,
            "filter": 99,
            "transpose_semitones": 0,
            "fine_cents": 0.0
          }
        ],
        "vcf_env": { "attack": 0, "decay": 20, "sustain": 20, "release": 20, "amount": 0 },
        "vca_env": { "attack": 0, "decay": 80, "sustain": 90, "release": 30 },
        "velocity_sens": {
          "loudness": 30,
          "filter": 10,
          "attack": 0,
          "release_on": false,
          "release": 0
        },
        "warp": { "velocity": 0, "time": 99, "attack_offset": 0 },
        "lfo": {
          "depth": 0,
          "rate": 42,
          "delay": 64,
          "desync": true,
          "aftertouch_depth": 0,
          "modwheel_depth": 50
        },
        "key_to_filter": 50,
        "constant_pitch": true,
        "one_shot": true,
        "midi_channel_offset": 0,
        "output_port": 0,
        "extensions": {
          "choke_group": 1
        }
      }
    ]
  },

  "global_trims": {
    "cutoff": 0,
    "amount": 0,
    "resonance": 0,
    "vca_attack": 0,
    "vca_decay": 0,
    "vca_sustain": 0,
    "vca_release": 0,
    "vcf_attack": 0,
    "vcf_decay": 0,
    "vcf_sustain": 0,
    "vcf_release": 0,
    "lfo_rate": 0,
    "lfo_depth": 0,
    "lfo_delay": 0,
    "lfo_shape": "sine",
    "lfo_to_filter": 0,
    "lfo_sync": false,
    "vel_to_filter": 0,
    "vel_to_loudness": 0
  },

  "extensions": {
    "voice_limit": 8,
    "glide": { "enabled": false, "time_ms": 120.0 },
    "wide": { "enabled": false, "detune_cents": 10.0, "spread_pct": 70.0, "start_offset": true }
  }
}
```

### 2.3 Compilation from IR v2 to `s950::Patch` & `KG#` vs `ALL` Semantics
- **Sample compilation:** Each entry in `samples[]` is decoded, processed through `input_stage` and `timestretch`, and stored once in a map `sample_id -> SoundPtr`. Multiple keygroups/zones referencing the same `sample_id` share the exact same `std::shared_ptr<const s950::Sound>`.
- **Velocity zone compilation (S950 mode):**
  - Given `threshold = clamp(velocity_switch_threshold, 0, 128)`:
    - If `threshold > 0` and `zones[0]` (`soft`) has a valid `sample_id`, emit a `KeygroupPatch` with `keygroupIndex = kg.index`, `velocityFrom = 0`, `velocityTo = min(127, threshold - 1)`.
    - If `threshold < 128` and `zones[1]` (`loud`) has a valid `sample_id`, emit a `KeygroupPatch` with `keygroupIndex = kg.index`, `velocityFrom = threshold`, `velocityTo = 127`.
  - This guarantees the hardware invariant in `Patch.h`: Soft and Loud zones share `keygroupIndex` and can never overlap on a single note strike.
- **Velocity zone compilation (S1000 mode):** Up to 4 zones (`zones[0..3]`) emit `KeygroupPatch` entries using each zone's explicit `velocity_low` / `velocity_high` (plus `velocity_crossfade` gain scaling when enabled).
- **`KG#` vs `ALL` editing semantics (`EDIT PROGRAM 03–17`):**
  - When UI/agent edit scope is `KG#` (1-based index), writes mutate only `program.keygroups[i]`.
  - When edit scope is `ALL`, writes apply across every element in `program.keygroups[]` (mirroring `VirtualS950Processor::setKeygroupValue(-1, ...)`), matching the real S950 bottom-left `KG#` / `ALL` cursor stop without overwriting `global_trims`.

### 2.4 Backward Compatibility with v1 JSON
The unified IR loader detects schema version automatically:
1. If `schema_version` starts with `"2."` or top-level `"program"` / `"samples"` objects exist → parse as **IR v2**.
2. Otherwise (top-level `"keygroups"` array with inline `"sample"` strings) → normalize **IR v1** in-memory into IR v2:
   - Synthesize one `samples[]` entry per unique `(sample, start_frame, end_frame, input_stage, timestretch, loop_from, loop_to, loops, alternates)` tuple.
   - Map top-level `name`, `positional_crossfade` → `program.*`; `gain`, `dac_mode`, `dac_oversample`, `filter_saturation`, `output_drive` → `hardware.*`; `bend_range` → `midi.pitch_bend_range_semitones`; `trims` → `global_trims`; `voice_limit` → `extensions.voice_limit`.
   - Map each v1 keygroup to a single-zone v2 keygroup preserving `velocity_from`/`velocity_to`.
3. All existing `Headless/s950_pedalboard.py` and JD-990 agent scripts remain 100% functional without modification.

---

## 3. Capability-Driven UI Contract

The Atlantis AU/VST3 UI MUST NOT hardcode model-specific feature flags across widgets. Instead, it reads `akai-s-series-capabilities.json` (embedded at compile time or loaded at startup) alongside the active IR's `model` field (`"s950"` or `"s1000"`).

### 3.1 Runtime Resolution Rules
For every capability `c` in `capabilities[]`, the UI evaluates `status = c.models[active_model]`:

| Status | UI Behavior |
|---|---|
| `supported` | Render full interactive control using `c.manual_label`, `c.range`, and `c.ui_hint`. Bind read/write directly to `c.ir_path`. |
| `partial` | Render interactive control for supported sub-fields; guard unsupported sub-actions (or show subtle status indicator) until full DSP/plugin parity is complete. |
| `planned` | In release builds, hide or render as non-interactive hardware-accurate read-only LCD placeholder (`---`); in dev builds, show `[PLANNED]` badge so engineers can verify layout without pretending the DSP exists. |
| `omitted_by_design` | **Never render** in the active model's UI. For `DISK`, route the front-panel `DISK` button to the native DAW file/preset/`.hfe` browser instead of emulating floppy formatting. |

### 3.2 Dynamic Class Switching (`S950` → `S1000`) Without UI Rewrite
Because both models share the same `Sample → Keygroup → Zone → Program` IR tree and the same capability manifest:

1. **Display & Navigation Shell (`model_profiles[model].display` & `navigation`):**
   - `s950`: Renders the **40×2 character backlit LCD** using `ui_hint.s950_lcd`, numbered `>NN` page prefix, 3-column front-panel quick-reference chart, and 2-digit keypad jump.
   - `s1000`: Swaps the display shell to the **40×8 / 240×64 graphic LCD** + bottom **F1–F8 softkey strip** populated from `ui_hint.s1000_softkey_group`, enabling inline graphic waveform trim/loop plots (`s1000.ui.graphic_lcd_and_softkeys`).
2. **Velocity Zone Editor:**
   - `s950`: `edit_program.04.velocity_switch_threshold` is active (`000..128`) with 2 zone slots (`Soft` p. 05–06, `Loud` p. 07–08); `s1000.keygroup.four_velocity_zones` is `omitted_by_design` (hidden).
   - `s1000`: `edit_program.04.velocity_switch_threshold` is `omitted_by_design` (hidden); `s1000.keygroup.four_velocity_zones` unlocks the 4-zone velocity range + crossfade matrix.
3. **Filter & Hardware Strip:**
   - `s950`: Locks `hardware.filter_topology` to `mf6_analog_36db_lowpass` and exposes `hardware.filter_saturation` (MF6CN-50).
   - `s1000`: Switches `hardware.filter_topology` to `digital_18db_lowpass`, hides `hardware.filter_saturation` (`omitted_by_design`), and unlocks `s1000.sample.stereo_channels` (`-L`/`-R`) and `s1000.modulation.lfo1_lfo2_env2`.

This guarantees that every control visible to a musician or agent is backed by real DSP, uses authentic Akai hardware terminology, and scales cleanly from S950 to S1000 without rewriting the UI or IR.
