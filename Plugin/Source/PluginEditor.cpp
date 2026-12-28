#include "PluginEditor.h"
#if JucePlugin_Build_Standalone
 #include <juce_audio_utils/juce_audio_utils.h>
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif
#include "Lcd/PixelLcd.h"

#include <cmath>

static const char* s1000SampleActionLabel (int page);

/// A sample's name as the display shows it. One loaded from a file can carry the whole path.
static juce::String shownSampleName (const std::string& raw)
{
    juce::String n = juce::String (raw).trim();
    if (n.containsChar ('/'))
        n = n.fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false);
    return n.toUpperCase().substring (0, 12);
}

/// Fields that hold a position in the sample, counted in samples.
static bool isFrameField (const juce::String& id) { return id == "sampStart" || id == "sampEnd" || id == "loopAt" || id == "loopLen"; }

namespace
{
    constexpr float kPi = 3.14159265358979323846f;

    /*
     * How an emulated LCD's dot buffer is drawn. All lengths are editor (logical) pixels.
     *
     * pitch     distance between dot centres. Default chosen so a dot lands on whole device
     *           pixels on a 2x display (heuristic; the real panels' dot pitch is unknown, no
     *           datasheet for either module was found).
     * dot       side of one square dot; pitch - dot is the visible gap between dots.
     * cellW/H   dots per character cell on a character LCD, with cellGap pitches of blank
     *           glass between cells. 0 means a graphic LCD with no cell structure.
     * ghost     colour of unlit dots inside character cells; transparent draws none.
     */
    struct LcdLook
    {
        float pitch = 2.0f;
        float dot   = 1.5f;
        int   cellW = 0, cellH = 0;
        float cellGapX = 0.0f, cellGapY = 0.0f;
        juce::Colour field, lit, ghost;
    };

    juce::Point<float> lcdDotOrigin (const LcdLook& look, int x, int y)
    {
        const float gx = look.cellW > 0 ? static_cast<float> (x / look.cellW) * look.cellGapX : 0.0f;
        const float gy = look.cellH > 0 ? static_cast<float> (y / look.cellH) * look.cellGapY : 0.0f;
        return { (static_cast<float> (x) + gx) * look.pitch, (static_cast<float> (y) + gy) * look.pitch };
    }

    juce::Point<float> lcdExtent (const LcdLook& look, const lcd::PixelLcd& px)
    {
        const auto last = lcdDotOrigin (look, px.width() - 1, px.height() - 1);
        return { last.x + look.dot, last.y + look.dot };
    }

    /** Draws the lit dots of px (and the ghost dots, if any) with the top-left dot at origin. */
    void paintPixelLcd (juce::Graphics& g, const lcd::PixelLcd& px, juce::Point<float> origin, const LcdLook& look)
    {
        if (! look.ghost.isTransparent())
        {
            g.setColour (look.ghost);
            for (int y = 0; y < px.height(); ++y)
                for (int x = 0; x < px.width(); ++x)
                    if (! px.get (x, y))
                    {
                        const auto o = origin + lcdDotOrigin (look, x, y);
                        g.fillRect (o.x, o.y, look.dot, look.dot);
                    }
        }
        g.setColour (look.lit);
        for (int y = 0; y < px.height(); ++y)
            for (int x = 0; x < px.width(); ++x)
                if (px.get (x, y))
                {
                    const auto o = origin + lcdDotOrigin (look, x, y);
                    g.fillRect (o.x, o.y, look.dot, look.dot);
                }
    }

    /*
     * S9500 front LCD (40x2 character module, positive mode: dark dots on a lit field).
     * Colours are observations: sampled by eye from photos of stock S900/S950 screens with
     * the original EL backlight (a YouTube before/after replacement video thumbnail), so
     * they carry camera white balance and panel ageing. The field is the backlit glass, the
     * ghost is the faint unselected dot visible inside each character cell on STN glass.
     */
    const juce::Colour kS9500Field { 0xff9fb6ad };
    const juce::Colour kS9500Ghost { 0xff99b0a7 };
    const juce::Colour kS9500Ink   { 0xff1f2d2b };
    constexpr float kS9500Pitch = 1.5f;   // 239 dot columns must fit the 412 px screen opening
    constexpr float kS9500Dot   = 1.0f;

    /*
     * S10000 graphic LCD (240x64, negative mode: light dots on a blue field, unlit dots not
     * visible). Observation: photos of stock S1000/S1100 panels show a field near #1e3347 and
     * lit dots near #677b8a, both from aged, dimmed EL backlights. Defaults below assume a
     * healthier backlight than those photos (heuristic), brighter than the aged samples and
     * darker than aftermarket LED replacements.
     */
    const juce::Colour kS10000Field { 0xff1d3a66 };
    const juce::Colour kS10000Ink   { 0xffd6e2ee };
    constexpr float kS10000Pitch = 2.0f;  // 240x64 dots -> 480x128 px inside the 520x164 opening
    constexpr float kS10000Dot   = 1.5f;

    /*
     * S10000 text uses the HD44780 A00 glyphs as a stand-in, in 6x8 cells. The real S1000
     * font is drawn by the OS from its EPROM (inferred: the LC7981 controller cannot mix its
     * own character mode with graphics) and has not been extracted. A00 puts a yen sign at
     * 0x5C and an arrow at 0x7E; the stand-in restores ASCII backslash and tilde there.
     */
    constexpr std::uint8_t kGlyphBackslash[8] { 0x00, 0x10, 0x08, 0x04, 0x02, 0x01, 0x00, 0x00 };
    constexpr std::uint8_t kGlyphTilde[8]     { 0x00, 0x00, 0x08, 0x15, 0x02, 0x00, 0x00, 0x00 };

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
   #if JucePlugin_Build_Standalone
    /*
     * JUCE's standalone wrapper mutes the input and shows "Audio input is muted to avoid
     * feedback loop" across the top of the window. Atlantis never passes its input to its
     * output: the input feeds the record meter and the recorder only, and the recorder takes
     * it only while armed. So there is no loop to guard against, and the wrapper's mute is
     * switched off, which also removes the bar. Null when hosted as a plugin.
     */
    if (auto* holder = juce::StandalonePluginHolder::getInstance())
        holder->getMuteInputValue().setValue (false);

   #if JUCE_MAC
    if (juce::StandalonePluginHolder::getInstance() != nullptr)
    {
        struct FileMenu : public juce::MenuBarModel
        {
            explicit FileMenu (VirtualS950Processor& p) : owner (p) {}
            juce::StringArray getMenuBarNames() override { return { "File" }; }
            juce::PopupMenu getMenuForIndex (int, const juce::String&) override
            {
                juce::PopupMenu m;
                m.addItem (1, "Open Atlantis Editor");
                return m;
            }
            void menuItemSelected (int id, int) override { if (id == 1) owner.launchMesaCompanion(); }
            VirtualS950Processor& owner;
        };
        fileMenu = std::make_unique<FileMenu> (processor);
        juce::MenuBarModel::setMacMainMenu (fileMenu.get());
    }
   #endif
   #endif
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

    // S10000 4x4 keypad. The manual (v2.0, pp. 13-21) lists 0-9, +/<, -/>, MARK, JUMP,
    // NAME and ENT/PLAY; the arrangement in rows is read from its front-panel drawing.
    s1kKeypad = {
        {  7, "7",    true,  {} }, {  8, "8",    true,  {} }, {  9, "9",    true,  {} }, { 20, "MARK",     false, {} },
        {  4, "4",    true,  {} }, {  5, "5",    true,  {} }, {  6, "6",    true,  {} }, { 21, "JUMP",     false, {} },
        {  1, "1",    true,  {} }, {  2, "2",    true,  {} }, {  3, "3",    true,  {} }, { 22, "NAME",     false, {} },
        { 10, "+/<",  false, {} }, {  0, "0",    true,  {} }, { 11, "-/>",  false, {} }, { 23, "ENT/PLAY", false, {} }
    };

    lastMidiCounter = processor.getMidiActivityCount();
    rebuildPageParams();
    updateLcdText();

    // Pure 1200 x 380 flat Akai rackmount chassis (V1: FLAT).
    // Double-click empty greyspace to flip Front/Back; right-click anywhere for Settings.
    setSize (1200, 380);
    startTimerHz (24);
}

VirtualS950Editor::~VirtualS950Editor()
{
   #if JUCE_MAC && JucePlugin_Build_Standalone
    if (fileMenu != nullptr)
        juce::MenuBarModel::setMacMainMenu (nullptr);
   #endif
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

    {
        const bool onRecPage = activeMode == Mode::Rec
                            || (activeMode == Mode::EditSample && (activePage == 15 || activePage == 16));
        const int  takesNow  = processor.getTakeCount();
        const int  recNow    = static_cast<int> (processor.getRecordState());
        if (takesNow != lastTakeCount)
        {
            // A take landed: on the S9500 go to the audition page, as the machine does.
            const bool landed = takesNow > lastTakeCount;
            lastTakeCount = takesNow;
            if (landed && activeMode == Mode::Rec && ! isS1000Model())
                selectModeAndPage (Mode::Rec, 8);
            rebuildPageParams();
            dirty = true;
        }
        if (onRecPage && (recNow != lastRecState || recNow != 0 || inputMeter > 0.0f))
        {
            updateLcdText();
            dirty = true;
        }
        lastRecState = recNow;
    }

    {
        // Input meter: hold the newest peak, fall by a fixed factor per timer tick so a
        // transient stays visible for a few frames.
        const float decayPerTick = 0.80f;
        const float next = std::max (processor.takeInputPeak(), inputMeter * decayPerTick);
        if (std::abs (next - inputMeter) > 0.002f) dirty = true;
        inputMeter = next < 0.001f ? 0.0f : next;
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
    if (isS1000Model() != layoutIsS1000)
    {
        rebuildPageParams();
        updateLcdText();
        resized();
        dirty = true;
    }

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
    putCursorOnTopDigit();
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
    else if (activeMode == Mode::Rec)         maxP = 8;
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
                    addCustom ("EDIT ALL",  "editAllScope", 0, 1, true);
                    addCustom ("GROUP XFADE", "posXfade",     0, 1, true);
                    addCustom ("POLYPHONY",  "s1kPoly",      1, 16);
                    break;
                case 1: // SPAN
                    addKg ("LOW KEY",   s950::KeygroupParam::LowKey,         0, 127);
                    addKg ("HIGH KEY",  s950::KeygroupParam::HighKey,        0, 127);
                    addKg ("TUNE SEMI", s950::KeygroupParam::Zone1Transpose, -50, 50);
                    addKg ("TUNE CENT", s950::KeygroupParam::Zone1Fine,      -50, 50);
                    break;
                case 2: // FILT (18 dB/oct + ENV2 -> Pitch)
                    addKg     ("CUTOFF", s950::KeygroupParam::Zone1Filter,   0, 99);
                    addKg     ("KEY FOLLOW",  s950::KeygroupParam::KeyToFilter, -50, 50);
                    addKg     ("VELOCITY>FREQ",   s950::KeygroupParam::VelToFilter, -50, 50);
                    addKg     ("ENV-2 >FREQ",  s950::KeygroupParam::VcfAmount,   -50, 50);
                    addCustom ("ENV-2 >PITCH", "s1kEnv2Pitch",                   -50, 50);
                    break;
                case 3: // ENV-1 (Amp)
                    addKg ("ATTACK", s950::KeygroupParam::VcaAttack,  0, 99);
                    addKg ("DECAY", s950::KeygroupParam::VcaDecay,   0, 99);
                    addKg ("SUSTAIN", s950::KeygroupParam::VcaSustain, 0, 99);
                    addKg ("RELEASE", s950::KeygroupParam::VcaRelease, 0, 99);
                    break;
                case 4: // ENV2 (Filter/Pitch)
                    addKg ("ATTACK", s950::KeygroupParam::VcfAttack,  0, 99);
                    addKg ("DECAY", s950::KeygroupParam::VcfDecay,   0, 99);
                    addKg ("SUSTAIN", s950::KeygroupParam::VcfSustain, 0, 99);
                    addKg ("RELEASE", s950::KeygroupParam::VcfRelease, 0, 99);
                    addKg ("ENV>FREQ",  s950::KeygroupParam::VcfAmount, -50, 50);
                    break;
                case 5: // SMP1 (Velocity zones & VXFADE)
                    addCustom ("XFD",  "s1kVxfade",                         0,   1, true);
                    addKg     ("V-HI",       s950::KeygroupParam::VelocitySwitch, 0, 128);
                    addKg     ("PITCH CONST", s950::KeygroupParam::ConstantPitch,  0,   1, true);
                    addKg     ("ONE-SHOT",   s950::KeygroupParam::OneShot,        0,   1, true);
                    break;
                case 6: // OUT (Stereo Pan + Pan LFO2)
                    addKg     ("LOUDNESS",    s950::KeygroupParam::Zone1Loudness, -50, 50);
                    addCustom ("STER.PAN",  "s1kPan",                           -50, 50);
                    addCustom ("PAN SPEED",   "s1kPanLfoRate",                      0, 99);
                    addCustom ("PAN DEPTH",  "s1kPanLfoDepth",                     0, 99);
                    addCustom ("PAN DELAY",  "s1kPanLfoDelay",                     0, 99);
                    break;
                case 7: // PTCH (Pitch LFO1 + Bend)
                    addKg    ("LFO DEPTH", s950::KeygroupParam::LfoDepth,  0, 99);
                    addKg    ("LFO SPEED",  s950::KeygroupParam::LfoRate,   0, 99);
                    addKg    ("LFO DELAY", s950::KeygroupParam::LfoDelay,  0, 99);
                    addKg    ("LFO DESYNC", s950::KeygroupParam::LfoDesync, 0,  1, true);
                    addApvts ("BENDWHEEL", "bendRange",                    0, 12);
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
                // SLCT picks the sample (manual p. 32); here, which take MONITOR plays.
                // The sample every EDIT SAMPLE page works on, chosen by name with DATA. A
                // sample is reached through the keygroup that holds it.
                if (processor.getActiveKeygroupCount() > 1)
                    addCustom ("SAMPLE", "sampSelect", 1, processor.getActiveKeygroupCount());
                if (isS1000Model() && processor.getTakeCount() > 0)
                    addCustom ("TAKE", "recTake", 0, processor.getTakeCount() - 1);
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
            {
                // Start and end are positions in the sample, counted in samples (manual p. 38).
                const auto tk = processor.getActiveKeygroupSnapshot (selectedKeygroup);
                const int  n  = tk.sound != nullptr ? static_cast<int> (tk.sound->audio.size()) : 64;
                addCustom ("START", "sampStart", 0, juce::jmax (0, n - 32));
                addCustom ("END",   "sampEnd",  32, juce::jmax (32, n));
            }
                break;
            case 8:
            {
                // "at:" is where playback loops back from, "lgth:" how far back (manual p. 40).
                const auto lk = processor.getActiveKeygroupSnapshot (selectedKeygroup);
                const int  n  = lk.sound != nullptr ? static_cast<int> (lk.sound->audio.size()) : 64;
                addCustom ("LOOP AT",  "loopAt",  32, juce::jmax (32, n));
                addCustom ("LOOP LEN", "loopLen", 32, juce::jmax (32, n));
            }
                addCustom ("REPLAY MODE", "sampReplayMode", 0, 2);
                break;
            case 9:
                addCustom ("X-FADE LEN", "xfadeLen", 64, 4096);
                break;
            case 10:
                addCustom ("RATE PRESET", "resamplePreset", 0, 2);
                break;
            case 15: // S1000 REC1
                addCustom ("MODE",        "recMode",  0, 1);
                addCustom ("START",       "recStart", 0, 2);
                addCustom ("BANDWIDTH",   "recBw1k",  0, 1);
                addCustom ("ORIG. PITCH", "recRoot",  0, 127);
                addCustom ("REC TIME",    "recTime",  3, 600);
                break;
            case 16: // S1000 REC2
                addCustom ("TRIG LEVEL",  "recTrig",   -60, 0);
                addCustom ("SOURCE",      "recSource",   0, 1);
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
    else if (activeMode == Mode::Rec)
    {
        const int takeMax = juce::jmax (0, processor.getTakeCount() - 1);
        switch (activePage)
        {
            case 1: addCustom ("MONITOR",   "recTake",  0, takeMax); break;
            case 2: addCustom ("SOURCE",    "recSource", 0, 1);      break;
            case 3: addCustom ("BANDWIDTH", "recBw950", 30, 190);    break;
            case 4: addCustom ("REC TIME",  "recTime",  3, 600);     break;
            case 5: addCustom ("PITCH",     "recRoot",  0, 127);     break;
            case 6: addCustom ("START",     "recStart", 0, 2);       break;
            case 7: addCustom ("TRIG LEVEL","recTrig", -60, 0);      break;
            default: break;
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
            else if (fp.apvtsId == "kgSelect" || fp.apvtsId == "sampSelect") fp.value = selectedKeygroup + 1;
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
            else if (fp.apvtsId == "sampStart")       fp.value = kg.sound != nullptr ? kg.sound->playFrom  : 0;
            else if (fp.apvtsId == "sampEnd")         fp.value = kg.sound != nullptr ? kg.sound->playEnd() : 0;
            else if (fp.apvtsId == "loopAt" || fp.apvtsId == "loopLen")
            {
                const int  n   = kg.sound != nullptr ? static_cast<int> (kg.sound->audio.size()) : 0;
                const bool has = kg.sound != nullptr && kg.sound->loopTo > kg.sound->loopFrom && kg.sound->loopTo <= n;
                if (fp.apvtsId == "loopAt") fp.value = has ? kg.sound->loopTo : n;
                else                        fp.value = has ? kg.sound->loopTo - kg.sound->loopFrom : n - n / 4;
            }
            else if (fp.apvtsId == "xfadeLen")        fp.value = xfadeLenSamples;
            else if (fp.apvtsId == "stretchPct")      fp.value = stretchPct;
            else if (fp.apvtsId == "stretchCycle")    fp.value = stretchCycle;
            else if (fp.apvtsId == "stretchIntell")   fp.value = stretchIntell ? 1.0 : 0.0;
            else if (fp.apvtsId == "stretchWidth")    fp.value = stretchWidth;
            else if (fp.apvtsId == "stretchQual")     fp.value = stretchQual;
            else if (fp.apvtsId == "resamplePreset")  fp.value = resamplePreset;
            else if (fp.apvtsId == "recTake")         fp.value = juce::jmax (0, processor.getMonitoredTake());
            else if (fp.apvtsId == "recBw950")        fp.value = processor.recordSetup.bandwidthHz / 100;
            else if (fp.apvtsId == "recBw1k")         fp.value = processor.recordSetup.bandwidthHz >= 12000 ? 1.0 : 0.0;
            else if (fp.apvtsId == "recTime")         fp.value = std::round (processor.recordSetup.seconds * 10.0);
            else if (fp.apvtsId == "recRoot")         fp.value = processor.recordSetup.rootNote;
            else if (fp.apvtsId == "recStart")        fp.value = processor.recordSetup.start;
            else if (fp.apvtsId == "recTrig")         fp.value = std::round (processor.recordSetup.triggerDb);
            else if (fp.apvtsId == "recMode")         fp.value = processor.recordSetup.stereo ? 1.0 : 0.0;
            else if (fp.apvtsId == "recSource")       fp.value = processor.recordSetup.fromOutput ? 1.0 : 0.0;
        }
    }
}

double VirtualS950Editor::fieldStep (size_t idx) const
{
    if (idx >= pageParams.size()) return 1.0;
    if (isFrameField (pageParams[idx].apvtsId)) return std::pow (10.0, frameDigit);
    return pageParams[idx].maxV <= 2.5 ? 0.05 : 1.0;
}

/**
 * One click of the S1000's CURSOR knob. In a number the digits are highlighted one at a time
 * from the left, and after the last digit the cursor goes to the next field; DATA changes the
 * highlighted digit (manual v2.0, pp. 19-20). Turning back retraces the same path.
 */
void VirtualS950Editor::turnS1000Cursor (int dir)
{
    if (pageParams.empty() || dir == 0) return;
    const int count = static_cast<int> (pageParams.size());
    auto topDigit = [this] (int idx)
    {
        const auto& p = pageParams[static_cast<size_t> (idx)];
        return isFrameField (p.apvtsId) ? juce::jmax (0, juce::String (static_cast<int> (p.maxV)).length() - 1) : 0;
    };
    selectedParamIdx = juce::jlimit (0, count - 1, selectedParamIdx);
    if (dir > 0)
    {
        if (frameDigit > 0) --frameDigit;
        else
        {
            selectedParamIdx = (selectedParamIdx + 1) % count;
            frameDigit = topDigit (selectedParamIdx);
        }
    }
    else
    {
        if (frameDigit < topDigit (selectedParamIdx)) ++frameDigit;
        else
        {
            selectedParamIdx = (selectedParamIdx - 1 + count) % count;
            frameDigit = 0;
        }
    }
    s1kTyped.clear();
    repaint();
}

void VirtualS950Editor::putCursorOnTopDigit()
{
    frameDigit = 0;
    if (pageParams.empty()) return;
    const auto idx = static_cast<size_t> (juce::jlimit (0, static_cast<int> (pageParams.size()) - 1, selectedParamIdx));
    if (isFrameField (pageParams[idx].apvtsId))
        frameDigit = juce::jmax (0, juce::String (static_cast<int> (pageParams[idx].maxV)).length() - 1);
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
        else if (fp.apvtsId == "sampSelect")
        {
            selectedKeygroup = juce::jlimit (0, juce::jmax (0, processor.getActiveKeygroupCount() - 1), iv - 1);
            editAllScope = false;
            syncParamsFromProcessor();
        }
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
        else if (fp.apvtsId == "sampStart")       { processor.setSamplePlayRange (selectedKeygroup, iv, -1); syncParamsFromProcessor(); }
        else if (fp.apvtsId == "sampEnd")         { processor.setSamplePlayRange (selectedKeygroup, -1, iv); syncParamsFromProcessor(); }
        else if (fp.apvtsId == "loopAt")          { processor.setSampleLoopRange (selectedKeygroup, iv, -1, false); syncParamsFromProcessor(); }
        else if (fp.apvtsId == "loopLen")         { processor.setSampleLoopRange (selectedKeygroup, -1, iv, false); syncParamsFromProcessor(); }
        else if (fp.apvtsId == "xfadeLen")        xfadeLenSamples = iv;
        else if (fp.apvtsId == "stretchPct")      stretchPct      = iv;
        else if (fp.apvtsId == "stretchCycle")    stretchCycle    = iv;
        else if (fp.apvtsId == "stretchIntell")   stretchIntell   = (iv != 0);
        else if (fp.apvtsId == "stretchWidth")    stretchWidth    = iv;
        else if (fp.apvtsId == "stretchQual")     stretchQual     = iv;
        else if (fp.apvtsId == "resamplePreset")  resamplePreset  = iv;
        else if (fp.apvtsId == "sampExec")        executeActiveSampleAction();
        else if (fp.apvtsId == "recTake")         processor.monitorTake (iv);
        else if (fp.apvtsId == "recBw950")        processor.recordSetup.bandwidthHz = iv * 100;
        else if (fp.apvtsId == "recBw1k")         processor.recordSetup.bandwidthHz = iv != 0 ? 20000 : 10000;
        else if (fp.apvtsId == "recTime")         processor.recordSetup.seconds     = iv / 10.0;
        else if (fp.apvtsId == "recRoot")         processor.recordSetup.rootNote    = iv;
        else if (fp.apvtsId == "recStart")        processor.recordSetup.start       = iv;
        else if (fp.apvtsId == "recTrig")         processor.recordSetup.triggerDb   = static_cast<float> (iv);
        else if (fp.apvtsId == "recMode")         processor.recordSetup.stereo      = iv != 0;
        else if (fp.apvtsId == "recSource")       processor.recordSetup.fromOutput  = iv != 0;
    }
    updateLcdText();
    repaint();
}

void VirtualS950Editor::updateLcdText()
{
    if (statusBanner.isNotEmpty())
    {
        lcdLine1 = juce::String (isS1000Model() ? ">ATLANTIS S10000 [IR v" : ">ATLANTIS S9500   [IR v") + processor.getActiveSchemaVersion() + "]";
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
            const juce::String sName = kg.sound != nullptr ? shownSampleName (kg.sound->name).substring (0, 10) : "NONE";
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
                lcdLine1 = ">" + fmtUnsigned2 (activePage) + " TRIM  Start:" + juce::String (kg.sound != nullptr ? kg.sound->playFrom : 0) + "  End:" + juce::String (kg.sound != nullptr ? kg.sound->playEnd() : 0);
                lcdLine2 = "    LEN:" + juce::String (sLen) + "f  (ENT=CUT / DISCARD)";
            }
            else if (activePage == 8)
            {
                lcdLine1 = ">08 LOOP  At:" + juce::String (kg.sound != nullptr ? kg.sound->loopTo : 0) + "  Len:" + juce::String (kg.sound != nullptr ? kg.sound->loopTo - kg.sound->loopFrom : 0);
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
        {
            // The S950's REC screens (manual pp. 16-18), one per page, in its order.
            const auto& rs     = processor.recordSetup;
            const int   takesN = processor.getTakeCount();
            const auto  next   = "TAKE " + juce::String (takesN + 1).paddedLeft ('0', 2);
            const auto  state  = processor.getRecordState();
            switch (activePage)
            {
                case 1:
                    lcdLine1 = ">01 REC  Next sample: " + next;
                    lcdLine2 = takesN == 0 ? juce::String ("    No takes yet")
                                           : "    Monitor: " + processor.getTakeName (juce::jmax (0, processor.getMonitoredTake()))
                                             + "  (" + juce::String (takesN) + (takesN == 1 ? " take)" : " takes)");
                    break;
                case 2:
                    lcdLine1 = ">02 Audio source";
                    lcdLine2 = rs.fromOutput ? juce::String ("    Sampler output (resample)")
                                             : juce::String ("    Analog input (1)");
                    break;
                case 3:
                    lcdLine1 = ">03 Audio bandwidth  " + juce::String (rs.bandwidthHz) + "Hz";
                    lcdLine2 = "    Sampling rate " + juce::String (juce::roundToInt (2.5 * rs.bandwidthHz)) + "Hz";
                    break;
                case 4:
                    lcdLine1 = ">04 Recording time  " + juce::String (rs.seconds, 1) + " SEC";
                    lcdLine2 = "    0.3 to 60.0 SEC";
                    break;
                case 5:
                    lcdLine1 = ">05 Pitch of sound being recorded";
                    lcdLine2 = "    " + juce::MidiMessage::getMidiNoteName (rs.rootNote, true, true, 3) + " (" + juce::String (rs.rootNote) + ")";
                    break;
                case 6:
                {
                    static const char* names[] = { "Audio level (3)", "Any key (1)", "At once (2)" };
                    lcdLine1 = ">06 Start sampling trigger";
                    lcdLine2 = "    " + juce::String (names[juce::jlimit (0, 2, rs.start)]);
                    break;
                }
                case 7:
                {
                    // Line 2 is the bar-graph meter: bars for level, T at the trigger, # in
                    // its place while recording (manual p. 18).
                    constexpr int bars = 24;
                    const auto dbToCol = [] (float db) { return juce::jlimit (0, bars - 1, juce::roundToInt ((db + 60.0f) / 60.0f * (bars - 1))); };
                    const int  level   = inputMeter > 0.0f ? dbToCol (juce::Decibels::gainToDecibels (inputMeter)) + 1 : 0;
                    juce::String meter;
                    for (int i = 0; i < bars; ++i)
                        meter << (i == dbToCol (rs.triggerDb) ? (state == s950::Recorder::Recording ? "#" : "T")
                                                              : (i < level ? "|" : "."));
                    if (state == s950::Recorder::Armed)
                        lcdLine1 = ">07 ARMED. Waiting to start  ENT=STOP";
                    else if (state == s950::Recorder::Recording)
                        lcdLine1 = ">07 RECORDING " + juce::String (juce::roundToInt (processor.getRecordProgress() * 100.0f)) + "%  ENT=STOP";
                    else
                        lcdLine1 = ">07 KNOB SETS TRIG LEVEL. ENT WHEN READY";
                    lcdLine2 = fmtSigned2 (juce::roundToInt (rs.triggerDb)) + "dB " + meter;
                    break;
                }
                default:
                    lcdLine1 = ">08 " + (takesN > 0 ? processor.getTakeName (takesN - 1) + " recorded" : juce::String ("Nothing recorded yet"));
                    lcdLine2 = "    HIT ENT TO PLAY";
                    break;
            }
            break;
        }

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
        "DISK LOAD: Atlantis IR JSON, WAV Sample, or Disk/ISO Image",
        startDir,
        { "Atlantis programs, samples and disk images", "*.json;*.wav;*.img;*.hfe;*.akai;*.iso;*.hda;*.bin" },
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
        "DISK 05: Save Atlantis IR v2 JSON",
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

void VirtualS950Editor::flashStatus (const juce::String& text)
{
    statusBanner      = text;
    statusBannerTicks = 72;
    updateLcdText();
    repaint();
}

void VirtualS950Editor::toggleRecording()
{
    if (processor.getRecordState() == s950::Recorder::Idle)
    {
        const auto error = processor.armRecording();
        if (error.isNotEmpty())
            flashStatus (error.toUpperCase());
    }
    else
    {
        processor.stopRecording();
    }
    updateLcdText();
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
        ok  = processor.trimActiveSample (selectedKeygroup);
        if (ok) { const int keep = selectedParamIdx; rebuildPageParams(); selectedParamIdx = keep; putCursorOnTopDigit(); }
        msg = ok ? "TRIM / CUT EXECUTED" : "NOTHING TO CUT";
    }
    else if (activePage == 8)
    {
        ok  = processor.setSampleLoopRange (selectedKeygroup, -1, -1, true);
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

void VirtualS950Editor::showSettingsMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("Settings");
    menu.addItem (1, "S9500  (12-bit · 36 dB/oct LPF · 8 voices)",  true, ! isS1000Model());
    menu.addItem (2, "S10000 (16-bit · 18 dB/oct LPF · 16 voices)", true,   isS1000Model());
    menu.addSeparator();
    menu.addItem (3, showingBack ? "Flip to Front Faceplate" : "Flip to Rear Parameter Panel");
    menu.addItem (4, "Open Atlantis Editor...");
   #if JucePlugin_Build_Standalone
    if (juce::StandalonePluginHolder::getInstance() != nullptr)
    {
        menu.addSeparator();
        menu.addItem (5, "Allow audio input for sampling (reopen Atlantis to apply)",
                      true, VirtualS950Processor::audioInputFlag().existsAsFile());
    }
   #endif

    menu.showMenuAsync (juce::PopupMenu::Options {}.withTargetComponent (this),
        [safe = juce::Component::SafePointer<VirtualS950Editor> (this)] (int result)
        {
            if (safe == nullptr || result == 0) return;
            if (result == 5)
            {
                const auto flag = VirtualS950Processor::audioInputFlag();
                if (flag.existsAsFile()) flag.deleteFile();
                else                     flag.create();
            }
            else if (result == 1)
            {
                safe->processor.setActiveModelName ("s950");
                safe->rebuildPageParams();
                safe->updateLcdText();
                safe->resized();
                safe->repaint();
            }
            else if (result == 2)
            {
                safe->processor.setActiveModelName ("s1000");
                safe->rebuildPageParams();
                safe->updateLcdText();
                safe->resized();
                safe->repaint();
            }
            else if (result == 3)
            {
                safe->showingBack = ! safe->showingBack;
                safe->repaint();
            }
            else if (result == 4)
            {
                safe->processor.launchMesaCompanion();
            }
        });
}

void VirtualS950Editor::resized()
{
    // Pure 1200 x 380 faceplate coordinate space (no top bar)
    const int oy = 0;
    settingsBtnRect = { 1064, oy + 14, 96, 22 };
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

    /*
     * S10000 front panel, after the S1000 front-panel drawing in the v2.0 manual (pp. 13-21),
     * scaled to the 1200 x 380 plate: contrast under the logo and power at the bottom of the
     * left column, a vertical drive slot, the LCD with soft keys and mode buttons under it,
     * CURSOR and DATA with the keypad below them, and a boxed input panel on the right.
     * The LCD keeps its 2-unit dot pitch, so it is wider than the drawing's proportion.
     */
    layoutIsS1000 = isS1000Model();
    if (layoutIsS1000)
    {
        // Every section shares one top line and one bottom line, as on the S1000's panel.
        constexpr int kTopY = 44, kBotY = 336;

        contrastRect = { 44,  oy + 74,           56, 56 };
        powerRect    = { 40,  oy + kBotY - 72,   64, 72 };
        floppyRect   = { 130, oy + kTopY,        48, kBotY - kTopY };

        // LCD column: bezel on the top line, mode buttons on the bottom line, keys spanning the LCD width.
        s1kLcdRect = { 200, oy + kTopY, 516, 166 };
        constexpr int kKeyW = 56;
        for (int i = 0; i < 8; ++i)
        {
            const int x = s1kLcdRect.getX() + (i * (s1kLcdRect.getWidth() - kKeyW)) / 7;
            s1kSoftkeyRects[static_cast<size_t> (i)] = { x, oy + 224,        kKeyW, 24 };
            s1kModeRects[static_cast<size_t> (i)]    = { x, oy + kBotY - 32, kKeyW, 32 };
        }

        // Wheel column: wheels on the top line, keypad box on the bottom line, same left and right edges.
        constexpr int kpX = 738, kpStepX = 48, kpStepY = 40, kpKeyW = 40, kpKeyH = 24;
        const int kpLastRowY = kBotY - 8 - kpKeyH;            // box extends 8 below the last row
        for (size_t i = 0; i < s1kKeypad.size(); ++i)
        {
            const int col = static_cast<int> (i) % 4, row = static_cast<int> (i) / 4;
            s1kKeypad[i].bounds = { kpX + col * kpStepX, oy + kpLastRowY - (3 - row) * kpStepY, kpKeyW, kpKeyH };
        }
        s1kEntRect = s1kKeypad.back().bounds;
        const int kpBoxL = kpX - 8, kpBoxR = kpX + 3 * kpStepX + kpKeyW + 8;
        s1kCursorWheelRect = { kpBoxL,      oy + kTopY, 80, 80 };
        s1kDataWheelRect   = { kpBoxR - 80, oy + kTopY, 80, 80 };

        // Input panel, full height. REC LEVEL and MAIN VOLUME across the top as on the S1000;
        // MONITOR beside REC GAIN.
        s1kInputPanelRect = { 944,  oy + kTopY, 228, kBotY - kTopY };
        recKnobRect       = { 974,  oy + 86,  52, 52 };
        outKnobRect       = { 1090, oy + 86,  52, 52 };
        s1kRecGainRect    = { 962,  oy + 196, 110, 14 };
        monKnobRect       = { 1098, oy + 176, 52, 52 };
        s1kXlrLeftRect    = { 978,  oy + 262, 56, 56 };
        s1kXlrRightRect   = { 1084, oy + 262, 56, 56 };
    }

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

    const auto full = getLocalBounds();
    if (showingBack)
        drawBackPanel (g, pal, full);
    else if (isS1000Model())
        drawS1000Faceplate (g, pal, full);
    else
        drawFaceplate (g, pal, full);
}

void VirtualS950Editor::drawTopBar (juce::Graphics&, const Palette&, juce::Rectangle<int>)
{
}

void VirtualS950Editor::drawS950Logo (juce::Graphics& g, const Palette& pal, float x, float y)
{
    // Squared geometric S9500 vector glyphs (zero bitmap, crisp at any DPI)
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
    // 0 0, stroked on the same centre-line as the other glyphs so they match in size
    juce::Path zeros;
    zeros.addRectangle (x + 83, y, 20, 17);
    zeros.addRectangle (x + 110, y, 20, 17);
    g.strokePath (zeros, juce::PathStrokeType (2.6f));
}

void VirtualS950Editor::drawS1000Logo (juce::Graphics& g, const Palette& pal, float x, float y)
{
    // Squared geometric S10000 vector glyphs (flat, crisp at any DPI)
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
    // 1, extended by half the stroke at each end to match the stroked glyphs' height
    g.drawLine (x + 32, y - 1.3f, x + 32, y + 18.3f, 2.6f);
    // 0 0 0 0, stroked on the same centre-line as the S
    juce::Path zeros;
    for (float zx : { 42.0f, 66.0f, 90.0f, 114.0f })
        zeros.addRectangle (x + zx, y, 18, 17);
    g.strokePath (zeros, juce::PathStrokeType (2.6f));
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

    // Top-left branding: ATLANTIS  MIDI DIGITAL SAMPLER
    g.setColour (pal.brandRed);
    g.setFont (juce::FontOptions (21.0f, juce::Font::bold));
    g.drawText ("ATLANTIS", 30, oy + 20, 140, 24, juce::Justification::centredLeft);
    g.setColour (pal.ink);
    g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
    g.drawText ("MIDI DIGITAL SAMPLER", 178, oy + 26, 150, 14, juce::Justification::centredLeft);

    // Squared S9500 geometric logo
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
        // 40 columns x 2 rows of 5x8-dot cells, one blank dot pitch between cells.
        lcd::PixelLcd px (40 * 5, 2 * 8);
        px.text (0, 0, lcdLine1.toStdString(), 5);
        px.text (0, 8, lcdLine2.toStdString(), 5);

        LcdLook look;
        look.pitch = kS9500Pitch;
        look.dot   = kS9500Dot;
        look.cellW = 5;  look.cellH = 8;
        look.cellGapX = 1.0f;  look.cellGapY = 1.0f;
        const auto field = pal.isManualPrint ? pal.lcdScreen : kS9500Field;
        const auto ink   = pal.isManualPrint ? pal.lcdText   : kS9500Ink;
        // CONTRAST knob: how far a lit dot moves from the field colour toward full ink.
        look.lit   = field.interpolatedWith (ink, pal.isManualPrint ? 1.0f : juce::jlimit (0.45f, 1.0f, 0.45f + 0.55f * lcdContrast));
        look.ghost = pal.isManualPrint ? juce::Colours::transparentBlack : kS9500Ghost;

        g.setColour (field);
        g.fillRect (screen.reduced (1));
        const auto ext = lcdExtent (look, px);
        paintPixelLcd (g, px, { screen.getCentreX() - ext.x * 0.5f, screen.getCentreY() - ext.y * 0.5f }, look);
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

    // Left column branding + S10000 squared logo
    g.setColour (pal.brandRed);
    g.setFont (juce::FontOptions (21.0f, juce::Font::bold));
    g.drawText ("ATLANTIS", 30, oy + 18, 140, 24, juce::Justification::centredLeft);
    g.setColour (pal.ink);
    g.setFont (juce::FontOptions (8.8f, juce::Font::bold));
    g.drawText ("MIDI STEREO DIGITAL SAMPLER", s1kLcdRect.getX(), oy + 24, 220, 12, juce::Justification::centredLeft);
    drawS1000Logo (g, pal, static_cast<float> (s1kLcdRect.getRight() - 140), static_cast<float> (oy + 16));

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
    // Vertical 3.5" drive between the left column and the LCD: slot, shutter, eject button.
    g.drawText ("DISK", floppyRect.getX() - 10, floppyRect.getY() - 15, floppyRect.getWidth() + 20, 13, juce::Justification::centred);
    g.setColour (pal.floppyBg);
    g.fillRect (floppyRect);
    g.setColour (pal.ink);
    g.drawRect (floppyRect, 1);
    g.setColour (pal.floppySlot);
    const juce::Rectangle<int> slot    (floppyRect.getCentreX() - 3, floppyRect.getY() + 16, 7, floppyRect.getHeight() - 70);
    const juce::Rectangle<int> shutter (floppyRect.getCentreX() - 11, floppyRect.getY() + 90, 23, 72);
    const juce::Rectangle<int> eject   (floppyRect.getX() + 10, floppyRect.getBottom() - 36, floppyRect.getWidth() - 20, 22);
    g.fillRect (slot);
    g.fillRect (shutter);
    g.fillRect (eject);
    if (pal.isManualPrint)
    {
        g.setColour (pal.plate);
        g.fillRect (slot.reduced (2));
        g.fillRect (shutter.reduced (2));
        g.fillRect (eject.reduced (2));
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
    {
        fLabels = { "SLCT", "REC1", "REC2", "TRIM", "LOOP", "REV", "TIME", "RATE" };
        if (const char* action = s1000SampleActionLabel (activePage))
            fLabels[7] = action;
    }
    else if (activeMode == Mode::Disk)
        fLabels = { "LOAD", "SAVE", "VOL-", "VOL+", "CLR", "HDSK", "S900", "INFO" };
    else if (activeMode == Mode::Play)
        fLabels = { "SLCT", "RNUM", "RESP", "DEL", "DISK", "VOL-", "VOL+", "PLAY" };
    else if (activeMode == Mode::Midi)
        fLabels = { "OMNI", "BEND", "POLY", "VELF", "VELL", "TEST", "DUMP", "SCSI" };

    if (isOn)
    {
        // 240x64 dots; text on a 40x8 grid of 6x8 cells. Row r of text starts at dot y = 8r.
        constexpr int kAdv = 6;
        lcd::PixelLcd px (240, 64);
        px.overrideGlyph ('\\', kGlyphBackslash);
        px.overrideGlyph ('~',  kGlyphTilde);
        auto put = [&px] (int col, int row, const juce::String& s, bool inverse = false)
        {
            px.text (col * kAdv, row * 8, s.substring (0, 40 - col).toStdString(), kAdv, inverse);
        };

        // Bottom row: eight 5-column soft-key legends. As on the S1000, the current page's
        // legend is plain and the others are inverse blocks with a 1-dot gap between them.
        for (int i = 0; i < 8; ++i)
        {
            const juce::String label (fLabels[static_cast<size_t> (i)]);
            const int x0 = i * 30;
            const int tx = x0 + (29 - (label.length() * kAdv - 1)) / 2;
            if (i == s1kSubPage)
                px.text (tx, 56, label.toStdString(), kAdv);
            else
            {
                px.fillRect (x0, 56, 29, 8, true);
                for (int c = 0; c < label.length(); ++c)
                {
                    const auto* rows = px.glyph (static_cast<char> (label[c]));
                    for (int r = 0; r < 8; ++r)
                        for (int b = 0; b < 5; ++b)
                            if ((rows[r] >> (4 - b)) & 1)
                                px.set (tx + c * kAdv + b, 56 + r, false);
                }
            }
        }

        const auto kg = processor.getActiveKeygroupSnapshot (selectedKeygroup);
        const juce::String pName = processor.getPatchName().isNotEmpty() ? processor.getPatchName().toUpperCase().substring (0, 12) : "PLACEHOLDER";
        const juce::String kgStr = editAllScope ? "ALL " : ("KG" + fmtUnsigned2 (selectedKeygroup + 1));

        // SELECT PROG, first soft key: the page the S1000 shows at power-on.
        const bool programsPage = (activeMode == Mode::Play && s1kSubPage == 0);

        // EDIT PROG, EDIT SAMPLE and DISK pages carry their own top line (see below); other
        // pages get an inverse row across the full width: unit, program, keygroup, voices in use.
        const bool ownTopLine = activeMode == Mode::EditProgram || activeMode == Mode::EditSample || activeMode == Mode::Disk;

        if (! programsPage && ! ownTopLine)
            put (0, 0, (" S10000 " + pName.paddedRight (' ', 12) + " " + kgStr + "  "
                    + juce::String (processor.getActiveVoices()) + "/16V").paddedRight (' ', 40), true);

        // Rows below the top-line rule sit 3 dots lower than the 8-dot text grid so the rule
        // has clear space above and below; five rows end at dot 50, above the soft keys.
        constexpr int kTop = 11;
        auto putAt = [&px] (int col, int y, const juce::String& s, bool inverse = false)
        {
            px.text (col * kAdv, y, s.substring (0, 40 - col).toStdString(), kAdv, inverse);
        };

        // A page parameter's value as the LCD shows it.
        auto fieldText = [this] (const FlatParam& p) -> juce::String
        {
            const int iv = static_cast<int> (std::llround (p.value));
            if (p.apvtsId == "recMode")           return iv != 0 ? "STEREO" : "MONO";
            if (p.apvtsId == "recSource")         return iv != 0 ? "OUTPUT" : "INPUT";
            if (p.apvtsId == "recStart")          return iv == 1 ? "MIDI NOTE" : (iv == 2 ? "AT ONCE" : "INPUT LEVEL");
            if (p.apvtsId == "recBw1k")           return iv != 0 ? "20kHz" : "10kHz";
            if (p.apvtsId == "recRoot")           return juce::MidiMessage::getMidiNoteName (iv, true, true, 3);
            if (p.apvtsId == "recTime")           return juce::String (iv / 10.0, 1) + "s";
            if (p.apvtsId == "recTrig")           return juce::String (iv) + "dB";
            if (p.apvtsId == "sampSelect")
            {
                const auto sk = processor.getActiveKeygroupSnapshot (iv - 1);
                return fmtUnsigned2 (iv) + " " + (sk.sound != nullptr ? shownSampleName (sk.sound->name) : juce::String ("-"));
            }
            if (p.apvtsId == "recTake")           return processor.getTakeCount() > 0 ? processor.getTakeName (iv) : juce::String ("none");
            if (p.isBool)                         return iv != 0 ? "ON" : "OFF";
            if (p.apvtsId == "s1kPan")            return iv == 0 ? "MID" : (iv < 0 ? "L" : "R") + juce::String (std::abs (iv)).paddedLeft ('0', 2);
            if (p.apvtsId == "sampReplayMode")    return iv == 0 ? "NO LOOP" : (iv == 1 ? "LOOP" : "ALT");
            if (p.apvtsId == "resamplePreset")    return iv == 0 ? "1/2" : (iv == 1 ? "2/3" : "3/4");
            if (p.apvtsId.endsWith ("Pct"))       return juce::String (iv) + "%";
            if (p.minV < 0.0)                     return fmtSigned2 (iv);
            if (p.maxV > 999.0)                   return juce::String (iv);
            if (p.maxV > 99.0)                    return fmtUnsigned3 (iv);
            return fmtUnsigned2 (iv);
        };
        auto fieldLabel = [] (const FlatParam& p) { return p.name.toLowerCase().trimCharactersAtEnd ("% "); };

        // Parameters down the page, label left and value right, the cursor field inverse.
        auto putParamList = [&] (int labelCol, int valueCol)
        {
            for (size_t i = 0; i < pageParams.size() && i < 5; ++i)
            {
                const int y = kTop + 8 * static_cast<int> (i);
                putAt (labelCol, y, fieldLabel (pageParams[i]));
                putAt (valueCol, y, fieldText (pageParams[i]).paddedLeft (' ', 3), static_cast<int> (i) == selectedParamIdx);
            }
        };

        // EDIT SAMPLE page names by panel page; the S1000 soft keys map onto these.
        auto samplePageTitle = [this]() -> juce::String
        {
            switch (activePage)
            {
                case 3: return "SLCT"; case 5: return "REV";  case 6: return "TRIM";
                case 8: return "LOOP"; case 10: return "RATE"; case 14: return "TIME";
                case 15: return "REC1"; case 16: return "REC2";
                default: return "SMPL";
            }
        };

        VirtualS950Processor::S1000DiskView diskView;
        const bool haveS1000Disk = activeMode == Mode::Disk && processor.getS1000DiskView (diskView);

        if (ownTopLine)
        {
            /*
             * The manual (v2.0) puts each page's context on its top line: keygroup, ONE/ALL
             * and program in EDIT PROG (pp. 52-53); media, partition and volume in DISK
             * (p. 69). EDIT SAMPLE shows the sample being edited. The layout below the line
             * is reconstructed from the manual's descriptions, not from photos.
             */
            juce::String title, rest;
            if (activeMode == Mode::EditProgram)
            {
                const int kgTotal = juce::jmax (1, processor.getActiveKeygroupCount());
                title = fLabels[static_cast<size_t> (s1kSubPage)];
                rest  = "KG" + juce::String (selectedKeygroup + 1).paddedLeft (' ', 2) + "/" + juce::String (kgTotal)
                      + "  " + (editAllScope ? "ALL" : "ONE") + "  prog:" + pName;
            }
            else if (activeMode == Mode::EditSample)
            {
                title = samplePageTitle();
                rest  = kg.sound != nullptr
                          ? shownSampleName (kg.sound->name).paddedRight (' ', 12)
                              + " " + juce::String (kg.sound->sourceRate) + "Hz" + (kg.sound->audioR.empty() ? " MONO" : " ST")
                          : juce::String ("no sample in memory");
            }
            else
            {
                title = "DISK";
                if (haveS1000Disk)
                    rest = diskView.media + (diskView.partition.isNotEmpty() ? " " + diskView.partition + ":" : juce::String())
                         + " vol " + juce::String (diskView.volumeIndex + 1) + "/" + juce::String (diskView.volumeCount);
                else if (processor.getProgramNames().size() > 0)
                    rest = "FLOPPY  S900 disk, read only";
                else
                    rest = "! ! No DISK ! !";
            }
            put (0, 0, title, true);
            put (static_cast<int> (title.length()) + 1, 0, rest);
            px.hline (0, 239, 9);
        }

        if (programsPage)
        {
            /*
             * PROGRAMS IN MEMORY, laid out after photos of stock S1000/S1100 screens: inverse
             * title over the left pane, volume in brackets to its right, a 1-dot divider, the
             * program list on the left and the selection on the right, with the value being
             * edited in inverse. With nothing loaded the S1000 holds one program named
             * TEST PROGRAM, which is what this page shows in that case.
             */
            constexpr int kSplitCol = 19;                 // left pane: text columns 0-18
            constexpr int kDividerX = kSplitCol * kAdv + 2;

            auto names = processor.getProgramNames();
            if (names.isEmpty())
                names.add (processor.getPatchName().isNotEmpty() ? processor.getPatchName() : juce::String ("TEST PROGRAM"));
            const int count = names.size();
            const int sel   = juce::jlimit (0, count - 1, processor.getSelectedProgram());

            put (0, 0, "PROGRAMS IN MEMORY", true);
            auto vol = processor.getS1000VolumeLabel();
            if (vol.startsWith ("NO ")) vol = "NO VOL. READ";
            put (kSplitCol + 1, 0, "(vol: " + vol.substring (0, 12) + ")");

            px.vline (kDividerX, 8, 54);

            // Up to six programs, scrolled so the selected one stays in view; * marks it.
            constexpr int kListRows = 6;
            const int first = juce::jlimit (0, juce::jmax (0, count - kListRows), sel - kListRows / 2);
            for (int i = 0; i < kListRows && first + i < count; ++i)
            {
                const int idx = first + i;
                put (0, 1 + i, juce::String (idx == sel ? "*" : " ")
                                 + juce::String (idx + 1).paddedLeft (' ', 3) + " "
                                 + names[idx].toUpperCase().substring (0, kSplitCol - 5));
            }

            constexpr int rc = kSplitCol + 1;
            put (rc + 1, 1, juce::String (count) + " program(s)");
            put (rc + 1, 2, juce::String (sel + 1) + " now active");
            put (rc, 3, "PROGRAM NUMBER:");
            put (rc + 15, 3, juce::String (sel + 1).paddedLeft (' ', 3), true);
            put (rc, 4, "DATA knob to select");
        }
        else if (activeMode == Mode::EditSample)
        {
            // TRIM, LOOP and REV show the waveform under one line of fields; SLCT, TIME and
            // RATE list their parameters. ENT/PLAY plays; F8 runs the page's operation.
            const bool wavePage = activePage == 5 || activePage == 6 || activePage == 8;
            if (wavePage)
            {
                // Short field names as the S1000 prints them on its trim and loop pages.
                auto shortName = [] (const FlatParam& p) -> juce::String
                {
                    if (p.apvtsId == "sampStart")      return "start:";
                    if (p.apvtsId == "sampEnd")        return "end:";
                    if (p.apvtsId == "loopAt")         return "at:";
                    if (p.apvtsId == "loopLen")        return "lgth:";
                    if (p.apvtsId == "sampReplayMode") return "";
                    return p.name.toLowerCase() + ":";
                };
                int col = 0;
                if (activePage == 5)
                    putAt (0, kTop, "REV reverses the sample");
                else
                {
                    for (size_t i = 0; i < pageParams.size(); ++i)
                    {
                        const auto label = shortName (pageParams[i]);
                        const auto value = fieldText (pageParams[i]);
                        putAt (col, kTop, label);
                        col += label.length();
                        const bool here = static_cast<int> (i) == selectedParamIdx;
                        if (here && isFrameField (pageParams[i].apvtsId))
                        {
                            // The cursor sits on one digit of a sample position; DATA steps by it.
                            const int width = juce::String (static_cast<int> (pageParams[i].maxV)).length();
                            const auto padded = value.paddedLeft ('0', width);
                            const int at = juce::jlimit (0, width - 1, width - 1 - frameDigit);
                            putAt (col, kTop, padded);
                            putAt (col + at, kTop, padded.substring (at, at + 1), true);
                            col += width + 1;
                            continue;
                        }
                        putAt (col, kTop, value, here);
                        col += value.length() + 1;
                    }
                }

                // Waveform below the fields, one peak per dot column.
                constexpr int wy = kTop + 9, wh = 35;
                px.rect (0, wy, 240, wh);
                const int midY = wy + wh / 2;
                px.hline (1, 238, midY);
                std::vector<float> peaks;
                processor.getActiveSampleWaveform (selectedKeygroup, peaks, 236);
                for (size_t i = 0; i < peaks.size(); ++i)
                {
                    const int hgt = static_cast<int> (std::round (juce::jlimit (0.0f, 1.0f, peaks[i]) * (wh / 2 - 2)));
                    px.vline (2 + static_cast<int> (i), midY - hgt, midY + hgt);
                }
                auto marker = [&px] (int x) { for (int y = wy + 1; y < wy + wh - 1; y += 2) px.set (x, y); };
                if (activePage == 6)
                {
                    const int n = kg.sound != nullptr ? juce::jmax (1, static_cast<int> (kg.sound->audio.size())) : 1;
                    marker (1 + static_cast<int> ((238LL * (kg.sound != nullptr ? kg.sound->playFrom  : 0)) / n));
                    marker (1 + static_cast<int> ((238LL * (kg.sound != nullptr ? kg.sound->playEnd() : n)) / n));
                }
                else if (activePage == 8 && kg.sound != nullptr && kg.sound->loops && ! kg.sound->audio.empty())
                {
                    const int n = static_cast<int> (kg.sound->audio.size());
                    marker (1 + static_cast<int> ((238LL * kg.sound->loopFrom) / n));
                    marker (1 + static_cast<int> ((238LL * kg.sound->loopTo) / n));
                }
            }
            else if (activePage == 16)
            {
                // REC2: trigger level and monitor, the level meter with the trigger marked,
                // and what the recorder is doing.
                putParamList (1, 16);
                constexpr int my = 29, mh = 7;   // below the two parameter rows (11..26)
                px.rect (0, my, 240, mh);
                auto dbToX = [] (float db) { return 1 + juce::jlimit (0, 237, juce::roundToInt ((db + 60.0f) / 60.0f * 237.0f)); };
                if (inputMeter > 0.0f)
                    for (int x = 1; x < dbToX (juce::Decibels::gainToDecibels (inputMeter)); ++x)
                        px.vline (x, my + 2, my + mh - 3);
                const int tx = dbToX (processor.recordSetup.triggerDb);
                px.vline (tx, my - 2, my + mh + 1);
                // Scale under the meter: dot rows 37..44, then the status line at 45..52,
                // clear of the soft-key legends at 56.
                putAt (0, 37, "-60dB");
                putAt (37, 37, "0dB");
                putAt (juce::jlimit (6, 34, tx / kAdv), 37, "T");
                const auto st = processor.getRecordState();
                juce::String line;
                if      (st == s950::Recorder::Armed)     line = "ARMED: waiting to start  ENT=STOP";
                else if (st == s950::Recorder::Recording) line = "RECORDING " + juce::String (juce::roundToInt (processor.getRecordProgress() * 100.0f)) + "%   ENT=STOP";
                else if (! processor.recordSetup.fromOutput && processor.getInputChannelCount() == 0)
                                                          line = "INPUT OFF: turn on in audio settings";
                else if (processor.getTakeCount() > 0)    line = processor.getTakeName (processor.getTakeCount() - 1) + " recorded   ENT=ARM";
                else                                      line = "ENT=ARM";
                putAt (0, 45, line, st == s950::Recorder::Recording);
            }
            else
            {
                putParamList (1, 16);
                if (activePage == 10 || activePage == 14)
                    putAt (30, kTop, "ENT=GO");
            }
        }
        else if (activeMode == Mode::EditProgram && (activePage == 9 || activePage == 10))
        {
            const bool isVcf = (activePage == 9);
            const int a = isVcf ? kg.vcfAttack  : kg.vcaAttack;
            const int d = isVcf ? kg.vcfDecay   : kg.vcaDecay;
            const int s = isVcf ? kg.vcfSustain : kg.vcaSustain;
            const int r = isVcf ? kg.vcfRelease : kg.vcaRelease;
            // Envelope plot below the rule in the left 25 columns; values to its right.
            constexpr int x0 = 0, y0 = kTop + 1, pw = 150, ph = 41;
            px.rect (x0, y0, pw, ph);
            const float w = static_cast<float> (pw - 8);
            const int xA = x0 + 4;
            const int yBot = y0 + ph - 4, yTop = y0 + 3;
            const int x1 = xA + static_cast<int> (w * (0.05f + 0.25f * static_cast<float> (a) / 99.0f));
            const int x2 = x1 + static_cast<int> (w * (0.05f + 0.25f * static_cast<float> (d) / 99.0f));
            const int x3 = x2 + static_cast<int> (w * 0.18f);
            const int x4 = x3 + static_cast<int> (w * (0.05f + 0.22f * static_cast<float> (r) / 99.0f));
            const int ySus = yBot - ((yBot - yTop) * s) / 99;
            px.line (xA, yBot, x1, yTop);
            px.line (x1, yTop, x2, ySus);
            px.line (x2, ySus, x3, ySus);
            px.line (x3, ySus, x4, yBot);

            putParamList (26, 36);
        }
        else if (activeMode == Mode::EditProgram)
        {
            const int kgTotal = juce::jmax (1, processor.getActiveKeygroupCount());
            if (s1kSubPage == 1)
            {
                // SPAN: up to four keyboards (MIDI 0-127, one dot per note) with each
                // keygroup's span as a bar beneath, and the KG/LOW/HIGH/TUNE table beside them.
                constexpr int kbX = 0, kbW = 128;
                putAt (23, kTop, "KG LOW  HIGH TUNE");
                const int firstKg = juce::jlimit (0, juce::jmax (0, kgTotal - 4), selectedKeygroup);
                for (int i = 0; i < 4 && firstKg + i < kgTotal; ++i)
                {
                    const int idx = firstKg + i;
                    const auto k  = processor.getActiveKeygroupSnapshot (idx);
                    const int y   = kTop + 9 + i * 9;
                    px.rect (kbX, y, kbW + 2, 5);
                    for (int n = 0; n < 128; ++n)
                    {
                        const int pc = n % 12;
                        if (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10)
                            px.vline (kbX + 1 + n, y + 1, y + 2);   // black keys: upper part only
                        else if (pc == 0)
                            px.set (kbX + 1 + n, y + 3);            // C marks along the bottom
                    }
                    px.hline (kbX + 1 + k.lowKey, kbX + 1 + std::max (k.lowKey, k.highKey), y + 6);
                    const int semi = static_cast<int> (std::llround (k.zoneTranspose));
                    putAt (23, y - 1, juce::String (idx + 1).paddedLeft (' ', 2) + " "
                                    + midiNoteName (k.lowKey).paddedRight (' ', 4) + " "
                                    + midiNoteName (k.highKey).paddedRight (' ', 4) + " "
                                    + fmtSigned2 (semi),
                         false);
                    if (idx == selectedKeygroup)
                        px.invertRect (23 * kAdv - 1, y - 1, 2 * kAdv + 1, 8);
                }
            }
            else if (s1kSubPage == 5)
            {
                /*
                 * SMP1: the keygroup's velocity zones, up to four (manual pp. 57-58). The
                 * engine holds each zone as its own keygroup entry over the same key span,
                 * which is how S1000 disk programs load, so the zones listed are the entries
                 * that share the selected keygroup's span. The cursor fields (xfd, then
                 * v-hi, pitch and one-shot) belong to the selected entry.
                 */
                const auto selKg = processor.getActiveKeygroupSnapshot (selectedKeygroup);
                putAt (0, kTop, "  sample     v-lo v-hi pitch 1sh xfd:");
                putAt (37, kTop, selKg.velocityCrossfade ? "ON " : "OFF", selectedParamIdx == 0);
                int row = 0;
                for (int i = 0; i < kgTotal && row < 4; ++i)
                {
                    const auto z = processor.getActiveKeygroupSnapshot (i);
                    if (z.lowKey != selKg.lowKey || z.highKey != selKg.highKey) continue;
                    const int  y   = kTop + 9 + 8 * row;
                    const bool sel = (i == selectedKeygroup);
                    const auto name = z.sound != nullptr ? juce::String (z.sound->name).toUpperCase().substring (0, 10) : juce::String ("--");
                    putAt (0,  y, juce::String (row + 1) + " " + name);
                    putAt (13, y, fmtUnsigned3 (z.velocityFrom));
                    putAt (18, y, fmtUnsigned3 (juce::jmin (127, z.velocityTo)), sel && selectedParamIdx == 1);
                    putAt (23, y, z.constantPitch ? "CONST" : "TRACK",          sel && selectedParamIdx == 2);
                    putAt (29, y, z.oneShot ? "ON " : "OFF",                    sel && selectedParamIdx == 3);
                    ++row;
                }
            }
            else
            {
                putParamList (1, 16);
            }
        }
        else if (activeMode == Mode::Disk)
        {
            /*
             * DISK (manual p. 69): the volume on the left, its files on the right with a type
             * letter (p program, S sample, D drum settings) and the share of memory each takes
             * when loaded. S900 disks list their programs marked *, read only.
             */
            constexpr int kSplitCol = 19;
            constexpr int kDividerX = kSplitCol * kAdv + 2;
            // Observation: "1048064=100%" (manual p. 34): the standard S1000's 2 MB of memory in 16-bit words.
            constexpr double kMemoryWords = 1048064.0;

            if (haveS1000Disk)
            {
                int progs = 0, samps = 0;
                for (const auto& f : diskView.files)
                {
                    if (f.type == 'p') ++progs;
                    else if (f.type == 's') ++samps;
                }
                putAt (0, kTop,      "volume: " + diskView.volume.toUpperCase().substring (0, kSplitCol - 9));
                putAt (0, kTop + 8,  juce::String (progs) + " programs");
                putAt (0, kTop + 16, juce::String (samps) + " samples");
                putAt (0, kTop + 24, juce::String (static_cast<int> (diskView.files.size())) + " files");
                putAt (0, kTop + 32, "F3/F4 change vol");
                px.vline (kDividerX, kTop, 54);

                for (int i = 0; i < 5 && i < static_cast<int> (diskView.files.size()); ++i)
                {
                    const auto& f = diskView.files[static_cast<size_t> (i)];
                    const char letter = f.type == 'p' ? 'p' : static_cast<char> (std::toupper (static_cast<unsigned char> (f.type)));
                    const int pct = juce::jmax (1, static_cast<int> (std::ceil (100.0 * (f.bytes / 2.0) / kMemoryWords)));
                    putAt (kSplitCol + 1, kTop + 8 * i, f.name.toUpperCase().substring (0, 12).paddedRight (' ', 12)
                                                         + " " + juce::String::charToString (letter)
                                                         + juce::String (pct).paddedLeft (' ', 4) + "%");
                }
            }
            else if (processor.getProgramNames().size() > 0)
            {
                const auto names = processor.getProgramNames();
                putAt (0, kTop, juce::String (names.size()) + " S900 programs");
                px.vline (kDividerX, kTop, 54);
                for (int i = 0; i < 5 && i < names.size(); ++i)
                    putAt (kSplitCol + 1, kTop + 8 * i, names[i].toUpperCase().substring (0, 12).paddedRight (' ', 12) + " *");
            }
            else
            {
                putAt (0, kTop + 8,  "No disk image loaded.");
                putAt (0, kTop + 24, "F1 LOAD opens an S1000 or S900 image,");
                putAt (0, kTop + 32, "or a WAV file.");
            }
        }
        else
        {
            put (0, 1, lcdLine1);
            put (0, 2, lcdLine2);

            // Key span of the selected keygroup across MIDI notes 0-127 (text row 3).
            constexpr int by = 26, bh = 7;
            px.rect (0, by, 240, bh);
            const int xLo = 1 + (238 * kg.lowKey) / 127;
            const int xHi = 1 + (238 * std::max (kg.lowKey + 1, kg.highKey)) / 127;
            px.fillRect (xLo, by + 2, std::max (2, xHi - xLo), bh - 4, true);

            put (0, 5, "SPAN " + midiNoteName (kg.lowKey) + "-" + midiNoteName (kg.highKey)
                       + " VEL " + fmtUnsigned3 (kg.velocityFrom) + "-" + fmtUnsigned3 (kg.velocityTo)
                       + " XF " + (kg.velocityCrossfade ? "ON" : "OFF"));
            put (0, 6, "DOUBLE-CLICK PANEL FOR REAR VIEW");
        }

        LcdLook look;
        look.pitch = kS10000Pitch;
        look.dot   = kS10000Dot;
        const auto field = pal.isManualPrint ? s1kScreenBg : kS10000Field;
        const auto ink   = pal.isManualPrint ? s1kInk      : kS10000Ink;
        look.lit = field.interpolatedWith (ink, pal.isManualPrint ? 1.0f : juce::jlimit (0.45f, 1.0f, 0.45f + 0.55f * lcdContrast));

        g.setColour (field);
        g.fillRect (scr.reduced (1));
        const auto ext = lcdExtent (look, px);
        paintPixelLcd (g, px, { scr.getCentreX() - ext.x * 0.5f, scr.getCentreY() - ext.y * 0.5f }, look);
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
    // Keypad under the wheels: legends above each key, as on the S9500 keypad.
    {
        const auto first = s1kKeypad.front().bounds, last = s1kKeypad.back().bounds;
        const juce::Rectangle<int> kpBox (first.getX() - 8, first.getY() - 18, last.getRight() - first.getX() + 16, last.getBottom() - first.getY() + 26);
        g.setColour (pal.keypadBg);
        g.fillRect (kpBox);
        g.setColour (pal.ink);
        g.drawRect (kpBox, 1.2f);
        for (const auto& kb : s1kKeypad)
        {
            const bool lit = kb.id == 23 && previewNote >= 0;
            g.setColour (pal.keypadText);
            g.setFont (juce::FontOptions (8.2f, juce::Font::bold));
            g.drawText (kb.label, kb.bounds.getX() - 6, kb.bounds.getY() - 12, kb.bounds.getWidth() + 12, 10, juce::Justification::centred);
            g.setColour (lit ? pal.ink : (kb.isBlue ? pal.keypadNumCap : pal.keypadNavCap));
            g.fillRect (kb.bounds);
            g.setColour (pal.ink);
            g.drawRect (kb.bounds, 1.2f);
        }
    }

    // Input panel: REC LEVEL, MAIN VOLUME and MONITOR knobs, the REC GAIN slider and the
    // two XLR inputs. MONITOR is not on the S1000; it is kept here because it sets the
    // plugin's output drive. REC GAIN is drawn at MID and is not connected to anything.
    g.setColour (pal.ink);
    g.drawRect (s1kInputPanelRect, 1.2f);
    drawFlatKnob (g, pal, recKnobRect.getCentre().toFloat(), 19.0f, recNorm, pal.knobRecBar, "REC LEVEL",   "", true);
    drawFlatKnob (g, pal, outKnobRect.getCentre().toFloat(), 19.0f, outNorm, pal.knobOutBar, "MAIN VOLUME", "", true);
    drawFlatKnob (g, pal, monKnobRect.getCentre().toFloat(), 19.0f, monNorm, pal.knobMonBar, "MONITOR",     "", true);

    g.setColour (pal.ink);
    g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
    g.drawText ("REC GAIN", s1kRecGainRect.getX(), s1kRecGainRect.getY() - 14, s1kRecGainRect.getWidth(), 11, juce::Justification::centred);
    g.setColour (pal.floppySlot);
    g.fillRect (s1kRecGainRect.withSizeKeepingCentre (s1kRecGainRect.getWidth(), 4));
    g.setColour (pal.isManualPrint ? pal.plate : pal.keypadNavCap);
    const juce::Rectangle<int> gainThumb (s1kRecGainRect.getCentreX() - 9, s1kRecGainRect.getY(), 18, s1kRecGainRect.getHeight());
    g.fillRect (gainThumb);
    g.setColour (pal.ink);
    g.drawRect (gainThumb, 1);
    g.setFont (juce::FontOptions (7.5f, juce::Font::bold));
    const int third = s1kRecGainRect.getWidth() / 3;
    g.drawText ("LOW",  s1kRecGainRect.getX(),             s1kRecGainRect.getBottom() + 3, third, 10, juce::Justification::centredLeft);
    g.drawText ("MID",  s1kRecGainRect.getX() + third,     s1kRecGainRect.getBottom() + 3, third, 10, juce::Justification::centred);
    g.drawText ("HIGH", s1kRecGainRect.getX() + 2 * third, s1kRecGainRect.getBottom() + 3, third, 10, juce::Justification::centredRight);

    // Input meter, a vertical bar at the panel's right edge. "OFF" when no input channels
    // are enabled, which is how a host that never turned the input on leaves it.
    {
        const auto meter = juce::Rectangle<int> (s1kInputPanelRect.getRight() - 12, s1kInputPanelRect.getY() + 10, 6, s1kInputPanelRect.getHeight() - 20);
        g.setColour (pal.floppySlot);
        g.fillRect (meter);
        if (processor.getInputChannelCount() > 0)
        {
            const int h = juce::roundToInt (juce::jlimit (0.0f, 1.0f, inputMeter) * meter.getHeight());
            g.setColour (inputMeter >= 0.99f ? juce::Colours::red : juce::Colour (0xff4caf50));
            g.fillRect (meter.withTop (meter.getBottom() - h));
        }
        else
        {
            g.setColour (pal.ink);
            g.setFont (juce::FontOptions (7.0f, juce::Font::bold));
            g.drawText ("OFF", meter.getX() - 8, meter.getBottom() + 1, 22, 8, juce::Justification::centred);
        }
    }

    g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
    g.drawText ("REC IN", s1kXlrLeftRect.getX(), s1kXlrLeftRect.getY() - 16, s1kXlrRightRect.getRight() - s1kXlrLeftRect.getX(), 11, juce::Justification::centred);
    for (auto [r, label] : { std::pair { s1kXlrLeftRect, "L" }, std::pair { s1kXlrRightRect, "R" } })
    {
        // XLR socket in a square plate, three pin holes in a triangle.
        g.setColour (pal.ink);
        g.drawRect (r, 1.2f);
        const auto c = r.getCentre().toFloat();
        const float rad = r.getWidth() * 0.36f;
        g.setColour (pal.isManualPrint ? pal.plate : pal.ink);
        g.fillEllipse (c.x - rad, c.y - rad, rad * 2.0f, rad * 2.0f);
        g.setColour (pal.ink);
        g.drawEllipse (c.x - rad, c.y - rad, rad * 2.0f, rad * 2.0f, 1.4f);
        g.setColour (pal.isManualPrint ? pal.ink : pal.plate);
        for (float a : { -2.6f, -0.55f, 1.57f })
            g.fillEllipse (c.x + std::cos (a) * rad * 0.5f - 2.5f, c.y + std::sin (a) * rad * 0.5f - 2.5f, 5.0f, 5.0f);
        g.setColour (pal.ink);
        g.drawText (label, r.getX(), r.getBottom() + 3, r.getWidth(), 11, juce::Justification::centred);
    }
}

void VirtualS950Editor::handleS1000Key (int id)
{
    const bool haveField = ! pageParams.empty();
    const auto field = static_cast<size_t> (juce::jlimit (0, juce::jmax (0, static_cast<int> (pageParams.size()) - 1), selectedParamIdx));

    if (id >= 0 && id <= 9)
    {
        if (activeMode == Mode::Play && s1kSubPage == 0)
        {
            // PROGRAMS IN MEMORY: a digit picks that program number.
            const int nProgs = processor.getProgramNames().size();
            if (nProgs > 0 && id > 0)
            {
                processor.selectProgram (juce::jlimit (0, nProgs - 1, id - 1));
                syncParamsFromProcessor();
                updateLcdText();
                repaint();
            }
            return;
        }
        if (! haveField) return;

        // Digits type a value into the field under the cursor, up to three of them; the value
        // takes effect as typed and is clamped to the field's range.
        if (isFrameField (pageParams[field].apvtsId))
        {
            // "The digit is entered at the rightmost highlighted position, and the cursor
            // moves one position to the right" (manual v2.0, p. 19).
            const auto place = static_cast<long long> (std::llround (std::pow (10.0, frameDigit)));
            const auto value = static_cast<long long> (std::llround (pageParams[field].value));
            const auto old   = (value / place) % 10;
            setParamValue (field, static_cast<double> (value + (id - old) * place));
            frameDigit = juce::jmax (0, frameDigit - 1);
            repaint();
            return;
        }
        if (s1kTyped.length() >= 3) s1kTyped.clear();
        s1kTyped << id;
        const double sign = pageParams[field].value < 0.0 ? -1.0 : 1.0;
        setParamValue (field, sign * s1kTyped.getDoubleValue());
        repaint();
        return;
    }

    s1kTyped.clear();
    switch (id)
    {
        /*
         * +/< and -/> do not change the value. In a number they move the cursor across its
         * digits, which sets how much one click of DATA is worth: "Use the +/< button to
         * position the cursor at the left of a numeric field, and the -/> button to highlight
         * digits to the right, one at a time" (manual v2.0, p. 19). So +/< goes to the
         * leftmost digit in one press and -/> steps right. In a signed field they give the
         * sign.
         */
        case 10:                                                                                  // +/<
        case 11:                                                                                  // -/>
            if (! haveField) break;
            if (isFrameField (pageParams[field].apvtsId))
            {
                if (id == 10) putCursorOnTopDigit();
                else          frameDigit = juce::jmax (0, frameDigit - 1);
            }
            else if (pageParams[field].minV < 0.0)
            {
                const double mag = std::abs (pageParams[field].value);
                setParamValue (field, id == 10 ? mag : -mag);
            }
            break;
        case 20:                                                                                  // MARK
            s1kHasMark  = true;
            s1kMarkMode = activeMode;
            s1kMarkPage = activePage;
            s1kMarkSub  = s1kSubPage;
            break;
        case 21:                                                                                  // JUMP
            if (s1kHasMark)
            {
                // Swap the current page with the marked one, so JUMP toggles between them.
                const Mode m = s1kMarkMode;
                const int  pg = s1kMarkPage, sub = s1kMarkSub;
                s1kMarkMode = activeMode;
                s1kMarkPage = activePage;
                s1kMarkSub  = s1kSubPage;
                selectModeAndPage (m, pg);
                s1kSubPage = sub;
                rebuildPageParams();
                updateLcdText();
            }
            break;
        case 22: break;                                                                           // NAME: letter entry not implemented
        case 23:                                                                                  // ENT/PLAY
            if (activeMode == Mode::EditSample && activePage == 16)
            {
                toggleRecording();
                return;
            }
            /*
             * On the S1000, ENT/PLAY plays and does nothing else. "By pressing the ENT/PLAY
             * button, you can hear the effect of setting the start and end points. However,
             * these changes will not be stored permanently until you press the CUT button"
             * (manual v2.0, p. 38); the same on the loop page (p. 40), and after a stretch or
             * a resample it "will replay the original sample" (pp. 47-48). What changes a
             * sample is a soft key: CUT, FIND, X-FD, REV, GO. See handleS1000Softkey.
             *
             * In EDIT SAMPLE it is the sample that is heard, at the pitch it was recorded at,
             * so the key played is the sample's own, brought inside the keygroup that holds it.
             */
            {
                const auto kg = processor.getActiveKeygroupSnapshot (selectedKeygroup);
                const bool hasSpan = kg.lowKey <= kg.highKey && kg.lowKey > 0;
                if (activeMode == Mode::EditSample && hasSpan && kg.sound != nullptr)
                    previewNote = juce::jlimit (kg.lowKey, kg.highKey, static_cast<int> (std::round (kg.sound->rootPitch)));
                else
                    previewNote = hasSpan ? kg.lowKey : processor.getMidiTestKey();
                processor.triggerPreviewNote (previewNote, processor.getMidiTestVel());
            }
            break;
        default: break;
    }
    repaint();
}

/// The EDIT SAMPLE pages that change the sample, and the name the S1000 gives the soft key that
/// does it (manual v2.0, pp. 38-48). Null on a page with nothing to carry out.
static const char* s1000SampleActionLabel (int page)
{
    switch (page)
    {
        case 6: case 7: return "CUT";
        case 8:         return "FIND";
        case 9:         return "X-FD";
        case 10: case 14: return "GO";
        default:        return nullptr;
    }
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
        // The S1000's EDIT SAMPLE soft keys (manual pp. 32-48): SLCT, REC1, REC2, then the
        // editing pages. REC1 and REC2 are panel pages 15 and 16, past the S950's 14.
        // On a page that changes the sample, F8 is that page's action key (CUT, FIND, X-FD,
        // GO) and not the way to RATE, which is reached from the other pages.
        if (fIdx == 7 && s1000SampleActionLabel (activePage) != nullptr)
        {
            executeActiveSampleAction();
            return;
        }
        if      (fIdx == 0) selectModeAndPage (Mode::EditSample, 3);  // SLCT / PARA
        else if (fIdx == 1) selectModeAndPage (Mode::EditSample, 15); // REC1 record setup
        else if (fIdx == 2) selectModeAndPage (Mode::EditSample, 16); // REC2 arm and meter
        else if (fIdx == 3) selectModeAndPage (Mode::EditSample, 6);  // TRIM
        else if (fIdx == 4) selectModeAndPage (Mode::EditSample, 8);  // LOOP
        else if (fIdx == 5)
        {
            selectModeAndPage (Mode::EditSample, 5);                  // REV (immediate execute)
            executeActiveSampleAction();
        }
        else if (fIdx == 6) selectModeAndPage (Mode::EditSample, 14); // TIME (CYCLIC/INTELL)
        else if (fIdx == 7) selectModeAndPage (Mode::EditSample, 10); // RATE (Resample)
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
    g.drawText (isS1000Model()
                    ? "ATLANTIS S10000  ·  REAR PARAMETER & KEYGROUP PANEL"
                    : "ATLANTIS S9500  ·  REAR PARAMETER & KEYGROUP PANEL",
                40, oy + 16, 460, 18, juce::Justification::centredLeft);

    g.setColour (pal.inkMuted);
    g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
    g.drawText ("DOUBLE-CLICK EMPTY GREYSPACE TO FLIP  ·  RIGHT-CLICK FOR SETTINGS",
                500, oy + 18, 550, 14, juce::Justification::centredRight);

    // Flat Settings button in rear header
    g.setColour (pal.plate);
    g.fillRect (settingsBtnRect);
    g.setColour (pal.ink);
    g.drawRect (settingsBtnRect, 1);
    g.setFont (juce::FontOptions (9.8f, juce::Font::bold));
    g.drawText ("SETTINGS", settingsBtnRect, juce::Justification::centred);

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
            "DISK 02: LOAD JSON / WAV / DISK IMAGE",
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
                                  ? "ATLANTIS S10000 · 16-BIT STEREO · 18dB/OCT DIGITAL LPF · 16 VOICES"
                                  : "ATLANTIS S9500 · 12-BIT MONO · 36dB/OCT MF6 LPF · 8 VOICES";
    g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
    g.drawText (sampInfo, 40, area.getBottom() - 28, 560, 18, juce::Justification::centredLeft);
    g.drawText (hwInfo,  600, area.getBottom() - 28, 560, 18, juce::Justification::centredRight);
}

bool VirtualS950Editor::isPointOnFrontControl (juce::Point<int> pt) const
{
    if (powerRect.contains (pt) || contrastRect.contains (pt) || floppyRect.contains (pt))
        return true;
    if (recKnobRect.contains (pt) || monKnobRect.contains (pt) || outKnobRect.contains (pt))
        return true;

    if (isS1000Model())
    {
        if (s1kLcdRect.contains (pt) || s1kCursorWheelRect.contains (pt)
            || s1kDataWheelRect.contains (pt))
            return true;
        for (const auto& kb : s1kKeypad)      if (kb.bounds.contains (pt)) return true;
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
    if (settingsBtnRect.contains (pt)) return true;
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

    // Right-click anywhere opens the Settings menu (S950 / S1000 model toggle & Front/Back flip)
    if (e.mods.isPopupMenu())
    {
        showSettingsMenu();
        return;
    }

    // Back panel interactions
    if (showingBack)
    {
        if (settingsBtnRect.contains (pt)) { showSettingsMenu(); return; }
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
                if (i == 7) { showSettingsMenu(); return; } // S1000 OPTION -> Settings menu
                s1kSubPage = 0;
                const Mode m = s1kModeMap[i];
                selectModeAndPage (m, m == Mode::EditProgram ? 6 : (m == Mode::Disk ? 2 : (m == Mode::EditSample ? 3 : 1)));
                return;
            }
        }

        for (const auto& kb : s1kKeypad)
        {
            if (kb.bounds.contains (pt))
            {
                handleS1000Key (kb.id);
                return;
            }
        }

        if (s1kCursorWheelRect.contains (pt) && ! pageParams.empty())
        {
            turnS1000Cursor (+1);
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
                setParamValue (static_cast<size_t> (selectedParamIdx), pageParams[static_cast<size_t> (selectedParamIdx)].value + fieldStep (static_cast<size_t> (selectedParamIdx)));
            else if (kb.id == 11 && ! pageParams.empty())
                setParamValue (static_cast<size_t> (selectedParamIdx), pageParams[static_cast<size_t> (selectedParamIdx)].value - fieldStep (static_cast<size_t> (selectedParamIdx)));
            else if (kb.id == 12 && ! pageParams.empty())
            {
                selectedParamIdx = (selectedParamIdx - 1 + static_cast<int> (pageParams.size())) % static_cast<int> (pageParams.size());
                putCursorOnTopDigit();
                repaint();
            }
            else if (kb.id == 13 && ! pageParams.empty())
            {
                // Inside a sample position, step down its digits before moving to the next field.
                if (isFrameField (pageParams[static_cast<size_t> (selectedParamIdx)].apvtsId) && frameDigit > 0)
                    --frameDigit;
                else
                {
                    selectedParamIdx = (selectedParamIdx + 1) % static_cast<int> (pageParams.size());
                    putCursorOnTopDigit();
                }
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
                if (activeMode == Mode::Rec && activePage == 7)
                    toggleRecording();
                // ENT executes EDIT SAMPLE actions (Reverse, Trim, Auto-Loop, X-Fade, Resample, Timestretch)
                else if (activeMode == Mode::EditSample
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
            setParamValue (idx, pageParams[idx].value + steps * fieldStep (idx));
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
    // The scroll wheel over the S1000's CURSOR knob turns it, either way.
    if (isS1000Model() && s1kCursorWheelRect.contains (e.getPosition()))
    {
        cursorScroll += wheel.deltaY;
        if (std::abs (cursorScroll) >= 0.05f)
        {
            turnS1000Cursor (cursorScroll < 0.0f ? +1 : -1);
            cursorScroll = 0.0f;
        }
        return;
    }
    const bool onWheel = isS1000Model() ? s1kDataWheelRect.contains (e.getPosition())
                                        : jogRect.contains (e.getPosition());
    if (onWheel && ! pageParams.empty())
    {
        const int dir = wheel.deltaY > 0.0f ? 1 : (wheel.deltaY < 0.0f ? -1 : 0);
        if (dir != 0)
        {
            jogAngle += dir * 0.25f;
            const auto idx = static_cast<size_t> (juce::jlimit (0, static_cast<int> (pageParams.size()) - 1, selectedParamIdx));
            setParamValue (idx, pageParams[idx].value + dir * fieldStep (idx));
        }
    }
}
