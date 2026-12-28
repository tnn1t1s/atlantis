#!/usr/bin/env python3
"""
Atlantis MIDI Player & Audio Faithfulness / Glitch Analyzer

Puts both the C++ Headless engine and the installed Atlantis VST3/AU plugins
(via Spotify Pedalboard) through a battery of real-world MIDI stress tests:
  1. Single-hit 808 BD fidelity (peak, RMS, DC offset, HF click/discontinuity ratio)
  2. Rapid 3-hit & 6-hit 808 BD retrigger stress test (reproduces hard-clip crackle)
  3. Full 808 multi-voice drum groove (BD, SN, CH, OH, CP, CB, LT, HT)
  4. Installed VST3 & AU Pedalboard live MIDI trigger verification

Usage:
  uv run --with pedalboard --with mido --with numpy python3 Headless/verify_audio_faithfulness.py
"""

import ctypes
import json
import math
import os
import subprocess
import sys
import wave
import struct
import numpy as np

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DISK_808 = os.path.join(REPO, "test_disks/images/polynominal/808.img")
VST3_PATH = os.path.expanduser("~/Library/Audio/Plug-Ins/VST3/Atlantis.vst3")
AU_PATH   = os.path.expanduser("~/Library/Audio/Plug-Ins/Components/Atlantis.component")
LIB_PATH  = os.path.join(REPO, "Headless/libs950_headless.dylib")
INSPECT   = os.path.join(REPO, "Headless/s950_disk_inspect")


def analyze_audio(name: str, audio: np.ndarray, sr: int = 44100):
    """Compute comprehensive faithfulness and glitch/crackle diagnostics."""
    if audio.ndim == 2:
        mono = 0.5 * (audio[0] + audio[1])
    else:
        mono = audio.astype(np.float64)

    n = len(mono)
    peak = float(np.max(np.abs(mono))) if n else 0.0
    rms  = float(np.sqrt(np.mean(mono ** 2))) if n else 0.0
    dc   = float(np.mean(mono)) if n else 0.0
    nans = int(np.sum(~np.isfinite(mono)))

    # Hard-clip detector (samples pinned at >= 0.999)
    clipped_samples = int(np.sum(np.abs(mono) >= 0.999))
    clip_pct = 100.0 * clipped_samples / max(1, n)

    # Discontinuity / click detector: max single-sample jump |x[n] - x[n-1]|
    diffs = np.abs(np.diff(mono)) if n > 1 else np.zeros(1)
    max_jump = float(np.max(diffs))
    big_jumps = int(np.sum(diffs > 0.25))

    # High-frequency crackle energy (> 4 kHz) vs total energy (especially telling on a 55 Hz 808 kick!)
    spec = np.abs(np.fft.rfft(mono * np.hanning(n))) ** 2
    freqs = np.fft.rfftfreq(n, d=1.0 / sr)
    total_e = float(np.sum(spec)) + 1e-18
    hf_e    = float(np.sum(spec[freqs > 4000.0]))
    hf_db   = 10.0 * math.log10(hf_e / total_e + 1e-18)

    print(f"\n[{name}]")
    print(f"  peak={peak:.4f}  rms={rms:.4f}  dc={dc:+.5f}  NaN/Inf={nans}")
    print(f"  clipped_samples={clipped_samples} ({clip_pct:.3f}%)  max_jump={max_jump:.4f}  jumps>0.25={big_jumps}")
    print(f"  HF (>4kHz) energy ratio={hf_db:+.2f} dB")

    return {
        "peak": peak,
        "rms": rms,
        "dc": dc,
        "nans": nans,
        "clipped_samples": clipped_samples,
        "max_jump": max_jump,
        "big_jumps": big_jumps,
        "hf_db": hf_db,
    }


def extract_808_bd_wav(out_wav: str):
    """Render a clean single 808 BD hit from 808.img via s950_disk_inspect."""
    subprocess.run([INSPECT, DISK_808, "--render", out_wav], check=True, capture_output=True)
    with wave.open(out_wav, "rb") as w:
        raw = w.readframes(w.getnframes())
        ch = w.getnchannels()
        sr = w.getframerate()
        arr = np.frombuffer(raw, dtype=np.int16).astype(np.float32) / 32768.0
        if ch == 2:
            arr = arr.reshape(-1, 2).T
        return arr, sr


def render_headless(prog_dict: dict, midi_events: list, num_frames: int, sr: int = 44100):
    lib = ctypes.CDLL(LIB_PATH)
    lib.s950_render_json.argtypes = [
        ctypes.c_char_p, ctypes.c_char_p,
        ctypes.POINTER(ctypes.c_float), ctypes.POINTER(ctypes.c_float),
        ctypes.c_int, ctypes.c_double, ctypes.c_char_p, ctypes.c_int
    ]
    lib.s950_render_json.restype = ctypes.c_int

    out_l = np.zeros(num_frames, dtype=np.float32)
    out_r = np.zeros(num_frames, dtype=np.float32)
    err = ctypes.create_string_buffer(256)
    rc = lib.s950_render_json(
        json.dumps(prog_dict).encode("utf-8"),
        json.dumps(midi_events).encode("utf-8"),
        out_l.ctypes.data_as(ctypes.POINTER(ctypes.c_float)),
        out_r.ctypes.data_as(ctypes.POINTER(ctypes.c_float)),
        num_frames,
        float(sr),
        err,
        256,
    )
    if rc != 0:
        raise RuntimeError(f"s950_render_json failed ({rc}): {err.value.decode()}")
    return np.vstack([out_l, out_r])


def main():
    sr = 44100
    print("=== Atlantis MIDI Player & Audio Faithfulness Analyzer ===")

    if not os.path.exists(DISK_808):
        print(f"ERROR: Missing test disk {DISK_808}")
        sys.exit(1)

    # 1. Single 808 BD hit directly from 808.img
    bd_wav = "/tmp/atlantis_808_bd_single.wav"
    bd_audio, bd_sr = extract_808_bd_wav(bd_wav)
    m_single = analyze_audio("1. Single 808.img BD hit (s950_disk_inspect)", bd_audio, bd_sr)

    # 2. Rapid 6-click 808 BD retriggering at 250 ms intervals with hot gain=1.6 (forcing >1.5x peak sum!)
    prog_bd = {
        "schema_version": "2.0.0",
        "model": "s950",
        "hardware": {
            "sample_rate_hz": sr,
            "output_gain": 1.6,
            "dac_mode": "linear",
            "dac_oversample": 2,
            "filter_saturation": 0.0,
            "output_drive": 0.0,
        },
        "samples": [
            {"id": "BD", "name": "BD", "source": {"type": "file", "uri": bd_wav}, "nominal_pitch": 36, "replay_mode": "one_shot"}
        ],
        "program": {
            "name": "808_BD_STRESS",
            "keygroups": [
                {
                    "index": 1, "low_key": 36, "high_key": 36, "velocity_switch_threshold": 128,
                    "zones": [{"role": "soft", "sample_id": "BD", "filter": 99, "loudness": 0}],
                    "constant_pitch": True, "one_shot": True
                }
            ]
        }
    }

    # Test with 6 hits spaced 250ms apart (overlapping 1.4s 808 tails!)
    midi_rapid = [{"type": "note_on", "note": 36, "velocity": 110, "time": i * 0.25} for i in range(6)]
    out_rapid = render_headless(prog_bd, midi_rapid, int(sr * 2.5), sr)
    m_rapid = analyze_audio("2. Rapid 6x 808 BD clicks (250ms spacing, overlapping tails, output_drive=0)", out_rapid, sr)

    # Same 6x test with soft analog output limiting (output_drive=0.25)
    prog_bd_soft = json.loads(json.dumps(prog_bd))
    prog_bd_soft["hardware"]["output_drive"] = 0.25
    out_rapid_soft = render_headless(prog_bd_soft, midi_rapid, int(sr * 2.5), sr)
    m_rapid_soft = analyze_audio("3. Rapid 6x 808 BD clicks (250ms spacing, analog soft-clip output_drive=0.25)", out_rapid_soft, sr)

    # 4. Pedalboard live MIDI player against installed Atlantis.vst3 and Atlantis.component
    try:
        import mido
        from pedalboard import load_plugin

        for label, ppath in [("4a. Pedalboard VST3 rapid MIDI trigger", VST3_PATH),
                             ("4b. Pedalboard AU rapid MIDI trigger", AU_PATH)]:
            plugin = load_plugin(ppath)
            msgs = []
            for i in range(6):
                t = i * 0.20
                msgs.append(mido.Message("note_on",  note=36 + (i % 4) * 2, velocity=110, time=t))
                msgs.append(mido.Message("note_off", note=36 + (i % 4) * 2, velocity=0,   time=t + 0.15))
            # Sort by absolute time, convert to delta? Pedalboard takes absolute time in seconds!
            out_pb = plugin(msgs, duration=1.8, sample_rate=float(sr))
            analyze_audio(label, out_pb, sr)
    except Exception as e:
        print(f"\n[Pedalboard check skipped/error]: {e}")

    print("\n=== Diagnosis Summary ===")
    if m_rapid["clipped_samples"] > 0:
        print(f"REPRODUCED CRACKLE: Rapid 808 BD hits produced {m_rapid['clipped_samples']} hard-clipped samples "
              f"(max_jump={m_rapid['max_jump']:.4f}, HF={m_rapid['hf_db']:+.2f} dB vs single hit {m_single['hf_db']:+.2f} dB)!")
    else:
        print("No hard clipping in headless 6x 808 BD render.")


if __name__ == "__main__":
    main()
