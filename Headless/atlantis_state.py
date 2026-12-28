"""
Reading and writing Atlantis's plugin state through Pedalboard's VST3 `raw_state`.

Pedalboard returns the VST3 wrapper's state: an XML document whose <IComponent> element
holds the plugin's own bytes in JUCE's base64 variant. These helpers unwrap and rewrap it,
send the {"record": ...} command and JSON programs (AGENT_API.md), and read takes back out.
"""
import base64, json, re, struct, zlib

import numpy as np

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


def record(p, cmd):
    """Arm the recorder with a {"record": cmd} command."""
    set_plugin_bytes(p, json.dumps({"record": cmd}).encode())


def load_program(p, prog):
    """Load a JSON program (AGENT_API.md section 5)."""
    set_plugin_bytes(p, json.dumps(prog).encode())
