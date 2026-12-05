#include "PluginEditor.h"

#include <cmath>

namespace
{
    constexpr float kPi = 3.14159265358979323846f;

    juce::String midiNoteName (int note)
    {
        static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        note = juce::jlimit (0, 127, note);
        return juce::String (names[note % 12]) + juce::String ((note / 12) - 2);
    }

    // Fixed-width S950 LCD number formatters (prevents horizontal jitter when scrolling values)
    juce::String fmtSigned2 (int v)
    {
        return (v >= 0 ? "+" : "-") + juce::String (std::abs (v)).paddedLeft ('0', 2);
    }

    juce::String fmtUnsigned2 (int v)
    {
        return juce::String (juce::jmax (0, v)).paddedLeft ('0', 2);
    }

    juce::String fmtUnsigned3 (int v)
    {
        return juce::String (juce::jmax (0, v)).paddedLeft ('0', 3);
    }
}

VirtualS950Editor::Palette VirtualS950Editor::activePalette() const
{
    Palette p;
    if (theme == Theme::V1FlatHardware)
    {
        p.bg             = juce::Colour (0xffc9ccc6);
        p.earBg          = juce::Colour (0xffcfd2cc);
        p.plate          = juce::Colour (0xffd7d9d4);
        p.ink            = juce::Colour (0xff1e2124);
        p.inkMuted       = juce::Colour (0xff565c62);
        p.brandRed       = juce::Colour (0xffb52624);
        p.lcdBezel       = juce::Colour (0xff121518);
        p.lcdScreen      = juce::Colour (0xff153930);
        p.lcdText        = juce::Colour (0xff7ff5d0);
        p.ledOn          = juce::Colour (0xffcf302a);
        p.ledOff         = juce::Colour (0xff26292d);
        p.modeCap        = juce::Colour (0xffe8e9e5);
        p.chartHeaderBg  = juce::Colour (0xff7e8287);
        p.chartHeaderInk = juce::Colour (0xffffffff);
        p.chartGrid      = juce::Colour (0xff7e8287);
        p.keypadBg       = juce::Colour (0xff7b7f84);
        p.keypadNumCap   = juce::Colour (0xff556b84);
        p.keypadNavCap   = juce::Colour (0xff494d52);
        p.keypadText     = juce::Colour (0xffffffff);
        p.wheelFill      = juce::Colour (0xff5b636e);
        p.wheelDimple    = juce::Colour (0xff444b54);
        p.knobFill       = juce::Colour (0xff282c30);
        p.knobRecBar     = juce::Colour (0xffc5322c);
        p.knobMonBar     = juce::Colour (0xffe6e3d8);
        p.knobOutBar     = juce::Colour (0xffcfd3d8);
        p.floppyBg       = juce::Colour (0xff141618);
        p.floppySlot     = juce::Colour (0xff25292e);
        p.barBg          = juce::Colour (0xffc6c9c3);
        p.barFill        = juce::Colour (0xff556b84);
        p.isManualPrint  = false;
    }
    else
    {
        // Version 2: Stylized 1988 Owner's Manual Print — ghostlike black & white ONLY
        p.bg             = juce::Colour (0xfff9f8f4);
        p.earBg          = juce::Colour (0xfff9f8f4);
        p.plate          = juce::Colour (0xfff9f8f4);
        p.ink            = juce::Colour (0xff141414);
        p.inkMuted       = juce::Colour (0xff666666);
        p.brandRed       = juce::Colour (0xff141414);
        p.lcdBezel       = juce::Colour (0xfff9f8f4);
        p.lcdScreen      = juce::Colour (0xfff2f1ec);
        p.lcdText        = juce::Colour (0xff141414);
        p.ledOn          = juce::Colour (0xff141414);
        p.ledOff         = juce::Colour (0xfff9f8f4);
        p.modeCap        = juce::Colour (0xfff9f8f4);
        p.chartHeaderBg  = juce::Colour (0xff141414);
        p.chartHeaderInk = juce::Colour (0xfff9f8f4);
        p.chartGrid      = juce::Colour (0xff4a4a4a);
        p.keypadBg       = juce::Colour (0xff141414);
        p.keypadNumCap   = juce::Colour (0xfff9f8f4);
        p.keypadNavCap   = juce::Colour (0xfff9f8f4);
        p.keypadText     = juce::Colour (0xfff9f8f4);
        p.wheelFill      = juce::Colour (0xfff9f8f4);
        p.wheelDimple    = juce::Colour (0xfff9f8f4);
        p.knobFill       = juce::Colour (0xfff9f8f4);
        p.knobRecBar     = juce::Colour (0xff141414);
        p.knobMonBar     = juce::Colour (0xff141414);
        p.knobOutBar     = juce::Colour (0xff141414);
        p.floppyBg       = juce::Colour (0xfff9f8f4);
        p.floppySlot     = juce::Colour (0xff141414);
        p.barBg          = juce::Colour (0xfff9f8f4);
        p.barFill        = juce::Colour (0xff141414);
        p.isManualPrint  = true;
    }
    return p;
}

VirtualS950Editor::VirtualS950Editor (VirtualS950Processor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    modeKeys = {{
        { Mode::Play,        "PLAY",   "",       true,  false, {} },
        { Mode::Rec,         "REC",    "",       true,  false, {} },
        { Mode::EditSample,  "EDIT",   "SAMPLE", true,  false, {} },
        { Mode::EditProgram, "EDIT",   "PRGRM",  true,  false, {} },
        { Mode::Midi,        "MIDI",   "",       true,  false, {} },
        { Mode::Utility,     "UTILITY","",       true,  true,  {} },
        { Mode::Disk,        "DISK",   "",       true,  false, {} },
        { Mode::MasterTune,  "MASTER", "TUNE",   false, false, {} }
    }};

    // Exact 3-column printed chart from the real Akai S950 faceplate
    chartRows = {
        // Col 0: EDIT SAMPLE
        { Mode::EditSample,  4, "REPLAY MODE",   "04", {} },
        { Mode::EditSample,  6, "START POINT",   "06", {} },
        { Mode::EditSample,  7, "END POINT",     "07", {} },
        { Mode::EditSample,  8, "LOOP LENGTH",   "08", {} },
        { Mode::EditSample,  9, "X-FADE LOOP",   "09", {} },
        { Mode::EditSample, 11, "SPLICE X-FADE", "11", {} },
        // Col 1: EDIT PROGRAM
        { Mode::EditProgram,  5, "SAMPLE NAME",  "05", {} },
        { Mode::EditProgram,  9, "VCF A.D.S.R.", "09", {} },
        { Mode::EditProgram, 10, "VCA A.D.S.R.", "10", {} },
        { Mode::EditProgram, 11, "VLCTY. SENS.", "11", {} },
        { Mode::EditProgram, 12, "PITCH WARP",   "12", {} },
        { Mode::EditProgram, 13, "LFO",          "13", {} },
        // Col 2: DISK
        { Mode::Disk, 1, "VOLUME SELECT",  "01", {} },
        { Mode::Disk, 2, "LOAD FROM DISK", "02", {} },
        { Mode::Disk, 5, "SAVE TO DISK",   "05", {} },
        { Mode::Disk, 8, "ERASE FROM DISK","08", {} },
        { Mode::Disk, 9, "DISK FORMAT",    "09", {} },
        { Mode::Disk, 0, "",               "",   {} }
    };

    // Exact PARAMETER KEY (3x4) + ARROW/CURSOR (2x4)
    keypadBtns = {
        {  7, "7",      true,  {} }, {  8, "8",      true,  {} }, {  9, "9",      true,  {} },
        {  4, "4",      true,  {} }, {  5, "5",      true,  {} }, {  6, "6",      true,  {} },
        {  1, "1",      true,  {} }, {  2, "2",      true,  {} }, {  3, "3",      true,  {} },
        {  0, "0",      true,  {} }, { 10, "ON/+",   true,  {} }, { 11, "OFF/-",  true,  {} },
        { 12, "<",      false, {} }, { 13, ">",      false, {} },
        { 14, "UP",     false, {} }, { 15, "DN",     false, {} },
        { 16, "SPACE",  false, {} }, { 17, "LETTER", false, {} },
        { 18, "ENT",    false, {} }, { 19, "P.B",    false, {} }
    };

    lastMidiCounter = processor.getMidiActivityCount();
    rebuildPageParams();
    updateLcdText();

    // 1200 x 380 pure exact S950 chassis + 32px minimal flat top bar = 1200 x 412
    // Double-click any empty greyspace to flip between Front Faceplate and Back Parameter Panel.
    setSize (1200, 412);
    startTimerHz (24);
}

VirtualS950Editor::~VirtualS950Editor()
{
    stopTimer();
    if (previewNote >= 0)
        processor.releasePreviewNote (previewNote);
}

void VirtualS950Editor::timerCallback()
{
    bool dirty = false;

    const unsigned midiNow = processor.getMidiActivityCount();
    if (midiNow != lastMidiCounter)
    {
        lastMidiCounter = midiNow;
        midiLedTicks = 6;
        dirty = true;
    }
    else if (midiLedTicks > 0)
    {
        --midiLedTicks;
        dirty = true;
    }

    if (statusBannerTicks > 0)
    {
        --statusBannerTicks;
        if (statusBannerTicks == 0)
        {
            statusBanner.clear();
            updateLcdText();
            dirty = true;
        }
    }

    const int dg = processor.getDiskGeneration();
    const int er = processor.getEditRevision();
    if (dg != lastDiskGen || er != lastEditRev)
    {
        lastDiskGen = dg;
        lastEditRev = er;
        const int kgCount = juce::jmax (1, processor.getActiveKeygroupCount());
        if (selectedKeygroup >= kgCount) selectedKeygroup = kgCount - 1;
        syncParamsFromProcessor();
        updateLcdText();
        resized();
        dirty = true;
    }

    if (pendingPageTicks > 0)
    {
        --pendingPageTicks;
        if (pendingPageTicks == 0)
            pendingPageDigit = -1;
    }

    if (processor.getActiveVoices() > 0)
        dirty = true;

    if (dirty) repaint();
}

void VirtualS950Editor::selectModeAndPage (Mode m, int page)
{
    if (m != activeMode || page != activePage)
    {
        bookmarkMode = activeMode;
        bookmarkPage = activePage;
        hasBookmark  = true;
    }
    activeMode = m;
    activePage = page;
    selectedParamIdx = 0;
    rebuildPageParams();
    updateLcdText();
    resized();
    repaint();
}

void VirtualS950Editor::stepPage (int delta)
{
    int maxP = 1;
    if      (activeMode == Mode::EditProgram) maxP = 17;
    else if (activeMode == Mode::EditSample)  maxP = 14;
    else if (activeMode == Mode::Disk)        maxP = 12;
    else if (activeMode == Mode::Midi)        maxP = 5;
    else if (activeMode == Mode::Rec)         maxP = 1;
    else return;

    int next = activePage + delta;
    if (next < 1)    next = maxP;
    if (next > maxP) next = 1;
    selectModeAndPage (activeMode, next);
}

void VirtualS950Editor::stepKeygroup (int delta)
{
    const int count = juce::jmax (1, processor.getActiveKeygroupCount());
    selectedKeygroup = (selectedKeygroup + delta + count) % count;
    editAllScope = false;
    syncParamsFromProcessor();
    updateLcdText();
    repaint();
}

void VirtualS950Editor::rebuildPageParams()
{
    pageParams.clear();

    auto addKg = [&] (const char* name, s950::KeygroupParam p, double lo, double hi, bool isBool = false)
    {
        FlatParam fp;
        fp.name    = name;
        fp.kind    = FlatParam::Kind::Keygroup;
        fp.kgParam = p;
        fp.minV    = lo;
        fp.maxV    = hi;
        fp.isBool  = isBool;
        pageParams.push_back (fp);
    };

    auto addApvts = [&] (const char* name, const char* id, double lo, double hi)
    {
        FlatParam fp;
        fp.name    = name;
        fp.kind    = FlatParam::Kind::Apvts;
        fp.apvtsId = id;
        fp.minV    = lo;
        fp.maxV    = hi;
        pageParams.push_back (fp);
    };

    auto addCustom = [&] (const char* name, const char* id, double lo, double hi, bool isBool = false)
    {
        FlatParam fp;
        fp.name    = name;
        fp.kind    = FlatParam::Kind::Custom;
        fp.apvtsId = id;
        fp.minV    = lo;
        fp.maxV    = hi;
        fp.isBool  = isBool;
        pageParams.push_back (fp);
    };

    if (activeMode == Mode::EditProgram)
    {
        const int progCount = juce::jmax (1, processor.getProgramNames().size());
        const int kgCount   = juce::jmax (1, processor.getActiveKeygroupCount());

        if (isS1000Model())
        {
            switch (s1kSubPage)
            {
                case 0: // KGRP
                    addCustom ("KEYGROUP",   "kgSelect",     1, kgCount);
                    addCustom ("ALL SCOPE",  "editAllScope", 0, 1, true);
                    addCustom ("POS X-FADE", "posXfade",     0, 1, true);
                    addCustom ("POLYPHONY",  "s1kPoly",      1, 16);
                    break;
                case 1: // SPAN
                    addKg ("LOW KEY",   s950::KeygroupParam::LowKey,         0, 127);
                    addKg ("HIGH KEY",  s950::KeygroupParam::HighKey,        0, 127);
                    addKg ("TRANSPOSE", s950::KeygroupParam::Zone1Transpose, -50, 50);
                    addKg ("FINE TUNE", s950::KeygroupParam::Zone1Fine,      -50, 50);
                    break;
                case 2: // FILT (18 dB/oct + ENV2 -> Pitch)
                    addKg     ("18dB CUTOFF", s950::KeygroupParam::Zone1Filter,   0, 99);
                    addKg     ("KEY FOLLOW",  s950::KeygroupParam::KeyToFilter, -50, 50);
                    addKg     ("VEL->FREQ",   s950::KeygroupParam::VelToFilter, -50, 50);
                    addKg     ("ENV2->FREQ",  s950::KeygroupParam::VcfAmount,   -50, 50);
                    addCustom ("ENV2->PITCH", "s1kEnv2Pitch",                   -50, 50);
                    break;
                case 3: // ENV-1 (Amp)
                    addKg ("ENV1 ATTK", s950::KeygroupParam::VcaAttack,  0, 99);
                    addKg ("ENV1 DECY", s950::KeygroupParam::VcaDecay,   0, 99);
                    addKg ("ENV1 SUST", s950::KeygroupParam::VcaSustain, 0, 99);
                    addKg ("ENV1 RELS", s950::KeygroupParam::VcaRelease, 0, 99);
                    break;
                case 4: // ENV2 (Filter/Pitch)
                    addKg ("ENV2 ATTK", s950::KeygroupParam::VcfAttack,  0, 99);
                    addKg ("ENV2 DECY", s950::KeygroupParam::VcfDecay,   0, 99);
                    addKg ("ENV2 SUST", s950::KeygroupParam::VcfSustain, 0, 99);
                    addKg ("ENV2 RELS", s950::KeygroupParam::VcfRelease, 0, 99);
                    addKg ("ENV2 AMT",  s950::KeygroupParam::VcfAmount, -50, 50);
                    break;
                case 5: // SMP1 (Velocity zones & VXFADE)
                    addCustom ("VEL XFADE",  "s1kVxfade",                         0,   1, true);
                    addKg     ("VEL SWITCH", s950::KeygroupParam::VelocitySwitch, 0, 128);
                    addKg     ("CONST PTCH", s950::KeygroupParam::ConstantPitch,  0,   1, true);
                    addKg     ("ONE-SHOT",   s950::KeygroupParam::OneShot,        0,   1, true);
                    break;
                case 6: // OUT (Stereo Pan + Pan LFO2)
                    addKg     ("LOUDNESS",    s950::KeygroupParam::Zone1Loudness, -50, 50);
                    addCustom ("STEREO PAN",  "s1kPan",                           -50, 50);
                    addCustom ("LFO2 RATE",   "s1kPanLfoRate",                      0, 99);
                    addCustom ("LFO2 DEPTH",  "s1kPanLfoDepth",                     0, 99);
                    addCustom ("LFO2 DELAY",  "s1kPanLfoDelay",                     0, 99);
                    break;
                case 7: // PTCH (Pitch LFO1 + Bend)
                    addKg    ("LFO1 DEPTH", s950::KeygroupParam::LfoDepth,  0, 99);
                    addKg    ("LFO1 RATE",  s950::KeygroupParam::LfoRate,   0, 99);
                    addKg    ("LFO1 DELAY", s950::KeygroupParam::LfoDelay,  0, 99);
                    addKg    ("LFO DESYNC", s950::KeygroupParam::LfoDesync, 0,  1, true);
                    addApvts ("BEND RANGE", "bendRange",                    0, 12);
                    break;
                default: break;
            }
            syncParamsFromProcessor();
            return;
        }

        switch (activePage)
        {
            case 1:
                addCustom ("PROGRAM #", "programIndex", 0, juce::jmax (0, progCount - 1));
                break;
            case 2:
                addCustom ("PROGRAM #",  "programIndex", 0, juce::jmax (0, progCount - 1));
                addCustom ("POS X-FADE", "posXfade",     0, 1, true);
                break;
            case 3:
                addCustom ("KEYGROUP",  "kgSelect",     1, kgCount);
                addCustom ("ALL SCOPE", "editAllScope", 0, 1, true);
                break;
            case 4:
                addKg ("VEL SWITCH", s950::KeygroupParam::VelocitySwitch, 0, 128);
                break;
            case 5:
                addKg ("LOW KEY",  s950::KeygroupParam::LowKey,  0, 127);
                addKg ("HIGH KEY", s950::KeygroupParam::HighKey, 0, 127);
                break;
            case 6:
                addKg ("LOUDNESS",  s950::KeygroupParam::Zone1Loudness,  -50, 50);
                addKg ("FILTER",    s950::KeygroupParam::Zone1Filter,      0, 99);
                addKg ("TRANSPOSE", s950::KeygroupParam::Zone1Transpose, -50, 50);
                addKg ("FINE TUNE", s950::KeygroupParam::Zone1Fine,      -50, 50);
                break;
            case 7:
                addKg ("LOUD LOW KEY",  s950::KeygroupParam::LowKey,  0, 127);
                addKg ("LOUD HIGH KEY", s950::KeygroupParam::HighKey, 0, 127);
                break;
            case 8:
                addKg ("LOUD LEVEL", s950::KeygroupParam::Zone2Loudness,  -50, 50);
                addKg ("LOUD FILT",  s950::KeygroupParam::Zone2Filter,      0, 99);
                addKg ("LOUD TRNSP", s950::KeygroupParam::Zone2Transpose, -50, 50);
                addKg ("LOUD FINE",  s950::KeygroupParam::Zone2Fine,      -50, 50);
                break;
            case 9:
                addKg ("VCF ATTACK",  s950::KeygroupParam::VcfAttack,  0, 99);
                addKg ("VCF DECAY",   s950::KeygroupParam::VcfDecay,   0, 99);
                addKg ("VCF SUSTAIN", s950::KeygroupParam::VcfSustain, 0, 99);
                addKg ("VCF RELEASE", s950::KeygroupParam::VcfRelease, 0, 99);
                addKg ("VCF AMOUNT",  s950::KeygroupParam::VcfAmount, -50, 50);
                break;
            case 10:
                addKg ("VCA ATTACK",  s950::KeygroupParam::VcaAttack,  0, 99);
                addKg ("VCA DECAY",   s950::KeygroupParam::VcaDecay,   0, 99);
                addKg ("VCA SUSTAIN", s950::KeygroupParam::VcaSustain, 0, 99);
                addKg ("VCA RELEASE", s950::KeygroupParam::VcaRelease, 0, 99);
                break;
            case 11:
                addKg ("VEL->LOUD",  s950::KeygroupParam::VelToLoudness,     -50, 50);
                addKg ("VEL->FILT",  s950::KeygroupParam::VelToFilter,       -50, 50);
                addKg ("VEL->ATTK",  s950::KeygroupParam::VelToAttack,         0, 99);
                addKg ("VEL REL ON", s950::KeygroupParam::VelocityReleaseOn,   0,  1, true);
                addKg ("VEL->REL",   s950::KeygroupParam::VelToRelease,      -50, 50);
                break;
            case 12:
                addKg ("WARP VEL",  s950::KeygroupParam::WarpVelocity,  0, 99);
                addKg ("WARP TIME", s950::KeygroupParam::WarpTime,      0, 99);
                addKg ("WARP OFFS", s950::KeygroupParam::WarpDepth,   -50, 50);
                break;
            case 13:
                addKg ("LFO DEPTH",  s950::KeygroupParam::LfoDepth,  0, 99);
                addKg ("LFO RATE",   s950::KeygroupParam::LfoRate,   0, 99);
                addKg ("LFO DELAY",  s950::KeygroupParam::LfoDelay,  0, 99);
                addKg ("LFO DESYNC", s950::KeygroupParam::LfoDesync, 0,  1, true);
                break;
            case 14:
                addKg ("LFO AFTCH", s950::KeygroupParam::LfoAftertouch, 0, 99);
                addKg ("LFO MODWH", s950::KeygroupParam::LfoModwheel,   0, 99);
                break;
            case 15:
                addKg ("KEY->FILT",  s950::KeygroupParam::KeyToFilter,  -50, 50);
                addKg ("CONST PTCH", s950::KeygroupParam::ConstantPitch,  0,  1, true);
                addKg ("ONE-SHOT",   s950::KeygroupParam::OneShot,        0,  1, true);
                break;
            case 16:
                addCustom ("MIDI CH", "midiBaseCh", 1, 16);
                break;
            case 17:
                addKg ("OUTPUT PORT", s950::KeygroupParam::OutputPort, 0, 10);
                break;
            default:
                addKg ("LOUDNESS",  s950::KeygroupParam::Zone1Loudness,  -50, 50);
                addKg ("FILTER",    s950::KeygroupParam::Zone1Filter,      0, 99);
                addKg ("TRANSPOSE", s950::KeygroupParam::Zone1Transpose, -50, 50);
                addKg ("FINE TUNE", s950::KeygroupParam::Zone1Fine,      -50, 50);
                break;
        }
    }
    else if (activeMode == Mode::EditSample)
    {
        switch (activePage)
        {
            case 3:
                addKg     ("LOUDNESS",  s950::KeygroupParam::Zone1Loudness, -50, 50);
                addCustom ("NOM PITCH", "sampNomPitch",                       0, 127);
                addKg     ("FINE TUNE", s950::KeygroupParam::Zone1Fine,     -50, 50);
                break;
            case 4:
                addCustom ("REPLAY MODE", "sampReplayMode", 0, 2);
                break;
            case 5:
                addCustom ("REVERSE (ENT)", "sampExec", 0, 1, true);
                break;
            case 6:
            case 7:
                addCustom ("START %",   "sampStartPct", 0, 95);
                addCustom ("END %",     "sampEndPct",   5, 100);
                break;
            case 8:
                addCustom ("LOOP START%", "loopStartPct",   0, 95);
                addCustom ("LOOP LEN %",  "loopLenPct",     5, 100);
                addCustom ("REPLAY MODE", "sampReplayMode", 0, 2);
                break;
            case 9:
                addCustom ("X-FADE LEN", "xfadeLen", 64, 4096);
                break;
            case 10:
                addCustom ("RATE PRESET", "resamplePreset", 0, 2);
                break;
            case 14:
                addCustom ("STRETCH %",   "stretchPct",    50, 400);
                addCustom ("CYCLE / D-T", "stretchCycle",  40, 2000);
                addCustom ("INTELL MODE", "stretchIntell",  0, 1, true);
                addCustom ("XF WIDTH",    "stretchWidth",   0, 20);
                addCustom ("QUALITY",     "stretchQual",    0, 100);
                break;
            default:
                addCustom ("NOM PITCH",   "sampNomPitch",   0, 127);
                addCustom ("REPLAY MODE", "sampReplayMode", 0, 2);
                break;
        }
    }
    else if (activeMode == Mode::Play)
    {
        const int progCount = juce::jmax (1, processor.getProgramNames().size());
        addCustom ("PROGRAM #", "programIndex", 0, juce::jmax (0, progCount - 1));
        if (isS1000Model() && s1kSubPage == 2) // S1000 SELECT PROG -> RESP
        {
            addCustom ("POLYPHONY",  "s1kPoly",    1, 16);
            addCustom ("MIDI CH",    "midiBaseCh", 1, 16);
            addCustom ("OMNI",       "midiOmni",   0,  1, true);
            addCustom ("STEREO PAN", "s1kPan",   -50, 50);
        }
    }
    else if (activeMode == Mode::Midi)
    {
        if (activePage == 2)
        {
            addCustom ("TEST CH",  "midiTestCh",  1, 16);
            addCustom ("TEST KEY", "midiTestKey", 0, 127);
            addCustom ("TEST VEL", "midiTestVel", 1, 127);
        }
        else if (activePage == 4)
        {
            addCustom ("PROG CHG",   "midiProgChange", 0, 1, true);
            addCustom ("CC07 LOUD",  "midiCc7",        0, 1, true);
            addApvts  ("BEND RANGE", "bendRange",      0, 12);
        }
        else if (activePage != 3)
        {
            addCustom ("BASIC CH", "midiBaseCh", 1, 16);
            addCustom ("OMNI",     "midiOmni",   0,  1, true);
        }
    }
    else if (activeMode == Mode::MasterTune)
    {
        if (isS1000Model())
            addCustom ("TRANSPOSE", "masterTranspose", -9, 9);
        addCustom ("MASTER TUNE", "masterTune", -50, 50);
    }

    syncParamsFromProcessor();
}

void VirtualS950Editor::syncParamsFromProcessor()
{
    const auto kg = processor.getActiveKeygroupSnapshot (selectedKeygroup);

    for (auto& fp : pageParams)
    {
        if (fp.kind == FlatParam::Kind::Keygroup)
        {
            switch (fp.kgParam)
            {
                case s950::KeygroupParam::Zone1Filter:       fp.value = kg.zoneFilter; break;
                case s950::KeygroupParam::Zone1Loudness:     fp.value = kg.zoneLoudness; break;
                case s950::KeygroupParam::Zone1Transpose:    fp.value = std::round (kg.zoneTranspose); break;
                case s950::KeygroupParam::Zone1Fine:         fp.value = std::round ((kg.zoneTranspose - std::round (kg.zoneTranspose)) * 100.0); break;
                case s950::KeygroupParam::Zone2Filter:       fp.value = kg.zoneFilter; break;
                case s950::KeygroupParam::Zone2Loudness:     fp.value = kg.zoneLoudness; break;
                case s950::KeygroupParam::Zone2Transpose:    fp.value = std::round (kg.zoneTranspose); break;
                case s950::KeygroupParam::Zone2Fine:         fp.value = std::round ((kg.zoneTranspose - std::round (kg.zoneTranspose)) * 100.0); break;
                case s950::KeygroupParam::VelocitySwitch:    fp.value = kg.velocityTo; break;
                case s950::KeygroupParam::VcfAmount:         fp.value = kg.vcfAmount; break;
                case s950::KeygroupParam::VcaAttack:         fp.value = kg.vcaAttack; break;
                case s950::KeygroupParam::VcaDecay:          fp.value = kg.vcaDecay; break;
                case s950::KeygroupParam::VcaSustain:        fp.value = kg.vcaSustain; break;
                case s950::KeygroupParam::VcaRelease:        fp.value = kg.vcaRelease; break;
                case s950::KeygroupParam::VcfAttack:         fp.value = kg.vcfAttack; break;
                case s950::KeygroupParam::VcfDecay:          fp.value = kg.vcfDecay; break;
                case s950::KeygroupParam::VcfSustain:        fp.value = kg.vcfSustain; break;
                case s950::KeygroupParam::VcfRelease:        fp.value = kg.vcfRelease; break;
                case s950::KeygroupParam::LfoRate:           fp.value = kg.lfoRate; break;
                case s950::KeygroupParam::LfoDepth:          fp.value = kg.lfoDepth; break;
                case s950::KeygroupParam::LfoDelay:          fp.value = kg.lfoDelay; break;
                case s950::KeygroupParam::LfoDesync:         fp.value = kg.lfoDesync ? 1.0 : 0.0; break;
                case s950::KeygroupParam::LfoAftertouch:     fp.value = kg.lfoAftertouchDepth; break;
                case s950::KeygroupParam::LfoModwheel:       fp.value = kg.lfoModwheelDepth; break;
                case s950::KeygroupParam::VelToFilter:       fp.value = kg.velToFilter; break;
                case s950::KeygroupParam::VelToLoudness:     fp.value = kg.velToLoudness; break;
                case s950::KeygroupParam::VelToAttack:       fp.value = kg.velToAttack; break;
                case s950::KeygroupParam::VelToRelease:      fp.value = kg.velToRelease; break;
                case s950::KeygroupParam::VelocityReleaseOn: fp.value = kg.velocityReleaseOn ? 1.0 : 0.0; break;
                case s950::KeygroupParam::KeyToFilter:       fp.value = kg.keyToFilter; break;
                case s950::KeygroupParam::WarpVelocity:      fp.value = kg.warpVelocity; break;
                case s950::KeygroupParam::WarpTime:          fp.value = kg.warpTime; break;
                case s950::KeygroupParam::WarpDepth:         fp.value = kg.warpDepth; break;
                case s950::KeygroupParam::ConstantPitch:     fp.value = kg.constantPitch ? 1.0 : 0.0; break;
                case s950::KeygroupParam::OneShot:           fp.value = kg.oneShot ? 1.0 : 0.0; break;
                case s950::KeygroupParam::OutputPort:        fp.value = kg.outputPort; break;
                case s950::KeygroupParam::LowKey:            fp.value = kg.lowKey; break;
                case s950::KeygroupParam::HighKey:           fp.value = kg.highKey; break;
                default: break;
            }
        }
        else if (fp.kind == FlatParam::Kind::Apvts)
        {
            if (auto* raw = processor.parameters.getRawParameterValue (fp.apvtsId))
                fp.value = static_cast<double> (raw->load());
        }
        else if (fp.kind == FlatParam::Kind::Custom)
        {
            if      (fp.apvtsId == "programIndex")   fp.value = juce::jmax (0, processor.getSelectedProgram());
            else if (fp.apvtsId == "posXfade")       fp.value = processor.getPositionalCrossfade() ? 1.0 : 0.0;
            else if (fp.apvtsId == "kgSelect")       fp.value = selectedKeygroup + 1;
            else if (fp.apvtsId == "editAllScope")   fp.value = editAllScope ? 1.0 : 0.0;
            else if (fp.apvtsId == "masterTune")     fp.value = processor.getMasterTuneCents();
            else if (fp.apvtsId == "midiBaseCh")     fp.value = processor.getMidiBaseChannel();
            else if (fp.apvtsId == "midiOmni")       fp.value = processor.getMidiOmni() ? 1.0 : 0.0;
            else if (fp.apvtsId == "midiProgChange") fp.value = processor.getMidiProgChange() ? 1.0 : 0.0;
            else if (fp.apvtsId == "midiCc7")        fp.value = processor.getMidiCc7Loudness() ? 1.0 : 0.0;
            else if (fp.apvtsId == "midiTestCh")      fp.value = processor.getMidiTestChannel();
            else if (fp.apvtsId == "midiTestKey")     fp.value = processor.getMidiTestKey();
            else if (fp.apvtsId == "midiTestVel")     fp.value = processor.getMidiTestVel();
            else if (fp.apvtsId == "masterTranspose") fp.value = processor.getMasterTranspose();
            else if (fp.apvtsId == "s1kPoly")         fp.value = processor.getS1000Polyphony();
            else if (fp.apvtsId == "s1kPan")          fp.value = std::round (kg.pan * 50.0f);
            else if (fp.apvtsId == "s1kPanLfoRate")   fp.value = kg.panLfoRate;
            else if (fp.apvtsId == "s1kPanLfoDepth")  fp.value = kg.panLfoDepth;
            else if (fp.apvtsId == "s1kPanLfoDelay")  fp.value = kg.panLfoDelay;
            else if (fp.apvtsId == "s1kEnv2Pitch")    fp.value = kg.env2ToPitch;
            else if (fp.apvtsId == "s1kVxfade")       fp.value = kg.velocityCrossfade ? 1.0 : 0.0;
            else if (fp.apvtsId == "sampNomPitch")    fp.value = kg.sound != nullptr ? std::round (kg.sound->rootPitch) : 60.0;
            else if (fp.apvtsId == "sampReplayMode")  fp.value = (kg.sound != nullptr && kg.sound->loops) ? (kg.sound->alternates ? 2.0 : 1.0) : 0.0;
            else if (fp.apvtsId == "sampStartPct")    fp.value = sampleStartPct;
            else if (fp.apvtsId == "sampEndPct")      fp.value = sampleEndPct;
            else if (fp.apvtsId == "loopStartPct")    fp.value = loopStartPct;
            else if (fp.apvtsId == "loopLenPct")      fp.value = loopLenPct;
            else if (fp.apvtsId == "xfadeLen")        fp.value = xfadeLenSamples;
            else if (fp.apvtsId == "stretchPct")      fp.value = stretchPct;
            else if (fp.apvtsId == "stretchCycle")    fp.value = stretchCycle;
            else if (fp.apvtsId == "stretchIntell")   fp.value = stretchIntell ? 1.0 : 0.0;
            else if (fp.apvtsId == "stretchWidth")    fp.value = stretchWidth;
            else if (fp.apvtsId == "stretchQual")     fp.value = stretchQual;
            else if (fp.apvtsId == "resamplePreset")  fp.value = resamplePreset;
        }
    }
}

void VirtualS950Editor::setParamValue (size_t idx, double newVal)
{
    if (idx >= pageParams.size()) return;
    auto& fp = pageParams[idx];
    fp.value = juce::jlimit (fp.minV, fp.maxV, newVal);
    const int iv = static_cast<int> (std::llround (fp.value));
    const int targetKg = editAllScope ? -1 : selectedKeygroup;

    if (fp.kind == FlatParam::Kind::Keygroup)
    {
        processor.setActiveKeygroupValue (targetKg, fp.kgParam, iv);
    }
    else if (fp.kind == FlatParam::Kind::Apvts)
    {
        if (auto* p = processor.parameters.getParameter (fp.apvtsId))
            p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (fp.value)));
    }
    else if (fp.kind == FlatParam::Kind::Custom)
    {
        if      (fp.apvtsId == "programIndex")    processor.selectProgram (iv);
        else if (fp.apvtsId == "posXfade")        processor.setPositionalCrossfade (iv != 0);
        else if (fp.apvtsId == "kgSelect")        { selectedKeygroup = juce::jlimit (0, juce::jmax (0, processor.getActiveKeygroupCount() - 1), iv - 1); editAllScope = false; }
        else if (fp.apvtsId == "editAllScope")    editAllScope = (iv != 0);
        else if (fp.apvtsId == "masterTune")      processor.setMasterTuneCents (iv);
        else if (fp.apvtsId == "masterTranspose") processor.setMasterTranspose (iv);
        else if (fp.apvtsId == "midiBaseCh")      processor.setMidiBaseChannel (iv);
        else if (fp.apvtsId == "midiOmni")        processor.setMidiOmni (iv != 0);
        else if (fp.apvtsId == "midiProgChange")  processor.setMidiProgChange (iv != 0);
        else if (fp.apvtsId == "midiCc7")         processor.setMidiCc7Loudness (iv != 0);
        else if (fp.apvtsId == "midiTestCh")      processor.setMidiTestChannel (iv);
        else if (fp.apvtsId == "midiTestKey")     processor.setMidiTestKey (iv);
        else if (fp.apvtsId == "midiTestVel")     processor.setMidiTestVel (iv);
        else if (fp.apvtsId == "s1kPoly")         processor.setS1000Polyphony (iv);
        else if (fp.apvtsId == "s1kPan")          processor.setS1000KeygroupPan (targetKg, iv);
        else if (fp.apvtsId == "s1kPanLfoRate")   processor.setS1000PanLfo (targetKg, iv, -1, -1);
        else if (fp.apvtsId == "s1kPanLfoDepth")  processor.setS1000PanLfo (targetKg, -1, iv, -1);
        else if (fp.apvtsId == "s1kPanLfoDelay")  processor.setS1000PanLfo (targetKg, -1, -1, iv);
        else if (fp.apvtsId == "s1kEnv2Pitch")    processor.setS1000Env2ToPitch (targetKg, iv);
        else if (fp.apvtsId == "s1kVxfade")       processor.setS1000VelocityCrossfade (targetKg, iv != 0);
        else if (fp.apvtsId == "sampNomPitch")    processor.setSampleNominalPitch (selectedKeygroup, iv);
        else if (fp.apvtsId == "sampReplayMode")  processor.setSampleReplayMode (selectedKeygroup, iv);
        else if (fp.apvtsId == "sampStartPct")    sampleStartPct  = juce::jmin (iv, sampleEndPct - 5);
        else if (fp.apvtsId == "sampEndPct")      sampleEndPct    = juce::jmax (iv, sampleStartPct + 5);
        else if (fp.apvtsId == "loopStartPct")    { loopStartPct  = iv; processor.setSampleLoopRange (selectedKeygroup, loopStartPct / 100.0, loopLenPct / 100.0, false); }
        else if (fp.apvtsId == "loopLenPct")      { loopLenPct    = iv; processor.setSampleLoopRange (selectedKeygroup, loopStartPct / 100.0, loopLenPct / 100.0, false); }
        else if (fp.apvtsId == "xfadeLen")        xfadeLenSamples = iv;
        else if (fp.apvtsId == "stretchPct")      stretchPct      = iv;
        else if (fp.apvtsId == "stretchCycle")    stretchCycle    = iv;
        else if (fp.apvtsId == "stretchIntell")   stretchIntell   = (iv != 0);
        else if (fp.apvtsId == "stretchWidth")    stretchWidth    = iv;
        else if (fp.apvtsId == "stretchQual")     stretchQual     = iv;
        else if (fp.apvtsId == "resamplePreset")  resamplePreset  = iv;
        else if (fp.apvtsId == "sampExec")        executeActiveSampleAction();
    }
    updateLcdText();
    repaint();
}

void VirtualS950Editor::updateLcdText()
{
    if (statusBanner.isNotEmpty())
    {
        lcdLine1 = ">ATLANTIS S950   [IR v" + processor.getActiveSchemaVersion() + "]";
        lcdLine2 = statusBanner.substring (0, 40);
        return;
    }

    const juce::String progName = processor.getPatchName().isNotEmpty()
                                    ? processor.getPatchName().toUpperCase().substring (0, 12)
                                    : "PLACEHOLDER";
    const juce::String kgTag = editAllScope
                                 ? "ALL "
                                 : ("KG" + fmtUnsigned2 (selectedKeygroup + 1));
    const auto kg = processor.getActiveKeygroupSnapshot (selectedKeygroup);

    switch (activeMode)
    {
        case Mode::EditProgram:
            switch (activePage)
            {
                case 1:
                    lcdLine1 = ">01 PROGRAM  " + progName.paddedRight (' ', 12);
                    lcdLine2 = "    Progs:" + fmtUnsigned2 (juce::jmax (1, processor.getProgramNames().size()))
                             + "   KGs:" + fmtUnsigned2 (processor.getActiveKeygroupCount());
                    break;
                case 2:
                    lcdLine1 = ">02 MIDI prog " + fmtUnsigned2 (juce::jmax (1, processor.getSelectedProgram() + 1)) + "  Key-loud +00";
                    lcdLine2 = "    Positional crossfade " + juce::String (processor.getPositionalCrossfade() ? "ON " : "OFF");
                    break;
                case 3:
                    lcdLine1 = ">03 KEYGROUP  Select:" + kgTag + "  Total:" + fmtUnsigned2 (processor.getActiveKeygroupCount());
                    lcdLine2 = "    Scope:" + juce::String (editAllScope ? "ALL KGs " : "SINGLE  ");
                    break;
                case 4:
                    lcdLine1 = ">04 VELOCITY SWITCH THRESHOLD";
                    lcdLine2 = kgTag + "  Vel switch: " + fmtUnsigned3 (kg.velocityTo) + " (000-128)";
                    break;
                case 5:
                    lcdLine1 = ">05 Soft sample " + (kg.sound != nullptr ? juce::String (kg.sound->name).toUpperCase().substring (0, 10) : "EMPTY");
                    lcdLine2 = kgTag + " Low key " + midiNoteName (kg.lowKey).paddedRight (' ', 3) + " " + fmtUnsigned3 (kg.lowKey)
                             + "  Hi key " + midiNoteName (kg.highKey).paddedRight (' ', 3) + " " + fmtUnsigned3 (kg.highKey);
                    break;
                case 6:
                {
                    const int semi = static_cast<int> (std::llround (std::round (kg.zoneTranspose)));
                    const int fine = static_cast<int> (std::llround ((kg.zoneTranspose - std::round (kg.zoneTranspose)) * 100.0));
                    lcdLine1 = ">06 Soft Loud  Filt  Trnsp  Fine";
                    lcdLine2 = kgTag + "     " + fmtSigned2 (kg.zoneLoudness)
                             + "    " + fmtUnsigned2 (kg.zoneFilter)
                             + "    " + fmtSigned2 (semi)
                             + "    " + fmtSigned2 (fine);
                    break;
                }
                case 7:
                    lcdLine1 = ">07 Loud sample " + (kg.sound != nullptr ? juce::String (kg.sound->name).toUpperCase().substring (0, 10) : "EMPTY");
                    lcdLine2 = kgTag + " Low key " + midiNoteName (kg.lowKey).paddedRight (' ', 3)
                             + "  Hi key " + midiNoteName (kg.highKey).paddedRight (' ', 3);
                    break;
                case 8:
                {
                    const int semi = static_cast<int> (std::llround (std::round (kg.zoneTranspose)));
                    const int fine = static_cast<int> (std::llround ((kg.zoneTranspose - std::round (kg.zoneTranspose)) * 100.0));
                    lcdLine1 = ">08 Loud Loud  Filt  Trnsp  Fine";
                    lcdLine2 = kgTag + "     " + fmtSigned2 (kg.zoneLoudness)
                             + "    " + fmtUnsigned2 (kg.zoneFilter)
                             + "    " + fmtSigned2 (semi)
                             + "    " + fmtSigned2 (fine);
                    break;
                }
                case 9:
                    lcdLine1 = ">09 VCF  Attk  Dcay  Sstain  Rlse  Amnt";
                    lcdLine2 = kgTag + "      " + fmtUnsigned2 (kg.vcfAttack)
                             + "    " + fmtUnsigned2 (kg.vcfDecay)
                             + "     " + fmtUnsigned2 (kg.vcfSustain)
                             + "     " + fmtUnsigned2 (kg.vcfRelease)
                             + "   " + fmtSigned2 (kg.vcfAmount);
                    break;
                case 10:
                    lcdLine1 = ">10 ENV  Attack  Decay  Sustain  Release";
                    lcdLine2 = kgTag + "      " + fmtUnsigned2 (kg.vcaAttack)
                             + "      " + fmtUnsigned2 (kg.vcaDecay)
                             + "      " + fmtUnsigned2 (kg.vcaSustain)
                             + "       " + fmtUnsigned2 (kg.vcaRelease);
                    break;
                case 11:
                    lcdLine1 = ">11 VLCTY Loud " + fmtSigned2 (kg.velToLoudness) + "   Attack " + fmtUnsigned2 (kg.velToAttack);
                    lcdLine2 = kgTag + " SENS Flt " + fmtSigned2 (kg.velToFilter)
                             + " " + (kg.velocityReleaseOn ? "ON " : "OFF") + " Rel " + fmtSigned2 (kg.velToRelease);
                    break;
                case 12:
                    lcdLine1 = ">12 WARP  Vel   Time   Attack offset";
                    lcdLine2 = kgTag + "       " + fmtUnsigned2 (kg.warpVelocity)
                             + "    " + fmtUnsigned2 (kg.warpTime)
                             + "      " + fmtSigned2 (kg.warpDepth);
                    break;
                case 13:
                    lcdLine1 = ">13 LFO  Depth  Rate  Delay  Desync";
                    lcdLine2 = kgTag + "       " + fmtUnsigned2 (kg.lfoDepth)
                             + "    " + fmtUnsigned2 (kg.lfoRate)
                             + "    " + fmtUnsigned2 (kg.lfoDelay)
                             + "     " + (kg.lfoDesync ? "ON " : "OFF");
                    break;
                case 14:
                    lcdLine1 = ">14 LFO MOD  Aftertouch   Mod wheel";
                    lcdLine2 = kgTag + "             " + fmtUnsigned2 (kg.lfoAftertouchDepth)
                             + "           " + fmtUnsigned2 (kg.lfoModwheelDepth);
                    break;
                case 15:
                    lcdLine1 = ">15 Key-flt  Const pitch   One-shot";
                    lcdLine2 = kgTag + "    " + fmtSigned2 (kg.keyToFilter)
                             + "       " + (kg.constantPitch ? "ON " : "OFF")
                             + "          " + (kg.oneShot ? "ON " : "OFF");
                    break;
                case 16:
                    lcdLine1 = ">16 MIDI CHANNEL OFFSET (OMNI OFF)";
                    lcdLine2 = kgTag + "  Basic Ch:" + fmtUnsigned2 (processor.getMidiBaseChannel())
                             + "  Omni:" + (processor.getMidiOmni() ? "ON " : "OFF");
                    break;
                case 17:
                {
                    juce::String portStr = "ALL (00)";
                    if      (kg.outputPort >= 1 && kg.outputPort <= 8) portStr = "MONO " + fmtUnsigned2 (kg.outputPort);
                    else if (kg.outputPort == 9)                       portStr = "LEFT (09)";
                    else if (kg.outputPort == 10)                      portStr = "RIGHT(10)";
                    lcdLine1 = ">17 OUTPUT ASSIGNMENT";
                    lcdLine2 = kgTag + "  Output: " + portStr;
                    break;
                }
                default:
                    lcdLine1 = ">06 Soft Loud  Filt  Trnsp  Fine";
                    lcdLine2 = kgTag + "     " + fmtSigned2 (kg.zoneLoudness) + "    " + fmtUnsigned2 (kg.zoneFilter);
                    break;
            }
            break;

        case Mode::Disk:
            lcdLine1 = ">DISK " + fmtUnsigned2 (activePage) + "  02:LOAD  05:SAVE  08:CLEAR";
            lcdLine2 = "ACTIVE: " + progName + "  (CLICK FLOPPY TO LOAD)";
            break;

        case Mode::EditSample:
        {
            const juce::String sName = kg.sound != nullptr ? juce::String (kg.sound->name).toUpperCase().substring (0, 10) : "NONE";
            const int sLen = kg.sound != nullptr ? static_cast<int> (kg.sound->audio.size()) : 0;
            const int sSr  = kg.sound != nullptr ? kg.sound->sourceRate : 44100;
            if (activePage == 3)
            {
                lcdLine1 = ">03 Loudness  Nom pitch  Fine pitch";
                lcdLine2 = "       " + fmtSigned2 (kg.zoneLoudness)
                         + "       " + midiNoteName (kg.sound != nullptr ? static_cast<int> (std::llround (kg.sound->rootPitch)) : 60).paddedRight (' ', 3)
                         + "       " + fmtSigned2 (static_cast<int> (std::llround ((kg.zoneTranspose - std::round (kg.zoneTranspose)) * 100.0)));
            }
            else if (activePage == 4)
            {
                const int m = (kg.sound != nullptr && kg.sound->loops) ? (kg.sound->alternates ? 3 : 2) : 1;
                lcdLine1 = ">04 REPLAY MODE  " + sName;
                lcdLine2 = "OneShot(1) Loop(2) Alt(3)  Active:" + juce::String (m);
            }
            else if (activePage == 5)
            {
                lcdLine1 = ">05 TIME DIRECTION  " + sName;
                lcdLine2 = "    Press ENT to REVERSE sample";
            }
            else if (activePage == 6 || activePage == 7)
            {
                lcdLine1 = ">" + fmtUnsigned2 (activePage) + " TRIM  Start:" + fmtUnsigned2 (sampleStartPct) + "%  End:" + fmtUnsigned3 (sampleEndPct) + "%";
                lcdLine2 = "    LEN:" + juce::String (sLen) + "f  (ENT=CUT / DISCARD)";
            }
            else if (activePage == 8)
            {
                lcdLine1 = ">08 LOOP  Start:" + fmtUnsigned2 (loopStartPct) + "%  Len:" + fmtUnsigned3 (loopLenPct) + "%";
                lcdLine2 = "    AUTO zero-cross search (ENT)";
            }
            else if (activePage == 9)
            {
                lcdLine1 = ">09 X-FADE LOOP  " + sName;
                lcdLine2 = "    X-fade len:" + juce::String (xfadeLenSamples) + "  Execute (ENT)";
            }
            else if (activePage == 10)
            {
                static const char* rateLabels[3] = { "1/2 BW", "2/3 (-7st)", "3/4 (-5st)" };
                lcdLine1 = ">10 RESAMPLE  " + juce::String (sSr) + "Hz -> " + rateLabels[juce::jlimit (0, 2, resamplePreset)];
                lcdLine2 = "    Press ENT to resample (destructive)";
            }
            else if (activePage == 14)
            {
                lcdLine1 = ">14 STRETCH  " + juce::String (stretchPct) + "%  D-time " + juce::String (stretchCycle);
                lcdLine2 = "    " + juce::String (stretchIntell ? "INTELL(Pol2)" : "CYCLIC(Mon1)")
                         + " W:" + fmtUnsigned2 (stretchWidth) + "  Do (ENT)";
            }
            else
            {
                lcdLine1 = ">" + fmtUnsigned2 (activePage) + " SAMPLE  " + sName;
                lcdLine2 = kg.sound != nullptr
                             ? ("SR:" + juce::String (sSr) + "Hz  LEN:" + juce::String (sLen) + "  ROOT:" + midiNoteName (static_cast<int> (std::llround (kg.sound->rootPitch))))
                             : "INSERT DISK / CLICK FLOPPY SLOT";
            }
            break;
        }

        case Mode::Play:
        {
            const auto names = processor.getProgramNames();
            const int sel = juce::jmax (0, processor.getSelectedProgram());
            lcdLine1 = ">PLAY  " + fmtUnsigned2 (sel + 1) + ":" + progName.paddedRight (' ', 12)
                     + "  (" + fmtUnsigned2 (juce::jmax (1, names.size())) + " PROGS)";
            lcdLine2 = "VOICES:" + juce::String (processor.getActiveVoices()) + "/8   KEYGROUPS:" + fmtUnsigned2 (processor.getActiveKeygroupCount());
            break;
        }

        case Mode::Midi:
            if (activePage == 2)
            {
                lcdLine1 = ">02 MIDI TEST (P.B AUDITION)";
                lcdLine2 = "    Ch:" + fmtUnsigned2 (processor.getMidiTestChannel())
                         + "  Key:" + midiNoteName (processor.getMidiTestKey()).paddedRight (' ', 3)
                         + "  Vel:" + fmtUnsigned3 (processor.getMidiTestVel());
            }
            else if (activePage == 3)
            {
                lcdLine1 = ">03 MIDI RECEIVE MONITOR";
                lcdLine2 = "    Ch:" + fmtUnsigned2 (processor.getLastMidiRxChannel())
                         + "  Key:" + midiNoteName (processor.getLastMidiRxKey()).paddedRight (' ', 3)
                         + "  Vel:" + fmtUnsigned3 (processor.getLastMidiRxVel());
            }
            else if (activePage == 4)
            {
                const int bend = static_cast<int> (std::llround (processor.parameters.getRawParameterValue ("bendRange")->load()));
                lcdLine1 = ">04 MIDI: Prog chg " + juce::String (processor.getMidiProgChange() ? "ON " : "OFF")
                         + "  Loudness " + juce::String (processor.getMidiCc7Loudness() ? "ON " : "OFF");
                lcdLine2 = "    Pitch wheel range (+/- semitones) " + fmtUnsigned2 (bend);
            }
            else
            {
                lcdLine1 = ">01 MIDI  Basic channel " + fmtUnsigned2 (processor.getMidiBaseChannel());
                lcdLine2 = "          Omni " + juce::String (processor.getMidiOmni() ? "ON " : "OFF");
            }
            break;

        case Mode::Rec:
            lcdLine1 = ">REC  Analog Input  BW:19000Hz (48kHz)";
            lcdLine2 = "REC LVL:" + fmtUnsigned2 (static_cast<int> (std::llround (processor.getRecInputLevel() * 99.0f)))
                     + "   MON LVL:" + fmtUnsigned2 (static_cast<int> (std::llround (processor.getMonitorLevel() * 99.0f)));
            break;

        case Mode::MasterTune:
        {
            const int cents = processor.getMasterTuneCents();
            const double a4 = 440.0 * std::pow (2.0, cents / 1200.0);
            lcdLine1 = ">MASTER TUNE  " + fmtSigned2 (cents) + " CENTS   A=" + juce::String (a4, 1) + "Hz";
            lcdLine2 = "    TURN CONTROL WHEEL TO FINE TUNE";
            break;
        }

        case Mode::Utility:
            lcdLine1 = ">UTILITY  (ME35T EXTERNAL TRIGGER)";
            lcdLine2 = "OMITTED BY DESIGN IN S-SERIES SPEC";
            break;
    }
}

void VirtualS950Editor::triggerDiskLoad()
{
    const juce::File startDir = processor.getDiskPath().isNotEmpty()
                                  ? juce::File (processor.getDiskPath()).getParentDirectory()
                                  : juce::File::getSpecialLocation (juce::File::userHomeDirectory);

    nativeDialog::chooseFileToOpen (
        *this,
        "DISK LOAD: Atlantis IR JSON, WAV Sample, or S950/S1000 Disk/ISO",
        startDir,
        { "Akai S950 / S1000 / Atlantis", "*.json;*.wav;*.img;*.hfe;*.akai;*.iso;*.hda" },
        [this] (const juce::File& chosen)
        {
            if (! chosen.existsAsFile()) return;
            juce::String err;
            const auto ext = chosen.getFileExtension().toLowerCase();
            bool ok = false;
            if (ext == ".json")     ok = processor.loadJsonFile (chosen, err);
            else if (ext == ".wav") ok = processor.importWavFile (chosen, err);
            else                    ok = processor.loadDisk (chosen, err);

            statusBanner = ok ? ("LOADED: " + chosen.getFileName().toUpperCase())
                              : ("ERR: " + err.toUpperCase());
            statusBannerTicks = 72;
            syncParamsFromProcessor();
            updateLcdText();
            resized();
            repaint();
        });
}

void VirtualS950Editor::triggerDiskSaveJson()
{
    const juce::File startDir = processor.getDiskPath().isNotEmpty()
                                  ? juce::File (processor.getDiskPath()).getParentDirectory()
                                  : juce::File::getSpecialLocation (juce::File::userHomeDirectory);
    const juce::String baseName = processor.getPatchName().isNotEmpty()
                                    ? processor.getPatchName().trim()
                                    : "atlantis_program";

    nativeDialog::chooseFileToSave (
        *this,
        "DISK 05: Save Akai S-Series IR v2 JSON",
        startDir.getChildFile (baseName + ".json"),
        { "Atlantis IR v2 JSON", "*.json" },
        "json",
        [this] (const juce::File& dest)
        {
            if (dest == juce::File()) return;
            juce::String err;
            const bool ok = processor.saveJsonFile (dest, err);
            statusBanner = ok ? ("SAVED IR v2: " + dest.getFileName().toUpperCase())
                              : ("SAVE ERR: " + err.toUpperCase());
            statusBannerTicks = 72;
            updateLcdText();
            repaint();
        });
}

void VirtualS950Editor::triggerDiskClear()
{
    processor.clearActiveProgram();
    statusBanner = "CLEARED -> PLACEHOLDER SAW";
    statusBannerTicks = 60;
    syncParamsFromProcessor();
    updateLcdText();
    resized();
    repaint();
}

void VirtualS950Editor::executeActiveSampleAction()
{
    bool ok = false;
    juce::String msg;

    if (activePage == 5)
    {
        ok  = processor.reverseActiveSample (selectedKeygroup);
        msg = ok ? "SAMPLE REVERSED IN PLACE" : "OOPS! NO SAMPLE TO REVERSE";
    }
    else if (activePage == 6 || activePage == 7)
    {
        ok  = processor.trimActiveSample (selectedKeygroup, sampleStartPct / 100.0, sampleEndPct / 100.0);
        if (ok) { sampleStartPct = 0; sampleEndPct = 100; }
        msg = ok ? "TRIM / CUT EXECUTED" : "OOPS! TRIM FAILED";
    }
    else if (activePage == 8)
    {
        ok  = processor.setSampleLoopRange (selectedKeygroup, loopStartPct / 100.0, loopLenPct / 100.0, true);
        msg = ok ? "AUTO ZERO-CROSS LOOP SET" : "OOPS! AUTO-LOOP FAILED";
    }
    else if (activePage == 9)
    {
        ok  = processor.crossfadeLoopActiveSample (selectedKeygroup, xfadeLenSamples);
        msg = ok ? ("X-FADE LOOP APPLIED (" + juce::String (xfadeLenSamples) + "f)") : "OOPS! ENABLE LOOP FIRST";
    }
    else if (activePage == 10)
    {
        static const double ratios[3] = { 0.5, 2.0 / 3.0, 0.75 };
        ok  = processor.resampleActiveSample (selectedKeygroup, ratios[juce::jlimit (0, 2, resamplePreset)]);
        msg = ok ? "RESAMPLE COMPLETE" : "OOPS! RESAMPLE FAILED";
    }
    else if (activePage == 14)
    {
        const double ratio = static_cast<double> (stretchPct) / 100.0;
        ok = processor.timestretchActiveSample (selectedKeygroup, ratio, stretchIntell,
                                                stretchCycle, stretchWidth, stretchQual, true);
        const auto kg = processor.getActiveKeygroupSnapshot (selectedKeygroup);
        const int newLen = kg.sound != nullptr ? static_cast<int> (kg.sound->audio.size()) : 0;
        msg = ok ? ("STRETCH " + juce::String (stretchPct) + "% " + (stretchIntell ? "INTELL" : "CYCLIC") + " -> " + juce::String (newLen) + "f")
                 : "OOPS! TIMESTRETCH FAILED";
    }
    else
    {
        return;
    }

    statusBanner      = msg;
    statusBannerTicks = 72;
    syncParamsFromProcessor();
    updateLcdText();
    repaint();
}

void VirtualS950Editor::cycleDacMode()
{
    const int curMode = processor.getDacMode();
    const int curOs   = processor.getDacOversample();
    int nextMode = 1, nextOs = 2;
    if (curMode == 0)              { nextMode = 1; nextOs = 2; }
    else if (curOs < 4)            { nextMode = 1; nextOs = 4; }
    else                           { nextMode = 0; nextOs = 2; }

    processor.setHardwareParams (nextMode, nextOs, processor.getFilterSaturation(), processor.getOutputDrive());
    statusBanner = juce::String ("DAC MODE: ") + (nextMode == 0 ? "LINEAR" : (nextOs == 4 ? "ZOH 4x" : "ZOH 2x"));
    statusBannerTicks = 48;
    updateLcdText();
    repaint();
}

void VirtualS950Editor::resized()
{
    // Top bar: y = 0..32
    modelS950Rect  = { 196, 5, 58,  22 };
    modelS1000Rect = { 258, 5, 64,  22 };
    themeV1Rect    = { 334, 5, 118, 22 };
    themeV2Rect    = { 456, 5, 134, 22 };
    dacPillRect    = {};
    flipPillRect   = { 602, 5, 108, 22 };

    // Exact S950 faceplate coordinate space offset by top bar y = 32
    const int oy = 32;
    powerRect    = { 32,  oy + 58,  62, 76 };
    contrastRect = { 226, oy + 80,  56, 56 };
    floppyRect   = { 32,  oy + 252, 292, 78 };
    lcdRect      = { 342, oy + 54,  566, 80 };

    // S1000 40x8 / 240x64 Graphic LCD + F1..F8 Softkeys + 8 Mode Buttons + Dual Wheels
    s1kLcdRect         = { 336, oy + 44,  544, 184 };
    for (int i = 0; i < 8; ++i)
    {
        s1kSoftkeyRects[static_cast<size_t> (i)] = { 340 + i * 68, oy + 236, 60, 26 };
        s1kModeRects[static_cast<size_t> (i)]    = { 340 + i * 68, oy + 292, 60, 32 };
    }
    s1kCursorWheelRect = { 916,  oy + 64,  92, 92 };
    s1kDataWheelRect   = { 1044, oy + 64,  92, 92 };
    s1kEntRect         = { 1044, oy + 286, 114, 38 };

    // 8 mode buttons
    const int mStartX = 344;
    const int mStepX  = 43;
    for (size_t i = 0; i < modeKeys.size(); ++i)
        modeKeys[i].bounds = { mStartX + static_cast<int> (i) * mStepX, oy + 190, 32, 22 };

    // 3-column printed chart (18 cells = 3 cols x 6 rows)
    const int cX = 342, cY = oy + 252, cW = 342, cColW = cW / 3, cRowH = 16;
    for (size_t i = 0; i < chartRows.size(); ++i)
    {
        const int col = static_cast<int> (i) / 6;
        const int row = static_cast<int> (i) % 6;
        chartRows[i].bounds = { cX + col * cColW, cY + row * cRowH, cColW, cRowH };
    }

    // Keypad block (x = 698..908, y = oy + 150..346)
    const int kx = 708, ky = oy + 192;
    for (int i = 0; i < 12; ++i)
    {
        const int col = i % 3;
        const int row = i / 3;
        keypadBtns[static_cast<size_t> (i)].bounds = { kx + col * 38, ky + row * 38, 29, 20 };
    }
    const int nx = 830;
    for (int i = 0; i < 8; ++i)
    {
        const int col = i % 2;
        const int row = i / 2;
        keypadBtns[static_cast<size_t> (12 + i)].bounds = { nx + col * 38, ky + row * 38, 29, 20 };
    }

    // Far-right wheel, 3 flat knobs, 3 flat jacks
    jogRect      = { 1000, oy + 54,  108, 108 };
    recKnobRect  = { 948,  oy + 210, 52,  52 };
    monKnobRect  = { 1028, oy + 210, 52,  52 };
    outKnobRect  = { 1108, oy + 210, 52,  52 };
    micJackRect  = { 958,  oy + 300, 32,  32 };
    lineJackRect = { 1038, oy + 300, 32,  32 };
    trigJackRect = { 1118, oy + 300, 32,  32 };

    // Back panel layout (inside y = 32..412, only active when showingBack == true)
    kgPadRects.clear();
    const int numPads = juce::jlimit (1, 16, processor.getActiveKeygroupCount()) + 1;
    const int padW = juce::jmin (62, (1120 - (numPads - 1) * 6) / numPads);
    for (int i = 0; i < numPads; ++i)
        kgPadRects.push_back ({ 40 + i * (padW + 6), oy + 88, padW, 28 });

    // Disk action buttons or flat parameter bars on Back Panel
    const int barY = oy + 148, barH = 44;
    for (int i = 0; i < 3; ++i)
        diskActionRects[static_cast<size_t> (i)] = { 40 + i * 378, barY, 364, barH };

    if (! pageParams.empty())
    {
        const int count = static_cast<int> (pageParams.size());
        const int cols  = (count <= 3) ? count : 2;
        const int gapX  = 24;
        const int gapY  = 16;
        const int w     = (1120 - (cols - 1) * gapX) / cols;
        for (int i = 0; i < count; ++i)
        {
            const int col = i % cols;
            const int row = i / cols;
            pageParams[static_cast<size_t> (i)].bounds = { 40 + col * (w + gapX),
                                                           barY + row * (barH + gapY),
                                                           w, barH };
        }
    }
}

void VirtualS950Editor::paint (juce::Graphics& g)
{
    const auto pal = activePalette();
    g.fillAll (pal.bg);

    drawTopBar (g, pal, { 0, 0, getWidth(), 32 });
    if (showingBack)
        drawBackPanel (g, pal, { 0, 32, getWidth(), 380 });
    else if (isS1000Model())
        drawS1000Faceplate (g, pal, { 0, 32, getWidth(), 380 });
    else
        drawFaceplate (g, pal, { 0, 32, getWidth(), 380 });
}

void VirtualS950Editor::drawTopBar (juce::Graphics& g, const Palette& pal, juce::Rectangle<int> area)
{
    g.setColour (pal.barBg);
    g.fillRect (area);
    g.setColour (pal.ink);
    g.drawHorizontalLine (area.getBottom() - 1, 0.0f, static_cast<float> (area.getWidth()));

    g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
    g.drawText ("ATLANTIS · S-SERIES", 18, 0, 174, area.getHeight(), juce::Justification::centredLeft);

    auto drawPill = [&] (juce::Rectangle<int> r, const char* txt, bool active)
    {
        g.setColour (active ? pal.ink : pal.plate);
        g.fillRect (r);
        g.setColour (pal.ink);
        g.drawRect (r, 1);
        g.setColour (active ? pal.plate : pal.ink);
        g.setFont (juce::FontOptions (9.8f, juce::Font::bold));
        g.drawText (txt, r, juce::Justification::centred);
    };

    drawPill (modelS950Rect,  "S950",             ! isS1000Model());
    drawPill (modelS1000Rect, "S1000",            isS1000Model());
    drawPill (themeV1Rect,    "V1: FLAT",         theme == Theme::V1FlatHardware);
    drawPill (themeV2Rect,    "V2: MANUAL PRINT", theme == Theme::V2ManualPrint);
    drawPill (flipPillRect,   showingBack ? "VIEW: BACK" : "VIEW: FRONT", showingBack);

    const int maxV = isS1000Model() ? 16 : 8;
    const juce::String rightInfo = processor.isPoweredOn()
                                 ? ((processor.getPatchName().isNotEmpty() ? processor.getPatchName().toUpperCase() : "PLACEHOLDER")
                                    + "   [IR v" + processor.getActiveSchemaVersion() + "]   "
                                    + juce::String (processor.getActiveVoices()) + "/" + juce::String (maxV) + "V")
                                 : "POWER: OFF (BYPASSED)";
    g.setColour (pal.ink);
    g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    g.drawText (rightInfo, area.getWidth() - 370, 0, 352, area.getHeight(), juce::Justification::centredRight);
}

void VirtualS950Editor::drawS950Logo (juce::Graphics& g, const Palette& pal, float x, float y)
{
    // Exact squared geometric Akai S950 vector glyphs (zero bitmap, crisp at any DPI)
    g.setColour (pal.isManualPrint ? pal.ink : pal.inkMuted);
    juce::Path sPath;
    sPath.startNewSubPath (x + 22, y);
    sPath.lineTo (x, y);
    sPath.lineTo (x, y + 8);
    sPath.lineTo (x + 22, y + 8);
    sPath.lineTo (x + 22, y + 17);
    sPath.lineTo (x, y + 17);
    g.strokePath (sPath, juce::PathStrokeType (2.6f));

    g.setColour (pal.ink);
    // 9
    juce::Path p9;
    p9.addRectangle (x + 29, y, 20, 8);
    p9.startNewSubPath (x + 49, y + 8);
    p9.lineTo (x + 49, y + 17);
    p9.lineTo (x + 29, y + 17);
    g.strokePath (p9, juce::PathStrokeType (2.6f));
    // 5
    juce::Path p5;
    p5.startNewSubPath (x + 76, y);
    p5.lineTo (x + 56, y);
    p5.lineTo (x + 56, y + 8);
    p5.lineTo (x + 76, y + 8);
    p5.lineTo (x + 76, y + 17);
    p5.lineTo (x + 56, y + 17);
    g.strokePath (p5, juce::PathStrokeType (2.6f));
    // 0
    g.drawRect (x + 83, y, 20.0f, 17.0f, 2.6f);
}

void VirtualS950Editor::drawS1000Logo (juce::Graphics& g, const Palette& pal, float x, float y)
{
    // Squared geometric Akai S1000 vector glyphs (flat, crisp at any DPI)
    g.setColour (pal.isManualPrint ? pal.ink : pal.inkMuted);
    juce::Path sPath;
    sPath.startNewSubPath (x + 20, y);
    sPath.lineTo (x, y);
    sPath.lineTo (x, y + 8);
    sPath.lineTo (x + 20, y + 8);
    sPath.lineTo (x + 20, y + 17);
    sPath.lineTo (x, y + 17);
    g.strokePath (sPath, juce::PathStrokeType (2.6f));

    g.setColour (pal.ink);
    // 1
    g.drawLine (x + 32, y, x + 32, y + 17, 2.6f);
    // 0 0 0
    g.drawRect (x + 42, y, 18.0f, 17.0f, 2.6f);
    g.drawRect (x + 66, y, 18.0f, 17.0f, 2.6f);
    g.drawRect (x + 90, y, 18.0f, 17.0f, 2.6f);
}

void VirtualS950Editor::drawFlatKnob (juce::Graphics& g, const Palette& pal, juce::Point<float> c, float r,
                                      float norm01, juce::Colour pointerCol, const char* title, const char* subtitle, bool showMinMax)
{
    // Radial tick marks around the dial (flat 2D technical drafting style)
    const float startAng = -2.35f;
    const float endAng   =  2.35f;
    const int   numTicks = showMinMax ? 11 : 7;
    g.setColour (pal.ink);
    for (int i = 0; i < numTicks; ++i)
    {
        const float a = startAng + (endAng - startAng) * (static_cast<float> (i) / static_cast<float> (numTicks - 1)) - kPi * 0.5f;
        const float r1 = r + 3.0f;
        const float r2 = r + (showMinMax ? 7.0f : 5.0f);
        g.drawLine (c.x + std::cos (a) * r1, c.y + std::sin (a) * r1,
                    c.x + std::cos (a) * r2, c.y + std::sin (a) * r2, 1.1f);
    }

    // Completely flat circle body
    g.setColour (pal.knobFill);
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    g.setColour (pal.ink);
    g.drawEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f, 1.5f);

    // Single flat pointer bar/line (ZERO 3D shading!)
    const float valAng = startAng + (endAng - startAng) * juce::jlimit (0.0f, 1.0f, norm01) - kPi * 0.5f;
    g.setColour (pointerCol);
    g.drawLine (c.x, c.y,
                c.x + std::cos (valAng) * (r - 2.0f),
                c.y + std::sin (valAng) * (r - 2.0f),
                pal.isManualPrint ? 1.8f : 3.4f);

    // Labels
    g.setColour (pal.ink);
    g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
    g.drawText (title, static_cast<int> (c.x - 42), static_cast<int> (c.y - r - (subtitle[0] ? 26 : 20)), 84, 12, juce::Justification::centred);
    if (subtitle[0] != '\0')
    {
        g.setFont (juce::FontOptions (7.8f, juce::Font::bold));
        g.drawText (subtitle, static_cast<int> (c.x - 42), static_cast<int> (c.y - r - 14), 84, 10, juce::Justification::centred);
    }

    if (showMinMax)
    {
        g.setFont (juce::FontOptions (7.5f, juce::Font::bold));
        g.drawText ("MIN", static_cast<int> (c.x - r - 14), static_cast<int> (c.y + r + 4), 26, 10, juce::Justification::centredLeft);
        g.drawText ("MAX", static_cast<int> (c.x + r - 12), static_cast<int> (c.y + r + 4), 26, 10, juce::Justification::centredRight);
    }
}

void VirtualS950Editor::drawFlatJack (juce::Graphics& g, const Palette& pal, juce::Point<float> c, const char* label)
{
    g.setColour (pal.isManualPrint ? pal.plate : pal.ink);
    g.fillEllipse (c.x - 13.0f, c.y - 13.0f, 26.0f, 26.0f);
    g.setColour (pal.ink);
    g.drawEllipse (c.x - 13.0f, c.y - 13.0f, 26.0f, 26.0f, 1.5f);
    g.setColour (pal.plate);
    g.fillEllipse (c.x - 8.5f, c.y - 8.5f, 17.0f, 17.0f);
    g.setColour (pal.ink);
    g.drawEllipse (c.x - 8.5f, c.y - 8.5f, 17.0f, 17.0f, 1.2f);
    if (! pal.isManualPrint)
        g.fillEllipse (c.x - 5.5f, c.y - 5.5f, 11.0f, 11.0f);
    else
        g.drawEllipse (c.x - 4.5f, c.y - 4.5f, 9.0f, 9.0f, 1.1f);

    g.setColour (pal.ink);
    g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
    g.drawText (label, static_cast<int> (c.x - 36), static_cast<int> (c.y - 26), 72, 11, juce::Justification::centred);
}

void VirtualS950Editor::drawFaceplate (juce::Graphics& g, const Palette& pal, juce::Rectangle<int> area)
{
    const int oy = area.getY();

    // Flat faceplate + outer crisp border
    g.setColour (pal.plate);
    g.fillRect (area);
    g.setColour (pal.ink);
    g.drawRect (area.reduced (1, 1), 2);

    // Subtle rack-ear divider lines in Manual Print mode
    if (pal.isManualPrint)
    {
        g.drawVerticalLine (16, static_cast<float> (area.getY()), static_cast<float> (area.getBottom()));
        g.drawVerticalLine (area.getWidth() - 16, static_cast<float> (area.getY()), static_cast<float> (area.getBottom()));
        for (int sx : { 5, area.getWidth() - 13 })
            for (int sy : { oy + 105, oy + 265 })
                g.fillRoundedRectangle (static_cast<float> (sx), static_cast<float> (sy), 8.0f, 10.0f, 2.0f);
    }

    // Top-left branding: AKAI professional  MIDI DIGITAL SAMPLER
    g.setColour (pal.brandRed);
    g.setFont (juce::FontOptions (21.0f, juce::Font::bold));
    g.drawText ("AKAI", 30, oy + 20, 72, 24, juce::Justification::centredLeft);
    g.setFont (juce::FontOptions (12.0f, juce::Font::italic));
    g.drawText ("professional", 98, oy + 24, 82, 18, juce::Justification::centredLeft);
    g.setColour (pal.ink);
    g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
    g.drawText ("MIDI DIGITAL SAMPLER", 178, oy + 26, 150, 14, juce::Justification::centredLeft);

    // Squared S950 geometric logo
    drawS950Logo (g, pal, 342.0f, static_cast<float> (oy + 24));

    const bool isOn = processor.isPoweredOn();

    // POWER rocker switch (flat — visibly flips ON/OFF and bypasses the unit!)
    g.setColour (pal.isManualPrint ? pal.plate : juce::Colour (0xff191c1f));
    g.fillRect (powerRect);
    g.setColour (pal.ink);
    g.drawRect (powerRect, 1.5f);
    auto rocker = powerRect.reduced (6, 6);
    g.setColour (pal.isManualPrint
                     ? (isOn ? pal.plate : juce::Colour (0xffe5e4de))
                     : (isOn ? juce::Colour (0xff2e3237) : juce::Colour (0xff1a1d20)));
    g.fillRect (rocker);
    g.setColour (pal.ink);
    g.drawRect (rocker, 1.0f);
    // Flat horizontal crease showing top/bottom rocker tilt
    g.drawHorizontalLine (isOn ? rocker.getY() + 14 : rocker.getBottom() - 14,
                          static_cast<float> (rocker.getX() + 4),
                          static_cast<float> (rocker.getRight() - 4));
    g.setColour (isOn ? (pal.isManualPrint ? pal.ink : pal.brandRed) : pal.inkMuted);
    g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
    g.drawText (isOn ? "POWER" : "OFF", powerRect, juce::Justification::centred);

    // DISPLAY CONTRAST flat knob
    drawFlatKnob (g, pal, contrastRect.getCentre().toFloat(), 19.0f, lcdContrast,
                  pal.isManualPrint ? pal.ink : juce::Colour (0xffcfd3d8), "DISPLAY", "CONTRAST", false);

    // FLOPPY DISK DRIVE (flat; clicking loads JSON/WAV/IMG/HFE!)
    g.setColour (pal.ink);
    g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
    g.drawText ("FLOPPY DISK DRIVE", floppyRect.getX(), floppyRect.getY() - 15, floppyRect.getWidth(), 13, juce::Justification::centred);
    g.setColour (pal.floppyBg);
    g.fillRect (floppyRect);
    g.setColour (pal.ink);
    g.drawRect (floppyRect, 1.5f);
    // Slot & center notch & eject button (flat 2D geometry)
    g.setColour (pal.floppySlot);
    g.fillRect (floppyRect.getX() + 14, floppyRect.getY() + 26, floppyRect.getWidth() - 28, 7);
    g.fillRect (floppyRect.getCentreX() - 36, floppyRect.getY() + 18, 72, 23);
    g.fillRect (floppyRect.getRight() - 62, floppyRect.getBottom() - 20, 38, 11);
    g.fillRect (floppyRect.getX() + 42, floppyRect.getBottom() - 17, 14, 5);
    if (pal.isManualPrint)
    {
        g.setColour (pal.plate);
        g.fillRect (floppyRect.getX() + 16, floppyRect.getY() + 28, floppyRect.getWidth() - 32, 3);
        g.fillRect (floppyRect.getCentreX() - 34, floppyRect.getY() + 20, 68, 19);
        g.fillRect (floppyRect.getRight() - 60, floppyRect.getBottom() - 18, 34, 7);
        g.fillRect (floppyRect.getX() + 44, floppyRect.getBottom() - 16, 10, 3);
    }

    // Wide LCD bezel + 40x2 backlit LCD + MIDI RECEIVE LED
    g.setColour (pal.lcdBezel);
    g.fillRect (lcdRect);
    g.setColour (pal.ink);
    g.drawRect (lcdRect, 1.5f);

    juce::Rectangle<int> screen (lcdRect.getX() + 26, lcdRect.getY() + 18, 412, 46);
    g.setColour (isOn ? pal.lcdScreen : (pal.isManualPrint ? juce::Colour (0xffe8e7e1) : juce::Colour (0xff0c1412)));
    g.fillRect (screen);
    g.setColour (pal.isManualPrint ? pal.ink : juce::Colour (0xff234c40));
    g.drawRect (screen, 1.2f);

    if (isOn)
    {
        const float alpha = pal.isManualPrint ? 1.0f : juce::jlimit (0.45f, 1.0f, 0.45f + 0.55f * lcdContrast);
        g.setColour (pal.lcdText.withAlpha (alpha));
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 15.0f, juce::Font::bold));
        g.drawText (lcdLine1, screen.reduced (10, 4).removeFromTop (19), juce::Justification::centredLeft, false);
        g.drawText (lcdLine2, screen.reduced (10, 4).removeFromBottom (19), juce::Justification::centredLeft, false);
    }

    // MIDI RECEIVE indicator
    const int midiX = lcdRect.getRight() - 60;
    g.setColour (pal.isManualPrint ? pal.ink : juce::Colour (0xffd7d9d4));
    g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
    g.drawText ("MIDI RECEIVE", midiX - 36, lcdRect.getY() + 18, 72, 11, juce::Justification::centred);
    g.drawVerticalLine (midiX, static_cast<float> (lcdRect.getY() + 31), static_cast<float> (lcdRect.getY() + 40));
    juce::Rectangle<int> ledBox (midiX - 5, lcdRect.getY() + 43, 10, 10);
    g.setColour ((isOn && midiLedTicks > 0) ? pal.ledOn : (pal.isManualPrint ? pal.plate : juce::Colour (0xff3c1e1e)));
    g.fillRect (ledBox);
    g.setColour (pal.isManualPrint ? pal.ink : juce::Colour (0xff5c5f64));
    g.drawRect (ledBox, 1.0f);

    // 8 Hardware Mode Buttons + 7 LED bars
    for (const auto& mk : modeKeys)
    {
        const bool isAct = isOn && (mk.mode == activeMode);
        g.setColour (mk.omitted ? pal.inkMuted : pal.ink);
        g.setFont (juce::FontOptions (8.0f, juce::Font::bold));
        if (mk.line2[0] != '\0')
        {
            g.drawText (mk.line1, mk.bounds.getX() - 6, mk.bounds.getY() - 34, mk.bounds.getWidth() + 12, 10, juce::Justification::centred);
            g.drawText (mk.line2, mk.bounds.getX() - 6, mk.bounds.getY() - 24, mk.bounds.getWidth() + 12, 10, juce::Justification::centred);
        }
        else
        {
            g.drawText (mk.line1, mk.bounds.getX() - 6, mk.bounds.getY() - 28, mk.bounds.getWidth() + 12, 10, juce::Justification::centred);
        }

        if (mk.hasLed)
        {
            juce::Rectangle<int> led (mk.bounds.getCentreX() - 7, mk.bounds.getY() - 11, 14, 4);
            g.setColour (isAct ? pal.ledOn : pal.ledOff);
            g.fillRect (led);
            g.setColour (pal.ink);
            g.drawRect (led, 1.0f);
        }

        g.setColour (pal.modeCap);
        g.fillRect (mk.bounds);
        g.setColour (pal.ink);
        g.drawRect (mk.bounds, isAct ? 2.0f : 1.3f);
    }

    // Exact 3-Column Printed Quick-Reference Chart
    juce::Rectangle<int> chartBox (342, oy + 234, 342, 114);
    g.setColour (pal.chartHeaderBg);
    g.fillRect (chartBox.getX(), chartBox.getY(), chartBox.getWidth(), 18);
    g.setColour (pal.chartHeaderInk);
    g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
    static const char* colHdrs[3] = { "EDIT SAMPLE", "EDIT PROGRAM", "DISK" };
    for (int c = 0; c < 3; ++c)
        g.drawText (colHdrs[c], chartBox.getX() + c * 114, chartBox.getY(), 114, 18, juce::Justification::centred);

    for (const auto& row : chartRows)
    {
        const bool sel = (row.label[0] != '\0' && row.mode == activeMode && row.page == activePage);
        if (sel)
        {
            g.setColour (pal.isManualPrint ? pal.ink : pal.lcdScreen);
            g.fillRect (row.bounds);
            g.setColour (pal.isManualPrint ? pal.plate : pal.lcdText);
        }
        else
        {
            g.setColour (pal.ink);
        }
        g.setFont (juce::FontOptions (7.6f, sel ? juce::Font::bold : juce::Font::plain));
        g.drawText (row.label, row.bounds.reduced (4, 0), juce::Justification::centredLeft);
        g.drawText (row.code,  row.bounds.reduced (4, 0), juce::Justification::centredRight);

        g.setColour (pal.chartGrid);
        g.drawRect (row.bounds, 1);
    }
    g.setColour (pal.ink);
    g.drawRect (chartBox, 1.2f);

    // Keypad Block (PARAMETER KEY + ARROW/CURSOR)
    juce::Rectangle<int> kpBox (698, oy + 150, 210, 198);
    g.setColour (pal.keypadBg);
    g.fillRect (kpBox);
    g.setColour (pal.ink);
    g.drawRect (kpBox, 1.2f);

    g.setColour (pal.keypadText);
    g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
    g.drawText ("PARAMETER", 706, oy + 156, 108, 10, juce::Justification::centred);
    g.drawText ("KEY",       706, oy + 166, 108, 10, juce::Justification::centred);
    g.drawText ("ARROW",     826, oy + 156, 72,  10, juce::Justification::centred);
    g.drawText ("/CURSOR",   826, oy + 166, 72,  10, juce::Justification::centred);

    for (const auto& kb : keypadBtns)
    {
        g.setColour (pal.keypadText);
        g.setFont (juce::FontOptions (8.2f, juce::Font::bold));
        g.drawText (kb.label, kb.bounds.getX() - 4, kb.bounds.getY() - 12, kb.bounds.getWidth() + 8, 10, juce::Justification::centred);

        g.setColour (kb.isBlue ? pal.keypadNumCap : pal.keypadNavCap);
        g.fillRect (kb.bounds);
        g.setColour (pal.ink);
        g.drawRect (kb.bounds, 1.2f);
    }

    // Large Flat CONTROL Wheel (ZERO 3D shading!)
    g.setColour (pal.ink);
    g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
    g.drawText ("CONTROL", jogRect.getX(), jogRect.getY() - 16, jogRect.getWidth(), 13, juce::Justification::centred);
    const auto jf = jogRect.toFloat();
    g.setColour (pal.isManualPrint ? pal.plate : pal.ink);
    g.fillEllipse (jf);
    g.setColour (pal.ink);
    g.drawEllipse (jf, 2.0f);
    const auto jInner = jf.reduced (6.0f);
    g.setColour (pal.wheelFill);
    g.fillEllipse (jInner);
    g.setColour (pal.ink);
    g.drawEllipse (jInner, 1.2f);

    const float dr = jInner.getWidth() * 0.28f;
    const float dx = jInner.getCentreX() + std::cos (jogAngle) * dr;
    const float dy = jInner.getCentreY() + std::sin (jogAngle) * dr;
    g.setColour (pal.wheelDimple);
    g.fillEllipse (dx - 11.0f, dy - 11.0f, 22.0f, 22.0f);
    g.setColour (pal.ink);
    g.drawEllipse (dx - 11.0f, dy - 11.0f, 22.0f, 22.0f, 1.2f);

    // 3 Flat Simple Knobs: REC LEVEL (MF6 Sat), MONITOR (Out Drive), OUTPUT (Gain)
    const float recNorm = processor.getRecInputLevel();
    const float monNorm = processor.getMonitorLevel();
    const float outNorm = processor.parameters.getRawParameterValue ("gain") != nullptr
                            ? juce::jlimit (0.0f, 1.0f, processor.parameters.getRawParameterValue ("gain")->load() * 0.5f)
                            : 0.35f;

    drawFlatKnob (g, pal, recKnobRect.getCentre().toFloat(), 19.0f, recNorm, pal.knobRecBar, "REC LEVEL", "", true);
    drawFlatKnob (g, pal, monKnobRect.getCentre().toFloat(), 19.0f, monNorm, pal.knobMonBar, "MONITOR",   "", true);
    drawFlatKnob (g, pal, outKnobRect.getCentre().toFloat(), 19.0f, outNorm, pal.knobOutBar, "OUTPUT", "LEFT - RIGHT", true);

    // 3 Flat Concentric Jack Sockets
    g.setColour (pal.ink);
    g.setFont (juce::FontOptions (8.0f, juce::Font::bold));
    g.drawText ("INPUT", 982, oy + 278, 64, 10, juce::Justification::centred);
    g.drawHorizontalLine (oy + 283, 974.0f, 996.0f);
    g.drawHorizontalLine (oy + 283, 1032.0f, 1054.0f);

    drawFlatJack (g, pal, micJackRect.getCentre().toFloat(),  "MIC");
    drawFlatJack (g, pal, lineJackRect.getCentre().toFloat(), "LINE");
    drawFlatJack (g, pal, trigJackRect.getCentre().toFloat(), "REC/PB TRIG");
}

void VirtualS950Editor::drawS1000Faceplate (juce::Graphics& g, const Palette& pal, juce::Rectangle<int> area)
{
    const int oy = area.getY();
    const bool isOn = processor.isPoweredOn();

    // Pure flat Akai S1000 chassis
    g.setColour (pal.plate);
    g.fillRect (area);
    g.setColour (pal.ink);
    g.drawRect (area.reduced (1, 1), 2);

    if (pal.isManualPrint)
    {
        g.drawVerticalLine (16, static_cast<float> (area.getY()), static_cast<float> (area.getBottom()));
        g.drawVerticalLine (area.getWidth() - 16, static_cast<float> (area.getY()), static_cast<float> (area.getBottom()));
        for (int sx : { 5, area.getWidth() - 13 })
            for (int sy : { oy + 105, oy + 265 })
                g.fillRoundedRectangle (static_cast<float> (sx), static_cast<float> (sy), 8.0f, 10.0f, 2.0f);
    }

    // Left column branding + S1000 squared logo
    g.setColour (pal.brandRed);
    g.setFont (juce::FontOptions (21.0f, juce::Font::bold));
    g.drawText ("AKAI", 30, oy + 18, 72, 24, juce::Justification::centredLeft);
    g.setFont (juce::FontOptions (12.0f, juce::Font::italic));
    g.drawText ("professional", 98, oy + 22, 82, 18, juce::Justification::centredLeft);
    g.setColour (pal.ink);
    g.setFont (juce::FontOptions (8.8f, juce::Font::bold));
    g.drawText ("MIDI STEREO DIGITAL SAMPLER", 30, oy + 42, 190, 12, juce::Justification::centredLeft);
    drawS1000Logo (g, pal, 336.0f, static_cast<float> (oy + 18));

    // POWER rocker switch
    g.setColour (pal.isManualPrint ? pal.plate : juce::Colour (0xff191c1f));
    g.fillRect (powerRect);
    g.setColour (pal.ink);
    g.drawRect (powerRect, 1);
    auto rocker = powerRect.reduced (6, 6);
    g.setColour (pal.isManualPrint
                     ? (isOn ? pal.plate : juce::Colour (0xffe5e4de))
                     : (isOn ? juce::Colour (0xff2e3237) : juce::Colour (0xff1a1d20)));
    g.fillRect (rocker);
    g.setColour (pal.ink);
    g.drawRect (rocker, 1);
    g.drawHorizontalLine (isOn ? rocker.getY() + 14 : rocker.getBottom() - 14,
                          static_cast<float> (rocker.getX() + 4), static_cast<float> (rocker.getRight() - 4));
    g.setColour (isOn ? (pal.isManualPrint ? pal.ink : pal.brandRed) : pal.inkMuted);
    g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
    g.drawText (isOn ? "POWER" : "OFF", powerRect, juce::Justification::centred);

    // LCD CONTRAST flat knob
    drawFlatKnob (g, pal, contrastRect.getCentre().toFloat(), 19.0f, lcdContrast,
                  pal.isManualPrint ? pal.ink : juce::Colour (0xffcfd3d8), "LCD", "CONTRAST", false);

    // Floppy Disk Drive slot (loads JSON/WAV/IMG/HFE/AKAI/ISO/HDA)
    g.setColour (pal.ink);
    g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
    g.drawText ("FLOPPY / SCSI / CD-ROM", floppyRect.getX(), floppyRect.getY() - 15, floppyRect.getWidth(), 13, juce::Justification::centred);
    g.setColour (pal.floppyBg);
    g.fillRect (floppyRect);
    g.setColour (pal.ink);
    g.drawRect (floppyRect, 1);
    g.setColour (pal.floppySlot);
    g.fillRect (floppyRect.getX() + 14, floppyRect.getY() + 26, floppyRect.getWidth() - 28, 7);
    g.fillRect (floppyRect.getCentreX() - 36, floppyRect.getY() + 18, 72, 23);
    g.fillRect (floppyRect.getRight() - 62, floppyRect.getBottom() - 20, 38, 11);
    if (pal.isManualPrint)
    {
        g.setColour (pal.plate);
        g.fillRect (floppyRect.getX() + 16, floppyRect.getY() + 28, floppyRect.getWidth() - 32, 3);
        g.fillRect (floppyRect.getCentreX() - 34, floppyRect.getY() + 20, 68, 19);
        g.fillRect (floppyRect.getRight() - 60, floppyRect.getBottom() - 18, 34, 7);
    }

    // ---- Center: 40x8 / 240x64 Backlit Graphic LCD ----
    const juce::Colour s1kScreenBg  = pal.isManualPrint ? juce::Colour (0xfff2f1ec) : juce::Colour (0xff153d7a);
    const juce::Colour s1kScreenOff = pal.isManualPrint ? juce::Colour (0xffe6e5df) : juce::Colour (0xff0c1930);
    const juce::Colour s1kInk       = pal.isManualPrint ? juce::Colour (0xff141414) : juce::Colour (0xffeaf4ff);

    g.setColour (pal.lcdBezel);
    g.fillRect (s1kLcdRect);
    g.setColour (pal.ink);
    g.drawRect (s1kLcdRect, 2);

    auto scr = s1kLcdRect.reduced (12, 10);
    g.setColour (isOn ? s1kScreenBg : s1kScreenOff);
    g.fillRect (scr);
    g.setColour (pal.isManualPrint ? pal.ink : juce::Colour (0xff2d62b3));
    g.drawRect (scr, 1);

    // Softkey legends per mode (F1..F8)
    std::array<const char*, 8> fLabels { "KGRP", "SPAN", "FILT", "ENV-1", "ENV2", "SMP1", "OUT", "PTCH" };
    if (activeMode == Mode::EditSample)
        fLabels = { "SLCT", "TRIM", "LOOP", "REV", "TIME", "RATE", "LOAD", "PLAY" };
    else if (activeMode == Mode::Disk)
        fLabels = { "LOAD", "SAVE", "VOL-", "VOL+", "CLR", "HDSK", "S900", "INFO" };
    else if (activeMode == Mode::Play)
        fLabels = { "SLCT", "RNUM", "RESP", "DEL", "DISK", "VOL-", "VOL+", "PLAY" };
    else if (activeMode == Mode::Midi)
        fLabels = { "OMNI", "BEND", "POLY", "VELF", "VELL", "TEST", "DUMP", "SCSI" };

    if (isOn)
    {
        const float alpha = pal.isManualPrint ? 1.0f : juce::jlimit (0.45f, 1.0f, 0.45f + 0.55f * lcdContrast);
        const auto inkCol = s1kInk.withAlpha (alpha);

        // Top inverted LCD header row
        auto topRow = scr.removeFromTop (20);
        g.setColour (inkCol);
        g.fillRect (topRow);
        g.setColour (s1kScreenBg);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 11.5f, juce::Font::bold));
        const juce::String pName = processor.getPatchName().isNotEmpty() ? processor.getPatchName().toUpperCase().substring (0, 12) : "PLACEHOLDER";
        const juce::String kgStr = editAllScope ? "ALL " : ("KG" + fmtUnsigned2 (selectedKeygroup + 1));
        g.drawText (" S1000 " + pName.paddedRight (' ', 12) + "  " + kgStr + "  18dB LPF  "
                    + juce::String (processor.getActiveVoices()) + "/16V",
                    topRow.reduced (4, 0), juce::Justification::centredLeft, false);

        // Bottom F1..F8 legend row inside graphic LCD
        auto botRow = scr.removeFromBottom (18);
        const int fw = botRow.getWidth() / 8;
        for (int i = 0; i < 8; ++i)
        {
            juce::Rectangle<int> cell (botRow.getX() + i * fw + 2, botRow.getY() + 1, fw - 4, botRow.getHeight() - 2);
            const bool activeF = (i == s1kSubPage);
            if (activeF)
            {
                g.setColour (inkCol);
                g.fillRect (cell);
                g.setColour (s1kScreenBg);
            }
            else
            {
                g.setColour (inkCol);
                g.drawRect (cell, 1);
            }
            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.5f, juce::Font::bold));
            g.drawText (fLabels[static_cast<size_t> (i)], cell, juce::Justification::centred);
        }

        // Middle 240x64 graphic canvas!
        auto canvas = scr.reduced (8, 6);
        g.setColour (inkCol);
        const auto kg = processor.getActiveKeygroupSnapshot (selectedKeygroup);

        if (activeMode == Mode::EditSample)
        {
            // Real live sample waveform plot!
            std::vector<float> peaks;
            processor.getActiveSampleWaveform (selectedKeygroup, peaks, 120);
            auto waveArea = canvas.withTrimmedTop (16);
            g.drawRect (waveArea, 1);
            const float midY = waveArea.getCentreY();
            g.drawHorizontalLine (static_cast<int> (midY), static_cast<float> (waveArea.getX()), static_cast<float> (waveArea.getRight()));
            const float stepX = static_cast<float> (waveArea.getWidth() - 4) / static_cast<float> (peaks.size());
            const float halfH = static_cast<float> (waveArea.getHeight()) * 0.44f;
            for (size_t i = 0; i < peaks.size(); ++i)
            {
                const float x = static_cast<float> (waveArea.getX() + 2) + static_cast<float> (i) * stepX;
                const float h = peaks[i] * halfH;
                g.drawVerticalLine (static_cast<int> (x), midY - h, midY + h);
            }
            // Live TRIM (F2) or LOOP (F3) markers on graphic waveform
            if (s1kSubPage == 1)
            {
                const int xS = waveArea.getX() + (waveArea.getWidth() * sampleStartPct) / 100;
                const int xE = waveArea.getX() + (waveArea.getWidth() * sampleEndPct) / 100;
                g.drawVerticalLine (xS, static_cast<float> (waveArea.getY()), static_cast<float> (waveArea.getBottom()));
                g.drawVerticalLine (xE, static_cast<float> (waveArea.getY()), static_cast<float> (waveArea.getBottom()));
            }
            else if (s1kSubPage == 2 && kg.sound != nullptr && kg.sound->loops && ! kg.sound->audio.empty())
            {
                const int n = static_cast<int> (kg.sound->audio.size());
                const int xL0 = waveArea.getX() + (waveArea.getWidth() * kg.sound->loopFrom) / n;
                const int xL1 = waveArea.getX() + (waveArea.getWidth() * kg.sound->loopTo) / n;
                g.drawVerticalLine (xL0, static_cast<float> (waveArea.getY()), static_cast<float> (waveArea.getBottom()));
                g.drawVerticalLine (xL1, static_cast<float> (waveArea.getY()), static_cast<float> (waveArea.getBottom()));
            }
            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 10.5f, juce::Font::bold));
            juce::String sInfo;
            if (s1kSubPage == 4)
                sInfo = "TIME: " + juce::String (stretchPct) + "% " + (stretchIntell ? "INTELL" : "CYCLIC")
                      + " CYC:" + juce::String (stretchCycle) + " W:" + juce::String (stretchWidth) + " (ENT=GO)";
            else if (s1kSubPage == 1)
                sInfo = "TRIM: START " + juce::String (sampleStartPct) + "%  END " + juce::String (sampleEndPct) + "% (ENT=CUT)";
            else if (s1kSubPage == 2)
                sInfo = "LOOP: START " + juce::String (loopStartPct) + "%  LEN " + juce::String (loopLenPct) + "% (ENT=FIND)";
            else if (s1kSubPage == 5)
                sInfo = "RATE RESAMPLE: " + juce::String (resamplePreset == 0 ? "1/2 BW" : (resamplePreset == 1 ? "2/3" : "3/4")) + " (ENT=GO)";
            else
                sInfo = kg.sound != nullptr
                          ? ("SAMPLE: " + juce::String (kg.sound->name).toUpperCase()
                             + "  " + juce::String (kg.sound->sourceRate) + "Hz  "
                             + juce::String (static_cast<int> (kg.sound->audio.size())) + "f"
                             + (kg.sound->audioR.empty() ? " MONO" : " STEREO"))
                          : "NO SAMPLE LOADED (PRESS F7 LOAD)";
            g.drawText (sInfo, canvas.removeFromTop (14), juce::Justification::centredLeft, false);
        }
        else if (activeMode == Mode::EditProgram && (activePage == 9 || activePage == 10))
        {
            // Real graphic ADSR envelope plot (ENV-1 or ENV2)!
            const bool isVcf = (activePage == 9);
            const float a = static_cast<float> (isVcf ? kg.vcfAttack  : kg.vcaAttack)  / 99.0f;
            const float d = static_cast<float> (isVcf ? kg.vcfDecay   : kg.vcaDecay)   / 99.0f;
            const float s = static_cast<float> (isVcf ? kg.vcfSustain : kg.vcaSustain) / 99.0f;
            const float r = static_cast<float> (isVcf ? kg.vcfRelease : kg.vcaRelease) / 99.0f;

            auto plot = canvas.withTrimmedTop (18).withTrimmedRight (160);
            g.drawRect (plot, 1);
            const float x0 = static_cast<float> (plot.getX() + 6);
            const float yBot = static_cast<float> (plot.getBottom() - 6);
            const float yTop = static_cast<float> (plot.getY() + 6);
            const float w = static_cast<float> (plot.getWidth() - 12);
            const float x1 = x0 + w * (0.05f + 0.25f * a);
            const float x2 = x1 + w * (0.05f + 0.25f * d);
            const float x3 = x2 + w * 0.18f;
            const float x4 = x3 + w * (0.05f + 0.22f * r);
            const float ySus = yBot - (yBot - yTop) * s;

            juce::Path envPath;
            envPath.startNewSubPath (x0, yBot);
            envPath.lineTo (x1, yTop);
            envPath.lineTo (x2, ySus);
            envPath.lineTo (x3, ySus);
            envPath.lineTo (x4, yBot);
            g.strokePath (envPath, juce::PathStrokeType (2.0f));

            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 11.0f, juce::Font::bold));
            g.drawText (isVcf ? "ENV2 (FILTER / PITCH)" : "ENV-1 (AMPLITUDE ADSR)", canvas.removeFromTop (15), juce::Justification::centredLeft);
            auto side = canvas.removeFromRight (150);
            g.drawText ("ATT: " + fmtUnsigned2 (isVcf ? kg.vcfAttack  : kg.vcaAttack),  side.removeFromTop (18), juce::Justification::centredLeft);
            g.drawText ("DEC: " + fmtUnsigned2 (isVcf ? kg.vcfDecay   : kg.vcaDecay),   side.removeFromTop (18), juce::Justification::centredLeft);
            g.drawText ("SUS: " + fmtUnsigned2 (isVcf ? kg.vcfSustain : kg.vcaSustain), side.removeFromTop (18), juce::Justification::centredLeft);
            g.drawText ("REL: " + fmtUnsigned2 (isVcf ? kg.vcfRelease : kg.vcaRelease), side.removeFromTop (18), juce::Justification::centredLeft);
        }
        else if (activeMode == Mode::Disk)
        {
            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 11.5f, juce::Font::bold));
            g.drawText ("DISK / SCSI / CD-ROM VOLUME BROWSER", canvas.removeFromTop (18), juce::Justification::centredLeft);
            g.drawText ("ACTIVE VOL: " + processor.getS1000VolumeLabel(), canvas.removeFromTop (18), juce::Justification::centredLeft);
            g.drawText ("PROGRAM:    " + pName + "  (" + juce::String (processor.getActiveKeygroupCount()) + " KGs)", canvas.removeFromTop (18), juce::Justification::centredLeft);
            g.drawText ("F1:LOAD ISO/IMG/JSON  F2:SAVE IR v2  F3/F4:VOL", canvas.removeFromTop (18), juce::Justification::centredLeft);
        }
        else
        {
            // Graphic Keyspan & Filter/Loudness summary
            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 11.5f, juce::Font::bold));
            g.drawText (lcdLine1, canvas.removeFromTop (18), juce::Justification::centredLeft, false);
            g.drawText (lcdLine2, canvas.removeFromTop (18), juce::Justification::centredLeft, false);

            // Keyspan bar (0..127)
            auto kbBar = canvas.removeFromTop (24).reduced (0, 4);
            g.drawRect (kbBar, 1);
            const int xLo = kbBar.getX() + (kbBar.getWidth() * kg.lowKey) / 127;
            const int xHi = kbBar.getX() + (kbBar.getWidth() * std::max (kg.lowKey + 1, kg.highKey)) / 127;
            g.fillRect (xLo, kbBar.getY() + 2, std::max (4, xHi - xLo), kbBar.getHeight() - 4);

            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 10.5f, juce::Font::plain));
            g.drawText ("SPAN: " + midiNoteName (kg.lowKey) + "-" + midiNoteName (kg.highKey)
                        + "  VEL: " + fmtUnsigned3 (kg.velocityFrom) + "-" + fmtUnsigned3 (kg.velocityTo)
                        + "  VXFADE: " + (kg.velocityCrossfade ? "ON" : "OFF"),
                        canvas.removeFromTop (18), juce::Justification::centredLeft, false);
            g.drawText ("DOUBLE-CLICK GREYSPACE TO FLIP TO REAR PARAMETER PANEL",
                        canvas.removeFromTop (16), juce::Justification::centredLeft, false);
        }
    }

    // ---- 8 Physical F1..F8 Softkey Buttons ----
    for (int i = 0; i < 8; ++i)
    {
        const auto& r = s1kSoftkeyRects[static_cast<size_t> (i)];
        g.setColour (pal.modeCap);
        g.fillRect (r);
        g.setColour (pal.ink);
        g.drawRect (r, (i == s1kSubPage && isOn) ? 2 : 1);
        g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        g.drawText ("F" + juce::String (i + 1), r, juce::Justification::centred);
    }

    // ---- 8 Authentic S1000 Mode Buttons (per v2.0 Operator's Manual) ----
    static const struct { Mode m; const char* l1; const char* l2; bool dim; } s1kModes[8] = {
        { Mode::Play,        "SELECT", "PROG",   false },
        { Mode::EditSample,  "EDIT",   "SAMPLE", false },
        { Mode::EditProgram, "EDIT",   "PROG",   false },
        { Mode::Midi,        "MIDI",   "",       false },
        { Mode::Disk,        "DISK",   "",       false },
        { Mode::MasterTune,  "MASTER", "TUNE",   false },
        { Mode::Utility,     "DRUM",   "",       true  },
        { Mode::Utility,     "OPTION", "",       true  }
    };
    for (int i = 0; i < 8; ++i)
    {
        const auto& r = s1kModeRects[static_cast<size_t> (i)];
        const bool act = isOn && ! s1kModes[i].dim && (s1kModes[i].m == activeMode);
        juce::Rectangle<int> led (r.getCentreX() - 7, r.getY() - 9, 14, 4);
        g.setColour (act ? pal.ledOn : pal.ledOff);
        g.fillRect (led);
        g.setColour (pal.ink);
        g.drawRect (led, 1);

        g.setColour (pal.modeCap);
        g.fillRect (r);
        g.setColour (pal.ink);
        g.drawRect (r, act ? 2 : 1);
        g.setColour (s1kModes[i].dim ? pal.inkMuted : pal.ink);
        g.setFont (juce::FontOptions (8.2f, juce::Font::bold));
        if (s1kModes[i].l2[0] != '\0')
        {
            g.drawText (s1kModes[i].l1, r.withHeight (15), juce::Justification::centred);
            g.drawText (s1kModes[i].l2, r.withY (r.getY() + 14).withHeight (15), juce::Justification::centred);
        }
        else
        {
            g.drawText (s1kModes[i].l1, r, juce::Justification::centred);
        }
    }

    // ---- Right Column: Dual Flat Rotary Wheels (CURSOR & DATA) + Knobs + ENT/PLAY ----
    auto drawWheel = [&] (juce::Rectangle<int> r, const char* title, float angle)
    {
        g.setColour (pal.ink);
        g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        g.drawText (title, r.getX(), r.getY() - 16, r.getWidth(), 13, juce::Justification::centred);
        const auto rf = r.toFloat();
        g.setColour (pal.isManualPrint ? pal.plate : pal.ink);
        g.fillEllipse (rf);
        g.setColour (pal.ink);
        g.drawEllipse (rf, 2.0f);
        const auto in = rf.reduced (5.0f);
        g.setColour (pal.wheelFill);
        g.fillEllipse (in);
        g.setColour (pal.ink);
        g.drawEllipse (in, 1.2f);
        const float rad = in.getWidth() * 0.28f;
        const float dx = in.getCentreX() + std::cos (angle) * rad;
        const float dy = in.getCentreY() + std::sin (angle) * rad;
        g.setColour (pal.wheelDimple);
        g.fillEllipse (dx - 9.0f, dy - 9.0f, 18.0f, 18.0f);
        g.setColour (pal.ink);
        g.drawEllipse (dx - 9.0f, dy - 9.0f, 18.0f, 18.0f, 1.2f);
    };

    drawWheel (s1kCursorWheelRect, "CURSOR", -1.2f + selectedParamIdx * 0.55f);
    drawWheel (s1kDataWheelRect,   "DATA",   jogAngle);

    // Flat REC LEVEL, MONITOR, MAIN VOLUME knobs (reuse same coordinates on right side!)
    const float recNorm = processor.getRecInputLevel();
    const float monNorm = processor.getMonitorLevel();
    const float outNorm = processor.parameters.getRawParameterValue ("gain") != nullptr
                            ? juce::jlimit (0.0f, 1.0f, processor.parameters.getRawParameterValue ("gain")->load() * 0.5f)
                            : 0.35f;
    drawFlatKnob (g, pal, recKnobRect.getCentre().toFloat(), 19.0f, recNorm, pal.knobRecBar, "REC LEVEL", "", true);
    drawFlatKnob (g, pal, monKnobRect.getCentre().toFloat(), 19.0f, monNorm, pal.knobMonBar, "MONITOR",   "", true);
    drawFlatKnob (g, pal, outKnobRect.getCentre().toFloat(), 19.0f, outNorm, pal.knobOutBar, "MAIN VOL",  "STEREO", true);

    // ENT / PLAY audition key
    g.setColour (previewNote >= 0 ? pal.ink : pal.keypadNavCap);
    g.fillRect (s1kEntRect);
    g.setColour (pal.ink);
    g.drawRect (s1kEntRect, 1);
    g.setColour (pal.isManualPrint ? pal.ink : juce::Colours::white);
    if (previewNote >= 0 && pal.isManualPrint) g.setColour (pal.plate);
    g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    g.drawText ("ENT / PLAY", s1kEntRect, juce::Justification::centred);
}

void VirtualS950Editor::handleS1000Softkey (int fIdx)
{
    s1kSubPage = fIdx;
    if (activeMode == Mode::EditProgram)
    {
        if      (fIdx == 0) selectModeAndPage (Mode::EditProgram, 3);  // KGRP
        else if (fIdx == 1) selectModeAndPage (Mode::EditProgram, 5);  // SPAN
        else if (fIdx == 2) selectModeAndPage (Mode::EditProgram, 6);  // FILT
        else if (fIdx == 3) selectModeAndPage (Mode::EditProgram, 10); // ENV-1
        else if (fIdx == 4) selectModeAndPage (Mode::EditProgram, 9);  // ENV2
        else if (fIdx == 5) selectModeAndPage (Mode::EditProgram, 4);  // SMP1 / VXFADE
        else if (fIdx == 6) selectModeAndPage (Mode::EditProgram, 17); // OUT / PAN LFO2
        else if (fIdx == 7) selectModeAndPage (Mode::EditProgram, 13); // PTCH / LFO1
    }
    else if (activeMode == Mode::EditSample)
    {
        if      (fIdx == 0) selectModeAndPage (Mode::EditSample, 3);  // SLCT / PARA
        else if (fIdx == 1) selectModeAndPage (Mode::EditSample, 6);  // TRIM
        else if (fIdx == 2) selectModeAndPage (Mode::EditSample, 8);  // LOOP
        else if (fIdx == 3)
        {
            selectModeAndPage (Mode::EditSample, 5);                  // REV (immediate execute)
            executeActiveSampleAction();
        }
        else if (fIdx == 4) selectModeAndPage (Mode::EditSample, 14); // TIME (CYCLIC/INTELL)
        else if (fIdx == 5) selectModeAndPage (Mode::EditSample, 10); // RATE (Resample)
        else if (fIdx == 6) triggerDiskLoad();
        else if (fIdx == 7)
        {
            const auto kg = processor.getActiveKeygroupSnapshot (selectedKeygroup);
            previewNote = (kg.lowKey <= kg.highKey && kg.lowKey > 0) ? kg.lowKey : processor.getMidiTestKey();
            processor.triggerPreviewNote (previewNote, processor.getMidiTestVel());
        }
    }
    else if (activeMode == Mode::Disk)
    {
        if (fIdx == 0)      triggerDiskLoad();
        else if (fIdx == 1) triggerDiskSaveJson();
        else if (fIdx == 2) { processor.stepS1000Volume (-1); updateLcdText(); repaint(); }
        else if (fIdx == 3) { processor.stepS1000Volume (+1); updateLcdText(); repaint(); }
        else if (fIdx == 4) triggerDiskClear();
        else repaint();
    }
    else if (activeMode == Mode::Play)
    {
        if (fIdx == 4)      triggerDiskLoad();
        else if (fIdx == 5) { processor.stepS1000Volume (-1); updateLcdText(); repaint(); }
        else if (fIdx == 6) { processor.stepS1000Volume (+1); updateLcdText(); repaint(); }
        else if (fIdx == 7)
        {
            const auto kg = processor.getActiveKeygroupSnapshot (selectedKeygroup);
            previewNote = (kg.lowKey <= kg.highKey && kg.lowKey > 0) ? kg.lowKey : processor.getMidiTestKey();
            processor.triggerPreviewNote (previewNote, processor.getMidiTestVel());
        }
        else
        {
            rebuildPageParams();
            updateLcdText();
            resized();
            repaint();
        }
    }
    else if (activeMode == Mode::Midi)
    {
        if (fIdx == 5)
        {
            previewNote = processor.getMidiTestKey();
            processor.triggerPreviewNote (previewNote, processor.getMidiTestVel());
        }
        else
        {
            selectModeAndPage (Mode::Midi, juce::jlimit (1, 4, fIdx + 1));
        }
    }
}

void VirtualS950Editor::drawBackPanel (juce::Graphics& g, const Palette& pal, juce::Rectangle<int> area)
{
    const int oy = area.getY();

    // Flat rear chassis in matching V1 Hardware or V2 Manual Print aesthetic
    g.setColour (pal.isManualPrint ? pal.plate : juce::Colour (0xffc8cbc5));
    g.fillRect (area);
    g.setColour (pal.ink);
    g.drawRect (area.reduced (1, 1), 2);

    if (pal.isManualPrint)
    {
        g.drawVerticalLine (16, static_cast<float> (area.getY()), static_cast<float> (area.getBottom()));
        g.drawVerticalLine (area.getWidth() - 16, static_cast<float> (area.getY()), static_cast<float> (area.getBottom()));
    }

    // Rear panel header
    g.setColour (pal.ink);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText ("AKAI S950  ·  REAR PARAMETER & KEYGROUP PANEL", 40, oy + 18, 460, 18, juce::Justification::centredLeft);

    g.setColour (pal.inkMuted);
    g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
    g.drawText ("DOUBLE-CLICK EMPTY GREYSPACE TO FLIP BACK TO FRONT FACEPLATE", 560, oy + 20, 600, 14, juce::Justification::centredRight);

    // Compact mirrored LCD status line so you always know which mode/page you are editing on the back
    juce::Rectangle<int> miniLcd (40, oy + 44, 1120, 30);
    g.setColour (pal.lcdScreen);
    g.fillRect (miniLcd);
    g.setColour (pal.ink);
    g.drawRect (miniLcd, 1);
    if (processor.isPoweredOn())
    {
        g.setColour (pal.lcdText);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.5f, juce::Font::bold));
        g.drawText (lcdLine1 + "   |   " + lcdLine2, miniLcd.reduced (10, 0), juce::Justification::centredLeft, false);
    }

    // Keygroup strip (ALL + KG01..KGN)
    for (size_t i = 0; i < kgPadRects.size(); ++i)
    {
        const auto& r = kgPadRects[i];
        const bool isAll = (i == 0);
        const int  kgIdx = static_cast<int> (i) - 1;
        const bool sel   = isAll ? editAllScope : (! editAllScope && selectedKeygroup == kgIdx);
        const bool hit   = (! isAll) && processor.getKeygroupActivity (kgIdx).sounding;

        g.setColour (sel ? pal.ink : (hit ? pal.barFill : pal.plate));
        g.fillRect (r);
        g.setColour (pal.ink);
        g.drawRect (r, 1);

        g.setColour ((sel || hit) ? pal.plate : pal.ink);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText (isAll ? "ALL" : ("KG" + fmtUnsigned2 (kgIdx + 1)), r, juce::Justification::centred);
    }

    // Active page controls (completely flat bars or flat DISK buttons)
    if (activeMode == Mode::Disk)
    {
        static const char* labels[3] = {
            "DISK 02: LOAD JSON / WAV / S950 DISK",
            "DISK 05: SAVE IR v2 JSON",
            "DISK 08: CLEAR / RESET PROGRAM"
        };
        for (size_t i = 0; i < 3; ++i)
        {
            const auto& r = diskActionRects[i];
            g.setColour (pal.plate);
            g.fillRect (r);
            g.setColour (pal.ink);
            g.drawRect (r, 1);
            g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
            g.drawText (labels[i], r, juce::Justification::centred);
        }
    }
    else if (pageParams.empty())
    {
        g.setColour (pal.inkMuted);
        g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        g.drawText (activeMode == Mode::Utility
                        ? "UTILITY (ME35T EXTERNAL TRIGGER) IS OMITTED BY DESIGN — FLIP TO FRONT AND SELECT EDIT PRGRM, PLAY, OR DISK."
                        : "NO DIRECT PARAMETERS ON THIS PAGE — FLIP TO FRONT TO SELECT EDIT PRGRM, PLAY, MIDI, OR DISK.",
                    40, oy + 160, 1120, 36, juce::Justification::centredLeft);
    }
    else
    {
        for (size_t i = 0; i < pageParams.size(); ++i)
        {
            const auto& fp = pageParams[i];
            const bool sel = (static_cast<int> (i) == selectedParamIdx);
            const float norm = static_cast<float> ((fp.value - fp.minV) / juce::jmax (1e-6, fp.maxV - fp.minV));

            g.setColour (pal.plate);
            g.fillRect (fp.bounds);

            const int fillW = static_cast<int> (std::llround (fp.bounds.getWidth() * juce::jlimit (0.0f, 1.0f, norm)));
            g.setColour (pal.isManualPrint ? juce::Colour (0xffdcdbd5) : pal.barFill.withAlpha (0.35f));
            g.fillRect (fp.bounds.getX(), fp.bounds.getY(), fillW, fp.bounds.getHeight());

            g.setColour (pal.ink);
            g.drawRect (fp.bounds, sel ? 2 : 1);

            g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
            g.drawText (fp.name, fp.bounds.reduced (12, 0), juce::Justification::centredLeft);

            const juce::String valStr = fp.isBool
                                          ? (fp.value >= 0.5 ? "ON" : "OFF")
                                          : (fp.maxV <= 2.5
                                               ? juce::String (fp.value, 2)
                                               : (fp.minV < 0.0 ? fmtSigned2 (static_cast<int> (std::llround (fp.value)))
                                                                : fmtUnsigned2 (static_cast<int> (std::llround (fp.value)))));
            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.5f, juce::Font::bold));
            g.drawText (valStr, fp.bounds.reduced (12, 0), juce::Justification::centredRight);
        }
    }

    // Rear hardware specification footer
    g.setColour (pal.ink);
    g.drawHorizontalLine (area.getBottom() - 36, 40.0f, 1160.0f);
    const auto kg = processor.getActiveKeygroupSnapshot (selectedKeygroup);
    const juce::String sampInfo = kg.sound != nullptr
                                    ? ("SAMPLE: " + juce::String (kg.sound->name).toUpperCase()
                                       + " (" + juce::String (kg.sound->sourceRate) + " Hz, "
                                       + juce::String (static_cast<int> (kg.sound->audio.size())) + " frames)")
                                    : "SAMPLE: NONE";
    const juce::String hwInfo = isS1000Model()
                                  ? "AKAI S1000 · 16-BIT STEREO · 18dB/OCT DIGITAL LPF · 16 VOICES"
                                  : "AKAI S950 · 12-BIT MONO · 36dB/OCT MF6 LPF · 8 VOICES";
    g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
    g.drawText (sampInfo, 40, area.getBottom() - 28, 560, 18, juce::Justification::centredLeft);
    g.drawText (hwInfo,  600, area.getBottom() - 28, 560, 18, juce::Justification::centredRight);
}

bool VirtualS950Editor::isPointOnFrontControl (juce::Point<int> pt) const
{
    if (pt.y < 32) return true;
    if (powerRect.contains (pt) || contrastRect.contains (pt) || floppyRect.contains (pt))
        return true;
    if (recKnobRect.contains (pt) || monKnobRect.contains (pt) || outKnobRect.contains (pt))
        return true;

    if (isS1000Model())
    {
        if (s1kLcdRect.contains (pt) || s1kCursorWheelRect.contains (pt)
            || s1kDataWheelRect.contains (pt) || s1kEntRect.contains (pt))
            return true;
        for (const auto& r : s1kSoftkeyRects) if (r.contains (pt)) return true;
        for (const auto& r : s1kModeRects)    if (r.contains (pt)) return true;
        return false;
    }

    if (lcdRect.contains (pt) || jogRect.contains (pt))
        return true;
    if (micJackRect.contains (pt) || lineJackRect.contains (pt) || trigJackRect.contains (pt))
        return true;
    for (const auto& mk : modeKeys)
        if (mk.bounds.contains (pt)) return true;
    for (const auto& r : chartRows)
        if (r.label[0] != '\0' && r.bounds.contains (pt)) return true;
    for (const auto& kb : keypadBtns)
        if (kb.bounds.contains (pt)) return true;
    return false;
}

bool VirtualS950Editor::isPointOnBackControl (juce::Point<int> pt) const
{
    if (pt.y < 32) return true;
    for (const auto& r : kgPadRects)
        if (r.contains (pt)) return true;
    if (activeMode == Mode::Disk)
        for (const auto& r : diskActionRects)
            if (r.contains (pt)) return true;
    for (const auto& fp : pageParams)
        if (fp.bounds.contains (pt)) return true;
    return false;
}

void VirtualS950Editor::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto pt = e.getPosition();
    if (pt.y < 32) return;

    const bool onControl = showingBack ? isPointOnBackControl (pt) : isPointOnFrontControl (pt);
    if (! onControl)
    {
        showingBack = ! showingBack;
        repaint();
    }
}

void VirtualS950Editor::mouseDown (const juce::MouseEvent& e)
{
    const auto pt = e.getPosition();

    // Top bar model, theme & Front/Back flip switches
    if (modelS950Rect.contains (pt))  { processor.setActiveModelName ("s950");  rebuildPageParams(); updateLcdText(); repaint(); return; }
    if (modelS1000Rect.contains (pt)) { processor.setActiveModelName ("s1000"); rebuildPageParams(); updateLcdText(); repaint(); return; }
    if (themeV1Rect.contains (pt))    { theme = Theme::V1FlatHardware; repaint(); return; }
    if (themeV2Rect.contains (pt))    { theme = Theme::V2ManualPrint;  repaint(); return; }
    if (flipPillRect.contains (pt))   { showingBack = ! showingBack; repaint(); return; }

    // Back panel interactions
    if (showingBack)
    {
        if (! processor.isPoweredOn()) return;

        for (size_t i = 0; i < kgPadRects.size(); ++i)
        {
            if (kgPadRects[i].contains (pt))
            {
                editAllScope = (i == 0);
                if (i > 0) selectedKeygroup = static_cast<int> (i) - 1;
                syncParamsFromProcessor();
                updateLcdText();
                repaint();
                return;
            }
        }

        if (activeMode == Mode::Disk)
        {
            if (diskActionRects[0].contains (pt)) { triggerDiskLoad(); return; }
            if (diskActionRects[1].contains (pt)) { triggerDiskSaveJson(); return; }
            if (diskActionRects[2].contains (pt)) { triggerDiskClear(); return; }
        }

        for (size_t i = 0; i < pageParams.size(); ++i)
        {
            if (pageParams[i].bounds.contains (pt))
            {
                selectedParamIdx = static_cast<int> (i);
                dragTarget       = DragTarget::ParamBar;
                dragParamIndex   = static_cast<int> (i);
                const double norm = juce::jlimit (0.0, 1.0, static_cast<double> (pt.x - pageParams[i].bounds.getX()) / juce::jmax (1, pageParams[i].bounds.getWidth()));
                setParamValue (i, pageParams[i].minV + norm * (pageParams[i].maxV - pageParams[i].minV));
                return;
            }
        }
        return;
    }

    // Front panel interactions
    // Hardware POWER switch -> bypasses/silences unit and shuts off LCD & LEDs
    if (powerRect.contains (pt))
    {
        processor.setPoweredOn (! processor.isPoweredOn());
        repaint();
        return;
    }

    // Ignore front-panel interactions while powered OFF
    if (! processor.isPoweredOn())
        return;

    // Floppy Drive -> DISK Load!
    if (floppyRect.contains (pt)) { triggerDiskLoad(); return; }

    // S1000 front-panel controls (F1..F8 softkeys, 8 mode keys, CURSOR/DATA wheels, ENT/PLAY)
    if (isS1000Model())
    {
        for (int i = 0; i < 8; ++i)
        {
            if (s1kSoftkeyRects[static_cast<size_t> (i)].contains (pt))
            {
                handleS1000Softkey (i);
                return;
            }
        }

        static const Mode s1kModeMap[8] = {
            Mode::Play, Mode::EditSample, Mode::EditProgram, Mode::Midi,
            Mode::Disk, Mode::MasterTune, Mode::Utility,     Mode::Utility
        };
        for (int i = 0; i < 8; ++i)
        {
            if (s1kModeRects[static_cast<size_t> (i)].contains (pt))
            {
                s1kSubPage = 0;
                const Mode m = s1kModeMap[i];
                selectModeAndPage (m, m == Mode::EditProgram ? 6 : (m == Mode::Disk ? 2 : 1));
                return;
            }
        }

        if (s1kEntRect.contains (pt))
        {
            if (activeMode == Mode::EditSample
                && (activePage == 5 || activePage == 6 || activePage == 7 || activePage == 8 || activePage == 9 || activePage == 10 || activePage == 14))
            {
                executeActiveSampleAction();
                return;
            }
            const auto kg = processor.getActiveKeygroupSnapshot (selectedKeygroup);
            previewNote = (kg.lowKey <= kg.highKey && kg.lowKey > 0) ? kg.lowKey : processor.getMidiTestKey();
            processor.triggerPreviewNote (previewNote, processor.getMidiTestVel());
            repaint();
            return;
        }

        if (s1kCursorWheelRect.contains (pt) && ! pageParams.empty())
        {
            selectedParamIdx = (selectedParamIdx + 1) % static_cast<int> (pageParams.size());
            repaint();
            return;
        }

        dragStartY = static_cast<float> (pt.y);
        if (s1kDataWheelRect.contains (pt)) { dragTarget = DragTarget::JogWheel; jogAccum = 0.0f; return; }
        if (contrastRect.contains (pt))     { dragTarget = DragTarget::ContrastKnob; dragStartVal = lcdContrast; return; }
        if (recKnobRect.contains (pt))      { dragTarget = DragTarget::RecKnob;      dragStartVal = processor.getRecInputLevel(); return; }
        if (monKnobRect.contains (pt))      { dragTarget = DragTarget::MonKnob;      dragStartVal = processor.getMonitorLevel(); return; }
        if (outKnobRect.contains (pt))
        {
            dragTarget   = DragTarget::OutKnob;
            dragStartVal = processor.parameters.getRawParameterValue ("gain") != nullptr
                             ? static_cast<double> (processor.parameters.getRawParameterValue ("gain")->load())
                             : 0.7;
            return;
        }
        return;
    }

    // REC/PB Trigger jack -> Audition!
    if (trigJackRect.contains (pt))
    {
        const auto kg = processor.getActiveKeygroupSnapshot (selectedKeygroup);
        previewNote = (kg.lowKey <= kg.highKey && kg.lowKey > 0) ? kg.lowKey : processor.getMidiTestKey();
        processor.triggerPreviewNote (previewNote, processor.getMidiTestVel());
        repaint();
        return;
    }

    // 8 Mode Buttons
    for (const auto& mk : modeKeys)
    {
        if (mk.bounds.contains (pt))
        {
            int defPage = 1;
            if (mk.mode == Mode::EditProgram) defPage = 6;
            if (mk.mode == Mode::Disk)        defPage = 2;
            selectModeAndPage (mk.mode, defPage);
            return;
        }
    }

    // 3-Column Printed Chart
    for (const auto& row : chartRows)
    {
        if (row.label[0] != '\0' && row.bounds.contains (pt))
        {
            selectModeAndPage (row.mode, row.page);
            if (row.mode == Mode::Disk && row.page == 2) triggerDiskLoad();
            if (row.mode == Mode::Disk && row.page == 5) triggerDiskSaveJson();
            if (row.mode == Mode::Disk && row.page == 8) triggerDiskClear();
            return;
        }
    }

    // Keypad buttons
    for (const auto& kb : keypadBtns)
    {
        if (kb.bounds.contains (pt))
        {
            if (kb.id == 10 && ! pageParams.empty())
                setParamValue (static_cast<size_t> (selectedParamIdx), pageParams[static_cast<size_t> (selectedParamIdx)].value + 1.0);
            else if (kb.id == 11 && ! pageParams.empty())
                setParamValue (static_cast<size_t> (selectedParamIdx), pageParams[static_cast<size_t> (selectedParamIdx)].value - 1.0);
            else if (kb.id == 12 && ! pageParams.empty())
            {
                selectedParamIdx = (selectedParamIdx - 1 + static_cast<int> (pageParams.size())) % static_cast<int> (pageParams.size());
                repaint();
            }
            else if (kb.id == 13 && ! pageParams.empty())
            {
                selectedParamIdx = (selectedParamIdx + 1) % static_cast<int> (pageParams.size());
                repaint();
            }
            else if (kb.id == 14) stepPage (-1);
            else if (kb.id == 15) stepPage (+1);
            else if (kb.id == 16)
            {
                // Authentic S950 SPACE 2-position page bookmark toggle (Manual p. 10)
                if (hasBookmark)
                {
                    const Mode targetMode = bookmarkMode;
                    const int  targetPage = bookmarkPage;
                    selectModeAndPage (targetMode, targetPage);
                }
            }
            else if (kb.id == 17) stepKeygroup (+1);
            else if (kb.id == 18)
            {
                // ENT executes EDIT SAMPLE actions (Reverse, Trim, Auto-Loop, X-Fade, Resample, Timestretch)
                if (activeMode == Mode::EditSample
                    && (activePage == 5 || activePage == 6 || activePage == 7 || activePage == 8 || activePage == 9 || activePage == 10 || activePage == 14))
                {
                    executeActiveSampleAction();
                }
                else
                {
                    const auto kg = processor.getActiveKeygroupSnapshot (selectedKeygroup);
                    previewNote = (activeMode == Mode::Midi)
                                    ? processor.getMidiTestKey()
                                    : ((kg.lowKey <= kg.highKey && kg.lowKey > 0) ? kg.lowKey : processor.getMidiTestKey());
                    processor.triggerPreviewNote (previewNote, processor.getMidiTestVel());
                    repaint();
                }
            }
            else if (kb.id == 19)
            {
                const auto kg = processor.getActiveKeygroupSnapshot (selectedKeygroup);
                previewNote = (activeMode == Mode::Midi)
                                ? processor.getMidiTestKey()
                                : ((kg.lowKey <= kg.highKey && kg.lowKey > 0) ? kg.lowKey : processor.getMidiTestKey());
                processor.triggerPreviewNote (previewNote, processor.getMidiTestVel());
                repaint();
            }
            else if (kb.id >= 0 && kb.id <= 9)
            {
                // Authentic S950 2-digit direct page entry (or program select in PLAY mode)
                if (activeMode == Mode::Play)
                {
                    const int nProgs = processor.getProgramNames().size();
                    if (nProgs > 0)
                    {
                        const int idx = juce::jlimit (0, nProgs - 1, kb.id > 0 ? kb.id - 1 : 0);
                        processor.selectProgram (idx);
                        syncParamsFromProcessor();
                        updateLcdText();
                        repaint();
                    }
                }
                else
                {
                    int maxP = 17;
                    if      (activeMode == Mode::EditSample) maxP = 14;
                    else if (activeMode == Mode::Disk)       maxP = 12;
                    else if (activeMode == Mode::Midi)       maxP = 5;

                    if (pendingPageDigit >= 0 && pendingPageTicks > 0)
                    {
                        const int twoDigit = pendingPageDigit * 10 + kb.id;
                        pendingPageDigit = -1;
                        pendingPageTicks = 0;
                        if (twoDigit >= 1 && twoDigit <= maxP)
                            selectModeAndPage (activeMode, twoDigit);
                    }
                    else
                    {
                        pendingPageDigit = kb.id;
                        pendingPageTicks = 36; // ~1.5s window for second digit
                        if (kb.id >= 1 && kb.id <= maxP)
                            selectModeAndPage (activeMode, kb.id);
                    }
                }
            }
            return;
        }
    }

    // Draggable flat knobs & CONTROL wheel
    dragStartY = static_cast<float> (pt.y);
    if (jogRect.contains (pt))
    {
        dragTarget = DragTarget::JogWheel;
        jogAccum   = 0.0f;
    }
    else if (contrastRect.contains (pt))
    {
        dragTarget   = DragTarget::ContrastKnob;
        dragStartVal = lcdContrast;
    }
    else if (recKnobRect.contains (pt))
    {
        dragTarget   = DragTarget::RecKnob;
        dragStartVal = processor.getRecInputLevel();
    }
    else if (monKnobRect.contains (pt))
    {
        dragTarget   = DragTarget::MonKnob;
        dragStartVal = processor.getMonitorLevel();
    }
    else if (outKnobRect.contains (pt))
    {
        dragTarget   = DragTarget::OutKnob;
        dragStartVal = processor.parameters.getRawParameterValue ("gain") != nullptr
                         ? static_cast<double> (processor.parameters.getRawParameterValue ("gain")->load())
                         : 0.7;
    }
}

void VirtualS950Editor::mouseDrag (const juce::MouseEvent& e)
{
    if (dragTarget == DragTarget::None) return;
    const float dy = dragStartY - static_cast<float> (e.getPosition().y);

    if (dragTarget == DragTarget::JogWheel)
    {
        dragStartY = static_cast<float> (e.getPosition().y);
        jogAngle  += dy * 0.04f;
        jogAccum  += dy;
        const int steps = static_cast<int> (jogAccum / 5.0f);
        if (steps != 0 && ! pageParams.empty())
        {
            jogAccum -= static_cast<float> (steps) * 5.0f;
            const auto idx = static_cast<size_t> (juce::jlimit (0, static_cast<int> (pageParams.size()) - 1, selectedParamIdx));
            const double stepSz = (pageParams[idx].maxV <= 2.5) ? 0.05 : 1.0;
            setParamValue (idx, pageParams[idx].value + steps * stepSz);
        }
        repaint();
    }
    else if (dragTarget == DragTarget::ContrastKnob)
    {
        lcdContrast = juce::jlimit (0.0f, 1.0f, static_cast<float> (dragStartVal) + dy * 0.006f);
        repaint();
    }
    else if (dragTarget == DragTarget::RecKnob)
    {
        const float lvl = juce::jlimit (0.0f, 1.0f, static_cast<float> (dragStartVal) + dy * 0.006f);
        processor.setRecInputLevel (lvl);
        updateLcdText();
        repaint();
    }
    else if (dragTarget == DragTarget::MonKnob)
    {
        const float lvl = juce::jlimit (0.0f, 1.0f, static_cast<float> (dragStartVal) + dy * 0.006f);
        processor.setMonitorLevel (lvl);
        updateLcdText();
        repaint();
    }
    else if (dragTarget == DragTarget::OutKnob)
    {
        const float gVal = juce::jlimit (0.0f, 2.0f, static_cast<float> (dragStartVal) + dy * 0.01f);
        if (auto* p = processor.parameters.getParameter ("gain"))
            p->setValueNotifyingHost (p->convertTo0to1 (gVal));
        repaint();
    }
    else if (dragTarget == DragTarget::ParamBar && dragParamIndex >= 0 && dragParamIndex < static_cast<int> (pageParams.size()))
    {
        const auto idx = static_cast<size_t> (dragParamIndex);
        const auto& r  = pageParams[idx].bounds;
        const double norm = juce::jlimit (0.0, 1.0, static_cast<double> (e.getPosition().x - r.getX()) / juce::jmax (1, r.getWidth()));
        setParamValue (idx, pageParams[idx].minV + norm * (pageParams[idx].maxV - pageParams[idx].minV));
    }
}

void VirtualS950Editor::mouseUp (const juce::MouseEvent&)
{
    dragTarget     = DragTarget::None;
    dragParamIndex = -1;
    if (previewNote >= 0)
    {
        processor.releasePreviewNote (previewNote);
        previewNote = -1;
        repaint();
    }
}

void VirtualS950Editor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const bool onWheel = isS1000Model() ? s1kDataWheelRect.contains (e.getPosition())
                                        : jogRect.contains (e.getPosition());
    if (onWheel && ! pageParams.empty())
    {
        const int dir = wheel.deltaY > 0.0f ? 1 : (wheel.deltaY < 0.0f ? -1 : 0);
        if (dir != 0)
        {
            jogAngle += dir * 0.25f;
            const auto idx = static_cast<size_t> (juce::jlimit (0, static_cast<int> (pageParams.size()) - 1, selectedParamIdx));
            const double stepSz = (pageParams[idx].maxV <= 2.5) ? 0.05 : 1.0;
            setParamValue (idx, pageParams[idx].value + dir * stepSz);
        }
    }
}
