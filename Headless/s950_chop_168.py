#!/usr/bin/env python3
"""
Chop a 1-bar breakbeat into 16th-note S950 keygroups, play back at 168 BPM through
the headless S950 engine, and compare against a clean 168 BPM sped-up reference.
"""

import argparse
import ctypes
import json
import math
from pathlib import Path

from s950_hillclimb import S950Engine, hill_climb, read_wav_mono, write_wav_mono


def varispeed_clean(src_arr, target_bar_frames, bars=2):
    """Clean linear-interpolated speedup (no S950 ADC, ZOH, filter, or saturation)."""
    n_src = len(src_arr)
    out_len = target_bar_frames * bars
    out = (ctypes.c_float * out_len)()
    ratio = n_src / float(target_bar_frames)
    for b in range(bars):
        base = b * target_bar_frames
        for i in range(target_bar_frames):
            pos = i * ratio
            i0 = int(pos)
            i1 = min(n_src - 1, i0 + 1)
            frac = pos - i0
            out[base + i] = src_arr[i0] + (src_arr[i1] - src_arr[i0]) * frac
    return out


def build_s950_8th_program(n_src, sr, target_bar_frames, bars=2, transpose_semis=0.0,
                           adc_sr=22050.0, input_gain_db=4.0, clip_knee=0.30, zone_filter=88,
                           filter_sat=0.25, output_drive=0.20, gain=0.95):
    slices = 8
    slice_len = n_src / float(slices)
    keygroups = []
    for k in range(slices):
        s0 = int(round(k * slice_len))
        s1 = int(round((k + 1) * slice_len)) if k < slices - 1 else n_src
        keygroups.append(
            {
                "name": f"SLICE_{k+1:02d}",
                "sample": "break",
                "low_key": 36 + k,
                "high_key": 36 + k,
                "root_pitch": 36 + k,
                "start_frame": s0,
                "end_frame": s1,
                "one_shot": True,
                "constant_pitch": True,
                "choke_group": 1,
                "zone_filter": zone_filter,
                "zone_transpose": transpose_semis,
                "vca_attack": 0,
                "vca_decay": 0,
                "vca_sustain": 99,
                "vca_release": 15,
            }
        )

    step_frames = target_bar_frames / float(slices)
    midi = []
    for b in range(bars):
        for k in range(slices):
            sample_pos = int(round((b * slices + k) * step_frames))
            midi.append(
                {
                    "type": "note_on",
                    "note": 36 + k,
                    "velocity": 120,
                    "sample": sample_pos,
                }
            )

    return {
        "name": "UNTOUCHABLES_168",
        "sample_rate": sr,
        "gain": gain,
        "dac_mode": "zoh",
        "dac_oversample": 2,
        "filter_saturation": filter_sat,
        "output_drive": output_drive,
        "input_stage": {
            "enabled": True,
            "sample_rate": adc_sr,
            "input_gain_db": input_gain_db,
            "clip_knee": clip_knee,
            "asymmetry": 0.05,
            "anti_alias": True,
            "bit_depth": 12,
        },
        "keygroups": keygroups,
        "midi": midi,
    }


def main():
    root = Path(__file__).resolve().parent.parent
    wav_path = root / "Visualizer" / "audio" / "untouchables-break-44k.wav"
    out_dir = root / "Visualizer" / "audio"
    out_dir.mkdir(parents=True, exist_ok=True)

    src_arr, sr = read_wav_mono(wav_path)
    n_src = len(src_arr)
    native_bpm = 4.0 * 60.0 / (n_src / float(sr))
    target_bpm = 168.0
    speed_ratio = target_bpm / native_bpm
    pitch_semis = 12.0 * math.log2(speed_ratio)

    bars = 2
    target_bar_frames = int(round(sr * (4.0 * 60.0 / target_bpm)))  # 63000 frames @ 44.1kHz
    total_frames = target_bar_frames * bars

    print(f"Source: {wav_path.name} ({n_src} frames, {n_src/sr:.4f}s, native {native_bpm:.2f} BPM)")
    print(f"Target: {target_bpm:.1f} BPM -> {speed_ratio:.4f}x speedup ({pitch_semis:+.2f} semitones), {bars} bars = {total_frames} frames ({total_frames/sr:.3f}s)")

    # 1. Clean 168 BPM sped-up reference (no S950)
    clean_168 = varispeed_clean(src_arr, target_bar_frames, bars=bars)
    clean_wav = out_dir / "untouchables_168_clean_spedup.wav"
    write_wav_mono(clean_wav, clean_168, sr)

    engine = S950Engine()
    samples = {"break": (src_arr, sr)}

    # 2. S950 8th-chopped @ 168 BPM (original slice pitch, choked on 8ths)
    prog_chop = build_s950_8th_program(n_src, sr, target_bar_frames, bars=bars, transpose_semis=0.0)
    s950_chop = engine.render(prog_chop, samples, total_frames, sr)
    chop_wav = out_dir / "untouchables_168_s950_chopped.wav"
    write_wav_mono(chop_wav, s950_chop, sr)

    # 3. S950 8th-chopped + pitched up to 168 BPM (+9.71 st)
    prog_pitch = build_s950_8th_program(n_src, sr, target_bar_frames, bars=bars, transpose_semis=pitch_semis)
    s950_pitch = engine.render(prog_pitch, samples, total_frames, sr)
    pitch_wav = out_dir / "untouchables_168_s950_pitched.wav"
    write_wav_mono(pitch_wav, s950_pitch, sr)

    # Save the S950 program JSON
    prog_out = root / "Visualizer" / "untouchables-168-program.json"
    prog_out.write_text(json.dumps(prog_chop, indent=2))

    # Quantitative comparisons vs Clean 168 BPM sped-up reference
    sc_chop = engine.score(s950_chop, clean_168, total_frames, sr)
    sc_pitch = engine.score(s950_pitch, clean_168, total_frames, sr)

    print("\n--- Score vs Clean 168 BPM Sped-Up (no S950) ---")
    print("A) S950 8th-Chopped (original pitch @ 168 BPM):")
    print(json.dumps(sc_chop, indent=2))
    print("\nB) S950 8th-Chopped + Pitched (+9.71 st @ 168 BPM):")
    print(json.dumps(sc_pitch, indent=2))

    # Update Visualizer/sample-trace.json so the open Electron app reloads live
    trace_payload = {
        "title": "Untouchables Break — 8th-Note S950 @ 168 BPM vs Clean 168 BPM",
        "sample_rate": sr,
        "num_frames": total_frames,
        "audio": {
            "source": str(clean_wav),
            "best": str(chop_wav),
            "target": str(pitch_wav),
        },
        "trace": [
            {
                "eval": 0,
                "phase": "s950_chopped_orig_pitch",
                "changed_param": "zone_filter",
                "params": {
                    "sample_rate": 22050.0,
                    "input_gain_db": 4.0,
                    "zone_filter": 88.0,
                    "filter_saturation": 0.25,
                    "zone_transpose": 0.0,
                    "gain": 0.95,
                    "output_drive": 0.20,
                },
                "score": sc_chop,
            },
            {
                "eval": 1,
                "phase": "s950_chopped_pitched_168",
                "changed_param": "zone_transpose",
                "params": {
                    "sample_rate": 22050.0,
                    "input_gain_db": 4.0,
                    "zone_filter": 88.0,
                    "filter_saturation": 0.25,
                    "zone_transpose": round(pitch_semis, 2),
                    "gain": 0.95,
                    "output_drive": 0.20,
                },
                "score": sc_pitch,
            },
        ],
    }
    trace_path = root / "Visualizer" / "sample-trace.json"
    trace_path.write_text(json.dumps(trace_payload, indent=2))
    print(f"\nUpdated live Visualizer trace: {trace_path}")
    print(f"Wrote WAVs:\n  Clean 168 BPM:        {clean_wav}\n  S950 Chopped 168 BPM: {chop_wav}\n  S950 Pitched 168 BPM: {pitch_wav}")


def run_hillclimb_to_clean(budget=350):
    root = Path(__file__).resolve().parent.parent
    wav_path = root / "Visualizer" / "audio" / "untouchables-break-44k.wav"
    out_dir = root / "Visualizer" / "audio"
    out_dir.mkdir(parents=True, exist_ok=True)

    src_arr, sr = read_wav_mono(wav_path)
    n_src = len(src_arr)
    native_bpm = 4.0 * 60.0 / (n_src / float(sr))
    target_bpm = 168.0
    pitch_semis = 12.0 * math.log2(target_bpm / native_bpm)

    bars = 2
    target_bar_frames = int(round(sr * (4.0 * 60.0 / target_bpm)))
    total_frames = target_bar_frames * bars

    # Target = clean 168 BPM EPS-16+ style sped-up reference
    clean_168 = varispeed_clean(src_arr, target_bar_frames, bars=bars)
    engine = S950Engine()
    samples = {"break": (src_arr, sr)}

    def build_prog(p):
        return build_s950_8th_program(
            n_src, sr, target_bar_frames, bars=bars,
            transpose_semis=p["zone_transpose"],
            adc_sr=p["sample_rate"],
            input_gain_db=p["input_gain_db"],
            clip_knee=p["clip_knee"],
            zone_filter=int(round(p["zone_filter"])),
            filter_sat=p["filter_saturation"],
            output_drive=p["output_drive"],
            gain=p["gain"],
        )

    # Start from our dull/saturated S950 preset so we can watch the agent recover the snare snap!
    specs = [
        ("sample_rate", 10000.0, 48000.0, 22050.0),
        ("input_gain_db", -6.0, 18.0, 4.0),
        ("clip_knee", 0.0, 0.6, 0.30),
        ("zone_filter", 40.0, 99.0, 88.0),
        ("filter_saturation", 0.0, 1.0, 0.25),
        ("output_drive", 0.0, 1.0, 0.20),
        ("gain", 0.5, 1.6, 0.95),
        ("zone_transpose", pitch_semis - 0.5, pitch_semis + 0.5, pitch_semis),
    ]

    init_params = {name: init for name, _, _, init in specs}
    dull_s950 = engine.render(build_prog(init_params), samples, total_frames, sr)

    res = hill_climb(engine, build_prog, specs, samples, clean_168, total_frames, sr, budget=budget, seed=11)
    best_s950 = engine.render(build_prog(res["best_params"]), samples, total_frames, sr)

    dull_wav = out_dir / "untouchables_168_s950_dull_start.wav"
    best_wav = out_dir / "untouchables_168_s950_hillclimbed.wav"
    tgt_wav = out_dir / "untouchables_168_clean_spedup.wav"
    write_wav_mono(dull_wav, dull_s950, sr)
    write_wav_mono(best_wav, best_s950, sr)
    write_wav_mono(tgt_wav, clean_168, sr)

    trace_payload = {
        "title": "Untouchables 168 BPM — S950 Hill-Climb Toward Clean EPS-16+ Snare Snap",
        "sample_rate": sr,
        "num_frames": total_frames,
        "audio": {
            "source": str(wav_path),
            "best": str(best_wav),
            "target": str(tgt_wav),
        },
        "audio_labels": {
            "source": "Source",
            "best": "Candidate",
            "target": "Target",
        },
        "summary": {k: v for k, v in res.items() if k != "trace"},
        "trace": res["trace"],
    }
    trace_path = root / "Visualizer" / "sample-trace.json"
    trace_path.write_text(json.dumps(trace_payload, indent=2))

    summary = {k: v for k, v in res.items() if k != "trace"}
    print(json.dumps(summary, indent=2))
    print(f"\nUpdated live Visualizer trace ({len(res['trace'])} steps): {trace_path}")
    print(f"Audition mapping in Electron Visualizer:\n  A (Source): Dull S950 start  ({dull_wav})\n  B (S950):   Hill-climbed S950 ({best_wav})\n  C (Target): Clean 168 BPM    ({tgt_wav})")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--hillclimb", action="store_true", help="Hill-climb S950 params to match clean 168 BPM snare snap")
    parser.add_argument("--budget", type=int, default=350)
    args = parser.parse_args()
    if args.hillclimb:
        run_hillclimb_to_clean(budget=args.budget)
    else:
        main()
