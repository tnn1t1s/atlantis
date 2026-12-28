#!/usr/bin/env python3
"""
End-to-end Spotify Pedalboard test driving Mz950 Headless.vst3 via plain UTF-8 JSON
program (set_program) with a classic 168 BPM Alex Reece / Pulp Fiction two-step beat.

Run with:
  uv run --with pedalboard --with mido python3 Headless/test_pedalboard_twostep.py
"""

import json
import math
import time
from pathlib import Path

from mido import Message
from pedalboard import load_plugin
from pedalboard.io import AudioFile

import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from s950_pedalboard import set_program  # noqa: E402


def main():
    root = Path(__file__).resolve().parent.parent
    vst3_path = Path.home() / "Library/Audio/Plug-Ins/VST3/Mz950 Headless.vst3"
    wav_path = root / "Visualizer/audio/untouchables-break-44k.wav"
    out_wav = root / "Visualizer/audio/pedalboard_twostep_reece.wav"

    assert vst3_path.exists(), f"VST3 not found at {vst3_path}"
    assert wav_path.exists(), f"Source break not found at {wav_path}"

    sr = 44100
    n_src = 110421  # untouchables-break-44k.wav (1 bar @ 95.85 BPM)
    native_bpm = 4.0 * 60.0 / (n_src / float(sr))
    target_bpm = 168.0
    pitch_semis = 12.0 * math.log2(target_bpm / native_bpm)  # +9.72 st

    slices = 8
    slice_len = n_src / float(slices)
    keygroups = []
    for k in range(slices):
        s0 = int(round(k * slice_len))
        s1 = int(round((k + 1) * slice_len)) if k < slices - 1 else n_src
        is_kick = k in (0, 5)
        is_snare = k in (2, 6)
        keygroups.append(
            {
                "name": f"SLICE_{k+1:02d}",
                "sample": str(wav_path),
                "low_key": 36 + k,
                "high_key": 36 + k,
                "root_pitch": 36 + k,
                "start_frame": s0,
                "end_frame": s1,
                "one_shot": True,
                "constant_pitch": True,
                "choke_group": 1,
                "zone_filter": 96 if is_snare else (92 if is_kick else 94),
                "zone_transpose": pitch_semis,
                "zone_loudness": 1 if is_kick else (2 if is_snare else -2),
                "vel_to_filter": 20,
                "vel_to_loudness": 45,
                "vca_attack": 0,
                "vca_decay": 0 if is_kick else (48 if is_snare else 34),
                "vca_sustain": 99 if is_kick else (12 if is_snare else 0),
                "vca_release": 20,
            }
        )

    program = {
        "name": "PEDALBOARD_REECE_2STEP",
        "sample_rate": sr,
        "gain": 0.92,
        "dac_mode": "zoh",
        "dac_oversample": 2,
        "filter_saturation": 0.08,
        "output_drive": 0.10,
        "input_stage": {
            "enabled": True,
            "sample_rate": 44100.0,
            "input_gain_db": 0.0,
            "clip_knee": 0.05,
            "asymmetry": 0.0,
            "anti_alias": True,
            "bit_depth": 12,
        },
        "keygroups": keygroups,
    }

    print(f"Loading VST3 via Spotify Pedalboard: {vst3_path}")
    t0 = time.perf_counter()
    s950 = load_plugin(str(vst3_path))
    assert s950.is_instrument, "Mz950 Headless.vst3 should be recognized as an instrument"

    # The JSON program goes inside the VST3 host's state envelope (issue #21)
    set_program(s950, program)

    # Classic 4-bar 168 BPM Alex Reece / Pulp Fiction two-step MIDI pattern:
    # Step grid = 16th notes (0..63), bar = 1.4286 s, 16th = 0.08929 s
    bars = 4
    bar_sec = 4.0 * 60.0 / target_bpm
    step16_sec = bar_sec / 16.0
    duration = bar_sec * bars

    # Notes: 36=Kick1, 37=Hat1, 38=Snare1, 39=Ghost1, 41=Kick2, 42=Snare2, 43=Hat2
    pattern_1bar = [
        (0, 36, 126),   # 1:   Kick
        (2, 37, 82),    # 1-and: Crisp hat
        (4, 38, 127),   # 2:   Snare crack
        (6, 39, 68),    # 2-and: Ghost shuffle
        (7, 43, 62),    # 2-a: Light hat
        (10, 41, 122),  # 3-and: Two-step syncopated kick
        (12, 42, 125),  # 4:   Snare crack
        (14, 43, 78),   # 4-and: Rolling hat
    ]

    midi_messages = []
    for b in range(bars):
        for st, note, vel in pattern_1bar:
            t_on = (b * 16 + st) * step16_sec
            # Slight turnaround ghost kick on bar 4 step 15
            midi_messages.append(Message("note_on", note=note, velocity=vel, time=t_on))
            midi_messages.append(Message("note_off", note=note, velocity=0, time=t_on + 0.05))
        if b == 3:
            t_ghost = (b * 16 + 15) * step16_sec
            midi_messages.append(Message("note_on", note=36, velocity=92, time=t_ghost))
            midi_messages.append(Message("note_off", note=36, velocity=0, time=t_ghost + 0.04))

    midi_messages.sort(key=lambda m: m.time)

    t_ren = time.perf_counter()
    audio = s950(midi_messages, duration=duration, sample_rate=sr, num_channels=2)
    ren_ms = (time.perf_counter() - t_ren) * 1000.0
    total_ms = (time.perf_counter() - t0) * 1000.0

    peak = float(abs(audio).max())
    rms = float((audio ** 2).mean() ** 0.5)
    print(f"Rendered {duration:.2f}s stereo via Pedalboard VST3 in {ren_ms:.1f} ms (total {total_ms:.1f} ms)")
    print(f"Output shape={audio.shape}, peak={peak:.3f} ({20*math.log10(peak+1e-9):+.1f} dBFS), rms={rms:.3f} ({20*math.log10(rms+1e-9):+.1f} dBFS)")
    assert peak > 0.1, "Rendered audio is silent!"

    with AudioFile(str(out_wav), "w", sr, audio.shape[0]) as f:
        f.write(audio)
    print(f"Saved Pedalboard VST3 render: {out_wav}")

    # Live-reload into the Electron Visualizer as B: Candidate
    trace_path = root / "Visualizer/sample-trace.json"
    if trace_path.exists():
        trace = json.loads(trace_path.read_text())
        trace["title"] = "Spotify Pedalboard VST3 Test — 168 BPM Alex Reece Two-Step (Mz950 Headless.vst3)"
        trace["audio"]["best"] = str(out_wav)
        trace_path.write_text(json.dumps(trace, indent=2))
        print(f"Live-reloaded Electron Visualizer: {trace_path}")


if __name__ == "__main__":
    main()
