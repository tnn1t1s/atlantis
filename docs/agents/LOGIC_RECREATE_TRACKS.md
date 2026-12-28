# Recreating a record on Atlantis, with Logic Pro as the sequencer

For an agent asked to rebuild part of a record (a bass line, a break, a stab) on Atlantis and
play it from Logic Pro. Written 2026-12-10, after the first such rebuild (Alex Reece, "Pulp
Fiction": one bass note from MC Solaar's "Dévotion" and one bar of TLC's "Creep", at 160 BPM),
which was sequenced from Ableton Live. Each claim below is marked:

- **[done]** it worked in that session, on the build named in section 1.
- **[untested]** it follows from the documentation or the code but nobody has run it with Logic.
  Check it before you depend on it, and correct this file when you know.

## 0. What the job is, and whose decisions are whose

The person recreates the record; you prepare everything that does not need ears, then hand over.

- You: find the sources, cut the samples, measure tempo and positions, write the program, render
  it offline, compare the render with the record by measurement, write the MIDI.
- The person: every judgment by ear (where the sample starts, where the loop sits, how dark the
  filter is, levels), made on the Atlantis panel. Their panel settings are the result. Save them,
  never overwrite them.
- Work inside the sampler. Do not fix a click with a fade, or a tone with an EQ, outside Atlantis.
  Use trim, loop, filter, envelopes and tuning, as on the hardware. If Atlantis cannot do what the
  hardware does, that is a finding: write it down (see `docs/ui/s1000-manual-requirements.md`).
- Do not start playback, in Logic or into Atlantis, unless the person asks. Check your work by
  reading values and by offline renders.
- Do not bounce, freeze or print anything in the person's Logic project, and do not change
  settings they made by hand.
- Before quitting or relaunching Atlantis, save its program (section 6). A relaunch without a
  save loses what the person set on the panel.

## 1. The build

- Repository `~/Development/atlantis`. Read `docs/agents/README.md`, `BUILD_AND_TEST.md` and
  `KNOWN_GOTCHAS.md` first, and `AGENT_API.md` for the Pedalboard contract.
- Build targets (from `Plugin/`): `cmake --build build --config Release --target
  VirtualS950_Standalone`, `VirtualS950_VST3`, `VirtualS950_AU`. Each build copies its product
  into `~/Library/Audio/Plug-Ins/`.
- Logic loads only the Audio Unit. On 2026-12-10 the installed
  `~/Library/Audio/Plug-Ins/Components/Atlantis.component` dated from 5 December and lacked that
  week's S1000 panel work, while the VST3 and the Standalone were current. Compare dates and
  build `VirtualS950_AU` if the AU is behind. **[untested]** Logic may need a restart, or a
  rescan in Plug-in Manager, to pick up a rebuilt AU.
- `cd Headless && make test` must pass before you trust a build.

## 2. Prepare the samples

1. Find what was sampled (WhoSampled, then listen to confirm). Get the record and each source as
   WAV files.
2. Measure the record: bar length and tempo, and the time of the first downbeat of the part you
   are rebuilding. State the tempo you measured, not the one a website gives.
3. Cut each sample from its source, a little long at both ends; the person trims on the panel.
   For a break, cut the bar into hits with `rcy` (`~/Development/rcy`, `workflows/pick-hits`);
   the person picks the cuts in its window. Grid cuts are not acceptable for breaks.
4. Work out the tuning. A break sped up from 95.9 to 160 BPM is +8.87 semitones
   (`12 * log2(160 / 95.9)`). A pitched sample needs its root note: find the note's pitch and
   set `nominal_pitch` to that MIDI note.

## 3. Write the program

The program is one JSON file (schema `2.0.0`, read and written by `Headless/ProgramLoader.h`).
The working example is the Pulp Fiction program:
`~/Development/rcy/runs/devotion-2026-12-10/demo/saved/final.json`. Its shape:

```json
{
 "schema_version": "2.0.0",
 "model": "s1000",
 "hardware": {"sample_rate_hz": 48000, "output_gain": 0.3, "filter_topology": "digital_18db_lowpass"},
 "midi": {"basic_channel": 1, "omni": true},
 "samples": [
  {"id": "SAMPLE_12", "name": "PHRASE",
   "source": {"type": "file", "uri": "/absolute/path/12_phrase.wav"},
   "nominal_pitch": 35.0,
   "replay_mode": "alternating",
   "loop": {"from_frame": 41094, "to_frame": 49547, "crossfade_frames": 0},
   "play_from": 645, "start_frame": 0, "end_frame": 56876}
 ],
 "program": {"name": "REECE DEMO", "keygroups": [
  {"index": 12, "low_key": 24, "high_key": 48,
   "zones": [{"role": "soft", "sample_id": "SAMPLE_12", "loudness": 22, "filter": 14, "transpose_semitones": 0.0}],
   "vca_env": {"attack": 0, "decay": 0, "sustain": 99, "release": 15},
   "constant_pitch": false, "one_shot": false}
 ]}
}
```

- `"model": "s1000"` selects the S1000 panel and engine; use `"filter_topology":
  "digital_18db_lowpass"` with it. `"s950"` gives the S950.
- Sample paths are absolute. Keep the WAVs beside the program.
- One keygroup per break hit, one key each (the example uses keys 60 to 70), tuned with
  `transpose_semitones`. A pitched sample gets one keygroup across a key range, with
  `constant_pitch: false`.
- Filter values run 0 to 99. On the example bass, 99 is open (spectral centroid about 1000 Hz)
  and 14 is the record's dark tone (about 119 Hz).
- A real S1000 loops forward only. `"alternating"` is the S950's loop and is offered on the
  S1000 page for now; it will be replaced when the JOIN page exists. Prefer a forward loop
  unless the person asks otherwise.

Start from neutral values (filter open, no loop unless the note must sustain) and say so. The
person sets the rest by ear.

## 4. Render offline and compare, before anyone listens

Pedalboard loads the VST3 and renders notes without a DAW. **[done]**, with one correction to
`AGENT_API.md`: in this build, with pedalboard 0.9.26, setting `plugin.raw_state` to the program
JSON did **not** load it; the placeholder saw wave played instead. Setting the environment
variable before loading the plugin does work:

```python
import os, mido
from pedalboard import load_plugin
os.environ["ATLANTIS_AUTOLOAD"] = "/absolute/path/program.json"   # read once, when the plugin is constructed
s = load_plugin(os.path.expanduser("~/Library/Audio/Plug-Ins/VST3/Atlantis.vst3"))
notes = [mido.Message("note_on", note=35, velocity=100, time=0.0),
         mido.Message("note_off", note=35, time=1.4)]
audio = s(notes, duration=3.0, sample_rate=44100, num_channels=2)
```

Load a fresh plugin for each program. A complete script is
`~/Development/tnn1t1s-kitkat/cards/sample-breakdown/pulp-fiction-s1000/analysis/render_s1000.py`.
`Headless/s950_render --program P.json --out O.wav --midi M.json --frames N` renders the same
thing without Pedalboard; the two agreed.

Check every render: if the peak is near 0.88 and the pitch is 62 Hz whatever you play, the
program did not load. Then compare with the record: place the render against the same bars,
and report level, spectral centroid and note timing differences as numbers. Tell the person
what differs; do not adjust by your own taste.

## 5. Logic Pro

Logic has no scripting interface for notes, regions or plugin state. An agent reaches it in two
ways: files it can import, and the screen (computer use), which is slow and which the person
must allow. Plan for the person to do the two or three clicks, and tell them exactly which.

### Route A: the Standalone as an external instrument (recommended)

The Standalone can be launched with its whole program and keeps a MIDI port an agent can also
reach, so the person hears from Logic exactly what you prepared.

1. Launch it with the program. A saved window state overrides the autoload, so remove it first
   **[done]**:

   ```bash
   sed -i '' '/name="filterState"/d' ~/Library/Application\ Support/Atlantis.settings
   ATLANTIS_AUTOLOAD=/absolute/path/program.json \
     ~/Development/atlantis/Plugin/build/VirtualS950_artefacts/Release/Standalone/Atlantis.app/Contents/MacOS/Atlantis
   ```

   Run it in the background; it stays up until quit. Audio input is muted until the person
   arms recording on the panel.
2. It creates two CoreMIDI ports, `Atlantis MIDI In` (notes and SysEx) and `Atlantis MIDI Out`
   **[done]**. Ableton sent notes to `Atlantis MIDI In` on channel 1 in the first session.
3. In Logic **[untested]**: New Track, External MIDI, MIDI Destination `Atlantis MIDI In`,
   channel 1. The Standalone's sound goes to the audio device chosen under its Options menu,
   not through Logic's mixer. To have it on a Logic channel strip, the person needs a loopback
   device or the interface's own loopback, and an audio track or the External Instrument plugin
   listening to it. Ask which they want; do not install a loopback driver yourself.
4. Set the Standalone's sample rate to match Logic's project. The example program says 48000.

### Route B: the Audio Unit inside Logic

Software Instrument track, instrument slot, AU Instruments, tnn1t1s, Atlantis (see
`docs/GETTING_STARTED.md`). The sound then runs through Logic's mixer and is saved with the
project.

- **[untested]** How to get your prepared program into it. The plugin's own ports and
  `ATLANTIS_AUTOLOAD` belong to the Standalone and to a plugin you construct yourself; Logic
  hosts Audio Units in its own process, so an environment variable you set will not reach it.
  The disk slot on the faceplate opens a file dialog for WAVs and disk images; find out
  whether it takes a program JSON before promising this route. If it does not, build the
  program in the Standalone (route A), then the person loads the samples in the AU and repeats
  the settings, or stays on route A.
- Loading through a file dialog is a job for the person or for computer use, not for a script.

### Getting the notes into Logic

Write a Standard MIDI File and have it imported. **[untested with Logic; the same notes went
into Ableton through its own API]**

- One track per sampler part (bass, break), channel 1, the tempo in the file, 480 ticks per
  quarter note. `mido` writes this in a few lines.
- Note lengths matter: a looped sample sounds for as long as the note is held, and the VCA
  release adds a tail. Take lengths from the record, not from a grid.
- The person drags the file onto the track (or File, Import, MIDI File) and, when Logic asks,
  imports the tempo. Tell them the bar the part starts on.
- Keep the notes as JSON beside the MIDI file (`[note, beat, length_beats, velocity]`), so the
  offline render in section 4 and Logic play the same thing.

## 6. While the person works, and after

- They change the panel by ear (EDIT SAMPLE: TRIM, LOOP; EDIT PROG: FILT, ENV, SPAN). CURSOR
  walks a number's digits and DATA changes the digit under it, as the S1000 manual says.
- Save the program as it stands, to a new file each time, before any relaunch:
  `~/Development/rcy/runs/devotion-2026-12-10/demo/save_atlantis.py OUT.json` sends the save
  request over SysEx to the Standalone **[done earlier on 2026-12-10; later the same day it got
  no answer three times, cause not found]**. If it does not answer, ask the person to save from
  the panel (DISK, SAVE) and do not relaunch until a file exists.
- Read the saved file and report what they changed (start, loop, filter, levels). Those values
  are the recreation; write them into the record of the session.
- Re-render the saved program (section 4) and compare with the record again, as the closing
  check.

## 7. What to report as faults

Anything where the panel or the engine differs from the Akai manual or from the record's
behaviour is worth an entry in `docs/ui/s1000-manual-requirements.md` or an issue on
`tnn1t1s/atlantis`. Known on 2026-12-10: the Pedalboard `raw_state` load (section 4), the
SysEx save not answering (section 6), the alternating loop on the S1000 page (section 3), and
the installed AU lagging the other formats (section 1).
