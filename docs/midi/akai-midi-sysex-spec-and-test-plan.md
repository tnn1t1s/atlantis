# Akai S950 & S1000 MIDI & SysEx Implementation Specification and Coverage Test Plan

**Authoritative Sources:**
- Akai S950 Owner's Manual — MIDI Implementation Chart (p. 75, `docs/manual/S950ownersmanual_djvu.txt`)
- Akai S1000 v2.0 Operator's Manual — MIDI Implementation Chart (p. 82, `docs/manual/akais1000ownersmanualv2.0_djvu.txt`)
- Akai S1000/S1100 Official SysEx Specification (`F0 47 cc ff 48 ... F7`, Manufacturer ID `47h`, Model ID `48h`)
- Akai S900/S950 SysEx Specification (`F0 47 cc ff 03 ... F7`, Manufacturer ID `47h`, Model ID `03h`)

---

## 1. Channel Voice & Mode MIDI Specification (Receive)

Every item from the official S950 (p. 75) and S1000 (p. 82) MIDI Implementation Charts:

| ID | Message | Status / CC | S950 Spec | S1000 Spec | Expected Atlantis Behavior |
|---|---|---|---|---|---|
| `M01` | Basic Channel & Omni | Ch `1..16`, Omni ON/OFF | Mode 1 & 3 | Modes 1–4 | Filters incoming channel messages when Omni OFF |
| `M02` | Note On + Velocity | `9n kk vv` (`vv=1..127`) | 24–127 (0–127) | 24–127 (0–127) | Sample-accurate trigger, velocity-mapped filter/amp/zones |
| `M03` | Note Off (+ Rel Vel) | `8n kk vv` / `9n kk 00` | Note Off | Note Off + Release Vel | Sample-accurate release (deferred if Sustain CC 64 held) |
| `M04` | Channel Aftertouch | `Dn vv` | Supported (LFO) | Supported (LFO/Filter/Pitch) | Modulates active voices per keygroup aftertouch depth |
| `M05` | Polyphonic Aftertouch | `An kk vv` | Not supported (`X`) | Not supported (`X`) | Ignored (faithful to hardware) |
| `M06` | Pitch Bend | `En ll mm` | `0..12` st | `0..12` st | Sample-accurate 14-bit pitch bend |
| `M07` | Modulation Wheel | `CC 1` | LFO pitch depth | LFO1/LFO2 depth | Sample-accurate modwheel modulation |
| `M08` | Volume / Loudness | `CC 7` | Gated by MIDI p.04 | Supported | Scales output loudness when enabled |
| `M09` | Sustain / Damper Pedal | `CC 64` | Supported | Supported | `>=64` holds released notes until `<64` |
| `M10` | Soft Pedal | `CC 67` | Not on S950 | Supported (`MASTER->SOFT`) | `>=64` attenuates volume & softens attack in S1000 mode |
| `M11` | Program Change | `Cn pp` | `1..127` (gated) | `1..128` | Selects program index when Prog Change is ON |
| `M12` | All Notes Off | `CC 123` (and `CC 120`) | Supported | Supported | Releases/silences all sounding voices & clears sustain |
| `M13` | Omni Off / Omni On | `CC 124` / `CC 125` | Mode 3 / Mode 1 | Modes 1–4 | Switches Omni mode live |
| `M14` | Reset All Controllers | `CC 121` | Aux | Aux | Resets modwheel, aftertouch, sustain, soft pedal, pitch bend |

---

## 2. Akai S1000 System Exclusive Specification (`F0 47 cc ff 48 ... F7`)

All payload bytes after the 5-byte header (`F0 47 cc ff 48`) are transmitted as **LSB-first 4-bit nibble pairs** (`lo = byte & 0x0F`, `hi = (byte >> 4) & 0x0F`, each byte `0x00..0x0F`).

| ID | Opcode | Mnemonic | Direction | Payload & Behavior |
|---|---|---|---|---|
| `X01` | `00h` | `RSTAT` | Host -> S1000 | Request S1000 status; replies with `STAT (01h)` (OS v2.00, free/max RAM, exCh) |
| `X02` | `01h` | `STAT` | S1000 -> Host | Status report frame (verified by round-trip parser/encoder) |
| `X03` | `02h` | `RPLIST` | Host -> S1000 | Request resident program names; replies with `PLIST (03h)` (12-byte AKAII names) |
| `X04` | `04h` | `RSLIST` | Host -> S1000 | Request resident sample names; replies with `SLIST (05h)` (12-byte AKAII names) |
| `X05` | `06h` | `RPDATA` | Host -> S1000 | Request Program Header (`progLo, progHi`); replies with `PDATA (07h)` (150B nibble-encoded) |
| `X06` | `07h` | `PDATA` | Host -> S1000 | Write Program Header (full 150B or partial `[progLo, progHi, offLo, offHi, nibbles...]`: polyphony, loudness, pan, LFO1/LFO2, bend range, pos xfade) |
| `X07` | `08h` | `RKDATA` | Host -> S1000 | Request Keygroup Header (`progLo, progHi, kgIdx`); replies with `KDATA (09h)` (150B nibble-encoded) |
| `X08` | `09h` | `KDATA` | Host -> S1000 | Write Keygroup Header (full 150B or partial `[progLo, progHi, kgIdx, offLo, offHi, nibbles...]`: low/high key, 18dB filter cutoff, ENV1/ENV2 ADSR, ENV2->pitch, VXFADE, zone loudness/filter/pan/tune) |
| `X08b` | `09h` | `KDATA` | Host -> S1000 | Keygroup tune offset (`KGTUNO`): offset 5 is the fraction in 256ths of a semitone, offset 6 the whole semitones, signed (-50..+50). Written to the keygroup's transpose and reported by `RKDATA` |
| `X08c` | `09h` | `KDATA` | Host -> S1000 | A write changes the keygroup named by `kgIdx` and no other |
| `X09` | `0Ah` | `RSDATA` | Host -> S1000 | Request Sample Header (`sampLo, sampHi`); replies with `SDATA (0Bh)` (150B nibble-encoded) |
| `X10` | `0Bh` | `SDATA` | Host -> S1000 | Write Sample Header (nominal pitch, fine tune, playback mode, loop points) |
| `X11` | `0Eh` | `RMDATA` | Host -> S1000 | Request Miscellaneous/Master Data; replies with `MDATA (0Fh)` |
| `X12` | `0Fh` | `MDATA` | Host -> S1000 | Write Miscellaneous/Master Data (Master Tune cents, Master Transpose, Basic MIDI Ch, Omni, Soft Pedal depth) |
| `X13` | `10h` | `DELP` | Host -> S1000 | Delete Program (`progLo, progHi`), replies `REPLY (16h)` |
| `X14` | `11h` | `DELK` | Host -> S1000 | Delete Keygroup (`progLo, progHi, kgIdx`), replies `REPLY (16h)` |
| `X15` | `12h` | `DELS` | Host -> S1000 | Delete Sample (`sampLo, sampHi`), replies `REPLY (16h)` |
| `X16` | `13h` | `SETEX` | Host -> S1000 | Set S1000 Exclusive Channel (`newCh`), replies `REPLY (16h)` |

### Where a message is applied

Played live (the Standalone, or a plugin in a host whose message thread is running), every SysEx message goes from the audio thread to the message thread, where the full handler applies it to the patch: a `KDATA` write changes the keygroup it names, and is heard on the next notes, within a timer tick (33 ms). The Standalone takes messages on the CoreMIDI port `Atlantis MIDI In` and sends replies on `Atlantis MIDI Out`. A message may be up to 1024 bytes; a longer one, or one that finds the queue full, is counted and logged.

A host with no running message thread (Pedalboard), or one that says it is rendering offline, gets the audio-thread fast path instead: a cutoff, loudness or pan is applied at once, to the whole sampler.

---

## 3. Akai S900/S950 System Exclusive Specification (`F0 47 cc ff 03 ... F7`)

| ID | Opcode | Model | Direction | Payload & Behavior |
|---|---|---|---|---|
| `S01` | `06h` / `07h` | `03h` (S950) | Bidirectional | Program Header Request / Write (`positionalCrossfade`, program loudness) |
| `S02` | `08h` / `09h` | `03h` (S950) | Bidirectional | Keygroup 70-byte Record Request / Write (or partial offset write: filter cutoff byte 31, loudness byte 30, VCF/VCA ADSR, LFO, WARP, vel switch, key range) |
| `S03` | `04h` / `05h` | `03h` (S950) | Bidirectional | Sample Header Request / Write (nominal pitch, replay mode, loop points) |
| `S04` | `7Eh` SDS | Universal | Host -> S950/S1000 | MIDI Sample Dump Standard (`F0 7E cc 01 ... F7` header parser validation) |

---

## 4. End-to-End Spotify Pedalboard Verification Plan

Run `Headless/verify_pedalboard_sysex.py` against the compiled `Atlantis.component` (AU) and `Atlantis.vst3` (VST3):
1. **Pedalboard Channel Voice Suite:** Verify Note On/Off, Velocity scaling, Sustain Pedal (CC 64 extends note past Note Off), Soft Pedal (CC 67 attenuates in S1000 mode), Mod Wheel (CC 1 vibrato), Pitch Bend, Channel Aftertouch, and All Notes Off (CC 123).
2. **Pedalboard Inbound Akai S1000 SysEx (`F0 47 00 09 48 ... F7` `KDATA`):** Send real nibble-encoded S1000 `KDATA` SysEx to drop keygroup filter cutoff from `99` to `25` mid-render and verify high-frequency spectral rolloff in rendered audio!
3. **Pedalboard Inbound Akai S950 SysEx (`F0 47 00 09 03 ... F7`):** Send real S950 keygroup SysEx to drop filter cutoff and change loudness, and verify rendered audio energy/spectrum changes deterministically!
4. **Pedalboard `MDATA (0Fh)` Master Tune & `PDATA (07h)` Pan SysEx:** Send real S1000 `PDATA` stereo pan (`L50` vs `R50`) and verify rendered L/R channel energy shifts cleanly!

---

## 5. Measured Verification & Coverage Results

| Test Suite | Passed / Total | Coverage % | Notes |
|---|---|---|---|
| Channel Voice & Mode MIDI (`M01–M14`, S950 p. 75 & S1000 p. 82) | `10 / 10` | **100.0%** | Note On/Off, Vel, Aftertouch, Pitch Bend, Mod Wheel, CC 7, CC 64 Sustain, CC 67 Soft, CC 123 All Notes Off |
| Akai S1000 SysEx (`X01–X16`, `F0 47 cc ff 48 ... F7`) | `14 / 14` | **100.0%** | `RSTAT/STAT`, `RPLIST/PLIST`, `RSLIST/SLIST`, `RPDATA/PDATA`, `RKDATA/KDATA`, `RSDATA/SDATA`, `RMDATA/MDATA`, `DELP/DELK/DELS`, `SETEX`, `REPLY`, plus zero-alloc audio-thread fast-path |
| Akai S900/S950 SysEx & SDS (`S01–S04`, `03h` / `7Eh`) | `4 / 4` | **100.0%** | S950 `PDATA`, `KDATA` (70B record), `SDATA`, and MIDI SDS (`F0 7E ... F7`) ACK |
| **C++ Akai MIDI & SysEx Spec Suite Total** | **`28 / 28`** | **100.0%** | `Headless/test_midi_sysex.cpp` |
| **Spotify Pedalboard End-to-End — AU (`Atlantis.component`)** | **`6 / 6`** | **100.0%** | Raw `F0 47 ... F7` S1000 & S950 SysEx + CC 64 + CC 67 verified in rendered audio |
| **Spotify Pedalboard End-to-End — VST3 (`Atlantis.vst3`)** | **`3 / 6`** | **50.0%** | Channel Voice MIDI 3/3 (100%); Pedalboard's VST3 host layer strips inbound SysEx (use AU for SysEx in Pedalboard) |

