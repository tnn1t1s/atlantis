"""
Headless end-to-end checks of Atlantis recording, through Pedalboard.

Arms with the {"record": {...}} state command (AGENT_API.md), feeds audio or renders
MIDI, reads the take back out of the saved state, and checks its rate, length, pitch,
word length, and that a fresh instance restores and plays it.

Run from the repo root, with the plugin built and installed:
  uv run --no-project --with pedalboard --with mido --with numpy python Headless/test_pedalboard_recording.py
"""
# JUCE MemoryBlock::toBase64Encoding / fromBase64Encoding ("<size>.<chars>", 6 bits per char, LSB-first)
CH = ".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+"
def jb64_decode(s):
    size_s, enc = s.split('.', 1)
    size = int(size_s); out = bytearray(size); pos = 0
    for c in enc:
        v = CH.index(c)
        for b in range(6):
            if (v >> b) & 1 and (pos + b) // 8 < size:
                out[(pos + b) // 8] |= 1 << ((pos + b) % 8)
        pos += 6
    return bytes(out)
def jb64_encode(data):
    nbits = len(data) * 8; chars = []
    for pos in range(0, nbits, 6):
        v = 0
        for b in range(6):
            if pos + b < nbits and (data[(pos + b) // 8] >> ((pos + b) % 8)) & 1:
                v |= 1 << b
        chars.append(CH[v])
    return f"{len(data)}." + "".join(chars)
import base64, zlib, json, re, struct, sys
import numpy as np
from mido import Message
from pedalboard import load_plugin


VST3 = str(__import__("pathlib").Path.home() / "Library/Audio/Plug-Ins/VST3/Atlantis.vst3")
SR = 44100
fails = 0


def check(cond, what):
    global fails
    print(("PASS " if cond else "FAIL ") + what)
    fails += 0 if cond else 1


def plugin_bytes(p):
    """The plugin's own state (inside the VST3 wrapper)."""
    st = bytes(p.raw_state)
    m = re.search(rb'<IComponent>([^<]*)</IComponent>', st)
    raw = jb64_decode(m.group(1).decode())
    if raw[:4] == b'VC2!':
        n = struct.unpack('<I', raw[4:8])[0]
        return raw[8:8 + n], raw
    return raw, raw


def set_plugin_bytes(p, payload, keep_xml_header=False):
    st = bytes(p.raw_state)
    m = re.search(rb'<IComponent>([^<]*)</IComponent>', st)
    raw = jb64_decode(m.group(1).decode())
    if raw[:4] == b'VC2!':
        n = 8 + struct.unpack('<I', raw[4:8])[0]
        trailer = raw[n + 1:] if raw[n:n + 1] == b'\x00' else raw[n:]
    else:
        trailer = b''
        jp = raw.find(b'JUCEPrivateData')
        if jp >= 0:
            # JSON state: trailer begins after the JSON text; find the VC2! of the private data
            k = raw.find(b'VC2!')
            trailer = raw[k:] if k >= 0 else b''
    newraw = payload + trailer
    outer_len = struct.unpack('<I', st[4:8])[0]
    outer, tail = st[8:8 + outer_len], st[8 + outer_len:]
    mo = re.search(rb'<IComponent>([^<]*)</IComponent>', outer)
    outer = outer[:mo.start(1)] + jb64_encode(newraw).encode() + outer[mo.end(1):]
    p.raw_state = b'VC2!' + struct.pack('<I', len(outer)) + outer + tail


def takes_from(p):
    xml, _ = plugin_bytes(p)
    xml = xml.decode('utf-8', 'replace')
    out = []
    for m in re.finditer(r'<TAKE ([^>]*)>([^<]*)</TAKE>', xml):
        attrs = dict(re.findall(r'(\w+)="([^"]*)"', m.group(1)))
        pcm = zlib.decompress(base64.b64decode(m.group(2).strip()))
        a = np.frombuffer(pcm, dtype='<i2').astype(np.float32) / 32768.0
        ch = int(attrs['channels'])
        out.append((attrs, a.reshape(-1, ch).T))
    model = re.search(r'<MODEL name="([^"]*)"', xml)
    return out, (model.group(1) if model else None), xml


def freq_of(x, sr):
    x = x - x.mean()
    spec = np.abs(np.fft.rfft(x * np.hanning(len(x))))
    return np.argmax(spec) * sr / len(x)


def sine(seconds, f=440.0, amp=0.5, lead_silence=0.0):
    n = int(seconds * SR)
    t = np.arange(n) / SR
    y = amp * np.sin(2 * np.pi * f * t).astype(np.float32)
    pad = np.zeros(int(lead_silence * SR), dtype=np.float32)
    y = np.concatenate([pad, y])
    return np.stack([y, y])


def record(p, cmd):
    set_plugin_bytes(p, json.dumps({"record": cmd}).encode())


# 1. S1000 from the input, at once, 1.0 s, 44.1 kHz.
p = load_plugin(VST3)
record(p, {"model": "s1000", "seconds": 1.0, "start": "at_once", "source": "input", "bandwidth_hz": 20000})
p.process(sine(2.0), SR, buffer_size=512, reset=False)
takes, model, xml = takes_from(p)
check(len(takes) == 1, f"S1000 input: one take (got {len(takes)})")
if takes:
    a, x = takes[0]
    check(model == "s1000", f"S1000 input: model saved as s1000 (got {model})")
    check(int(a['rate']) == 44100, f"S1000 input: rate 44100 (got {a['rate']})")
    check(abs(int(a['frames']) - 44100) <= 2, f"S1000 input: 1.0 s = 44100 frames (got {a['frames']})")
    f = freq_of(x[0], int(a['rate']))
    check(abs(f - 440) < 3, f"S1000 input: pitch 440 Hz (got {f:.1f})")
    check(abs(np.abs(x[0]).max() - 0.5) < 0.02, f"S1000 input: level 0.5 at REC LEVEL centre (got {np.abs(x[0]).max():.3f})")
    s1000_state = bytes(p.raw_state)

# 2. S950 from the input, 16 kHz bandwidth -> 40 kHz, 12-bit.
p = load_plugin(VST3)
record(p, {"model": "s950", "seconds": 1.0, "start": "at_once", "source": "input", "bandwidth_hz": 16000})
p.process(sine(2.0), SR, buffer_size=512, reset=False)
takes, model, _ = takes_from(p)
check(len(takes) == 1, f"S950 input: one take (got {len(takes)})")
if takes:
    a, x = takes[0]
    check(int(a['rate']) == 40000, f"S950 input: rate 40000 (got {a['rate']})")
    check(abs(int(a['frames']) - 40000) <= 2, f"S950 input: 1.0 s = 40000 frames (got {a['frames']})")
    f = freq_of(x[0], int(a['rate']))
    check(abs(f - 440) < 3, f"S950 input: pitch 440 Hz (got {f:.1f})")
    codes = np.round(x[0] * 32768.0).astype(int)
    check(np.all(codes % 16 == 0), "S950 input: 12-bit words (every sample a multiple of 16 in 16-bit)")

# 3. Level trigger: 0.5 s of silence, then the tone; the take starts at the tone.
p = load_plugin(VST3)
record(p, {"model": "s1000", "seconds": 0.5, "start": "level", "trigger_db": -20, "source": "input", "bandwidth_hz": 20000})
p.process(sine(1.5, lead_silence=0.5), SR, buffer_size=512, reset=False)
takes, _, _ = takes_from(p)
check(len(takes) == 1, f"level trigger: one take (got {len(takes)})")
if takes:
    a, x = takes[0]
    first = int(np.argmax(np.abs(x[0]) > 0.05))
    check(first < 20, f"level trigger: take starts at the tone (first loud frame {first})")

# 4. Resample the sampler's own output while it plays a note.
p = load_plugin(VST3)
record(p, {"model": "s1000", "seconds": 1.0, "start": "note", "source": "output", "bandwidth_hz": 20000})
out = p([Message("note_on", note=60, velocity=100, time=0.1), Message("note_off", note=60, time=1.4)],
        duration=1.6, sample_rate=SR, num_channels=2)
takes, _, _ = takes_from(p)
check(len(takes) == 1, f"resample output: one take (got {len(takes)})")
if takes:
    a, x = takes[0]
    k = int(0.1 * SR)
    seg = out[0, k:k + int(a['frames'])]
    n = min(len(seg), x.shape[1])
    corr = np.corrcoef(seg[:n], x[0][:n])[0, 1]
    check(np.abs(x[0]).max() > 0.05, f"resample output: take is not silent (peak {np.abs(x[0]).max():.3f})")
    check(corr > 0.95, f"resample output: take matches what the sampler played (corr {corr:.4f})")

# 5. Restore: a fresh instance given the S1000 project plays the take on C3.
if 's1000_state' in dir():
    q = load_plugin(VST3)
    q.raw_state = s1000_state
    t2, model2, _ = takes_from(q)
    check(len(t2) == 1 and model2 == "s1000", f"restore: take and model come back (takes {len(t2)}, model {model2})")
    y = q([Message("note_on", note=60, velocity=127, time=0.0), Message("note_off", note=60, time=0.9)],
          duration=1.0, sample_rate=SR, num_channels=2)
    f = freq_of(y[0][:int(0.8 * SR)], SR)
    check(np.abs(y).max() > 0.05, f"restore: C3 plays the take (peak {np.abs(y).max():.3f})")
    check(abs(f - 440) < 3, f"restore: C3 plays it at the recorded pitch (got {f:.1f} Hz)")

# 6. Armed before audio runs, then processed at 48 kHz: Pedalboard prepares at 44.1 kHz when the
#    state is set and again at 48 kHz to process; the armed take must survive the change of rate.
p = load_plugin(VST3)
record(p, {"model": "s1000", "source": "input", "start": "at_once", "seconds": 1.0, "bandwidth_hz": 20000})
t48 = np.arange(48000) / 48000
x48 = (0.5 * np.sin(2 * np.pi * 440 * t48)).astype(np.float32)
p.process(np.vstack([np.concatenate([x48, np.zeros(4096, np.float32)])] * 2), 48000, buffer_size=512, reset=False)
t, _, _ = takes_from(p)
check(len(t) == 1, f"48 kHz host: the armed take survives the change of rate (takes {len(t)})")
if t:
    a48, w48 = t[0]
    check(abs(freq_of(w48[0], int(a48["rate"])) - 440) < 3, f"48 kHz host: take is at 440 Hz (got {freq_of(w48[0], int(a48['rate'])):.1f})")

print("FAILURES:", fails)
sys.exit(1 if fails else 0)
