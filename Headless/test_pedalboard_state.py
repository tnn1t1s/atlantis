#!/usr/bin/env python3
"""
Regression test for issue #21: a JSON program set through Pedalboard reaches Atlantis,
in both the VST3 and the AU build.

Run with:
  uv run --with pedalboard --with mido --with numpy python3 Headless/test_pedalboard_state.py
"""

import json
import sys
import tempfile
import wave
from pathlib import Path

import numpy as np
from mido import Message

sys.path.insert(0, str(Path(__file__).resolve().parent))
from s950_pedalboard import DEFAULT_AU, DEFAULT_VST3, _plugin_chunk, _program_bytes, set_program  # noqa: E402
from pedalboard import load_plugin  # noqa: E402

# A decaying 220 Hz burst, 0.2 s mono 16-bit: the test needs no audio from the repo.
WAV = Path(tempfile.mkdtemp()) / "burst.wav"
with wave.open(str(WAV), "wb") as w:
    t = np.arange(8820) / 44100.0
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(44100)
    w.writeframes((np.sin(2 * np.pi * 220 * t) * np.exp(-t * 15) * 0.8 * 32767).astype("<i2").tobytes())


def program(gain):
    n = wave.open(str(WAV)).getnframes()
    return {"name": "STATE_TEST", "sample_rate": 44100, "gain": gain,
            "keygroups": [{"sample": str(WAV), "low_key": 60, "high_key": 60, "root_pitch": 60,
                           "start_frame": 0, "end_frame": n, "one_shot": True, "constant_pitch": True}]}


def peak(plugin):
    note = [Message("note_on", note=60, velocity=127, time=0.0), Message("note_off", note=60, velocity=0, time=0.1)]
    return float(np.abs(plugin(note, duration=0.3, sample_rate=44100, num_channels=2)).max())


def check(path):
    plugin = load_plugin(str(path))
    default = peak(plugin)
    set_program(plugin, program(0.1))
    quiet = peak(plugin)
    assert _program_bytes(_plugin_chunk(plugin.raw_state)) == json.dumps(program(0.1)).encode(), "state read back is not the program sent"
    set_program(plugin, program(0.9))
    loud = peak(plugin)
    print(f"{path.name}: default {default:.4f}, gain 0.1 {quiet:.4f}, gain 0.9 {loud:.4f}")
    assert loud > 0.05 and quiet > 0.0, "the program renders silence"
    assert loud > 4 * quiet, "gain has no effect: the program was not adopted"
    assert abs(loud - default) > 1e-3 or abs(quiet - default) > 1e-3, "output equals the default program"


if __name__ == "__main__":
    for p in (DEFAULT_VST3, DEFAULT_AU):
        assert p.exists(), f"plugin not installed at {p}"
        check(p)
    print("ok")
