"""
Three resampling use cases from the issues, run headless through Pedalboard, with checks.

  #8  Pitch up, record, pitch back down
  #12 Freeze a filter performance into breakbeat slices
  #4  Layer three EQ'd breaks, overdrive the sum, record the composite, chop it

Each writes WAV files to the output folder, for listening, and prints PASS/FAIL lines.
No break audio is in the repository; pass your own:

  uv run --no-project --with pedalboard --with mido --with numpy --with soundfile \\
      python Headless/demo_resampling_use_cases.py OUT_DIR AMEN.wav APACHE.wav THIRD.wav

AMEN.wav is read as 4 bars, APACHE.wav as 2 bars and THIRD.wav as 1 bar; pass --bars to
change that (e.g. --bars 4,2,1).
"""
import argparse, os, sys

import numpy as np
import soundfile as sf
from mido import Message
from pedalboard import Pedalboard, Distortion, HighpassFilter, LowpassFilter, PeakFilter, load_plugin

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from atlantis_state import load_program, record, takes_from  # noqa: E402

VST3 = os.path.expanduser("~/Library/Audio/Plug-Ins/VST3/Atlantis.vst3")
SR = 44100
fails = 0


def check(cond, what):
    global fails
    print(("PASS " if cond else "FAIL ") + what, flush=True)
    fails += 0 if cond else 1


def read_bar(path, bars_in_file):
    """The first bar of a break, as stereo float32 at 44.1 kHz."""
    x, sr = sf.read(path, dtype="float32", always_2d=True)
    assert sr == SR, f"{path}: expected 44.1 kHz, got {sr}"
    x = x.T if x.shape[1] == 2 else np.vstack([x[:, 0], x[:, 0]])
    return x[:, : int(x.shape[1] / bars_in_file)]


def stretch(x, new_len):
    """Resample by linear interpolation: speed and pitch change together, as on a deck."""
    old = np.arange(x.shape[1])
    new = np.linspace(0, x.shape[1] - 1, new_len)
    return np.vstack([np.interp(new, old, ch) for ch in x]).astype(np.float32)


def hf_ratio(x, sr, split_hz=6000):
    """Share of spectral energy above split_hz."""
    spec = np.abs(np.fft.rfft(x)) ** 2
    f = np.fft.rfftfreq(len(x), 1 / sr)
    return spec[f >= split_hz].sum() / max(spec.sum(), 1e-12)


def centroid(x, sr):
    spec = np.abs(np.fft.rfft(x * np.hanning(len(x))))
    f = np.fft.rfftfreq(len(x), 1 / sr)
    return (spec * f).sum() / max(spec.sum(), 1e-12)


def crest_db(x):
    return 20 * np.log10(np.abs(x).max() / max(np.sqrt((x ** 2).mean()), 1e-12))


def take_to_wav(take, path):
    attrs, x = take
    sf.write(path, x.T, int(attrs["rate"]))
    return path, int(attrs["rate"]), x


def render_notes(p, notes, duration):
    """notes: list of (key, start_s, length_s)."""
    msgs = []
    for key, t0, ln in notes:
        msgs += [Message("note_on", note=key, velocity=110, time=t0), Message("note_off", note=key, time=t0 + ln)]
    msgs.sort(key=lambda m: m.time)
    return p(msgs, duration=duration, sample_rate=SR, num_channels=2)


def slice_program(wav, frames, n_slices, low_key, model):
    """One-shot slices of a WAV across consecutive keys, at constant pitch."""
    step = frames // n_slices
    return {
        "name": "SLICES", "model": model, "sample_rate": SR,
        "keygroups": [
            {"sample": wav, "low_key": low_key + i, "high_key": low_key + i, "root_pitch": low_key + i,
             "start_frame": i * step, "end_frame": (i + 1) * step, "one_shot": True,
             "constant_pitch": True, "zone_filter": 99}
            for i in range(n_slices)
        ],
    }


def case_8(out, amen):
    """Play a bar 5 semitones fast into the S950, record it, play it 5 semitones down."""
    print("\n#8 pitch up, record, pitch back down", flush=True)
    bar = amen
    up = 2 ** (5 / 12)                                   # 33 1/3 -> about 45 RPM
    fast = stretch(bar, int(bar.shape[1] / up))
    lead = np.zeros((2, int(0.1 * SR)), dtype=np.float32)

    def take_of(audio, seconds):
        p = load_plugin(VST3)
        record(p, {"model": "s950", "source": "input", "start": "at_once",
                   "seconds": seconds, "bandwidth_hz": 10000, "root_note": 60})
        p.process(np.hstack([audio, lead]), SR, buffer_size=512, reset=False)
        takes, _, _ = takes_from(p)
        return p, takes

    bar_s = bar.shape[1] / SR
    p_fast, t_fast = take_of(fast, bar_s / up)
    p_flat, t_flat = take_of(bar, bar_s)
    check(len(t_fast) == 1 and len(t_flat) == 1, "#8: both takes recorded")
    if len(t_fast) != 1 or len(t_flat) != 1:
        return

    # Each plugin is left playing its own take as MONITOR.
    slowed = render_notes(p_fast, [(55, 0.0, bar_s + 0.2)], bar_s + 0.4)
    direct = render_notes(p_flat, [(60, 0.0, bar_s + 0.2)], bar_s + 0.4)
    sf.write(os.path.join(out, "08-direct.wav"), direct.T, SR)
    sf.write(os.path.join(out, "08-pitched-up-then-down.wav"), slowed.T, SR)

    def sounding_s(y):
        env = np.abs(y[0]) > 0.01
        idx = np.nonzero(env)[0]
        return (idx[-1] - idx[0]) / SR if len(idx) else 0.0

    check(t_fast[0][1].shape[1] < 0.8 * t_flat[0][1].shape[1],
          f"#8: the sped-up take uses {t_fast[0][1].shape[1] / t_flat[0][1].shape[1]:.0%} of the memory")
    check(abs(sounding_s(slowed) - sounding_s(direct)) < 0.05,
          f"#8: played 5 semitones down it lasts as long as the bar ({sounding_s(slowed):.2f} s vs {sounding_s(direct):.2f} s)")
    hs, hd = hf_ratio(slowed[0], SR, 5000), hf_ratio(direct[0], SR, 5000)
    check(hs < hd, f"#8: the slowed take is darker above 5 kHz ({hs:.4f} vs {hd:.4f}), the converter's band moved down")


def case_12(out, amen):
    """Resample a break through the S1000 while sweeping cutoff, then slice the result."""
    print("\n#12 freeze a filter performance into slices", flush=True)
    src = os.path.join(out, "12-source-bar.wav")
    sf.write(src, amen.T, SR)
    frames = amen.shape[1]
    bar_s = frames / SR

    p = load_plugin(VST3)
    load_program(p, {"name": "BREAK", "model": "s1000", "sample_rate": SR,
                     "keygroups": [{"sample": src, "low_key": 0, "high_key": 127, "root_pitch": 60,
                                    "one_shot": True, "constant_pitch": False, "zone_filter": 99}]})
    record(p, {"model": "s1000", "source": "output", "start": "note", "seconds": bar_s, "bandwidth_hz": 20000})

    # Cutoff swept from closed to open over the bar, a controller message every 20 ms.
    msgs = [Message("note_on", note=60, velocity=110, time=0.0)]
    steps = int(bar_s / 0.02)
    for i in range(steps):
        msgs.append(Message("control_change", control=74, value=int(10 + 117 * i / max(1, steps - 1)), time=i * 0.02))
    msgs.append(Message("note_off", note=60, time=bar_s))
    msgs.sort(key=lambda m: m.time)
    p(msgs, duration=bar_s + 0.3, sample_rate=SR, num_channels=2)

    takes, _, _ = takes_from(p)
    check(len(takes) == 1, f"#12: the filter performance was recorded (takes {len(takes)})")
    if not takes:
        return
    wav, rate, x = take_to_wav(takes[0], os.path.join(out, "12-frozen-sweep.wav"))

    # Eight slices on keys 36..43, played as a new pattern.
    q = load_plugin(VST3)
    load_program(q, slice_program(wav, x.shape[1], 8, 36, "s1000"))
    pattern = [0, 0, 2, 1, 7, 6, 4, 3]                     # rearranged timbral states
    slot = bar_s / 8
    y = render_notes(q, [(36 + k, i * slot, slot) for i, k in enumerate(pattern)], bar_s + 0.3)
    sf.write(os.path.join(out, "12-slices-rearranged.wav"), y.T, SR)

    cents = [centroid(x[0][i * (x.shape[1] // 8):(i + 1) * (x.shape[1] // 8)], rate) for i in range(8)]
    print("     slice centroids (Hz):", " ".join(f"{c:.0f}" for c in cents))
    check(cents[-1] > 1.5 * cents[0], f"#12: later slices are brighter, the sweep is frozen in ({cents[0]:.0f} -> {cents[-1]:.0f} Hz)")
    check(np.abs(y).max() > 0.05, "#12: the rearranged slices play")


def case_4(out, a, b, c):
    """Three breaks, each EQ'd for one quality, summed into an overdriven desk, recorded and chopped."""
    print("\n#4 layered, overdriven composite (Tramen-style)", flush=True)
    n = min(a.shape[1], b.shape[1], c.shape[1])
    a, b, c = (stretch(v, n) for v in (a, b, c))            # same bar length, pitch follows tempo

    hats   = Pedalboard([HighpassFilter(6000)])(a, SR)                       # the bite of the hi-hats
    ride   = Pedalboard([PeakFilter(3500, 6.0, 0.8), HighpassFilter(1500)])(b, SR)  # ride texture
    weight = Pedalboard([LowpassFilter(400)])(c, SR)                         # weight of the kick and snare
    linear = (0.6 * hats + 0.5 * ride + 0.9 * weight).astype(np.float32)
    desk   = Pedalboard([Distortion(drive_db=18.0)])(linear, SR) * 0.5     # overdriven summing
    sf.write(os.path.join(out, "04-linear-sum.wav"), linear.T, SR)

    p = load_plugin(VST3)
    bar_s = n / SR
    record(p, {"model": "s1000", "source": "input", "start": "at_once", "seconds": bar_s,
               "bandwidth_hz": 20000, "stereo": True})
    p.process(np.hstack([desk.astype(np.float32), np.zeros((2, 4096), np.float32)]), SR, buffer_size=512, reset=False)
    takes, _, _ = takes_from(p)
    check(len(takes) == 1, f"#4: the composite was recorded (takes {len(takes)})")
    if not takes:
        return
    wav, rate, x = take_to_wav(takes[0], os.path.join(out, "04-composite-take.wav"))

    check(x.shape[0] == 2, "#4: stereo take on the S1000")
    cl, cx = crest_db(linear[0]), crest_db(x[0])
    check(cx < cl - 3, f"#4: the desk squashed the peaks, crest factor {cl:.1f} dB -> {cx:.1f} dB")

    # Chop into 16 and play a new 16th-note pattern.
    q = load_plugin(VST3)
    load_program(q, slice_program(wav, x.shape[1], 16, 36, "s1000"))
    pattern = [0, 1, 2, 3, 4, 5, 2, 3, 8, 9, 12, 11, 4, 5, 14, 15]
    slot = bar_s / 16
    y = render_notes(q, [(36 + k, i * slot, slot) for i, k in enumerate(pattern)], bar_s + 0.3)
    sf.write(os.path.join(out, "04-composite-rechopped.wav"), y.T, SR)
    check(np.abs(y).max() > 0.05, "#4: the chopped composite plays")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out")
    ap.add_argument("breaks", nargs=3)
    ap.add_argument("--bars", default="4,2,1")
    args = ap.parse_args()
    os.makedirs(args.out, exist_ok=True)
    bars = [int(v) for v in args.bars.split(",")]
    amen, apache, third = (read_bar(f, n) for f, n in zip(args.breaks, bars))

    case_8(args.out, amen)
    case_12(args.out, amen)
    case_4(args.out, amen, apache, third)

    print("\nFAILURES:", fails, "   WAVs in", args.out)
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
