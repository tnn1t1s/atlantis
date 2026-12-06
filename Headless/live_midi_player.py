#!/usr/bin/env python3
"""
Atlantis Live CoreMIDI + Akai SysEx Sequencer

Opens a macOS CoreMIDI virtual output port ("Atlantis Live Sequencer") and
streams real-time MIDI notes, CCs, and Akai F0 47 ... F7 SysEx frames directly
into the running Atlantis Standalone app (or any DAW / Logic Pro).

Usage:
  uv run --with mido --with python-rtmidi python3 Headless/live_midi_player.py --pattern chords
  uv run --with mido --with python-rtmidi python3 Headless/live_midi_player.py --pattern 808-sysex --bars 8
  uv run --with mido --with python-rtmidi python3 Headless/live_midi_player.py --pattern s1000-loops --bpm 120
"""
import argparse
import time
import mido


def enc_nibbles(vals):
    out = []
    for v in vals:
        b = v & 0xFF
        out.append(b & 0x0F)
        out.append((b >> 4) & 0x0F)
    return out


def sx_s1000_kdata(offset, raw_bytes, ex_ch=0):
    # F0 47 cc 09 48 progLo progHi kgIdx offLo offHi nibbles F7 (mido omits F0/F7)
    data = [0x47, ex_ch, 0x09, 0x48, 0, 0, 0, offset & 0x7F, (offset >> 7) & 0x7F] + enc_nibbles(raw_bytes)
    return mido.Message("sysex", data=data)


def sx_s1000_pdata(offset, raw_bytes, ex_ch=0):
    data = [0x47, ex_ch, 0x07, 0x48, 0, 0, offset & 0x7F, (offset >> 7) & 0x7F] + enc_nibbles(raw_bytes)
    return mido.Message("sysex", data=data)


def build_808_events(bars, bpm, with_sysex):
    step = 60.0 / bpm / 4.0
    evs = []
    BD, RM, SN, CP, CB, CH, LT, OH, HT = 36, 37, 38, 39, 40, 42, 45, 46, 47

    def add_note(bar, s, note, vel=112, dur=0.10):
        t = (bar * 16 + s) * step
        evs.append((t, mido.Message("note_on", note=note, velocity=vel)))
        evs.append((t + dur, mido.Message("note_off", note=note, velocity=0)))

    for bar in range(bars):
        for s in ([0, 6, 10] if bar % 2 == 0 else [0, 3, 10, 14]):
            add_note(bar, s, BD, 118 if s in (0, 10) else 102, 0.18)
        add_note(bar, 4, SN, 112, 0.10)
        add_note(bar, 12, SN, 115, 0.10)
        add_note(bar, 12, CP, 96, 0.10)
        if bar % 2 == 1:
            add_note(bar, 7, RM, 88, 0.08)
        for s in range(0, 16, 2):
            if s == 14 and bar % 2 == 0:
                add_note(bar, s, OH, 95, 0.18)
            else:
                add_note(bar, s, CH, 102 if s % 4 == 0 else 78, 0.05)
        if bar >= 2:
            for s in (0, 3, 6, 10, 14):
                add_note(bar, s, CB, 84, 0.08)
        if bar % 4 == 3:
            add_note(bar, 13, HT, 108, 0.10)
            add_note(bar, 14, HT, 102, 0.10)
            add_note(bar, 15, LT, 115, 0.14)

        if with_sysex:
            # Sweep filter cutoff 22 -> 99 across the pattern + stereo ping-pong pan on bars 2+
            for sub in range(4):
                t = (bar * 16 + sub * 4) * step
                u = (bar * 4 + sub) / max(1, bars * 4 - 1)
                cut = int(round(22 + u * 77))
                evs.append((t, sx_s1000_kdata(7, [cut])))
                if bar >= 2:
                    pan = -40 if (sub % 2 == 0) else 40
                    evs.append((t, sx_s1000_pdata(26, [pan & 0xFF])))
            if bar == bars - 1:
                evs.append(((bar * 16 + 15) * step, sx_s1000_pdata(26, [0])))
                evs.append(((bar * 16 + 15) * step, sx_s1000_kdata(7, [99])))
    return evs


def build_chords_events(bars, bpm):
    beat = 60.0 / bpm
    bar_s = beat * 4.0
    chords = [
        [48, 55, 58, 62, 63],  # Cm9
        [44, 51, 55, 58, 60],  # Abmaj9
        [46, 53, 56, 60, 62],  # Bb9
        [43, 50, 53, 57, 58],  # Gm7
    ]
    evs = []
    for bar in range(bars):
        t0 = bar * bar_s
        notes = chords[bar % len(chords)]
        # Unfold filter cutoff via live Akai S1000 SysEx
        for k in range(8):
            u = (bar * 8 + k) / max(1, bars * 8 - 1)
            cut = int(round(24 + u * 72))
            evs.append((t0 + k * (bar_s / 8.0), sx_s1000_kdata(7, [cut])))
        # Hold sustain pedal for lush chord voicing
        evs.append((t0, mido.Message("control_change", control=64, value=127)))
        for idx, n in enumerate(notes):
            evs.append((t0 + idx * 0.03, mido.Message("note_on", note=n, velocity=96)))
            evs.append((t0 + bar_s * 0.82, mido.Message("note_off", note=n, velocity=0)))
        evs.append((t0 + bar_s * 0.94, mido.Message("control_change", control=64, value=0)))
    evs.append((bars * bar_s, sx_s1000_kdata(7, [99])))
    return evs


def build_s1000_loops_events(bars, bpm):
    bar_s = (60.0 / bpm) * 4.0
    evs = []
    for i in range(bars):
        note = 36 + (i % 16)
        t0 = i * bar_s
        evs.append((t0, mido.Message("note_on", note=note, velocity=115)))
        evs.append((t0 + bar_s * 0.95, mido.Message("note_off", note=note, velocity=0)))
    return evs


def main():
    ap = argparse.ArgumentParser(description="Live CoreMIDI + Akai SysEx sequencer for Atlantis")
    ap.add_argument("--pattern", choices=["808", "808-sysex", "chords", "s1000-loops"], default="chords")
    ap.add_argument("--bpm", type=float, default=120.0)
    ap.add_argument("--bars", type=int, default=4)
    ap.add_argument("--port", type=str, default="", help="Existing MIDI output port name (blank = create virtual port)")
    ap.add_argument("--wait", type=float, default=1.0, help="Seconds to wait after opening virtual port before playback")
    args = ap.parse_args()

    target_port = args.port
    if not target_port:
        avail = mido.get_output_names()
        for nm in avail:
            if "Atlantis MIDI In" in nm:
                target_port = nm
                break

    if target_port:
        out = mido.open_output(target_port)
        print(f"Connected directly to CoreMIDI port: {target_port}")
    else:
        out = mido.open_output("Atlantis Live Sequencer", virtual=True)
        print("Opened CoreMIDI virtual source: 'Atlantis Live Sequencer'")
        print(f"Waiting {args.wait:.1f}s for Atlantis / DAW to attach...")
        time.sleep(args.wait)

    if args.pattern == "808":
        evs = build_808_events(args.bars, args.bpm, with_sysex=False)
    elif args.pattern == "808-sysex":
        evs = build_808_events(args.bars, args.bpm, with_sysex=True)
    elif args.pattern == "s1000-loops":
        evs = build_s1000_loops_events(args.bars, args.bpm)
    else:
        evs = build_chords_events(args.bars, args.bpm)

    evs.sort(key=lambda x: x[0])
    print(f"Streaming {len(evs)} live MIDI/SysEx events ({args.pattern}, {args.bars} bars @ {args.bpm:.0f} BPM)...")
    t_start = time.perf_counter()
    for t_target, msg in evs:
        now = time.perf_counter() - t_start
        if t_target > now:
            time.sleep(t_target - now)
        out.send(msg)
    time.sleep(0.5)
    out.send(mido.Message("control_change", control=123, value=0))
    out.close()
    print("Live MIDI playback complete.")


if __name__ == "__main__":
    main()
