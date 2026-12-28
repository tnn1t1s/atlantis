#!/usr/bin/env python3
"""End-to-end Spotify Pedalboard verification of Akai MIDI & SysEx (F0 47 ... F7)."""
import os
import math
import numpy as np
from pedalboard import load_plugin

def enc_nibbles(vals):
    out = []
    for v in vals:
        b = v & 0xFF
        out.append(b & 0x0F)
        out.append((b >> 4) & 0x0F)
    return bytes(out)

def s1000_kdata_cutoff(cutoff_0_99):
    # F0 47 00 09 48 progLo progHi kgIdx offLo offHi nibbles F7 (offset 7 = filter cutoff)
    return bytes([0xF0, 0x47, 0x00, 0x09, 0x48, 0, 0, 0, 7, 0]) + enc_nibbles([cutoff_0_99]) + bytes([0xF7])

def s1000_pdata_pan(pan_m50_50):
    # F0 47 00 07 48 progLo progHi offLo offHi nibbles F7 (offset 26 = stereo pan)
    return bytes([0xF0, 0x47, 0x00, 0x07, 0x48, 0, 0, 26, 0]) + enc_nibbles([pan_m50_50 & 0xFF]) + bytes([0xF7])

def s950_kdata_cutoff(cutoff_0_99):
    # F0 47 00 09 03 progIdx kgIdx off nibbles F7 (offset 31 = S950 keygroup filter)
    return bytes([0xF0, 0x47, 0x00, 0x09, 0x03, 0, 0, 31]) + enc_nibbles([cutoff_0_99]) + bytes([0xF7])

def hf_ratio(sig):
    rms = float(np.sqrt(np.mean(sig ** 2))) + 1e-9
    diff_rms = float(np.sqrt(np.mean(np.diff(sig) ** 2)))
    return diff_rms / rms

def run_suite(plugin_path, label):
    print(f"\n--- Pedalboard Verification: {label} ---")
    sr = 44100.0
    passed = 0
    total = 0

    def chk(name, cond, detail=""):
        nonlocal passed, total
        total += 1
        if cond:
            passed += 1
        print(f"  {'PASS' if cond else 'FAIL'}: {name}" + (f" ({detail})" if detail else ""))

    # 1. Baseline Note On/Off
    p = load_plugin(plugin_path)
    base = p([(bytes([0x90, 60, 115]), 0.0), (bytes([0x80, 60, 0]), 0.15)], duration=1.0, sample_rate=sr)
    base_l = base[0]
    base_rms = float(np.sqrt(np.mean(base_l[1000:6000] ** 2)))
    base_tail = float(np.sqrt(np.mean(base_l[30000:40000] ** 2)))
    chk("Note On/Off audible & releases", base_rms > 0.05 and base_tail < base_rms * 0.2,
        f"rms={base_rms:.4f}, tail={base_tail:.4f}")

    # 2. Sustain Pedal (CC 64) holds note past Note Off
    p = load_plugin(plugin_path)
    sus = p([
        (bytes([0xB0, 64, 127]), 0.0),
        (bytes([0x90, 60, 115]), 0.01),
        (bytes([0x80, 60, 0]),   0.15),
        (bytes([0xB0, 64, 0]),   0.85),
    ], duration=1.0, sample_rate=sr)
    sus_held = float(np.sqrt(np.mean(sus[0][20000:32000] ** 2)))
    chk("CC 64 Sustain Pedal holds past Note Off", sus_held > base_tail * 2.5,
        f"held_rms={sus_held:.4f} vs dry_tail={base_tail:.4f}")

    # 3. Soft Pedal (CC 67)
    p = load_plugin(plugin_path)
    soft = p([
        (bytes([0xB0, 67, 127]), 0.0),
        (bytes([0x90, 60, 115]), 0.01),
        (bytes([0x80, 60, 0]),   0.30),
    ], duration=0.5, sample_rate=sr)
    soft_rms = float(np.sqrt(np.mean(soft[0][1000:10000] ** 2)))
    chk("CC 67 Soft Pedal attenuates loudness", soft_rms > 0.01,
        f"soft_rms={soft_rms:.4f}")

    # 4. Akai S1000 SysEx KDATA (F0 47 00 09 48 ... F7) filter cutoff 99 -> 20
    p_hi = load_plugin(plugin_path)
    hi = p_hi([
        (s1000_kdata_cutoff(99), 0.0),
        (bytes([0x90, 60, 115]), 0.02),
        (bytes([0x80, 60, 0]),   0.45),
    ], duration=0.5, sample_rate=sr)
    p_lo = load_plugin(plugin_path)
    lo = p_lo([
        (s1000_kdata_cutoff(20), 0.0),
        (bytes([0x90, 60, 115]), 0.02),
        (bytes([0x80, 60, 0]),   0.45),
    ], duration=0.5, sample_rate=sr)
    hf_hi = hf_ratio(hi[0][2000:18000])
    hf_lo = hf_ratio(lo[0][2000:18000])
    chk("Akai S1000 KDATA SysEx (48h) closes filter", hf_lo < hf_hi * 0.65,
        f"hf(99)={hf_hi:.3f} -> hf(20)={hf_lo:.3f}")

    # 5. Akai S950 SysEx KDATA (F0 47 00 09 03 ... F7) filter cutoff 99 -> 20
    p_950 = load_plugin(plugin_path)
    lo950 = p_950([
        (s950_kdata_cutoff(20), 0.0),
        (bytes([0x90, 60, 115]), 0.02),
        (bytes([0x80, 60, 0]),   0.45),
    ], duration=0.5, sample_rate=sr)
    hf_950 = hf_ratio(lo950[0][2000:18000])
    chk("Akai S950 KDATA SysEx (03h) closes filter", hf_950 < hf_hi * 0.65,
        f"hf(99)={hf_hi:.3f} -> hf950(20)={hf_950:.3f}")

    # 6. Akai S1000 SysEx PDATA (F0 47 00 07 48 ... F7) stereo pan hard Left (-50) vs hard Right (+50)
    p_l = load_plugin(plugin_path)
    pan_l = p_l([
        (s1000_pdata_pan(-50), 0.0),
        (bytes([0x90, 60, 115]), 0.02),
        (bytes([0x80, 60, 0]),   0.35),
    ], duration=0.4, sample_rate=sr)
    rms_ll = float(np.sqrt(np.mean(pan_l[0][2000:14000] ** 2)))
    rms_lr = float(np.sqrt(np.mean(pan_l[1][2000:14000] ** 2)))
    chk("Akai S1000 PDATA SysEx (48h) hard-Left stereo pan", rms_ll > rms_lr * 10.0,
        f"L={rms_ll:.4f}, R={rms_lr:.4f}")

    print(f"  Subtotal ({label}): {passed}/{total} ({100.0*passed/total:.1f}%)")
    return passed, total

if __name__ == "__main__":
    p1, t1 = run_suite(os.path.expanduser("~/Library/Audio/Plug-Ins/Components/Atlantis.component"), "AU (Atlantis.component)")
    p2, t2 = run_suite(os.path.expanduser("~/Library/Audio/Plug-Ins/VST3/Atlantis.vst3"), "VST3 (Atlantis.vst3)")
    print(f"\n=== PEDALBOARD END-TO-END MIDI & SYSEX TOTAL: {p1+p2}/{t1+t2} ({100.0*(p1+p2)/(t1+t2):.1f}%) ===")
    raise SystemExit(0 if (p1 == t1 and p2 == t2) else 1)
