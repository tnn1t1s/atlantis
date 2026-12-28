#!/usr/bin/env python3
"""
Make the two sounds the browser demos open with: site/play/sounds/reese.wav and drums.wav.

  git clone https://github.com/sfzinstruments/virtuosity_drums
  python3 Web/make_sounds.py virtuosity_drums        needs numpy, scipy, soundfile, pedalboard

The bass is two phase-distortion voices, the kind of synthesis in a Casio CZ, a few cents apart. It is
dark on purpose: a Reese is nearly all below 250 Hz, with the octave louder than the root.

The drums are one bar played with recordings from Virtuosity Drums (CC0, played by Austin McMahon at
Virtuosity Musical Instruments, Boston), mostly through its old "lofi" microphone.
"""
import sys
from pathlib import Path
import numpy as np, soundfile as sf
from scipy.signal import lfilter
from pedalboard import Compressor, Distortion, HighpassFilter, HighShelfFilter, LowpassFilter, PeakFilter, Pedalboard

SR = 44100
OUT = Path(__file__).resolve().parent.parent / "site/play/sounds"
OUT.mkdir(parents=True, exist_ok=True)
peak = lambda x: x * .891 / np.abs(x).max()


# ---------- the bass ----------
LENGTH, LOOP_FROM, LOOP = 31700, 9504, 21088


def voice(phase, depth, bend):
    """A CZ "double sine": the cosine runs twice per period, the first time quickly. depth is the CZ's DCW."""
    p = phase % 1.0
    twice = np.where(p < bend, p / bend, 1 + (p - bend) / (1 - bend))
    return np.cos(2 * np.pi * ((1 - depth) * p + depth * twice))


def reese(depth=.8734, bend=.3615, lowpass=115.24):
    """depth, bend and lowpass were fitted so that the root, octave and next few partials sit at the levels
    measured in a classic Reese. The two voices start nearly together, so the note opens on a swell."""
    n = np.arange(-SR, LENGTH)                                  # run in for a second so the filter has settled
    a = np.exp(-2 * np.pi * lowpass / SR)

    def note(shift):
        x = sum(level * voice(cycles * (n - LOOP_FROM) / LOOP + shift + apart, depth, bend)
                for cycles, apart, level in ((27, 0, .86), (28, .414, 1.0)))   # whole cycles, so the loop joins exactly
        for _ in range(2):                                      # two gentle low-pass stages
            x = lfilter([1 - a], [1, -a], x)
        x = x[SR:]
        return x - x[LOOP_FROM:LOOP_FROM + LOOP].mean()

    # Shift both voices together until the loop starts on a rising zero crossing.
    shifts = np.linspace(0, 1, 721)
    x = min((y for y in map(note, shifts) if y[LOOP_FROM - 1] < 0 <= y[LOOP_FROM]), key=lambda y: -y[LOOP_FROM - 1])
    return x * (.5 - .5 * np.cos(np.pi * np.clip(np.arange(LENGTH) / 1500, 0, 1)))


# ---------- the drums ----------
BAR = 76853                                                     # about 137.7 BPM


def drums(library):
    root = Path(library) / "Samples"

    def hit(kind, name, mics):
        """One recorded hit, its microphones lined up on the loudest one's first sound."""
        parts, on = [], None
        for mic, level in mics:
            x, r = sf.read(root / mic / kind / f"{mic}_{name}.flac", always_2d=True)
            assert r in (44100, 48000)
            x = x.mean(1)
            if r != SR:
                m = int(len(x) * SR / r); x = np.interp(np.arange(m) * r / SR, np.arange(len(x)), x)
            parts.append((x, level))
        n = max(len(x) for x, _ in parts); y = np.zeros(n)
        for x, level in parts: y[:len(x)] += x * level
        on = int(np.argmax(np.abs(y) > .06 * np.abs(y).max()))
        return y[max(0, on - 60):]

    def kick(v, r):
        """This kick drum rings on a low note, so it is damped, as if with a blanket, to leave room for a bass."""
        y = hit("kick", f"kick_snon_vl{v}_rr{r}", (("lofi", 1.0), ("kickmic", .45), ("mid", .8)))
        t = np.arange(len(y)) / SR
        return 1.7 * y * np.where(t < .035, 1, np.exp(-(t - .035) / .042))

    snare = lambda v: hit("snare", f"snare_center_vl{v}", (("lofi", .9), ("snaremic", .55), ("mid", .7)))
    ride = lambda v, r: hit("ride", f"ride_ride_vl{v}_rr{r}", (("lofi", .85), ("mid", 1.35)))
    hat = lambda v, r: hit("hh", f"hh_half_vl{v}_rr{r}", (("lofi", .5), ("mid", .8)))
    pedal = lambda v, r: hit("hh", f"hh_closed_vl{v}_rr{r}", (("lofi", .7), ("mid", .7)))

    # (sixteenth, how late in milliseconds, level, sound). The backbeat sits back, the ghost notes lean in.
    def bar(k):
        r = lambda i: (i + k) % 4 + 1
        return [(0, 0, 1, kick(4, r(0))), (3, 5, .62, kick(3, r(1))), (6, -3, .8, kick(3, r(2))), (10, 3, .95, kick(4, r(3))),
                (4, 9, 1, snare(33 + k)), (7, -4, 1.5, snare(8 + k)), (9, 2, 1.6, snare(10 + k)), (12, 11, 1, snare(35 - k)), (14, -5, 1.3, snare(6 + k)), (15, 3, 1.4, snare(13 + k)),
                *[(s, d, g, ride(v, r(s // 2))) for s, d, g, v in ((0, 0, .8, 3), (2, 4, .6, 2), (4, 2, .75, 3), (6, -2, .6, 2), (8, 1, .8, 3), (10, 5, .6, 2), (12, 3, .75, 3))],
                (14, 2, .75, hat(3, r(1))), (8, 0, .5, pedal(2, r(2)))]

    x = np.zeros(BAR * 4 + SR * 6)
    for k in range(3):
        for step, late, level, y in bar(k):
            i = max(0, int(k * BAR + step * BAR / 16 + late * SR / 1000)); x[i:i + len(y)] += y * level
    # Worked the way a break on an old record has been: squeezed, driven a little, no deep lows or air.
    desk = Pedalboard([HighpassFilter(70), HighpassFilter(55), PeakFilter(125, 4, .9), PeakFilter(420, -2, .8), Compressor(-17, 2.5, 8, 60), Distortion(5),
                       PeakFilter(3400, 2, .8), HighShelfFilter(7000, 5), LowpassFilter(15000)])
    y = desk(peak(x).astype("f4"), SR)[BAR * 2:BAR * 3]          # the third bar, with the second one's cymbals still ringing
    f = 90; y[:f] *= np.linspace(0, 1, f); y[-f:] *= np.linspace(1, 0, f)
    return y


if __name__ == "__main__":
    sf.write(OUT / "reese.wav", peak(reese()), SR, subtype="PCM_16")
    sf.write(OUT / "drums.wav", peak(drums(sys.argv[1])), SR, subtype="PCM_16")
    print("wrote", OUT)
