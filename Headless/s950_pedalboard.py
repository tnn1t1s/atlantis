#!/usr/bin/env python3
"""
Reusable Spotify Pedalboard helper for external agents (e.g., the JD-990 agent)
driving Atlantis.vst3 / Atlantis.component with a plain UTF-8 JSON program.

Pedalboard's `raw_state` is the host's state, not the plugin's: JUCE's VST3 host
reads it as `VC2!` + XML whose `IComponent` element carries the plugin's chunk,
and the AU host reads the `jucePluginState` entry of a binary plist. Bare JSON
assigned to `raw_state` fails that parse and is dropped without an error, so the
plugin keeps its default program (issue #21). `set_program` puts the JSON where
each host hands it to the plugin, and checks that the plugin took it.
"""

import json
import math
import plistlib
import re
import struct
import wave
from pathlib import Path

from pedalboard import load_plugin

DEFAULT_VST3 = Path.home() / "Library/Audio/Plug-Ins/VST3/Atlantis.vst3"
DEFAULT_AU = Path.home() / "Library/Audio/Plug-Ins/Components/Atlantis.component"


def load_s950_vst3(plugin_path=None):
    """Load Atlantis VST3 (or AU fallback) in Spotify Pedalboard."""
    path = Path(plugin_path) if plugin_path else DEFAULT_VST3
    if not path.exists() and plugin_path is None and DEFAULT_AU.exists():
        path = DEFAULT_AU
    if not path.exists():
        raise FileNotFoundError(f"Atlantis plugin not found at {path}")
    return load_plugin(str(path))


# juce::MemoryBlock::toBase64Encoding / fromBase64Encoding: "<size>." then 6-bit
# groups, least significant first, in JUCE's own alphabet.
_JUCE_B64 = ".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+"


def _juce_b64_encode(data):
    bits = int.from_bytes(data, "little")
    n = (len(data) * 8 + 5) // 6
    return f"{len(data)}." + "".join(_JUCE_B64[(bits >> (6 * i)) & 63] for i in range(n))


def _juce_b64_decode(text):
    size, _, chars = text.partition(".")
    bits = 0
    for i, c in enumerate(chars):
        bits |= _JUCE_B64.index(c) << (6 * i)
    return (bits & ((1 << (8 * int(size))) - 1)).to_bytes(int(size), "little")


_ICOMPONENT = re.compile(r"<IComponent>(.*?)</IComponent>", re.S)


def _plugin_chunk(raw):
    """The plugin's own state inside a host raw_state (VST3 or AU)."""
    if raw[:4] == b"VC2!":
        n = struct.unpack("<I", raw[4:8])[0]
        m = _ICOMPONENT.search(raw[8:8 + n].decode("utf-8"))
        if not m:
            raise ValueError("VST3 host state has no IComponent element")
        return _juce_b64_decode(m.group(1).strip())
    if raw[:6] == b"bplist":
        return bytes(plistlib.loads(raw)["jucePluginState"])
    raise ValueError("unrecognised host state: neither VST3 (VC2!) nor AU (bplist)")


def _with_plugin_chunk(raw, chunk):
    """The host raw_state with the plugin's chunk replaced by `chunk`."""
    if raw[:4] == b"VC2!":
        n = struct.unpack("<I", raw[4:8])[0]
        xml = raw[8:8 + n].decode("utf-8").rstrip("\0")
        xml, count = _ICOMPONENT.subn(lambda _: "<IComponent>" + _juce_b64_encode(chunk) + "</IComponent>", xml)
        if count != 1:
            raise ValueError("VST3 host state has no IComponent element")
        body = xml.encode("utf-8") + b"\0"
        return b"VC2!" + struct.pack("<I", len(body)) + body
    if raw[:6] == b"bplist":
        d = plistlib.loads(raw)
        d["jucePluginState"] = chunk
        return plistlib.dumps(d, fmt=plistlib.FMT_BINARY)
    raise ValueError("unrecognised host state: neither VST3 (VC2!) nor AU (bplist)")


def _program_bytes(chunk):
    """The JSON program at the head of a plugin chunk. JUCE's VST3 wrapper appends its
    own private data after a NUL; JSON holds no NUL, so the program ends at the first."""
    return chunk.split(b"\0", 1)[0]


def set_program(s950_plugin, program_dict):
    """Load a JSON program into Atlantis hosted by Pedalboard (VST3 or AU).

    Raises RuntimeError when the plugin does not adopt it (for example a sample path
    that can't be read), rather than rendering the default program."""
    text = json.dumps(program_dict).encode("utf-8")
    s950_plugin.raw_state = _with_plugin_chunk(s950_plugin.raw_state, text)
    if _program_bytes(_plugin_chunk(s950_plugin.raw_state)) != text:
        raise RuntimeError("Atlantis did not adopt the program (check its sample paths and schema)")


def _wav_info(wav_path):
    with wave.open(str(wav_path), "rb") as wf:
        return wf.getnframes(), wf.getframerate()


def make_parallel_chord_program(
    chord_wav_path,
    root_pitch=60,
    low_key=24,
    high_key=96,
    adc_sample_rate=24000.0,
    input_gain_db=4.0,
    zone_filter=80,
    vcf_amount=12,
    vcf_decay=45,
    vca_attack=8,
    vca_decay=0,
    vca_sustain=99,
    vca_release=42,
    filter_saturation=0.25,
    output_drive=0.20,
    gain=0.85,
    loops=False,
    loop_from=None,
    loop_to=None,
    timestretch=None,
):
    """
    Build a classic 90s jungle parallel-chord S950 program from a single sampled chord WAV
    (e.g., a JD-990 pad chord). Playing single MIDI notes transposes the entire chord in
    parallel with authentic 12-bit ZOH DAC aliasing and 36 dB/octave Butterworth filtering.
    """
    wav_path = str(Path(chord_wav_path).resolve())
    n_frames, src_sr = _wav_info(wav_path)

    kg = {
        "name": "PARALLEL_CHORD",
        "sample": wav_path,
        "low_key": low_key,
        "high_key": high_key,
        "root_pitch": float(root_pitch),
        "start_frame": 0,
        "end_frame": n_frames,
        "constant_pitch": False,
        "one_shot": False,
        "choke_group": 0,
        "loops": bool(loops),
        "loop_from": int(loop_from) if loop_from is not None else int(n_frames * 0.25),
        "loop_to": int(loop_to) if loop_to is not None else int(n_frames * 0.85),
        "zone_filter": int(zone_filter),
        "vcf_attack": 0,
        "vcf_decay": int(vcf_decay),
        "vcf_sustain": 20,
        "vcf_release": int(vca_release),
        "vcf_amount": int(vcf_amount),
        "vca_attack": int(vca_attack),
        "vca_decay": int(vca_decay),
        "vca_sustain": int(vca_sustain),
        "vca_release": int(vca_release),
        "vel_to_filter": 30,
        "vel_to_loudness": 45,
        "key_to_filter": 25,
    }
    if timestretch:
        kg["timestretch"] = timestretch

    return {
        "name": "S950_PARALLEL_CHORDS",
        "sample_rate": src_sr,
        "gain": float(gain),
        "dac_mode": "zoh",
        "dac_oversample": 2,
        "filter_saturation": float(filter_saturation),
        "output_drive": float(output_drive),
        "input_stage": {
            "enabled": True,
            "sample_rate": float(adc_sample_rate),
            "input_gain_db": float(input_gain_db),
            "clip_knee": 0.30,
            "asymmetry": 0.05,
            "anti_alias": True,
            "bit_depth": 12,
        },
        "keygroups": [kg],
    }


def make_sliced_break_program(
    break_wav_path,
    slices=8,
    bars_in_source=1,
    target_bpm=168.0,
    base_note=36,
    adc_sample_rate=24000.0,
    input_gain_db=4.0,
    zone_filter=88,
    filter_saturation=0.25,
    output_drive=0.20,
    gain=0.90,
    pitch_to_target=True,
):
    """Build an 8th/16th-note sliced S950 breakbeat program with exclusive choke group 1."""
    wav_path = str(Path(break_wav_path).resolve())
    n_src, src_sr = _wav_info(wav_path)
    native_bpm = (4.0 * bars_in_source * 60.0) / (n_src / float(src_sr))
    transpose = 12.0 * math.log2(target_bpm / native_bpm) if pitch_to_target else 0.0

    slice_len = n_src / float(slices)
    keygroups = []
    for k in range(slices):
        s0 = int(round(k * slice_len))
        s1 = int(round((k + 1) * slice_len)) if k < slices - 1 else n_src
        keygroups.append(
            {
                "name": f"SLICE_{k+1:02d}",
                "sample": wav_path,
                "low_key": base_note + k,
                "high_key": base_note + k,
                "root_pitch": base_note + k,
                "start_frame": s0,
                "end_frame": s1,
                "one_shot": True,
                "constant_pitch": True,
                "choke_group": 1,
                "zone_filter": int(zone_filter),
                "zone_transpose": transpose,
                "vca_attack": 0,
                "vca_decay": 0,
                "vca_sustain": 99,
                "vca_release": 18,
            }
        )

    return {
        "name": f"S950_BREAK_{int(round(target_bpm))}",
        "sample_rate": src_sr,
        "gain": float(gain),
        "dac_mode": "zoh",
        "dac_oversample": 2,
        "filter_saturation": float(filter_saturation),
        "output_drive": float(output_drive),
        "input_stage": {
            "enabled": True,
            "sample_rate": float(adc_sample_rate),
            "input_gain_db": float(input_gain_db),
            "clip_knee": 0.30,
            "asymmetry": 0.05,
            "anti_alias": True,
            "bit_depth": 12,
        },
        "keygroups": keygroups,
    }


def render_midi(s950_plugin, program_dict, midi_messages, duration, sample_rate=44100, num_channels=2):
    """Load a JSON program into Atlantis VST3/AU (set_program) and render MIDI to numpy audio."""
    set_program(s950_plugin, program_dict)
    return s950_plugin(midi_messages, duration=duration, sample_rate=sample_rate, num_channels=num_channels)
