#!/usr/bin/env python3
"""Check an unpacked Linux package: the VST3 must sound the same as the command-line renderer.

  pip install pedalboard mido numpy
  python3 scripts/check_plugin_matches_engine.py <unpacked Atlantis-linux-... folder>

Both are rendered in stereo: a mono S1000 render is 3 dB louder, because it is not panned.
Makes its own test sound, so it needs no samples.
"""
import json, math, struct, subprocess, sys, tempfile, wave
from pathlib import Path

import numpy as np
from mido import Message

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "Headless"))
from s950_pedalboard import load_s950_vst3, set_program  # noqa: E402

SR = 44100
package = Path(sys.argv[1]).resolve()
tmp = Path(tempfile.mkdtemp())

with wave.open(str(tmp / "tone.wav"), "wb") as f:
    f.setnchannels(1); f.setsampwidth(2); f.setframerate(SR)
    f.writeframes(b"".join(struct.pack("<h", int(9000 * sum(math.sin(2 * math.pi * hz * h * n / SR) / h
                  for hz in (56, 58) for h in range(1, 6)))) for n in range(SR)))

notes = [(60, 0.0, 0.9), (67, 1.0, 0.9), (55, 2.0, 0.9)]
(tmp / "notes.json").write_text(json.dumps(
    [{"note": n, "velocity": 110, "time": t, "duration": d} for n, t, d in notes]))
midi = [m for n, t, d in notes for m in (Message("note_on", note=n, velocity=110, time=t),
                                         Message("note_off", note=n, velocity=0, time=t + d))]
plugin = load_s950_vst3(package / "Atlantis.vst3")
failed = False

for model in ("s950", "s1000"):
    for cutoff in (99, 45):
        program = {"schema_version": 2, "model": model,
                   "samples": [{"id": "tone", "uri": str(tmp / "tone.wav"), "nominal_pitch": 60,
                                "loops": True, "loop": {"from_frame": 11025, "to_frame": 33075}}],
                   "program": {"name": "CHECK", "keygroups": [{"low_key": 0, "high_key": 127,
                               "zones": [{"sample_id": "tone", "filter": cutoff}]}]}}
        (tmp / "program.json").write_text(json.dumps(program))
        subprocess.run([str(package / "bin/s950_render"), "--program", str(tmp / "program.json"), "--midi",
                        str(tmp / "notes.json"), "--out", str(tmp / "engine.wav"), "--frames", str(3 * SR),
                        "--pcm16"], check=True, stdout=subprocess.DEVNULL)
        with wave.open(str(tmp / "engine.wav")) as f:
            engine = np.frombuffer(f.readframes(f.getnframes()), "<i2").reshape(-1, 2).T / 32768
        set_program(plugin, program)
        heard = plugin(midi, duration=3.0, sample_rate=SR, num_channels=2, reset=True)
        n = min(engine.shape[1], heard.shape[1])
        peak = float(np.abs(engine).max())
        worst = float(np.abs(engine[:, :n] - heard[:, :n]).max())
        ok = peak > 0.05 and worst < 0.001
        failed |= not ok
        print(f"{'PASS' if ok else 'FAIL'} {model} filter {cutoff}: peak {peak:.3f}, largest difference {worst:.6f}")

sys.exit(failed)
