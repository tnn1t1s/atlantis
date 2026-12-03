#!/usr/bin/env python3
"""
Headless Agentic S950 Hill-Climbing Harness (Issue #6)

Zero external Python dependencies (uses stdlib ctypes + array + json + math + random).
Wraps Headless/libs950_headless.dylib for fast offline S950 rendering and C++ multi-res
STFT + onset + RMS + per-band scoring, enabling closed-loop hill-climbing on jungle breaks
with zero human in the loop.

Usage:
  python3 Headless/s950_hillclimb.py --self-test
"""

import argparse
import ctypes
import json
import math
import os
import random
import struct
import time
import wave
from pathlib import Path


class S950AudioScore(ctypes.Structure):
    _fields_ = [
        ("total_loss", ctypes.c_double),
        ("stft_sc", ctypes.c_double),
        ("stft_log_l1", ctypes.c_double),
        ("onset_l1", ctypes.c_double),
        ("rms_l1", ctypes.c_double),
        ("low_band", ctypes.c_double),
        ("mid_band", ctypes.c_double),
        ("high_band", ctypes.c_double),
    ]

    def to_dict(self):
        return {name: getattr(self, name) for name, _ in self._fields_}


class S950Engine:
    """Thin ctypes wrapper over libs950_headless.dylib."""

    def __init__(self, lib_path=None):
        if lib_path is None:
            lib_path = str(Path(__file__).resolve().parent / "libs950_headless.dylib")
        self.lib = ctypes.CDLL(lib_path)

        self.lib.s950_render_memory.argtypes = [
            ctypes.c_char_p,
            ctypes.c_char_p,
            ctypes.POINTER(ctypes.POINTER(ctypes.c_float)),
            ctypes.POINTER(ctypes.c_int),
            ctypes.POINTER(ctypes.c_int),
            ctypes.POINTER(ctypes.c_char_p),
            ctypes.c_int,
            ctypes.POINTER(ctypes.c_float),
            ctypes.POINTER(ctypes.c_float),
            ctypes.c_int,
            ctypes.c_double,
            ctypes.c_char_p,
            ctypes.c_int,
        ]
        self.lib.s950_render_memory.restype = ctypes.c_int

        self.lib.s950_score_buffers.argtypes = [
            ctypes.POINTER(ctypes.c_float),
            ctypes.POINTER(ctypes.c_float),
            ctypes.c_int,
            ctypes.c_double,
            ctypes.POINTER(S950AudioScore),
        ]
        self.lib.s950_score_buffers.restype = ctypes.c_int

    def render(self, program_dict, samples_map, num_frames, sample_rate=44100.0, midi_list=None):
        """Render mono float32 ctypes array in memory with zero disk I/O."""
        prog_bytes = json.dumps(program_dict).encode("utf-8")
        midi_bytes = json.dumps(midi_list).encode("utf-8") if midi_list is not None else None

        n_samps = len(samples_map)
        buf_ptrs = (ctypes.POINTER(ctypes.c_float) * n_samps)()
        lens = (ctypes.c_int * n_samps)()
        rates = (ctypes.c_int * n_samps)()
        names = (ctypes.c_char_p * n_samps)()

        # Keep references alive across the C call
        keepalive = []
        for i, (name, (c_arr, sr)) in enumerate(samples_map.items()):
            buf_ptrs[i] = c_arr
            lens[i] = len(c_arr)
            rates[i] = int(sr)
            nb = name.encode("utf-8")
            names[i] = nb
            keepalive.append((c_arr, nb))

        out_left = (ctypes.c_float * num_frames)()
        err_buf = ctypes.create_string_buffer(256)

        rc = self.lib.s950_render_memory(
            prog_bytes,
            midi_bytes,
            buf_ptrs,
            lens,
            rates,
            names,
            n_samps,
            out_left,
            None,
            num_frames,
            float(sample_rate),
            err_buf,
            256,
        )
        if rc != 0:
            raise RuntimeError(f"s950_render_memory failed ({rc}): {err_buf.value.decode()}")
        return out_left

    def score(self, cand_buf, target_buf, num_frames, sample_rate=44100.0):
        sc = S950AudioScore()
        rc = self.lib.s950_score_buffers(
            cand_buf, target_buf, num_frames, float(sample_rate), ctypes.byref(sc)
        )
        if rc != 0:
            raise RuntimeError(f"s950_score_buffers failed ({rc})")
        return sc.to_dict()


def read_wav_mono(path):
    """Pure-stdlib 16-bit PCM WAV reader returning (ctypes float array, sample_rate)."""
    with wave.open(str(path), "rb") as wf:
        sr = wf.getframerate()
        nch = wf.getnchannels()
        sw = wf.getsampwidth()
        nframes = wf.getnframes()
        raw = wf.readframes(nframes)
        if sw != 2:
            raise ValueError(f"Expected 16-bit PCM WAV, got {sw * 8}-bit")
        ints = struct.unpack(f"<{nframes * nch}h", raw)
        arr = (ctypes.c_float * nframes)()
        if nch == 1:
            for i in range(nframes):
                arr[i] = ints[i] / 32768.0
        else:
            inv = 1.0 / (32768.0 * nch)
            for i in range(nframes):
                s = 0
                base = i * nch
                for c in range(nch):
                    s += ints[base + c]
                arr[i] = s * inv
        return arr, sr


def write_wav_mono(path, c_arr, sr=44100):
    """Pure-stdlib 16-bit PCM WAV writer from a ctypes float array."""
    nframes = len(c_arr)
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(int(sr))
        ints = [max(-32768, min(32767, int(round(c_arr[i] * 32767.0)))) for i in range(nframes)]
        wf.writeframes(struct.pack(f"<{nframes}h", *ints))


def make_synthetic_break(num_frames, sr=44100):
    """Generates a punchy synthetic drum break (kick + snare + hat transients) for self-testing."""
    arr = (ctypes.c_float * num_frames)()
    rng = random.Random(42)
    step = num_frames // 8
    for i in range(num_frames):
        local = i % step
        hit = i // step
        t = local / sr
        v = 0.0
        if hit in (0, 3, 6):  # kick
            freq = 55.0 + 140.0 * math.exp(-t * 40.0)
            v += 0.85 * math.sin(2.0 * math.pi * freq * t) * math.exp(-t * 14.0)
        if hit in (2, 5, 7):  # snare
            tone = math.sin(2.0 * math.pi * 190.0 * t) * math.exp(-t * 25.0)
            noise = (rng.random() * 2.0 - 1.0) * math.exp(-t * 18.0)
            v += 0.45 * tone + 0.55 * noise
        # 8th-note hi-hat
        v += 0.22 * (rng.random() * 2.0 - 1.0) * math.exp(-t * 55.0)
        arr[i] = max(-1.0, min(1.0, v))
    return arr


def hill_climb(engine, build_program_fn, param_specs, samples_map, target_buf, num_frames, sr=44100.0, budget=500, seed=7):
    """
    Two-phase black-box hill-climber:
      1. Brief random global warm-start (~12% of budget) to avoid coarse local minima.
      2. Adaptive multi-scale coordinate descent + joint Gaussian probes.
    param_specs: list of (name, lo, hi, init_val)
    """
    rng = random.Random(seed)
    best_params = {name: float(init) for name, _, _, init in param_specs}
    best_audio = engine.render(build_program_fn(best_params), samples_map, num_frames, sr)
    best_score = engine.score(best_audio, target_buf, num_frames, sr)
    init_loss = best_score["total_loss"]

    evals = 1
    t0 = time.perf_counter()
    trace = [
        {
            "eval": 0,
            "phase": "init",
            "changed_param": "init",
            "params": dict(best_params),
            "score": dict(best_score),
        }
    ]

    # Phase 1: global warm-start
    warm_evals = min(max(16, budget // 8), max(0, budget - 1))
    for _ in range(warm_evals):
        cand = {name: rng.uniform(lo, hi) for name, lo, hi, _ in param_specs}
        audio = engine.render(build_program_fn(cand), samples_map, num_frames, sr)
        sc = engine.score(audio, target_buf, num_frames, sr)
        evals += 1
        if sc["total_loss"] < best_score["total_loss"]:
            best_params = cand
            best_score = sc
            trace.append(
                {
                    "eval": evals,
                    "phase": "warm_start",
                    "changed_param": "global",
                    "params": dict(best_params),
                    "score": dict(best_score),
                }
            )

    # Phase 2: adaptive multi-scale coordinate + joint perturbation hill-climbing
    step_scale = 0.25

    while evals < budget:
        improved_round = False
        # Coordinate descent sweep with +/- step probes
        for name, lo, hi, _ in param_specs:
            if evals >= budget:
                break
            span = hi - lo
            delta = span * step_scale
            for sign in (-1.0, 1.0):
                if evals >= budget:
                    break
                cand = dict(best_params)
                cand[name] = max(lo, min(hi, best_params[name] + sign * delta))
                if abs(cand[name] - best_params[name]) < 1e-9:
                    continue
                audio = engine.render(build_program_fn(cand), samples_map, num_frames, sr)
                sc = engine.score(audio, target_buf, num_frames, sr)
                evals += 1
                if sc["total_loss"] < best_score["total_loss"]:
                    best_params = cand
                    best_score = sc
                    improved_round = True
                    trace.append(
                        {
                            "eval": evals,
                            "phase": "coordinate",
                            "changed_param": name,
                            "delta_sign": int(sign),
                            "params": dict(best_params),
                            "score": dict(best_score),
                        }
                    )
                    break

        # Random joint perturbation probe to escape diagonal valleys
        if not improved_round and evals < budget:
            for _ in range(min(4, budget - evals)):
                cand = dict(best_params)
                for name, lo, hi, _ in param_specs:
                    span = hi - lo
                    cand[name] = max(lo, min(hi, best_params[name] + rng.gauss(0.0, span * step_scale * 0.6)))
                audio = engine.render(build_program_fn(cand), samples_map, num_frames, sr)
                sc = engine.score(audio, target_buf, num_frames, sr)
                evals += 1
                if sc["total_loss"] < best_score["total_loss"]:
                    best_params = cand
                    best_score = sc
                    improved_round = True
                    trace.append(
                        {
                            "eval": evals,
                            "phase": "joint",
                            "changed_param": "joint",
                            "params": dict(best_params),
                            "score": dict(best_score),
                        }
                    )

        if not improved_round:
            step_scale *= 0.55
            if step_scale < 0.002:
                break

    elapsed = time.perf_counter() - t0
    return {
        "init_loss": init_loss,
        "best_loss": best_score["total_loss"],
        "reduction_pct": 100.0 * (1.0 - best_score["total_loss"] / max(1e-12, init_loss)),
        "best_params": best_params,
        "best_score": best_score,
        "evals": evals,
        "elapsed_sec": elapsed,
        "evals_per_sec": evals / max(1e-9, elapsed),
        "trace": trace,
    }


def run_self_test(trace_out=None):
    sr = 44100
    num_frames = sr // 2  # 0.5s 4-slice jungle pattern
    engine = S950Engine()
    src = make_synthetic_break(sr, sr)
    samples = {"break": (src, sr)}

    def build_prog(p):
        return {
            "name": "SELF_TEST",
            "gain": p["gain"],
            "dac_mode": "zoh",
            "dac_oversample": 2,
            "filter_saturation": p["filter_saturation"],
            "output_drive": p["output_drive"],
            "input_stage": {
                "enabled": True,
                "sample_rate": p["sample_rate"],
                "input_gain_db": p["input_gain_db"],
                "clip_knee": 0.3,
                "anti_alias": True,
                "bit_depth": 12,
            },
            "keygroups": [
                {
                    "sample": "break",
                    "low_key": 36 + k,
                    "high_key": 36 + k,
                    "root_pitch": 36 + k,
                    "start_frame": k * (sr // 4),
                    "end_frame": (k + 1) * (sr // 4),
                    "one_shot": True,
                    "constant_pitch": True,
                    "choke_group": 1,
                    "zone_filter": int(round(p["zone_filter"])),
                    "zone_transpose": p["zone_transpose"],
                }
                for k in range(4)
            ],
            "midi": [
                {"type": "note_on", "note": 36 + k, "velocity": 120, "sample": k * (num_frames // 4)}
                for k in range(4)
            ],
        }

    # Ground-truth S950 jungle break target
    truth = {
        "gain": 0.85,
        "filter_saturation": 0.55,
        "output_drive": 0.35,
        "sample_rate": 16000.0,
        "input_gain_db": 9.0,
        "zone_filter": 58.0,
        "zone_transpose": -2.5,
    }
    target_buf = engine.render(build_prog(truth), samples, num_frames, sr)

    # Scrambled starting point far from truth
    specs = [
        ("gain", 0.3, 1.2, 0.50),
        ("filter_saturation", 0.0, 1.0, 0.05),
        ("output_drive", 0.0, 1.0, 0.0),
        ("sample_rate", 8000.0, 44100.0, 38000.0),
        ("input_gain_db", -6.0, 24.0, 0.0),
        ("zone_filter", 20.0, 99.0, 95.0),
        ("zone_transpose", -7.0, 7.0, 2.0),
    ]

    result = hill_climb(engine, build_prog, specs, samples, target_buf, num_frames, sr, budget=500)

    if trace_out:
        out_path = Path(trace_out).resolve()
        out_path.parent.mkdir(parents=True, exist_ok=True)
        audio_dir = out_path.parent / "audio"
        audio_dir.mkdir(parents=True, exist_ok=True)
        src_wav = audio_dir / "source.wav"
        tgt_wav = audio_dir / "target.wav"
        best_wav = audio_dir / "best.wav"
        best_buf = engine.render(build_prog(result["best_params"]), samples, num_frames, sr)
        write_wav_mono(src_wav, src, sr)
        write_wav_mono(tgt_wav, target_buf, sr)
        write_wav_mono(best_wav, best_buf, sr)

        payload = {
            "title": "S950 Synthetic Jungle Break Self-Recovery",
            "sample_rate": sr,
            "num_frames": num_frames,
            "truth": truth,
            "audio": {
                "source": str(src_wav),
                "target": str(tgt_wav),
                "best": str(best_wav),
            },
            "summary": {k: v for k, v in result.items() if k != "trace"},
            "trace": result["trace"],
        }
        out_path.write_text(json.dumps(payload, indent=2))
        print(f"Wrote trace ({len(result['trace'])} steps) to {out_path}")

    summary = {k: v for k, v in result.items() if k != "trace"}
    print(json.dumps(summary, indent=2))
    assert result["reduction_pct"] > 90.0, f"Expected >90% loss reduction, got {result['reduction_pct']:.2f}%"
    print(f"PASS: Self-recovery reduced loss by {result['reduction_pct']:.2f}% in {result['evals']} evals ({result['evals_per_sec']:.1f} evals/sec)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="Headless S950 agentic hill-climbing harness")
    parser.add_argument("--self-test", action="store_true", help="Run synthetic self-recovery benchmark")
    parser.add_argument("--trace-out", type=str, default=None, help="Write JSON hill-climbing trace + WAVs for Visualizer")
    args = parser.parse_args()
    if args.self_test:
        run_self_test(trace_out=args.trace_out)
    else:
        parser.print_help()
