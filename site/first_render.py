import array, glob, json, os, struct, subprocess, sys, wave

RATE = 44100

# The renderer: from a release download, or built from source.
found = (glob.glob("Atlantis-cli-*/s950_render") + glob.glob("Atlantis-linux-*/bin/s950_render")
         + [p for p in ["atlantis/Headless/s950_render"] if os.path.exists(p)])
if not found:
    sys.exit("s950_render not found. Download it, or build it, in this folder first.")
RENDER = found[0]

# 1. A sound to sample: two saws, 56 Hz and 58 Hz, one second.
def saw(hz, n):
    return 2 * ((hz * n / RATE) % 1) - 1

with wave.open("note.wav", "wb") as f:
    f.setnchannels(1); f.setsampwidth(2); f.setframerate(RATE)
    f.writeframes(b"".join(
        struct.pack("<h", int(12000 * (saw(56, n) + saw(58, n))))
        for n in range(RATE)))

# 2. A program: the note across the keyboard. In 22,050 frames both saws
#    finish whole cycles (28 and 29), so the loop joins cleanly.
def program(cutoff):
    return {
        "schema_version": 2,
        "model": "s950",
        "samples": [{
            "id": "note", "uri": "note.wav", "nominal_pitch": 60,
            "loops": True, "loop": {"from_frame": 11025, "to_frame": 33075}}],
        "program": {"name": "FIRST", "keygroups": [{
            "low_key": 0, "high_key": 127,
            "zones": [{"sample_id": "note", "filter": cutoff}]}]}}

# 3. Three notes, times in seconds.
json.dump([
    {"note": 60, "velocity": 110, "time": 0.0, "duration": 1.4},
    {"note": 63, "velocity": 110, "time": 1.5, "duration": 1.4},
    {"note": 55, "velocity": 110, "time": 3.0, "duration": 2.8},
], open("notes.json", "w"))

# 4. How bright a file is: energy of its sample-to-sample steps over its own energy.
def brightness(path):
    with wave.open(path, "rb") as f:
        x = array.array("h", f.readframes(f.getnframes()))
    steps = sum((b - a) ** 2 for a, b in zip(x, x[1:]))
    return (steps / sum(a * a for a in x)) ** 0.5

# 5. Render the same notes with the filter open and half closed.
for cutoff in (99, 50):
    json.dump(program(cutoff), open(f"prog{cutoff}.json", "w"))
    subprocess.run([RENDER, "--program", f"prog{cutoff}.json",
                    "--midi", "notes.json", "--out", f"out{cutoff}.wav",
                    "--frames", str(6 * RATE), "--mono", "--pcm16"], check=True)
    print(f"filter {cutoff}: brightness {brightness(f'out{cutoff}.wav'):.3f}")
