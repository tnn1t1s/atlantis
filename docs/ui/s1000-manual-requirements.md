# S1000 panel: differences from the manual

A checklist of where the Atlantis S1000 panel differs from the Akai S1000 Operator's Manual,
version 2.0 (89/11). Each entry is one difference: what the manual says, what Atlantis does,
and how it was checked. Nothing here has been fixed; this is an assessment of what is.

- Recorded on: 2026-12-10
- Build examined: branch `fix/edit-sample-select` (main at `ad774d9` plus PR #34), Standalone
- Manual: read in full, pages 2 to 83. Page numbers below are the manual's own.
- Screens: every page reachable from the mode keys and soft keys was opened in the running
  app and captured (`s1000-audit-screens/`), except keys that would change or play something
  (REV, CUT, FIND, GO, PLAY, TEST, LOAD, SAVE, CLR).

## How to read an entry

`- [ ] ID (severity, how checked) Title` then the manual, then Atlantis.

Severity:

- **A** Wrong sound, lost work, or a task that cannot be done from the panel.
- **B** The panel does something other than the manual says, or says something untrue.
- **C** A page, field or key of the real machine is absent.
- **D** Appearance or wording only.

How checked: **screen** (seen in the running app), **code** (read in `PluginEditor.cpp`),
**both**, or **unchecked** (noted from the manual, Atlantis not yet examined).

`[x]` marks an entry dealt with since the assessment, with the pull request that did it.

## Summary

| Area | A | B | C | D |
|---|---|---|---|---|
| 1. Front panel and data entry | 1 | 9 | 3 | 3 |
| 2. SELECT PROG | 0 | 5 | 4 | 1 |
| 3. EDIT SAMPLE: select, record | 2 | 5 | 8 | 1 |
| 4. EDIT SAMPLE: trim, loop, join | 2 | 3 | 7 | 1 |
| 5. EDIT SAMPLE: ED.2, time, rate | 2 | 6 | 8 | 0 |
| 6. EDIT PROG | 1 | 12 | 15 | 2 |
| 7. MIDI | 0 | 4 | 7 | 0 |
| 8. DISK | 2 | 3 | 6 | 0 |
| 9. MASTER TUNE, DRUM, OPTION | 0 | 4 | 4 | 0 |
| **Total (131 graded)** | **10** | **51** | **62** | **8** |
| 10. Engine behaviour to verify | 14 entries, ungraded | | | |

The ten that matter most for making records on the panel, in my judgement:

1. L-01 the S1000 has no alternating loop, and Atlantis offers ALT on its loop page
2. L-02 one loop, where the S1000 has eight with a time or HOLD each
3. J-01 no JOIN page (splice, mix, copy part of a sample)
4. P-20, P-21 no SMP2 or SMP3 pages (per-sample tune, loudness, filter, pan, playback type, velocity to start)
5. E-02 the four playback types are absent (LOOP IN RELEASE, LOOP UNTIL RELEASE, NO LOOPING, PLAY TO SAMPLE END)
6. S-01 a sample can be chosen only through a keygroup that holds it
7. G-08 NAME does nothing, so nothing can be named, copied or renamed
8. T-01, R-01 time stretch and resample replace the sample, where the S1000 writes a new one and keeps the original
9. P-01 EDIT PROG has no opening page and its page tree is flattened
10. D-01 DISK says "No DISK" while a program is in memory, and SAVE is not the S1000's

---

## 1. Front panel and data entry (pp. 17 to 22)

- [x] **G-01 (B, both) CURSOR on a number** (done in PR #35, 2026-12-10: the owner chose the
  manual's way; CURSOR walks the digits, `+/<` goes to the leftmost, `-/>` steps right)
  Manual p. 19: on a numeric field CURSOR highlights the digits one at a time from the left,
  then moves to the next field; DATA changes the last highlighted digit.
  Atlantis before PR #35: CURSOR moved between fields only; `+/<` and `-/>` chose the digit.

- [ ] **G-02 (B, code) Digit cursor exists only on four fields**
  Manual p. 19: every numeric field takes a digit cursor.
  Atlantis: only `start`, `end`, `at`, `lgth` (`isFrameField`). On every other number `+/<`
  and `-/>` set the sign of a signed field and do nothing on an unsigned one.

- [ ] **G-03 (B, code) DATA carry**
  Manual p. 19: turning DATA more than ten clicks carries into the next digit, so the whole
  value moves.
  Atlantis: DATA adds 10^digit per click, which gives the same result. Needs a check that a
  step past the range stops at the limit and does not wrap. Listed to confirm, likely fine.

- [ ] **G-04 (B, code) Number keys** (PR #35 does this on the four sample-position fields;
  other fields still as below, see G-02)
  Manual p. 19: a number key enters a digit at the highlighted position and moves the cursor
  one place right.
  Atlantis: typed digits build a new value from nothing (up to 3 digits, 7 on sample
  positions), replace the field as each is typed, and ignore the digit cursor.

- [ ] **G-05 (B, code) Number keys on the program list**
  Manual p. 19 and p. 27: when selecting a program by number "you must press the ENT/PLAY
  button to confirm your choice".
  Atlantis: one digit, 1 to 9, selects that program at once. Programs 10 and up cannot be
  typed, and no confirmation is asked.

- [ ] **G-06 (B, code) MARK remembers a page, not a field**
  Manual p. 21: MARK remembers the cursor position (the field); JUMP returns to it from any
  page; JUMP again returns to where you jumped from.
  Atlantis: stores mode, page and soft-key page. The cursor field and the selected keygroup
  are not stored. The second JUMP does return.

- [ ] **G-07 (C, code) Default mark**
  Manual p. 21: at power-on the mark is the program select field of SELECT PROG.
  Atlantis: no mark until MARK is pressed; JUMP then does nothing.

- [ ] **G-08 (A, code) NAME does nothing**
  Manual pp. 21 to 22: NAME turns the keypad into letters (each key carries a letter); CURSOR
  moves within the name; `+/<` is backspace and `-/>` is space in letter mode; in number
  mode they give "+" and "-" and MARK and JUMP give "#" and "."; ENT/PLAY ends naming. Names
  are 12 upper-case characters, 10 for stereo samples.
  Atlantis: `case 22: break;`. No sample, program, volume or file can be named, so COPY, REN,
  the J sample of JOIN, and the new sample of TIME and RATE have no way in. The key legends
  carry no letters.

- [ ] **G-09 (B, both) ENT/PLAY note**
  Manual pp. 22, 36, 66: ENT/PLAY plays the note set on the MIDI TRAN page, default C3,
  velocity 127.
  Atlantis: in EDIT SAMPLE it plays the sample's own root key, held inside its keygroup
  (decided 2026-12-10, issue #30, so the sample is heard at recorded pitch; the manual's S3200
  wording supports this). Elsewhere it plays the keygroup's lowest key, not the TRAN note. The
  default test velocity is 110, not 127.

- [ ] **G-10 (B, both) Three kinds of soft-key legend**
  Manual pp. 17 to 18: "Selected" legends (the page you are on), "Function" legends (open
  another page) and "Action" legends (boxed; do something).
  Atlantis: two looks only. The current page is plain text and everything else is an inverse
  block, so an action key (CUT, FIND, GO) looks like a page key. On RATE the GO key is drawn
  as the selected page.

- [ ] **G-11 (C, both) SLCT as "back"**
  Manual p. 20: SLCT, usually F1, returns to the previous or opening page of the mode.
  Atlantis: F1 is SLCT in SELECT PROG and EDIT SAMPLE only. EDIT PROG has no SLCT (see P-01).

- [ ] **G-12 (C, unchecked) Note names or numbers**
  Manual pp. 29, 34, 53, 60: on any page with notes, pressing that page's own soft key again
  switches between note names and MIDI numbers.
  Atlantis: SPAN shows names only; SLCT shows `nom pitch 035` as a number only; REC1 shows a
  name only. No toggle.

- [ ] **G-13 (D, screen) Status line that the S1000 does not have**
  Atlantis: SELECT PROG sub-pages, MIDI, MASTER TUNE, DRUM and OPTION show an inverse top
  line "S10000 REECE DEMO KG12 0/16V", a key-span bar, a "SPAN C0-C2 VEL 000-127 XF OFF" line
  and "DOUBLE-CLICK PANEL FOR REAR VIEW". None of it is in the manual; the last is help text
  on the instrument's own display.

- [ ] **G-14 (D, screen) "VOICES:0/8" on the S1000**
  Atlantis: the RNUM, RESP and DEL pages print "VOICES:0/8" (the S950's count) under a top
  line that says "0/16V".

- [ ] **G-15 (D, screen) Lower-case field names**
  Atlantis prints field names in lower case as the manual quotes them ("stretch", "key
  follow"), which matches. The generic pages (G-13) print S950-style upper-case lines. Listed
  so one style is chosen when G-13 is dealt with.

- [ ] **G-16 (B, unchecked) Power-on page**
  Manual p. 26: at power-on the display shows SELECT PROG, "PROGRAMS IN MEMORY".
  Atlantis: the Standalone restores its last session; which page it opens on with no session
  was not checked.

## 2. SELECT PROG (pp. 26 to 31)

- [ ] **SP-01 (B, screen) Opening page wording**
  The opening page is close: title, list, asterisk on the selected program. It adds "1
  program(s)", "1 now active", "PROGRAM NUMBER:" and "DATA knob to select", after photos, not
  the manual. Left as is unless a photo shows otherwise. The volume reads "NO VOL. READ" after
  a program was loaded from a file, which is untrue to the user's eye.

- [ ] **SP-02 (B, screen) RNUM shows a generic page**
  Manual p. 28: RNUM renumbers the highlighted program 1 to 128, then GO; several programs
  may share a number and are then selected together.
  Atlantis: F2 shows the generic status page (G-13). Nothing can be renumbered.

- [ ] **SP-03 (B, both) RESP shows a generic page**
  Manual pp. 28 to 29, PLAY RESPONSE: program name, MIDI channel (1 to 16 or OM), polyphony
  1 to 16, priority LOW/NORM/HIGH/HOLD, key range low and high, octave shift +/-2, mono
  output, effect output ON/OFF, stereo level 00 to 99, pan L50..MID..R50, basic loudness.
  Atlantis: the page has five fields in code (program, polyphony, MIDI channel, omni, stereo
  pan) but the screen draws the generic status page, so the cursor field and its value cannot
  be seen. Priority, key range, octave shift, mono out, effect out, stereo level and loudness
  are absent.

- [ ] **SP-04 (C, screen) DEL**
  Manual pp. 29 to 30: DEL offers PROG, PNUM and ALL!, each with GO and ABORT, and asks
  whether to delete samples no program uses; TEST PROGRAM survives ALL!.
  Atlantis: F4 shows the generic page; nothing can be deleted.

- [ ] **SP-05 (B, code) DISK soft key**
  Manual pp. 30 to 31: F5 lists the disk's programs; P+S loads one program and its samples;
  VOL loads the whole disk after YES; "!! insufficient waveform memory !!" when it will not fit.
  Atlantis: F5 opens the computer's file dialog. No list, no P+S, no VOL.

- [ ] **SP-06 (B, both) VOL-, VOL+ and PLAY soft keys**
  Atlantis: F6 and F7 step the disk volume and F8 plays a note. The manual's SELECT PROG has
  no such keys (its legends are RNUM, RESP, DEL, DISK).

- [ ] **SP-07 (C, code) Programs sharing a number**
  Manual pp. 28, 59, 64: a program number selects every program that carries it, which is how
  the S1000 plays several programs at once (layers, multitimbral setups).
  Atlantis: one program is selected at a time.

- [ ] **SP-08 (C, unchecked) A held note survives a program change**
  Manual p. 27: a note that is sounding carries on when another program is selected.

- [ ] **SP-09 (C, code) Program list length and scrolling**
  Manual p. 27: CURSOR scrolls the list, DATA selects. Atlantis: the list scrolls to follow
  the selection; CURSOR does not scroll it on its own.

- [ ] **SP-10 (D, unchecked) Limits**
  Manual p. 82: 100 programs, 200 samples. Atlantis has no stated limit.

## 3. EDIT SAMPLE: selecting and recording (pp. 32 to 37)

- [ ] **S-01 (A, both) Choosing the sample**
  Manual pp. 32, 40: every EDIT SAMPLE page names the sample on its top line and that name
  is a field: "If you press the ENT/PLAY button and an unexpected sound comes out, select the
  sample you want in this field." Any sample in memory can be chosen, in a program or not.
  Atlantis: the sample is chosen on SLCT only (PR #34, not yet merged), as "12 PHRASE", by
  keygroup. A sample that no keygroup uses cannot be reached. The name on the other pages'
  top line is not a field.

- [ ] **S-02 (C, screen) Monitoring program**
  Manual p. 32: "monitoring program" is MONITOR or a program name and decides what ENT/PLAY
  sounds. Atlantis: absent.

- [ ] **S-03 (C, screen) COPY, REN, DEL**
  Manual p. 32: the opening page copies, renames and deletes a sample (GO or ABORT).
  Atlantis: absent. Depends on G-08.

- [ ] **S-04 (B, screen) SLCT page fields**
  Manual p. 32: the opening page has the sample name and the monitoring program, nothing else.
  Atlantis: `loudness`, `nom pitch`, `fine tune` sit here. Loudness and fine tune are the
  keygroup's (the same values as EDIT PROG), not the sample's. On the S1000 the sample's pitch
  and tuning live on ED.2 (see E-01).

- [ ] **S-05 (B, screen) Soft keys of the opening page**
  Manual pp. 32 to 37: REC1, REC2, ED.1, ED.2. ED.1 opens TRIM, from which LOOP and JOIN are
  reached; ED.2 opens the parameters page, from which TIME and RATE are reached.
  Atlantis: one flat row, SLCT REC1 REC2 TRIM LOOP REV TIME RATE. JOIN and the ED.2 page have
  no key. REV, an action, sits among page keys and acts the moment it is pressed (see E-05).

- [ ] **S-06 (C, screen) Top line of each page**
  Manual p. 38: the TRIM and LOOP pages show memory free as a percentage, which changes after
  a CUT. Atlantis shows the page name, sample name, rate and MONO or ST. The page name in
  inverse at top left is Atlantis's own.

- [ ] **R1-01 (C, screen) REC1 fields absent**
  Manual pp. 33 to 35, in cursor order: mode, (V)iew LEFT/RIGHT, start, monitor OFF/ON/AUTO,
  free memory (words and %, "1048064=100%"), sample name, bandwidth, orig. pitch, record time.
  Atlantis has mode, start, bandwidth, orig. pitch, rec time. View, monitor, the free memory
  readout and the sample name field are absent, so a take cannot be given a name before
  recording or aimed at an existing sample.

- [ ] **R1-02 (B, code) Start: FOOTSWITCH**
  Manual p. 33: INPUT LEVEL, MIDI NOTE or FOOTSWITCH. Atlantis's third choice is "AT ONCE".

- [ ] **R1-03 (B, screen) Record time**
  Manual p. 35: set to 0.01 s, with bytes and percent of memory shown beside it.
  Atlantis: 0.1 s steps ("4.0s"), 0.3 to 60 s, no memory figures. The S1000's limit follows
  from memory (23.76 s mono at 44.1 kHz unexpanded).

- [ ] **R1-04 (C, screen) DIGI soft key**
  Manual p. 35: REC1 has a DIGI key for the digital interface. Absent; reasonable to leave
  out, listed for completeness.

- [ ] **R2-01 (A, both) REC2: ENT/PLAY arms and stops the recorder**
  Manual pp. 35 to 36: ARM is a soft key; once armed only GO and EXIT are live; recording
  cannot be stopped once begun; ENT/PLAY replays the take.
  Atlantis: ENT/PLAY arms, and stops ("ENT=ARM", "ENT=STOP" on screen). There is no ARM, GO
  or EXIT key, and the take cannot be auditioned from this page with ENT/PLAY. Noted in issue
  #30.

- [ ] **R2-02 (C, screen) REC2 fields absent**
  Manual p. 35: MONO/STEREO, V, sample name, trigger level, ptch, tim. Atlantis has trigger
  level and source.

- [ ] **R2-03 (B, screen) "source" INPUT/OUTPUT**
  Atlantis can record its own output. The S1000 cannot; this is an addition (useful, and the
  only way to resample inside the plugin). Listed as a non-hardware extra.

- [ ] **R2-04 (C, screen) METR / MOFF**
  Manual p. 35: a soft key turns the meter on and off. Absent.

- [ ] **R2-05 (C, screen) Level-against-time graph**
  Manual p. 36: while recording, a graph of level in dB against time is drawn. Atlantis shows
  a percentage. The trigger marker and the level bar are present, laid out across the screen
  where the manual describes a hollow box and solid bar at the left.

- [ ] **R2-06 (D, code) Rec gain switch**
  Manual p. 82: HIGH -58 dBm, MID -38 dBm, LOW -18 dBm. The panel has the switch; whether it
  changes input gain by those 20 dB steps was not checked.

## 4. EDIT SAMPLE: trim, loop, join (pp. 38 to 44)

- [ ] **TR-01 (C, screen) ZIN, ZOUT and the view key**
  Manual p. 39: ZIN and ZOUT zoom the display down to single samples, the machine keeps the
  start or end point in view, and F7 flips between viewing the start and the end.
  Atlantis: one fixed view of the whole sample. Start and end cannot be set to a waveform
  feature by eye.

- [ ] **TR-02 (C, screen) Stereo mode field**
  Manual p. 38: "mode:" STEREO edits the -L and -R samples together. Absent.

- [ ] **TR-03 (B, code) Trim inside a loop**
  Manual p. 42: if a new start or end falls inside a loop, the screen says so and the new
  point is ignored until the loop is moved or turned off.
  Atlantis: not checked; `setSamplePlayRange` has no loop test that I saw. To verify.

- [ ] **TR-04 (D, screen) Start and end shown together with leading zeros**
  Matches the manual's "second line of this page". Fine. Listed only because the field under
  the cursor shows leading zeros ("00645") and the other does not ("56876" of a 5-digit
  maximum), which is consistent here but will look uneven with 6- and 7-digit samples.

- [ ] **L-01 (A, both) ALT on the loop page**
  Manual pp. 39 to 42, and the S3200 manual for the later family: loops play forward. There
  is no alternating loop on the S1000, S1100 or S2800/S3000 series. The S950 has it (replay
  mode 3).
  Atlantis: the S1000 LOOP page offers NO LOOP / LOOP / ALT, and the Pulp Fiction demo uses
  ALT. Decision recorded 2026-12-10: "do this for now, but let's discuss". The hardware way is
  a reversed copy joined on and looped forward, which needs J-01.

- [ ] **L-02 (A, screen) One loop, no loop time**
  Manual p. 40: "LOOP:" selects one of up to eight loops; "time:" is how long each repeats in
  milliseconds, below 1 is OFF, 10 seconds or more is HOLD; loops play in number order; a loop
  repeats a whole number of times within its time; no loop inside a loop.
  Atlantis: one loop, held. No loop number, no time. The manual's own example (a stutter, then
  a held tail) cannot be made.

- [ ] **L-03 (C, screen) Xfd field and X-FD key**
  Manual p. 41: "Xfd:" sets the crossfade length and the X-FD key carries it out, changing
  the sample for good.
  Atlantis: F8 on LOOP is FIND. The crossfade page exists in code (page 9, action "X-FD") but
  no S1000 soft key opens it.

- [ ] **L-04 (C, screen) Zoomed join display**
  Manual p. 39: the loop page shows the whole sample on the left and, on the right, a
  magnified view of the point where the loop rejoins, with ZIN and ZOUT.
  Atlantis: whole sample only. Judging a loop point by eye is not possible.

- [ ] **L-05 (B, code) FIND**
  Manual p. 41: FIND starts from the length set and counts down, a new candidate each press.
  Atlantis: runs a zero-crossing search; whether repeated presses walk down through
  candidates was not checked.

- [ ] **L-06 (C, screen) TRIM, JOIN and ED.2 keys on the loop page**
  Manual pp. 42, 43: the loop page has a TRIM key; TRIM has LOOP and JOIN keys.
  Atlantis: the flat row serves; JOIN is absent.

- [ ] **L-07 (B, screen) Loop markers**
  Atlantis draws the loop start (`at - lgth`) and `at`. Matches "two vertical lines". Fine.
  Listed to record that `at` is the loop's end point here, as on the S1000 ("when playback
  reaches this point, it will go back").

- [ ] **J-01 (C, screen) JOIN page absent**
  Manual pp. 43 to 44: samples A and B, result J (must differ from both; an existing sample
  may be overwritten after GO/ABORT); "first" and "last" for each; "X-fade over" in samples;
  "scale" +/-25 dB each; soft keys A->J (copy part of A), SPLI (splice), MIX; the lengths for
  splice and mix shown at the bottom; loops are not carried into J.
  Atlantis: the S950 splice page exists in the S950 panel; the S1000 panel has no JOIN.

- [ ] **J-02 (C, code) Samples are not objects of their own**
  Behind S-01, S-03, J-01, T-01, R-01: the S1000 keeps a list of samples in memory apart from
  programs, and its operations take a sample and write another. Atlantis reaches a sample
  only through a keygroup entry. Most "absent" entries in sections 3 to 5 come back to this.

## 5. EDIT SAMPLE: ED.2, time stretch, resample (pp. 44 to 48)

- [ ] **E-01 (C, screen) ED.2 parameters page absent**
  Manual pp. 44 to 45: sample name; original pitch; fine tuning in semitones and cents;
  playback type; loop tune offset; one action key, REV.
  Atlantis: original pitch is on SLCT as a number; the rest are absent or elsewhere.

- [ ] **E-02 (A, both) Playback types**
  Manual p. 45: LOOP IN RELEASE (the HOLD loop carries on through the release), LOOP UNTIL
  RELEASE (on release the loop ends and the rest of the sample plays), NO LOOPING, PLAY TO
  SAMPLE END (a trigger plays the whole sample).
  Atlantis: NO LOOP / LOOP / ALT on the loop page, and a one-shot switch per keygroup on
  SMP1. LOOP UNTIL RELEASE, which decides how every looped sound with a tail ends, has no
  equivalent that I found.

- [ ] **E-03 (C, screen) Loop tune offset**
  Manual p. 45: shifts the pitch of the HOLD loop by up to +/-50 cents. Absent.

- [ ] **E-04 (B, screen) Sample fine tune**
  Manual p. 45: belongs to the sample. Atlantis's `fine tune` on SLCT is the keygroup's
  (S-04), so two programs using one sample do not share it.

- [ ] **E-05 (B, both) REV**
  Manual p. 45: REV is the action key of the ED.2 page. Loop points keep their absolute
  positions.
  Atlantis: REV is the sixth page key; pressing it opens a page that says "REV reverses the
  sample" and reverses at once. Looking at the page costs a reversal. Whether loop points
  stay put was not checked.

- [ ] **T-01 (A, code) Time stretch replaces the sample**
  Manual pp. 46 to 47: "you cannot stretch a sample to itself"; the result is a new sample
  with a name; afterwards the PLAY soft key plays the result and ENT/PLAY "will replay the
  original sample".
  Atlantis: `timestretchActiveSample(keygroup, ...)` works on the keygroup's sample; no new
  name, no PLAY key, the original is gone from the panel. Noted in issue #30.

- [ ] **T-02 (B, screen) Stretch range**
  Manual p. 45: 25% to 2000%. Atlantis: 50 to 400.

- [ ] **T-03 (C, screen) Stretch zone**
  Manual p. 46: "stretch zone" and "to" choose the part to stretch; the ZONE key plays that
  part stretched at the set cycle length (CYCLIC only). Absent; the whole sample is stretched.

- [ ] **T-04 (C, screen) autC**
  Manual p. 46: autC finds a cycle length. Absent.

- [ ] **T-05 (B, screen) Field names and ranges**
  Manual pp. 46 to 47: "stretch mode" CYCLIC or INTELL; "Cycle length" in samples; "quality"
  and "width" 0 to 99, INTELL only; new length, time and memory share shown as the factor
  changes.
  Atlantis: "intell mode OFF/ON", "cycle / d-t" 40 to 2000, "xf width" 0 to 20, "quality" 0
  to 100; no resulting length or time shown.

- [ ] **T-06 (C, code) Progress and abort**
  Manual p. 47: a message shows the time remaining; holding F8 aborts. Not checked; the
  stretch appears to run in one call.

- [ ] **T-07 (B, screen) "ENT=GO" on the TIME and RATE pages**
  Atlantis prints "ENT=GO" at the right of both pages. Since issue #30, F8 is GO and ENT/PLAY
  only plays. The text is stale and tells the user the wrong key.

- [ ] **R-01 (B, code) Resample replaces the sample**
  Manual p. 48: "You cannot resample a sample to itself"; a new name; PLAY plays the result,
  ENT/PLAY the original. Atlantis: as T-01.

- [ ] **R-02 (C, screen) New sample rate is a preset of three**
  Manual p. 48: "new sample rate" is a free value, default half the original; the page shows
  the new length, memory share and "tune offset"; 3/4 and 2/3 are separate soft keys that act
  at once (5 or 7 semitones down); GO is for a rate you set yourself.
  Atlantis: "rate preset" 1/2, 2/3, 3/4, then GO. No free rate, no readouts.

- [ ] **R-03 (C, screen) Resampling filter**
  Manual p. 48: Filter 1 (highest) to Filter 4 (lowest), or autoF. Absent.

- [ ] **R-04 (C, screen) RATE unreachable from TRIM and LOOP**
  On TRIM, LOOP, TIME and RATE the eighth key is the action key, so RATE can be opened only
  from SLCT, REC1, REC2 or REV. On the S1000, RATE is reached from ED.2 or TIME.

## 6. EDIT PROG (pp. 51 to 63)

- [ ] **P-01 (A, screen) No opening page; page tree flattened**
  Manual pp. 51 to 63: EDIT PROG opens on a page whose one field is the program to edit, with
  COPY, REN and DEL, and keys KGRP, MIDI, OUT, PTCH. KGRP leads to the keygroup pages: SPAN,
  FILT, ENV-1, ENV2, SMP1, SMP2, and SMP3 from SMP2. OUT and PTCH belong to the whole program.
  Atlantis: one row, KGRP SPAN FILT ENV-1 ENV2 SMP1 OUT PTCH. No program field (the program
  name on the top line is not a field), no COPY/REN/DEL, no MIDI, SMP2 or SMP3 page. OUT and
  PTCH carry the keygroup header "KG12/12 ONE" as though they were keygroup pages.

- [ ] **P-02 (B, screen) Top line fields**
  Manual pp. 54, 57: on keygroup pages the top line's keygroup number, ONE/ALL and program
  name are fields. Atlantis shows them; they are changed on KGRP only.

- [ ] **P-03 (C, code) Hold EDIT PROG and play a key**
  Manual p. 52: holding EDIT PROG and playing a key selects the keygroup that key plays;
  repeated presses step through overlapping keygroups; works on every keygroup page.
  Atlantis: absent. With 12 keygroups this is the fast way around a break kit.

- [ ] **P-04 (C, screen) Change number of keygroups**
  Manual p. 52: the number of keygroups (up to 99) is shown below the keygroup number and is
  changed with `+/<` and `-/>` only. Atlantis: shown as "KG12/12" on the top line; cannot be
  changed, so a keygroup cannot be added or removed from the panel.

- [ ] **P-05 (B, screen) Polyphony on KGRP**
  Manual pp. 52, 60: KGRP has keygroup, number of keygroups, ONE/ALL, crossfade, coherence.
  Polyphony is on the EDIT PROG MIDI page. Atlantis lists polyphony on KGRP.

- [ ] **P-06 (C, screen) Note-on sample coherence**
  Manual p. 53: ON makes the notes of a chord start together. Absent (Atlantis has no such
  stagger, so this may be a field that only needs to exist).

- [ ] **P-07 (B, screen) SPAN: tune shows semitones only**
  Manual p. 53: TUNE in semitones and cents. Atlantis: the table shows "+09" for a keygroup
  tuned +8.871; the cents field exists in the cursor order but is not drawn, and the value
  shown is rounded, so the screen disagrees with the sound.

- [ ] **P-08 (C, screen) SPAN: BEAT**
  Manual p. 53: BEAT is a fixed pitch offset that does not scale with the key, for chorus
  between two layers. Absent.

- [ ] **P-09 (C, code) SPAN: setting a span by playing keys; octave steps**
  Manual p. 53: with the cursor on LOW, play a key and the cursor moves on to HIGH, then to
  the next keygroup; with the cursor on a whole note name DATA moves an octave per click.
  Absent.

- [ ] **P-10 (B, both) SPAN: cursor fields**
  Manual p. 53: the KG column is a field (DATA chooses the keygroup), then LOW, HIGH, TUNE,
  BEAT across the row. Atlantis: the cursor order is low, high, tune semi, tune cent of the
  selected keygroup; the highlight is drawn on the KG number of the selected row whichever
  field the cursor is on, so the screen does not show which value DATA will change.

- [ ] **P-11 (B, screen) FILT: ranges**
  Manual p. 54: key follow -24 to +24; velocity > freq -99 to +99.
  Atlantis: both -50 to +50.

- [ ] **P-12 (C, screen) FILT: absent fields**
  Manual pp. 54 to 55: "pressure > freq" +/-50; "vel > loud offset" +/-50. Absent. (Engine
  has velocity to loudness for the S950 panel.)

- [ ] **P-13 (C, screen) ENV-1: absent fields**
  Manual pp. 55 to 56: "vel. > Att", "vel. > Rel", "off vel. > Rel", "key > DEC&REL", each
  +/-50, and "attack hold" ON/OFF. Atlantis: attack, decay, sustain, release only.

- [ ] **P-14 (B, screen) ENV-1: the picture at zero**
  Atlantis draws a sloped attack when attack is 00 and a sloped release when release is 00
  (each segment has a minimum width), so the picture shows time that is not there.

- [ ] **P-15 (B, screen) ENV2: env > freq here, and other fields absent**
  Manual p. 56: ENV2 has the same fields as ENV-1 with "vel. > env.out" last. The depth to
  the filter is on FILT ("envelope-2 > freq").
  Atlantis: ENV2 ends with "env>freq", the same value as FILT's "env-2 >freq", shown twice.
  The five extra fields are absent.

- [ ] **P-16 (B, screen) SMP1: sample name shows a file path**
  Atlantis: the zone's sample reads "/USERS/PAL" (the start of the WAV's path) where EDIT
  SAMPLE shows "PHRASE". `shownSampleName` is not used on this page.

- [ ] **P-17 (B, screen) SMP1: the sample is not a field**
  Manual p. 57: move to the sample field and choose a sample; a sample named by a program but
  not in memory shows a question mark; a new program has SINE. Atlantis: the name is shown,
  not chosen, so a keygroup's sample cannot be changed from the panel.

- [ ] **P-18 (B, screen) SMP1: v-lo is not a field; "1sh" column**
  Manual p. 57: "v-lo" and "v-hi" 0 to 127 for each of four samples; CONST/TRACK; "xfd".
  Atlantis: v-lo is shown but only v-hi is a field (to 128, an S950 range). "1sh" (one-shot)
  is not on the S1000's SMP1; playback type is on SMP2.

- [ ] **P-19 (B, code) SMP1: four samples in a keygroup**
  Manual p. 57: up to four samples in one keygroup. Atlantis holds each as its own keygroup
  entry over the same span, so the keygroup count and numbers on screen differ from the real
  machine's for any layered program, and "KG" numbers do not match the S1000's.

- [ ] **P-20 (C, screen) SMP2 page absent**
  Manual pp. 58 to 59, for each of the four samples: "sem.cnt" tuning; "loud" -50 to +50;
  "filt"; "pan" L50..MID..R50; "out" offset to the individual output; playback AS SAMPLE, LP
  in R, LP til R, NO LOOPS, TO END.
  Atlantis: tune is on SPAN, loudness on OUT, filter on FILT, pan on OUT, all per keygroup
  entry; the playback override is absent.

- [ ] **P-21 (C, screen) SMP3 page absent**
  Manual p. 59: velocity to sample start, -9999 to +9999, per sample.

- [ ] **P-22 (C, screen) EDIT PROG MIDI page absent**
  Manual pp. 59 to 60: program number; MIDI channel (OMN, 1 to 16); polyphony 1 to 16;
  priority LOW/NORM/HIGH/HOLD; reassignment OLDEST/QUIETEST; key range; octave shift +/-2.
  Atlantis: polyphony is on KGRP; channel and omni on the MIDI mode page; the rest absent.

- [ ] **P-23 (B, screen) OUT: loudness**
  Manual p. 61: program loudness 00 to 99. Atlantis: "loudness +22", the keygroup's, -50 to
  +50.

- [ ] **P-24 (C, screen) OUT: absent fields**
  Manual pp. 61 to 62: vel>loud, key>loud, prs>loud (+/-50); mono out (OFF, 1 to 8); efct
  out; ster. lev 00 to 99; keys pan +/-50; modwhl to pan. Atlantis: loudness, ster.pan, pan
  speed, depth, delay.

- [ ] **P-25 (C, screen) PTCH: absent fields**
  Manual pp. 62 to 63: key to LFO speed/depth/delay; modwheel, pressure and velocity to LFO
  depth (00 to 99); pressure to pitch +/-12; program tuning in semitones and cents.
  Atlantis: lfo depth, speed, delay, desync, bendwheel. (Aftertouch and mod wheel to LFO
  depth exist on the S950 panel, so the engine has them.)

- [ ] **P-26 (D, screen) PTCH: field order**
  Manual p. 62: speed, depth, delay. Atlantis: depth, speed, delay.

- [ ] **P-27 (C, code) ONE/ALL editing**
  Manual p. 52: with ALL, an edit applies to every keygroup. Atlantis has "edit all"; whether
  it applies on every keygroup page and to every field was not checked.

- [ ] **P-28 (C, code) Overlapping-group crossfade**
  Manual pp. 52 to 53: ON crossfades keygroups where their spans overlap. Atlantis has "group
  xfade"; whether it is per program and audible on overlapping spans was not checked.

- [ ] **P-29 (D, screen) Envelope page titles**
  Manual: "ENV-1" and "ENV2" (as Atlantis has them). Fine; listed because the legend widths
  differ and it is from the manual, not a slip.

- [ ] **P-30 (C, unchecked) Keygroup limit**
  Manual p. 52: up to 99 keygroups. Atlantis's limit was not checked.

## 7. MIDI (pp. 64 to 68)

- [ ] **M-01 (B, screen) Soft-key legends do not match their pages**
  Manual pp. 64 to 68: the MIDI mode opens on BASIC MIDI, with keys FILT, PPMs, RCVE, TRAN,
  DUMP (data dumps), SCSI and KBD.
  Atlantis: legends OMNI BEND POLY VELF VELL TEST DUMP SCSI. They open: OMNI the basic
  channel page; BEND a page titled "MIDI TEST (P.B AUDITION)"; POLY "MIDI RECEIVE MONITOR";
  VELF, VELL, DUMP and SCSI all the same "Prog chg / Loudness / Pitch wheel range" page; TEST
  plays a note. Four of eight legends name something the page under them is not.

- [ ] **M-02 (B, screen) BASIC MIDI page**
  Manual p. 64: "program select enable" ON/OFF; the Program Change channel; Program Change
  OMNI; the current program number; "OMNI override for play input".
  Atlantis: "Basic channel 01", "Omni ON" on one page; "Prog chg ON", "Loudness OFF" (CC 7)
  and "Pitch wheel range" on another. These are the S950's MIDI pages numbered ">01" to ">04".
  Pitch wheel range belongs to EDIT PROG > PTCH on the S1000 and is there too.

- [ ] **M-03 (C, screen) MIDI FILT grid**
  Manual p. 65: a grid of + and -, columns for channels 1 to 16 and "all", rows ON, WHLS,
  PRES, LOUD. Absent.

- [ ] **M-04 (C, screen) PPMs**
  Manual p. 66: bars of note-on velocity for the 16 channels. Absent.

- [ ] **M-05 (B, screen) Receive monitor**
  Manual p. 66: shows what arrives at MIDI IN, with a channel filter (OMNI or 1 to 16).
  Atlantis: shows the last note's channel, key and velocity; no filter; nothing but notes.

- [ ] **M-06 (B, screen) TRAN**
  Manual p. 66: channel, key and velocity of a test note with SEND ON and OFF keys; the same
  key and velocity serve ENT/PLAY.
  Atlantis: the fields exist (Ch 01, Key C3, Vel 110) under the BEND legend; one TEST key
  plays the note; no ON/OFF pair. See G-09 for ENT/PLAY and the 127 default.

- [ ] **M-07 (C, screen) Data dumps**
  Manual p. 67: logical channel; ALL PROGRAMS, ALL SAMPLES, SINGLE PROGRAM, SINGLE SAMPLE,
  DRUM SETTINGS; protocol STANDARD or S1000; SEND and ABORT. Absent. (Atlantis takes S1000
  SysEx edits live, PR #27, with no panel page for it.)

- [ ] **M-08 (C, screen) SCSI, KBD**
  Manual p. 68. Absent; reasonable to leave as empty pages.

- [ ] **M-09 (C, unchecked) Program Change channel apart from the note channel**
  Manual pp. 60, 64: Program Change can be received on its own channel or OMNI.

- [ ] **M-10 (C, unchecked) Omni default**
  Manual p. 26: OMNI ON by default. Atlantis shows "Omni ON" in this session; the default on
  a fresh start was not checked.

- [ ] **M-11 (C, unchecked) Notes 24 to 127**
  Manual p. 83: the S1000 responds to notes 24 to 127. Atlantis's range was not checked. The
  ENT/PLAY code treats a keygroup whose low key is 0 as having no span, which is a fault of
  its own whatever the range.

## 8. DISK (pp. 69 to 76)

- [ ] **D-01 (A, both) "! ! No DISK ! !" with a program in memory; SAVE**
  Manual pp. 69 to 72: DISK lists the files on the disk; SAVE lists what is in memory with
  sizes in blocks, takes a type of save, then WIPE or GO.
  Atlantis: with the demo program loaded from a file the page says "No disk image loaded".
  F2 SAVE writes Atlantis's own program file and sample folder (added 2026-12-10) through the
  computer's file dialog; nothing on the page says what is in memory or what will be written.
  Edits made on the panel are lost on quit unless this is done.

- [ ] **D-02 (B, screen) Soft keys**
  Manual: LOAD, SAVE, REN, DEL, HDSK, FORM on the main page; within LOAD, CLR and GO; within
  SAVE, WIPE and GO.
  Atlantis: LOAD SAVE VOL- VOL+ CLR HDSK S900 INFO. VOL-, VOL+, S900 and INFO are not the
  S1000's; HDSK, S900 and INFO do nothing; CLR empties memory at once where the S1000's CLR
  means "clear memory, then load the chosen files".

- [ ] **D-03 (C, screen) Type of load**
  Manual p. 70: ENTIRE VOLUME, ALL PROGS+SAMPLES, ALL PROGRAMS ONLY, ALL SAMPLES, CURSOR
  PROG+SAMPS, CURSOR ITEM ONLY, OPERATING SYSTEM. Atlantis: LOAD opens a file dialog and
  loads the image; no choice of what to load from it.

- [ ] **D-04 (C, code) File list**
  Manual p. 69: the list scrolls with the cursor; types p, S, D; percent of memory; S900
  items marked 9 and *. Atlantis: the first five files only, no cursor in the list. The
  letters and percentages are present.

- [ ] **D-05 (C, screen) Volume and partition fields**
  Manual p. 69: FLOPPYH/FLOPPYL or HARD, the partition letter and the volume are fields on
  the top line. Atlantis: shown as text; the volume steps with VOL- and VOL+.

- [ ] **D-06 (C, screen) REN, DEL, FORM, HDSK pages**
  Manual pp. 72 to 76. Absent. (REN also sets the "vol load number" that lets a Program
  Change load a volume.)

- [ ] **D-07 (B, code) Loading adds to memory**
  Manual p. 70: GO loads without deleting anything; a same-named file is still loaded.
  Atlantis: loading replaces what is in memory, as far as I could tell. To verify.

- [ ] **D-08 (C, unchecked) Auto-load at power-on**
  Manual p. 71: a disk in the drive at power-on is loaded. Atlantis restores its last
  session, which serves the same end.

- [x] **D-11 (A, both) A saved S1000 program came back as an S950** (done in PR #35)
  Found on 2026-12-10 after this assessment: the save wrote `"model": "s950"` and the S950's
  filter whatever the active model, so a saved S1000 program reloaded on the S950 panel through
  the 36 dB filter.

- [ ] **D-09 (B, code) What a save keeps**
  Not a manual point: Atlantis's saved program file does not carry every keygroup field (pan
  and the second envelope among them) and records sample paths as absolute. A save followed
  by a load is therefore not yet the same instrument. Listed here because SAVE on the real
  machine is complete.

- [ ] **D-10 (C, unchecked) Memory size**
  Manual p. 82: 2 MB standard (23.76 s mono at 44.1 kHz), 8 MB at most. Atlantis prints
  percentages against the 2 MB figure and has no memory limit.

## 9. MASTER TUNE, DRUM, OPTION (pp. 77 to 80)

- [ ] **MT-01 (B, screen) Wrong soft keys**
  Atlantis: MASTER TUNE, DRUM and OPTION all show EDIT PROG's legends (KGRP SPAN FILT ENV-1
  ENV2 SMP1 OUT PTCH), with KGRP drawn as selected. Pressing one was not tried; in code the
  soft-key handler does nothing in these modes.

- [ ] **MT-02 (B, both) Transpose is not on the screen**
  Manual p. 77: two scales show transposition (+/-9 semitones, CURSOR, one click a semitone)
  and tuning (+/-50 cents, DATA, one click a cent).
  Atlantis: the page has both fields in code, but the screen shows only "MASTER TUNE +00
  CENTS A=440.0Hz" and "TURN CONTROL WHEEL TO FINE TUNE", the S950's wording (the S1000 has
  no CONTROL wheel). The transpose value cannot be seen.

- [ ] **MT-03 (C, screen) Tone ON / OFF**
  Manual p. 77: two action keys turn a tuning tone on and off. Absent.

- [ ] **MT-04 (C, screen) TEMP**
  Manual p. 77: per-program temperament, each of the twelve notes +/-25 cents. Absent.

- [ ] **MT-05 (C, screen) SOFT**
  Manual p. 78: how the soft pedal (controller 67) lowers volume and softens attack, each 0
  to 99. Absent.

- [ ] **MT-06 (B, unchecked) Settings lost at power-off**
  Manual p. 77: transposition and tuning are not kept. Atlantis keeps its session.

- [ ] **DR-01 (B, screen) DRUM**
  Manual pp. 79 to 80: sets up one or two ME-35T trigger units over MIDI.
  Atlantis: ">UTILITY (ME35T EXTERNAL TRIGGER) OMITTED BY DESIGN IN S-SERIES SPEC". Leaving it
  out is reasonable; the page calls the mode UTILITY, an S950 name.

- [ ] **OP-01 (C, screen) OPTION**
  Manual p. 80: "not currently implemented". Atlantis shows the DRUM text. An empty page, or
  no response, would match.

## 10. Engine behaviour stated by the manual, not yet examined

These are claims the manual makes about sound and response. None was tested in this pass.
Each needs a measurement or a listening test against the claim, and where possible against
the S2800 on the desk.

- [ ] **X-01** Filter: 18 dB per octave low-pass, no resonance; at 99 everything passes, at
  00 nothing does (p. 54).
- [ ] **X-02** Loop repeats a whole number of times within its loop time (p. 40).
- [ ] **X-03** Reverse leaves loop points at the same absolute positions (p. 45).
- [ ] **X-04** Resampling at half rate drops pitch an octave unless tune offset corrects it;
  3/4 drops 5 semitones, 2/3 drops 7 (p. 48).
- [ ] **X-05** Pitch bend 0 to 12 semitones (p. 63, p. 83).
- [ ] **X-06** Controllers recognised: 1 modulation, 7 volume, 64 sustain, 67 soft pedal;
  channel pressure; note-off velocity; All Notes Off (123) (p. 83).
- [ ] **X-07** Sixteen voices; a keygroup that sounds four samples uses four per key; velocity
  crossfade uses two (p. 60).
- [ ] **X-08** Voice stealing by priority, then OLDEST or QUIETEST (p. 60).
- [ ] **X-09** LFO desync gives each note's LFO a slightly different rate (p. 63).
- [ ] **X-10** CONST plays the sample at its own pitch on every key (p. 58).
- [ ] **X-11** Velocity crossfade plays both zones with volumes set by where the velocity
  falls (p. 57); positional crossfade fades overlapping spans (p. 53).
- [ ] **X-12** Stereo samples are two mono samples, "-L" and "-R", played as a pair (p. 22).
- [ ] **X-13** Sampling rates 44.1 kHz and 22.05 kHz; 16-bit linear (p. 82).
- [ ] **X-14** Sample ends: the S2800 on the desk fades the last samples of a one-shot
  (measured 2026-12-09; Atlantis PR #29, `end_fade`). The S1000 manual does not mention it;
  whether the S1000 does the same is unknown.

## Notes for whoever picks these up

- The three parts of the S1000 that the panel most lacks are joined at the root: samples as
  things in memory with names (J-02), NAME (G-08), and the real page trees (S-05, P-01). Most
  C entries in sections 3 to 6 need one of those first.
- Several B entries are quick and would stop the screen from saying untrue things: T-07
  (ENT=GO), P-16 (file path as a sample name), MT-01 (wrong legends), M-01 (legends that do
  not match pages), G-14 (0/8 voices), P-07 (rounded tune).
- The generic status page (G-13) is the S950's two-line display stretched onto the S1000
  screen. Every S1000 page that still uses it is listed above: RNUM, RESP, DEL, all of MIDI,
  MASTER TUNE, DRUM, OPTION.
- The earlier audit, `manual-ui-audit.md`, marks the S1000 pages "COMPLETED". Read against
  the manual page by page, that holds for which pages exist under the mode keys, not for
  their fields, ranges or keys.
