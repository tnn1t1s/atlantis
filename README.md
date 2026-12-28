# Atlantis

Atlantis is a software emulation of two Akai rack samplers, the S950 and the S1000, for macOS on Apple Silicon. It runs as an Audio Unit or VST3 instrument inside a DAW such as Ableton Live or Logic Pro, or on its own as `Atlantis.app`. One plugin contains both samplers, labelled S9500 (the S950) and S10000 (the S1000) on the faceplate; you switch between them from the Settings menu.

![Atlantis S9500, modelled on the S950](docs/screenshots/s950-front.png)

![Atlantis S10000, modelled on the S1000](docs/screenshots/s1000-front.png)

The S9500 models a 12-bit mono sampler with 8 voices, a 36 dB/oct low-pass filter and the original 2-line display with numeric keypad. The S10000 models a 16-bit stereo sampler with 16 voices, an 18 dB/oct digital low-pass filter, the 8-line graphic display, F1–F8 soft keys and a numeric keypad. Both read the original disk formats: S900/S950 floppy images (`.img`, `.akai`, `.hfe`), S1000 hard-disk and CD-ROM images (`.iso`, `.hda`, `.bin`), and plain `.wav` files.

## Install

Download `Atlantis-macOS-arm64.pkg` from the [Releases page](https://github.com/tnn1t1s/atlantis/releases/latest) and open it. The installer puts three files in place:

| Format | Location | Used by |
|---|---|---|
| Standalone app | `/Applications/Atlantis.app` | playing without a DAW |
| Atlantis Editor | `/Applications/Atlantis Editor.app` | full-screen graphical S10000 program, keygroup, disk and waveform editor |
| Audio Unit | `/Library/Audio/Plug-Ins/Components/Atlantis.component` | Logic Pro, GarageBand, Ableton Live |
| VST3 | `/Library/Audio/Plug-Ins/VST3/Atlantis.vst3` | Ableton Live, Reaper, Bitwig |

The package isn't signed with an Apple Developer ID, so macOS will refuse to open it the first time. Go to System Settings → Privacy & Security, scroll down to the message about Atlantis and click Open Anyway. If a DAW later refuses to load the plugin for the same reason, clear the quarantine flag once from Terminal (it asks for your password):

```bash
sudo xattr -cr /Applications/Atlantis.app /Library/Audio/Plug-Ins/Components/Atlantis.component /Library/Audio/Plug-Ins/VST3/Atlantis.vst3
```

[docs/GETTING_STARTED.md](docs/GETTING_STARTED.md) walks through loading Atlantis in Ableton Live and Logic Pro, getting sound out of it, and the controls you need first.

## First steps

- Quit and reopen your DAW after installing or updating. A DAW that was running during the install keeps using the copy it loaded at startup.
- Right-click anywhere on the faceplate to open Settings, where you pick S9500 or S10000.
- Click the disk slot to load a disk image or a `.wav` file.
- Double-click an empty grey area of the faceplate to flip to the rear panel, which has the keygroup and parameter editor. Double-click empty grey space again to flip back.

The full guide to the front-panel pages for both samplers is in [docs/README.md](docs/README.md).

## Build from source

You need Xcode command-line tools, CMake 3.22 or later, and a JUCE checkout in a folder next to this repository:

```bash
git clone --depth 1 https://github.com/juce-framework/JUCE
git clone https://github.com/tnn1t1s/atlantis
cd atlantis
cmake -S Plugin -B Plugin/build -DCMAKE_BUILD_TYPE=Release
cmake --build Plugin/build --config Release -j 8
```

The build copies the VST3 and AU into `~/Library/Audio/Plug-Ins/` when it finishes. Pass `-DATLANTIS_INSTALL_AFTER_BUILD=OFF` to the first `cmake` command to turn that off, or `-DJUCE_PATH=<path>` if JUCE lives somewhere else. `scripts/build_macos_pkg.sh` turns a finished build into the installer package.

## Repository layout

- `Plugin/` holds the JUCE plugin, standalone app (`Atlantis.app`) and native companion editor (`Atlantis Editor.app`, under `Plugin/Source/Mesa/`): the sampler engine, the faceplate UI, the full-screen MESA II editor and the disk readers.
- `Headless/` holds the same engine as a C++17 library and command-line tools with no JUCE or UI. `make -C Headless all test` builds and tests it in a few seconds. `s950_pedalboard.py` drives the plugin from Python through Spotify's [Pedalboard](https://github.com/spotify/pedalboard), and [AGENT_API.md](AGENT_API.md) documents the JSON state it sends. Send a program with its `set_program`; setting `raw_state` to bare JSON is silently ignored.
- `Visualizer/` is a separate Electron app that shows the front and back panels with a waveform and FFT display. It doesn't run inside a DAW.
- `docs/` has the user guide, the S950 and S1000 manual specifications, the MIDI and SysEx specification, and notes for agents working on the code (`docs/agents/`).
- `site/` is the project web page, deployed to GitHub Pages.
- `Web/` builds the engine for the playable demos in `site/play/`, with Emscripten.

## Licence and attribution

Atlantis is licensed under AGPLv3; see [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

The S950 voice, filter and calibration tables (`Plugin/Source/S950/Cal.h`, `Engine`, `Voice`, `Filter`, `Patch`) derive from [simozzer/Mz950](https://github.com/simozzer/Mz950) by Simon Moscrop (AGPLv3). The S1000 v4.4 ROM `CYCLIC` and `INTELL` time-stretch geometry (`Headless/TimeStretch.h`) is adapted from [keebz/Z950](https://github.com/keebz/Z950) (MIT).

Atlantis is an independent project, not affiliated with, endorsed or sponsored by Akai Professional or inMusic. Akai, S900, S950 and S1000 are trademarks of their respective owners.
