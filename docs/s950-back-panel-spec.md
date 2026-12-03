# Mz950 Back Panel / Expanded Large LCD View — UI/UX & Engineering Spec

This specification defines the interactive **Back Panel / Expanded Large LCD View** (`docs/s950-back-panel.svg`) for the Mz950 Electron Visualizer (`Visualizer/`), designed as a seamless 2U 19-inch rack flip from `docs/s950-front-panel.svg` (`viewBox="0 0 1400 440"`).

---

## 1. Visual Architecture & Palette

- **Rack Geometry:** Identical `1400 × 440` viewBox, 2U rack ears (`x=30..102` and `x=1298..1370`, `y=40..400`), and main bezel (`x=102..1298`) so the hardware silhouette remains locked during the 3D flip.
- **EL Backlit LCD Palette:**
  - LCD glass background: `#10352d` (gradient `#123d34` → `#0d2c25`)
  - Active phosphor text & curves: `#74ffd8`
  - Structural borders & secondary accent: `#29a089`
  - Auxiliary markers: `#f5b942` (Loop / VCF ADSR), `#ff6b6b` (Sample End)
- **Layout Zones:**
  1. **Top Control Strip (`#top-bar`):** Compact S950 badge, mode tabs (`[EDIT SAMPLE]`, `[EDIT PROGRAM]`, `[INPUT / DAC]`), active keygroup/sample selector (`< KG 01/08 · AMEN_168_S01 [C3–C3] >`), and hardware toggle `[FLIP TO FRONT PANEL]`.
  2. **Expanded Backlit LCD (`#expanded-lcd`):** Full-width visual editor showing interactive waveform/envelope/filter plots above authentic Akai S950 page-numbered parameter cells (`01`, `03`, `06`, `07`, `08`, `09`, `14`, `ADC`, `DAC`, `OUT`).
  3. **Right Hardware Trim Strip (`#trim-strip`):** 2×2 physical rotary/stepped trims (`CUTOFF TRIM`, `INPUT DRIVE`, `SAMPLE RATE`, `MF6 SAT / DRV`), quick audition buttons (`AUDITION KG`, `A/B TARGET`), and the live `[RE-RENDER S950]` trigger.

---

## 2. Front-Panel Click Triggers & CSS 3D Flip Transition

### 2.1 Trigger Bindings

| Trigger Element | Location | Action |
|---|---|---|
| `EDIT SAMPLE` button (`#mode-buttons > g:nth-child(3)`) | Front Panel (`translate(529.8, 0)`) | Flips rack to Back Panel and activates `[EDIT SAMPLE]` tab; illuminates front `EDIT SAMPLE` LED. |
| `EDIT PROGRAM` button (`#mode-buttons > g:nth-child(4)`) | Front Panel (`translate(571.2, 0)`) | Flips rack to Back Panel and activates `[EDIT PROGRAM]` tab; illuminates front `EDIT PROGRAM` LED. |
| `PLAY` button (`#mode-buttons > g:nth-child(1)`) | Front Panel (`translate(447, 0)`) | Returns to Front Panel if flipped, or toggles playback when already on Front Panel. |
| `[FLIP TO FRONT PANEL]` (`#btn-flip-front`) | Back Panel Top Bar | Flips rack back to Front Panel; preserves current parameter edits in memory. |
| `Escape` key / `F` shortcut | Global Window | Toggles flip state between Front Panel and Back Panel. |

### 2.2 DOM & CSS 3D Flip Structure

Replace the single `#svg-mount` container inside `.rack-stage` (`Visualizer/index.html`) with a two-sided 3D card:

```html
<section class="rack-stage">
  <div class="rack-flip-scene">
    <div id="rack-flip-card" class="rack-flip-card">
      <div id="front-panel-face" class="rack-face rack-face--front"></div>
      <div id="back-panel-face"  class="rack-face rack-face--back"></div>
    </div>
  </div>
</section>
```

```css
.rack-flip-scene {
  width: 100%;
  max-width: 1380px;
  perspective: 1800px;
}

.rack-flip-card {
  position: relative;
  width: 100%;
  aspect-ratio: 1400 / 440;
  transform-style: preserve-3d;
  transition: transform 0.55s cubic-bezier(0.22, 1, 0.36, 1);
  border-radius: 6px;
  box-shadow: 0 18px 45px rgba(0, 0, 0, 0.55);
}

/* Horizontal 2U rack flip (rotateX) keeps left/right rack ears aligned.
   Swap to rotateY(180deg) if a vertical book-turn flip is preferred. */
.rack-flip-card.is-flipped {
  transform: rotateX(180deg);
}

.rack-face {
  position: absolute;
  inset: 0;
  backface-visibility: hidden;
  -webkit-backface-visibility: hidden;
}

.rack-face--back {
  transform: rotateX(180deg);
}
```

---

## 3. Parameter Mapping to `Headless/S950Headless.cpp`

All back-panel controls mutate an in-memory `programState` object matching the exact JSON schema parsed by `renderOfflineCore()` in `Headless/S950Headless.cpp`.

### 3.1 `EDIT SAMPLE` Mode (Pages 01–14 + 12-Bit ADC Input Stage)

| Akai Page / UI Control | LCD Readout / Widget | JSON Path in `programState` | Type / Range |
|---|---|---|---|
| **PG 01 — SELECT SAMPLE** | Sample dropdown + Root Note | `keygroups[i].sample`, `keygroups[i].name`, `keygroups[i].root_pitch`, `keygroups[i].source_rate` | `string`, `double` (`0..127`), `int` (Hz) |
| **PG 06 — START POINT** | Draggable teal `S:` waveform marker + numeric stepper | `keygroups[i].start_frame` | `int` (`0 .. end_frame`) |
| **PG 07 — END POINT** | Draggable coral `E:` waveform marker + numeric stepper | `keygroups[i].end_frame` | `int` (`start_frame .. srcLen`) |
| **PG 08 — LOOP LENGTH** | Draggable amber `L:` marker, Loop toggle, Alt toggle | `keygroups[i].loops`, `keygroups[i].alternates`, `keygroups[i].loop_from`, `keygroups[i].loop_to` | `bool`, `bool`, `int`, `int` (scaled by `loopScale` in C++) |
| **PG 14 — TIME STRETCH** | Ratio stepper + `[CYCLIC \| INTELL]` mode toggle + Cycle/Width/Qual | `keygroups[i].timestretch` (or root `timestretch`): `.enabled`, `.mode` (`"cyclic"` \| `"intell"`), `.ratio`, `.cycle_samples`, `.width`, `.qual`, `.clean` | `bool`, `string`, `double`, `int`, `int`, `int`, `bool` |
| **ADC — INPUT STAGE** | Sample Rate selector, Bit Depth, Input Gain, Knee, Asymmetry, Anti-Alias, Noise Floor | `keygroups[i].input_stage` (or root `input_stage`): `.enabled`, `.sample_rate`, `.bit_depth`, `.input_gain_db`, `.clip_knee`, `.asymmetry`, `.anti_alias`, `.noise_floor_db` | `bool`, `double` (7500–48000 Hz), `int` (default `12`), `double` (dB), `double`, `double`, `bool`, `double` |

### 3.2 `EDIT PROGRAM` Mode (Pages 03–09 + Global DAC / MF6 / Trims)

| Akai Page / UI Control | LCD Readout / Widget | JSON Path in `programState` | Type / Range |
|---|---|---|---|
| **PG 03 — KEYGROUP SELECT** | Top-bar `< KG 01/08 >` + Choke / One-Shot / Constant Pitch / Output Port | Active index `i`; `keygroups[i].choke_group`, `.one_shot`, `.constant_pitch`, `.output_port` | `int` (`0..16`), `bool`, `bool`, `int` |
| **PG 05 / 07 — KEY RANGE & TRANSPOSE** | Low/High key, Vel From/To, Zone Transpose & Loudness | `keygroups[i].low_key`, `.high_key`, `.velocity_from`, `.velocity_to`, `.zone_transpose`, `.zone_loudness` | `int` (`0..127`), `double` (semitones), `int` (`-50..+50`) |
| **PG 06 — FILTER & VCA/VCF ENVELOPES** | Interactive 36 dB/oct MF6 curve + draggable VCA/VCF ADSR breakpoints | `keygroups[i].zone_filter` (`0..99`), `.vcf_amount` (`-99..+99`), `.vcf_written`, `.vca_attack`, `.vca_decay`, `.vca_sustain`, `.vca_release`, `.vcf_attack`, `.vcf_decay`, `.vcf_sustain`, `.vcf_release` | `int` (`0..99` for ADSR/cutoff) |
| **PG 09 — LFO & VELOCITY** | LFO Rate/Depth/Delay/Desync + Velocity & Warp routing | `keygroups[i].lfo_rate`, `.lfo_depth`, `.lfo_delay`, `.lfo_modwheel_depth`, `.lfo_aftertouch_depth`, `.lfo_desync`, `.vel_to_filter`, `.key_to_filter`, `.vel_to_loudness`, `.vel_to_attack`, `.vel_to_release`, `.velocity_release_on`, `.warp_velocity`, `.warp_depth`, `.warp_time` | `int` / `bool` |
| **DAC / MF6 — GLOBAL HARDWARE** | ZOH/Linear toggle, Oversample (`1x/2x/4x`), MF6 Saturation, Output Drive, Gain, Polyphony | Root: `dac_mode` (`"linear"` \| `"zoh"`), `dac_oversample`, `filter_saturation`, `output_drive`, `gain`, `bend_range`, `voice_limit`, `positional_crossfade` | `string`, `int`, `double`, `double`, `double`, `double`, `int`, `bool` |
| **RIGHT TRIM STRIP** | 4 Hardware Rotary Knobs (`CUTOFF TRIM`, `INPUT DRIVE`, `SAMPLE RATE`, `MF6 SAT / DRV`) | `trims.cutoff`, `input_stage.input_gain_db`, `input_stage.sample_rate`, `filter_saturation` (plus optional `trims.resonance`, `trims.amount`, `trims.vca_*`, `trims.vcf_*`, `trims.lfo_*`) | `double` |

---

## 4. Live Re-Render IPC Hook (`libs950_headless.dylib`, ~3 ms)

### 4.1 Electron Preload & Main Process Bridge

Extend `Visualizer/preload.js`:

```js
contextBridge.exposeInMainWorld("s950Api", {
  // ...existing methods...
  getBackSvg:    () => ipcRenderer.invoke("s950:get-back-svg"),
  renderProgram: (payload) => ipcRenderer.invoke("s950:render-program", payload),
});
```

Add handlers in `Visualizer/main.js`:

1. **`s950:get-back-svg`:** Reads `docs/s950-back-panel.svg` verbatim.
2. **`s950:render-program`:** Accepts `{ programJson, midiJson, numFrames, sampleRate, targetPcm? }` and calls `s950_render_json` (or `s950_render_memory` for pre-loaded WAV buffers) in `Headless/libs950_headless.dylib` via FFI (`koffi`), then optionally calls `s950_score_buffers` against the active target buffer.

```c
// Exported C ABI in Headless/libs950_headless.dylib
int s950_render_json(
    const char* program_json, const char* midi_json,
    float* out_left, float* out_right,
    int num_frames, double sample_rate,
    char* err_buf, int err_buf_len);

int s950_score_buffers(
    const float* cand, const float* target,
    int num_frames, double sample_rate,
    struct s950_audio_score* out_score);
```

- **Return Payload:** `{ ok: true, renderMs: 3.1, sampleRate, pcmLeft: Float32Array, pcmRight?: Float32Array, score?: { total_loss, stft_sc, stft_log_l1, onset_l1, rms_l1, low_band, mid_band, high_band } }`.
- **Fallback:** If native FFI (`koffi`) is not installed, `main.js` falls back to spawning `Headless/s950_render` on a temp JSON/WAV pair (~18–25 ms).

### 4.2 Renderer Update Loop (`Visualizer/renderer.js`)

1. **Coalesced Live Trigger:** Dragging any waveform marker, ADSR node, or trim knob schedules a `16 ms` debounced `renderProgram()` call; clicking `[RE-RENDER S950]` or toggling a discrete button triggers immediately (`0 ms`).
2. **In-Flight Guard:** Only one `s950:render-program` IPC call runs at a time; if a newer edit arrives while rendering, `pendingRender = true` immediately dispatches one trailing render on completion.
3. **Immediate Visualizer Refresh:** On resolution (~3 ms):
   - Updates the Web Audio `AudioBuffer` for `B: Candidate` (seamlessly restarting playback if looping).
   - Redraws `#waveform-canvas` and `#fft-canvas` (Log 40 Hz – 22 kHz overlay).
   - Updates `#loss-badge`, `#band-list`, `#param-grid`, and the Back Panel `[RE-RENDER S950]` latency sub-label (`libs950_headless.dylib · 3.1 ms`).
