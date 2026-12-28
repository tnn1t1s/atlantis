# Getting started with the installed plugin

This guide assumes you've run the Atlantis installer (see the [README](../README.md#install)) and want to play it inside a DAW or on its own. Building from source isn't needed for any of it.

## Open it in a DAW

Quit the DAW before you install or update Atlantis, and start it again afterwards. A DAW scans for plugins when it starts and keeps the copy it loaded until it quits, so an update installed while it's running won't appear, and you'll keep seeing the old interface.

In Ableton Live, open Settings → Plug-Ins first and make sure Audio Units or VST3 system folders are switched on; either format works. Atlantis then shows up in the browser under Plug-Ins, in the folder for tnn1t1s. Drag it onto a MIDI track. Live shows a small strip in the device view at the bottom of the screen; click the wrench icon in that strip's title bar to open the Atlantis window.

In Logic Pro, create a Software Instrument track, click the instrument slot and choose AU Instruments → tnn1t1s → Atlantis.

Reaper and Bitwig find the VST3 after a plugin rescan. Load it as an instrument on a track that receives MIDI.

If you'd rather not use a DAW, open `/Applications/Atlantis.app`. It shows the same faceplate, and under Options you can set the audio output and the MIDI input. The standalone app also creates a CoreMIDI input called "Atlantis MIDI In", which other software on the Mac can send notes and Akai SysEx to.

## Make a sound

A new Atlantis instance has no samples loaded, so the keys stay silent until you give it something to play.

1. Click the disk slot on the left side of the faceplate. A file dialog opens.
2. Pick a `.wav` file, an S900/S950 floppy image (`.img`, `.akai`, `.hfe`) or an S1000 disk or CD-ROM image (`.iso`, `.hda`, `.bin`).
3. Play notes from your MIDI keyboard or the DAW's piano roll.

A `.wav` arrives as a single keygroup that covers the whole keyboard, with the sample at its original pitch on middle C (MIDI note 60). Disk images load the programs and keygroups stored on the disk. On an S1000 image with several volumes, go to DISK mode and use F3 (VOL−) and F4 (VOL+) to move between them.

## Find your way around the faceplate

![S9500](screenshots/s950-front.png)

Right-clicking anywhere on the faceplate opens Settings, where you choose S9500 (modelled on the S950) or S10000 (modelled on the S1000). The S10000's OPTION button and the SETTINGS button on the rear panel open the same menu.

Double-clicking any empty grey area flips the unit around to its rear panel, which holds the keygroup and parameter editor. Double-click empty grey space there to come back to the front.

The POWER rocker (top left on the S9500, bottom left on the S10000) mutes and bypasses the unit and turns off the display. If Atlantis is silent and the display is dark, click it.

On the S9500, the mode buttons under the display (EDIT SAMPLE, EDIT PRGRM, MIDI, DISK and the rest) choose a menu, and two digits on the blue keypad jump to a page in it; the chart printed under the buttons lists the page numbers. EDIT PRGRM then 0 9, for example, goes to the filter envelope. SPACE switches back and forth between the last two pages you visited, and P.B plays the current keygroup.

![S10000](screenshots/s1000-front.png)

On the S10000, the buttons along the bottom choose a mode, and F1–F8 under the display choose a page within it. The labels for each soft key are shown along the bottom edge of the display. The CURSOR knob moves the highlight between fields and DATA changes the highlighted value. On the keypad under the knobs, digits type a value into the highlighted field, +/< and -/> step it by one, and MARK saves the current page so that JUMP can switch between it and wherever you are. ENT/PLAY runs the selected operation, such as a trim or a time-stretch, or plays the sample.

Every page on both units is listed in [docs/README.md](README.md), and the original Akai manuals are in `docs/manual/`.

## Save your work

Your DAW saves the Atlantis state with the project. An S900/S950 floppy image goes into the project file whole, so the project opens with it on another machine. An imported `.wav` is saved as a path to the file, so keep the file where it was. S1000 disk and CD-ROM images may need loading again after the project reopens. To keep a program outside a project, use DISK → 05 SAVE, which writes it as an Atlantis `.json` file you can load again from the disk slot.

## When something doesn't work

- The DAW doesn't list Atlantis. Check that the format your DAW wants is enabled in its plugin settings, then quit and restart it. If macOS blocked the plugin, run the `xattr` command from the [README](../README.md#install).
- The window looks different from the screenshots. The DAW is still holding an older copy; quit it fully and open it again.
- No sound. Check that a sample or disk is loaded, the POWER switch is on, and the track is receiving MIDI. In Atlantis.app, check the MIDI input under Options.
