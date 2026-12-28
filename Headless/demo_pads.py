"""
Issue #9, atmospheric pads from a sampled chord, run headless through Pedalboard with checks.

A stereo synth chord (rendered by the JD-990 in tnn1t1s/jd990-pedalboard, or any held chord) is
recorded into Atlantis, looped, mapped across the keyboard and played as parallel chords; the
played progression is then recorded from the sampler's output into a new take. Done on the
S10000 (stereo, 16-bit) and the S9500 (mono, 12-bit). WAVs go to OUT_DIR for listening.

  uv run --no-project --with pedalboard --with mido --with numpy --with soundfile \\
      python Headless/demo_pads.py OUT_DIR CHORD.wav --root 48

CHORD.wav is read from --from-s for --seconds; --root is the MIDI note of the chord's root.
To make the JD-990 chord:  (in jd990-pedalboard)  uv run python scripts/render.py examples/cm9_pad.json cm9.wav
"""
import argparse, os, sys

import numpy as np
import soundfile as sf
from mido import Message
from pedalboard import load_plugin

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from atlantis_state import load_program, record, takes_from  # noqa: E402

VST3 = os.path.expanduser("~/Library/Audio/Plug-Ins/VST3/Atlantis.vst3")
SR = 44100                       # host rate for playback renders
PROGRESSION = [0, 3, 5, 1]       # C, Eb, F, Db above the root: parallel minor-ninth chords
CHORD_S = 1.6                    # seconds per chord in the progression
fails = 0


def check(cond, what):
    global fails
    print(("PASS " if cond else "FAIL ") + what, flush=True)
    fails += 0 if cond else 1


def log_spectrum(x, sr, lo=80.0, hi=4000.0, bins_per_semi=8):
    """Magnitude spectrum resampled onto a log-frequency axis (bins_per_semi per semitone)."""
    spec = np.abs(np.fft.rfft(x * np.hanning(len(x))))
    f = np.fft.rfftfreq(len(x), 1 / sr)
    n = int(12 * np.log2(hi / lo) * bins_per_semi)
    grid = lo * 2 ** (np.arange(n) / (12 * bins_per_semi))
    return np.log1p(np.interp(grid, f, spec))


def semitone_shift(ref, seg, sr, bins_per_semi=8, max_semi=8):
    """Transposition of seg against ref, in semitones, by cross-correlating log spectra."""
    a, b = log_spectrum(ref, sr), log_spectrum(seg, sr)
    a, b = a - a.mean(), b - b.mean()
    best, arg = -np.inf, 0
    for k in range(-max_semi * bins_per_semi, max_semi * bins_per_semi + 1):
        c = np.dot(a[max(0, -k):len(a) - max(0, k)], b[max(0, k):len(b) - max(0, -k)])
        if c > best:
            best, arg = c, k
    return arg / bins_per_semi


def zero_cross_near(x, i):
    """Nearest upward zero crossing of the mono sum to frame i."""
    m = x.mean(0)
    z = np.nonzero((m[:-1] <= 0) & (m[1:] > 0))[0]
    return int(z[np.argmin(np.abs(z - i))]) if len(z) else i


def play(p, root, duration):
    msgs, t = [], 0.0
    for k in PROGRESSION:
        msgs += [Message("note_on", note=root + k, velocity=100, time=t),
                 Message("note_off", note=root + k, time=t + CHORD_S - 0.05)]
        t += CHORD_S
    return p(msgs, duration=duration, sample_rate=SR, num_channels=2)


def pad_program(wav, root, model, loop_from, loop_to):
    """The take across the whole keyboard, looped back and forth over its middle, with a slow swell."""
    return {
        "name": "PAD", "model": model, "sample_rate": SR,
        "keygroups": [{
            "sample": wav, "low_key": 0, "high_key": 127, "root_pitch": root,
            "constant_pitch": False, "one_shot": False,
            "loops": True, "alternates": True,
            "loop_from": loop_from, "loop_to": loop_to,
            "zone_filter": 80, "vca_attack": 30, "vca_release": 50,
        }],
    }


def run(model, out, chord, src_rate, root, seconds):
    s1000 = model == "s1000"
    tag = "S10000" if s1000 else "S9500"
    print(f"\n#9 on the {tag}", flush=True)

    # 1. Record the chord from the input.
    p = load_plugin(VST3)
    record(p, {"model": model, "source": "input", "start": "at_once", "seconds": seconds,
               "bandwidth_hz": 20000 if s1000 else 16000, "root_note": root, "stereo": s1000})
    p.process(np.hstack([chord, np.zeros((2, 4096), np.float32)]), src_rate, buffer_size=512, reset=False)
    takes, _, _ = takes_from(p)
    check(len(takes) == 1, f"#9 {tag}: chord recorded")
    if not takes:
        return
    attrs, x = takes[0]
    rate = int(attrs["rate"])
    wav = os.path.join(out, f"09-{model}-take.wav")
    sf.write(wav, x.T, rate)
    check(x.shape[0] == (2 if s1000 else 1), f"#9 {tag}: {'stereo' if s1000 else 'mono'} take at {rate} Hz")
    if s1000:
        c = float(np.corrcoef(x[0], x[1])[0, 1])
        check(c < 0.9, f"#9 {tag}: the chorus width survives, L/R correlation {c:.2f}")

    # 2. Loop the middle of the take and map it across the keyboard.
    n = x.shape[1]
    q = load_plugin(VST3)
    load_program(q, pad_program(wav, root, model, zero_cross_near(x, int(0.35 * n)), zero_cross_near(x, int(0.85 * n))))

    # Held for longer than the take: the loop has to carry it.
    hold_s = 2.5 * n / rate
    held = q([Message("note_on", note=root, velocity=100, time=0.0), Message("note_off", note=root, time=hold_s)],
             duration=hold_s + 0.5, sample_rate=SR, num_channels=2)
    late = held[0, int((hold_s - 0.5) * SR):int(hold_s * SR)]
    check(np.sqrt((late ** 2).mean()) > 0.01, f"#9 {tag}: still sounding at {hold_s:.1f} s from a {n / rate:.1f} s take")

    # 3. Parallel chords, and each chord's measured transposition.
    dur = CHORD_S * len(PROGRESSION) + 1.0
    y = play(q, root, dur)
    sf.write(os.path.join(out, f"09-{model}-progression.wav"), y.T, SR)
    seg = lambda i: y[0, int((i * CHORD_S + 0.5) * SR):int((i * CHORD_S + 1.4) * SR)]
    shifts = [semitone_shift(seg(0), seg(i), SR) for i in range(len(PROGRESSION))]
    print("     measured shifts (semitones):", " ".join(f"{s:+.2f}" for s in shifts))
    check(all(abs(s - k) <= 0.25 for s, k in zip(shifts, PROGRESSION)),
          f"#9 {tag}: the chord moves in parallel, C Eb F Db = +0 +3 +5 +1")

    # 4. Resample the played progression into a new take.
    record(q, {"model": model, "source": "output", "start": "note", "seconds": dur,
               "bandwidth_hz": 20000 if s1000 else 16000, "root_note": root, "stereo": s1000})
    play(q, root, dur + 0.3)
    takes, _, _ = takes_from(q)
    check(len(takes) == 1, f"#9 {tag}: the progression was resampled into a new take")
    if takes:
        ra, r = takes[0]
        sf.write(os.path.join(out, f"09-{model}-resampled.wav"), r.T, int(ra["rate"]))
        check(r.shape[1] / int(ra["rate"]) > 0.9 * dur, f"#9 {tag}: resampled take is {r.shape[1] / int(ra['rate']):.1f} s")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out")
    ap.add_argument("chord")
    ap.add_argument("--root", type=int, required=True, help="MIDI note of the chord's root")
    ap.add_argument("--from-s", type=float, default=1.0, help="start of the part to record, seconds")
    ap.add_argument("--seconds", type=float, default=4.0, help="length to record, seconds")
    args = ap.parse_args()
    os.makedirs(args.out, exist_ok=True)
    x, sr = sf.read(args.chord, dtype="float32", always_2d=True)
    x = x.T if x.shape[1] == 2 else np.vstack([x[:, 0], x[:, 0]])
    x = x[:, int(args.from_s * sr):int((args.from_s + args.seconds) * sr)]
    x = x * (0.5 / max(np.abs(x).max(), 1e-9))
    for model in ("s1000", "s950"):
        run(model, args.out, x.astype(np.float32), sr, args.root, args.seconds)
    print("\nFAILURES:", fails, "   WAVs in", args.out)
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
