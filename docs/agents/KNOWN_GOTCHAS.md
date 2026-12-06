# Atlantis — Known Gotchas & Debugging Playbook

Read this before debugging silence, crackles, ISO parse failures, or Pedalboard quirks. Every item below was caught and fixed during real-world testing.

---

## 1. Audio Engine & DSP

- **S1000 18 dB/oct + ZOH Silence Bug (Fixed):** In `Plugin/Source/S950/Voice.cpp`, the ZOH oversampling loop must dispatch `useDigital18dB ? filter18L.process(...) : filter.process(...)`. Previously it only called `filter.process(...)`, which stays zeroed when `useDigital18dB` is active. Also, `loadS1000Disk()` must explicitly set `jsonDacMode.store(0)` (16-bit VLSI linear DAC).
- **GUI Preview Crackle / Race (Fixed):** Never call `engine->noteOn()` directly from the GUI thread (`PluginEditor`). `Engine`'s event ring is strictly single-producer single-consumer (SPSC). Always push GUI preview notes into `VirtualS950Processor::previewQueue`, which `processBlock()` drains on the audio thread.
- **Multi-Voice Transient Clipping (Fixed):** Stacking 3+ long 808 kicks sums above ±1.0. `Engine.cpp` uses bit-exact unity pass-through up to ±0.92 and a smooth C1 `tanh` soft-knee ceiling above ±0.92 so overlapping hits never harsh-clip while staying bit-exact on quiet/unit tests.
- **Choke Group Cut Timing:** `Engine.cpp` uses `killPair(vi)` for immediate choke cuts (verified by `test_headless.cpp` sample-4000 choke test). Do not replace with slow `handOver()` without updating the choke spec/test.
- **1994 Best Service S1000 CD-ROM Loudness:** Samples on `Best_Service_XX_Large_1500_Classic_Drumloops.iso` are recorded conservatively at -15 dBFS peak (-35 dBFS RMS). When auditioning live, boost `MAIN VOL` or send Akai S1000 `PDATA` loudness SysEx (`offset 27 = 99`).

---

## 2. Akai S1000 & S950 Disk / ISO Parsing

- **Real S1000 CD-ROM Partition Table (`0x4500`):** Byte `0x4500` is a uint16 **partition count** (`numParts`, up to 18 partitions `A..R` on CD-ROMs), and the uint16 partition sizes (in 8 KB blocks) start at **`0x4502`**, NOT `0x4500`. Volume directory starts at `0x00CA` (100 × 16B entries); 16-bit FAT starts at `0x070A`.
- **S950 Keygroup Velocity Zones:** Zones 1 and 2 inside an S950 keygroup are **velocity alternatives**, not layers (`velocitySwitch == 128` means Soft/Zone 1 only). Overlapping *keygroups* do layer.
- **S900 Compressed Samples:** Legacy S900 OS 4.0 disks set `osver != 0` and use 2nd-order delta-PCM compression; handled in `Plugin/Source/S950/Disk.cpp`.

---

## 3. Standalone CoreMIDI & Spotify Pedalboard

- **JUCE macOS Standalone Does Not Auto-Open External Virtual MIDI Ports:** `juce_StandaloneFilterWindow.h` defaults `autoOpenMidiDevices = false` on macOS. Therefore `VirtualS950Processor::prepareToPlay` creates Atlantis's own CoreMIDI destination (`"Atlantis MIDI In"`) when `wrapperType == wrapperType_Standalone`. Always connect live MIDI scripts to `"Atlantis MIDI In"`.
- **Launching Standalone Detached from Shell:** Never launch `Atlantis` with shell `&` (it dies when the command exits). Always use `open --env ATLANTIS_AUTOLOAD=<path> -a /Users/davidpalaitis/Developer/akai/atlantis/Plugin/build/VirtualS950_artefacts/Release/Standalone/Atlantis.app`.
- **Pedalboard SysEx (AU vs VST3):** Spotify Pedalboard forwards raw `F0 47 ... F7` SysEx into **AU (`Atlantis.component`)** natively (6/6 PASS), but its **VST3** host layer drops inbound raw SysEx frames. Always use AU when testing SysEx through Pedalboard.
- **Pedalboard Offline Timing:** Offline Pedalboard renders run faster than realtime in a few milliseconds before `timerCallback()` fires. Any SysEx parameter that must affect audio in the same render pass must be handled in `akai::sysex::inspectFastRealtimeEdit()` on the audio thread (zero allocations).

---

## 4. UI & IR v2 JSON Schema

- **`PluginEditor` Constructor Order:** Always populate `keypadBtns` and `chartRows` *before* calling `setSize(1200, 380)` (which immediately invokes `resized()`).
- **IR v2 JSON Field Names (`Headless/ProgramLoader.h`):**
  - Top-level: `"schema_version": 2`, `"dac_mode": "zoh"` or `"linear"` (**string**, not int), `"samples": [...]`, `"program": { "name": "...", "keygroups": [...] }`.
  - Sample entry: `"id"`, `"uri"` (or `"source": {"uri": "..."}`), `"nominal_pitch"`, `"source_rate"`, `"timestretch": { "enabled": true, "mode": "cyclic"|"intell", "ratio": 1.5, "cycle_samples": 900, "width": 1 }`.
  - Keygroup entry: `"low_key"`, `"high_key"`, `"choke_group"`, `"zones": [{ "sample_id": "...", "filter": 99, "loudness": 0, "transpose_semitones": 0.0 }]`.
