#include "PluginEditor.h"

#include <cmath>

namespace
{
    // Authentic Akai S950 1988 palette (matching docs/ui/atlantis-s950-plugin-mockup.svg)
    const juce::Colour kHeaderBg       { 0xff14181e };
    const juce::Colour kHeaderBorder   { 0xff2b333e };
    const juce::Colour kFaceplateTop   { 0xffeceef0 };
    const juce::Colour kFaceplateBot   { 0xffd7dce0 };
    const juce::Colour kFaceplateInk   { 0xff21262d };
    const juce::Colour kFaceplateMuted { 0xff5a636e };
    const juce::Colour kRackEarBg      { 0xff262c34 };
    const juce::Colour kBayBg          { 0xff232931 };
    const juce::Colour kBayBorder      { 0xff3a4452 };
    const juce::Colour kLcdBezel       { 0xff171c22 };
    const juce::Colour kLcdScreen      { 0xff0d3128 };
    const juce::Colour kLcdText        { 0xff74ffd8 };
    const juce::Colour kLcdDim         { 0xff3b8f7a };
    const juce::Colour kLedRedOn       { 0xffff3b30 };
    const juce::Colour kLedRedOff      { 0xff4c2424 };
    const juce::Colour kKeySlate       { 0xff46566a };
    const juce::Colour kKeySlateHi     { 0xff5c7089 };
    const juce::Colour kKeyAccent      { 0xffd94e34 };
    const juce::Colour kInspectorBg    { 0xff181c22 };
    const juce::Colour kInspectorCard  { 0xff212730 };
    const juce::Colour kMintAccent     { 0xff4de8be };
    const juce::Colour kAmberAccent    { 0xfff5b942 };

    juce::String midiNoteName (int note)
    {
        static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        note = juce::jlimit (0, 127, note);
        return juce::String (names[note % 12]) + juce::String ((note / 12) - 2);
    }

    void styleHardwareKnob (juce::Slider& s, juce::Label& l, const juce::String& caption,
                            double minV, double maxV, double step, juce::Colour textCol)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 52, 15);
        s.setRange (minV, maxV, step);
        s.setColour (juce::Slider::rotarySliderFillColourId,    kMintAccent);
        s.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff394350));
        s.setColour (juce::Slider::thumbColourId,               juce::Colours::white);
        s.setColour (juce::Slider::textBoxTextColourId,         textCol);
        s.setColour (juce::Slider::textBoxOutlineColourId,      juce::Colours::transparentBlack);
        s.setColour (juce::Slider::textBoxBackgroundColourId,   juce::Colours::transparentBlack);

        l.setText (caption, juce::dontSendNotification);
        l.setJustificationType (juce::Justification::centred);
        l.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        l.setColour (juce::Label::textColourId, textCol);
    }

    void styleInspectorSlider (juce::Slider& s, juce::Label& l)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 20);
        s.setColour (juce::Slider::trackColourId,             kMintAccent);
        s.setColour (juce::Slider::backgroundColourId,        juce::Colour (0xff2d3540));
        s.setColour (juce::Slider::thumbColourId,             juce::Colours::white);
        s.setColour (juce::Slider::textBoxTextColourId,       kLcdText);
        s.setColour (juce::Slider::textBoxBackgroundColourId, kLcdScreen);
        s.setColour (juce::Slider::textBoxOutlineColourId,    kBayBorder);

        l.setJustificationType (juce::Justification::centredLeft);
        l.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        l.setColour (juce::Label::textColourId, juce::Colour (0xffd2dae4));
    }

    void styleActionButton (juce::TextButton& b, juce::Colour bg, juce::Colour fg = juce::Colours::white)
    {
        b.setColour (juce::TextButton::buttonColourId,   bg);
        b.setColour (juce::TextButton::buttonOnColourId, bg.brighter (0.15f));
        b.setColour (juce::TextButton::textColourOffId,  fg);
        b.setColour (juce::TextButton::textColourOnId,   fg);
    }
}

VirtualS950Editor::VirtualS950Editor (VirtualS950Processor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setSize (1060, 650);

    // 8 authentic S950 mode buttons
    modeButtons = {{
        { Mode::Play,        "PLAY",        false, {} },
        { Mode::Rec,         "REC",         false, {} },
        { Mode::EditSample,  "EDIT SAMPLE", false, {} },
        { Mode::EditProgram, "EDIT PROG",   false, {} },
        { Mode::Midi,        "MIDI",        false, {} },
        { Mode::Utility,     "UTILITY",     true,  {} },
        { Mode::Disk,        "DISK",        false, {} },
        { Mode::MasterTune,  "MSTR TUNE",   false, {} }
    }};

    // Clickable 3-column S950 front-panel chart (manual-accurate, corrected 09 X-FADE, 13 SPLICE)
    chartRows = {
        // Column 1: EDIT SAMPLE
        { Mode::EditSample,  1, "01", "SELECT SAMPLE",  true,  {} },
        { Mode::EditSample,  3, "03", "PITCH / LOUD",   true,  {} },
        { Mode::EditSample,  5, "05", "PLAY / REVERSE", true,  {} },
        { Mode::EditSample,  6, "06", "START / END",    true,  {} },
        { Mode::EditSample,  8, "08", "LOOP LENGTH",    true,  {} },
        { Mode::EditSample,  9, "09", "X-FADE LOOP",    true,  {} },
        { Mode::EditSample, 13, "13", "SPLICE",         false, {} },
        { Mode::EditSample, 14, "14", "TIMESTRETCH",    true,  {} },

        // Column 2: EDIT PROGRAM
        { Mode::EditProgram,  1, "01", "SELECT PROG",   true,  {} },
        { Mode::EditProgram,  3, "03", "KEYGROUP / ALL",true,  {} },
        { Mode::EditProgram,  4, "04", "VEL SWITCH",    true,  {} },
        { Mode::EditProgram,  6, "06", "FILTER / LOUD", true,  {} },
        { Mode::EditProgram,  7, "07", "VCA ENVELOPE",  true,  {} },
        { Mode::EditProgram,  8, "08", "VCF ENVELOPE",  true,  {} },
        { Mode::EditProgram,  9, "09", "VEL SENS",      true,  {} },
        { Mode::EditProgram, 12, "12", "LFO / VIBRATO", true,  {} },

        // Column 3: DISK / MIDI / REC
        { Mode::Disk,  1, "D01", "LOAD JSON/WAV", true,  {} },
        { Mode::Disk,  2, "D02", "SAVE IR v2",    true,  {} },
        { Mode::Disk,  3, "D03", "CLEAR PROG",    true,  {} },
        { Mode::Midi,  1, "M01", "MIDI CH / OMNI",true,  {} },
        { Mode::Midi,  4, "M04", "BEND / VOICES", true,  {} },
        { Mode::Rec,   1, "R01", "12-BIT ADC",    true,  {} },
        { Mode::Play,  1, "PLY", "PERFORM TRIMS", true,  {} },
        { Mode::MasterTune, 1, "TUN", "MASTER TUNE", true, {} }
    };

    // Hardware · Analog & Converter Bay
    dacModeBox.addItem ("LIN DAC", 1);
    dacModeBox.addItem ("ZOH 2x",  2);
    dacModeBox.addItem ("ZOH 4x",  3);
    dacModeBox.setColour (juce::ComboBox::backgroundColourId, kLcdScreen);
    dacModeBox.setColour (juce::ComboBox::textColourId,       kLcdText);
    dacModeBox.setColour (juce::ComboBox::outlineColourId,    kBayBorder);
    dacModeBox.onChange = [this]
    {
        const int id = dacModeBox.getSelectedId();
        const int mode = (id == 1) ? 0 : 1;
        const int os   = (id == 3) ? 4 : 2;
        processor.setHardwareParams (mode, os,
                                     static_cast<float> (mf6SatSlider.getValue() * 0.01),
                                     static_cast<float> (outDriveSlider.getValue() * 0.01));
        updateLcdText();
        repaint();
    };
    addAndMakeVisible (dacModeBox);

    dacModeLbl.setText ("DAC STAGE", juce::dontSendNotification);
    dacModeLbl.setJustificationType (juce::Justification::centred);
    dacModeLbl.setFont (juce::FontOptions (9.5f, juce::Font::bold));
    dacModeLbl.setColour (juce::Label::textColourId, juce::Colour (0xffb8c4d0));
    addAndMakeVisible (dacModeLbl);

    styleHardwareKnob (mf6SatSlider, mf6SatLbl, "MF6 SAT", 0.0, 100.0, 1.0, juce::Colour (0xffd5dde6));
    mf6SatSlider.setTextValueSuffix ("%");
    mf6SatSlider.onValueChange = [this]
    {
        processor.setHardwareParams (processor.getDacMode(), processor.getDacOversample(),
                                     static_cast<float> (mf6SatSlider.getValue() * 0.01),
                                     static_cast<float> (outDriveSlider.getValue() * 0.01));
    };
    addAndMakeVisible (mf6SatSlider);
    addAndMakeVisible (mf6SatLbl);

    styleHardwareKnob (outDriveSlider, outDriveLbl, "OUT DRV", 0.0, 100.0, 1.0, juce::Colour (0xffd5dde6));
    outDriveSlider.setTextValueSuffix ("%");
    outDriveSlider.onValueChange = [this]
    {
        processor.setHardwareParams (processor.getDacMode(), processor.getDacOversample(),
                                     static_cast<float> (mf6SatSlider.getValue() * 0.01),
                                     static_cast<float> (outDriveSlider.getValue() * 0.01));
    };
    addAndMakeVisible (outDriveSlider);
    addAndMakeVisible (outDriveLbl);

    // Front-panel rig knobs (bound to APVTS)
    styleHardwareKnob (outputGainSlider, outputGainLbl, "OUTPUT",  0.0, 2.0, 0.01, kFaceplateInk);
    styleHardwareKnob (bendRangeSlider,  bendRangeLbl,  "BEND ST", 1.0, 12.0, 1.0, kFaceplateInk);
    styleHardwareKnob (cutoffTrimSlider, cutoffTrimLbl, "CUTOFF", -50.0, 50.0, 1.0, kFaceplateInk);
    styleHardwareKnob (resoTrimSlider,   resoTrimLbl,   "RESO",    0.0, 99.0, 1.0, kFaceplateInk);

    for (auto* c : std::initializer_list<juce::Component*> {
             &outputGainSlider, &outputGainLbl, &bendRangeSlider, &bendRangeLbl,
             &cutoffTrimSlider, &cutoffTrimLbl, &resoTrimSlider, &resoTrimLbl })
        addAndMakeVisible (c);

    gainAttach   = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.parameters, "gain",      outputGainSlider);
    bendAttach   = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.parameters, "bendRange", bendRangeSlider);
    cutoffAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.parameters, "vcfCutoff", cutoffTrimSlider);
    resoAttach   = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.parameters, "resonance", resoTrimSlider);

    // Dynamic Inspector controls
    for (size_t i = 0; i < inspectorParams.size(); ++i)
    {
        auto& ip = inspectorParams[i];
        styleInspectorSlider (ip.slider, ip.label);
        ip.slider.onValueChange = [this, i]
        {
            auto& item = inspectorParams[i];
            if (! item.active || ! item.isKeygroupParam) return;
            const int targetKg = editAllScope ? -1 : selectedKeygroup;
            processor.setActiveKeygroupValue (targetKg, item.kgParam, static_cast<int> (std::llround (item.slider.getValue())));
            updateLcdText();
            repaint (lcdRect);
        };
        addChildComponent (ip.slider);
        addChildComponent (ip.label);
    }

    styleActionButton (actionBtn1, kKeySlate);
    styleActionButton (actionBtn2, kKeySlate);
    styleActionButton (actionBtn3, kKeyAccent);
    addChildComponent (actionBtn1);
    addChildComponent (actionBtn2);
    addChildComponent (actionBtn3);

    programCombo.setColour (juce::ComboBox::backgroundColourId, kLcdScreen);
    programCombo.setColour (juce::ComboBox::textColourId,       kLcdText);
    programCombo.setColour (juce::ComboBox::outlineColourId,    kBayBorder);
    programCombo.onChange = [this]
    {
        const int idx = programCombo.getSelectedItemIndex();
        if (idx >= 0) processor.selectProgram (idx);
    };
    addChildComponent (programCombo);

    inspectorNoteLabel.setFont (juce::FontOptions (12.0f));
    inspectorNoteLabel.setColour (juce::Label::textColourId, juce::Colour (0xffa8b4c2));
    inspectorNoteLabel.setJustificationType (juce::Justification::centredLeft);
    addChildComponent (inspectorNoteLabel);

    // Sync initial hardware bay state
    const int dMode = processor.getDacMode();
    const int dOs   = processor.getDacOversample();
    dacModeBox.setSelectedId (dMode == 0 ? 1 : (dOs >= 4 ? 3 : 2), juce::dontSendNotification);
    mf6SatSlider.setValue (processor.getFilterSaturation() * 100.0, juce::dontSendNotification);
    outDriveSlider.setValue (processor.getOutputDrive() * 100.0, juce::dontSendNotification);

    lastMidiCounter = processor.getMidiActivityCount();
    rebuildInspectorControls();
    updateLcdText();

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
    bool needsRepaint = false;

    const unsigned midiNow = processor.getMidiActivityCount();
    if (midiNow != lastMidiCounter)
    {
        lastMidiCounter = midiNow;
        midiLedTicks = 6;
        needsRepaint = true;
    }
    else if (midiLedTicks > 0)
    {
        --midiLedTicks;
        needsRepaint = true;
    }

    if (statusBannerTicks > 0)
    {
        --statusBannerTicks;
        if (statusBannerTicks == 0)
        {
            statusBanner.clear();
            updateLcdText();
            needsRepaint = true;
        }
    }

    const int dg = processor.getDiskGeneration();
    const int er = processor.getEditRevision();
    if (dg != lastDiskGen || er != lastEditRev)
    {
        lastDiskGen = dg;
        lastEditRev = er;

        const int kgCount = juce::jmax (1, processor.getActiveKeygroupCount());
        if (selectedKeygroup >= kgCount)
            selectedKeygroup = kgCount - 1;

        const int dMode = processor.getDacMode();
        const int dOs   = processor.getDacOversample();
        dacModeBox.setSelectedId (dMode == 0 ? 1 : (dOs >= 4 ? 3 : 2), juce::dontSendNotification);
        mf6SatSlider.setValue (processor.getFilterSaturation() * 100.0, juce::dontSendNotification);
        outDriveSlider.setValue (processor.getOutputDrive() * 100.0, juce::dontSendNotification);

        syncInspectorFromProcessor();
        updateLcdText();
        needsRepaint = true;
    }

    // Repaint voice meter + keygroup hit pads
    if (processor.getActiveVoices() > 0)
        needsRepaint = true;

    if (needsRepaint)
        repaint();
}

void VirtualS950Editor::selectModeAndPage (Mode m, int page)
{
    activeMode = m;
    activePage = page;
    rebuildInspectorControls();
    updateLcdText();
    repaint();
}

void VirtualS950Editor::stepPage (int delta)
{
    std::vector<int> pages;
    for (const auto& r : chartRows)
        if (r.mode == activeMode)
            pages.push_back (r.page);

    if (pages.empty()) return;

    int pos = 0;
    for (size_t i = 0; i < pages.size(); ++i)
        if (pages[i] == activePage) { pos = static_cast<int> (i); break; }

    pos = (pos + delta + static_cast<int> (pages.size())) % static_cast<int> (pages.size());
    selectModeAndPage (activeMode, pages[static_cast<size_t> (pos)]);
}

void VirtualS950Editor::stepKeygroup (int delta)
{
    const int count = juce::jmax (1, processor.getActiveKeygroupCount());
    selectedKeygroup = (selectedKeygroup + delta + count) % count;
    editAllScope = false;
    syncInspectorFromProcessor();
    updateLcdText();
    repaint();
}

void VirtualS950Editor::nudgePrimaryParam (int delta)
{
    for (auto& ip : inspectorParams)
    {
        if (ip.active)
        {
            const double step = ip.slider.getInterval() > 0.0 ? ip.slider.getInterval() : 1.0;
            ip.slider.setValue (juce::jlimit (ip.slider.getMinimum(), ip.slider.getMaximum(),
                                              ip.slider.getValue() + delta * step),
                                juce::sendNotificationSync);
            return;
        }
    }
}

void VirtualS950Editor::triggerDiskLoad()
{
    const juce::File startDir = processor.getDiskPath().isNotEmpty()
                                  ? juce::File (processor.getDiskPath()).getParentDirectory()
                                  : juce::File::getSpecialLocation (juce::File::userHomeDirectory);

    nativeDialog::chooseFileToOpen (
        *this,
        "DISK 01: Load Atlantis IR JSON, WAV Sample, or S950 Disk",
        startDir,
        { "S950 / Atlantis Files", "*.json;*.wav;*.img;*.hfe" },
        [this] (const juce::File& chosen)
        {
            if (! chosen.existsAsFile()) return;
            juce::String err;
            const auto ext = chosen.getFileExtension().toLowerCase();
            bool ok = false;
            if (ext == ".json")
                ok = processor.loadJsonFile (chosen, err);
            else if (ext == ".wav")
                ok = processor.importWavFile (chosen, err);
            else
                ok = processor.loadDisk (chosen, err);

            statusBanner = ok ? ("LOADED: " + chosen.getFileName().toUpperCase())
                              : ("ERR: " + err.toUpperCase());
            statusBannerTicks = 72;
            syncInspectorFromProcessor();
            updateLcdText();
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
        "DISK 02: Save Akai S-Series IR v2 JSON",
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
    syncInspectorFromProcessor();
    updateLcdText();
    repaint();
}

void VirtualS950Editor::rebuildInspectorControls()
{
    for (size_t i = 0; i < inspectorParams.size(); ++i)
    {
        inspectorAttachments[i].reset();
        inspectorParams[i].active = false;
        inspectorParams[i].isKeygroupParam = false;
        inspectorParams[i].apvtsId.clear();
        inspectorParams[i].slider.setVisible (false);
        inspectorParams[i].label.setVisible (false);
    }

    actionBtn1.setVisible (false);
    actionBtn2.setVisible (false);
    actionBtn3.setVisible (false);
    programCombo.setVisible (false);
    inspectorNoteLabel.setVisible (false);

    int slot = 0;
    auto bindKg = [&] (const char* title, s950::KeygroupParam p, double lo, double hi)
    {
        if (slot >= static_cast<int> (inspectorParams.size())) return;
        auto& ip = inspectorParams[static_cast<size_t> (slot++)];
        ip.active          = true;
        ip.isKeygroupParam = true;
        ip.kgParam         = p;
        ip.label.setText (title, juce::dontSendNotification);
        ip.slider.setRange (lo, hi, 1.0);
        ip.slider.setVisible (true);
        ip.label.setVisible (true);
    };

    auto bindApvts = [&] (const char* title, const char* paramId)
    {
        if (slot >= static_cast<int> (inspectorParams.size())) return;
        const size_t idx = static_cast<size_t> (slot++);
        auto& ip = inspectorParams[idx];
        ip.active          = true;
        ip.isKeygroupParam = false;
        ip.apvtsId         = paramId;
        ip.label.setText (title, juce::dontSendNotification);
        inspectorAttachments[idx] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.parameters, paramId, ip.slider);
        ip.slider.setVisible (true);
        ip.label.setVisible (true);
    };

    switch (activeMode)
    {
        case Mode::Disk:
        {
            actionBtn1.setButtonText ("DISK 01: LOAD JSON / WAV / DISK");
            actionBtn1.onClick = [this] { triggerDiskLoad(); };
            actionBtn2.setButtonText ("DISK 02: SAVE IR v2 JSON");
            actionBtn2.onClick = [this] { triggerDiskSaveJson(); };
            actionBtn3.setButtonText ("DISK 03: CLEAR PROGRAM");
            actionBtn3.onClick = [this] { triggerDiskClear(); };
            actionBtn1.setVisible (true);
            actionBtn2.setVisible (true);
            actionBtn3.setVisible (true);

            inspectorNoteLabel.setText (
                "DISK 01-03 active per Akai S-Series IR v2 manifest. Legacy floppy format/copy/IB105 (DISK 04-12) omitted by design.",
                juce::dontSendNotification);
            inspectorNoteLabel.setVisible (true);
            break;
        }

        case Mode::EditProgram:
        {
            if (activePage == 7)
            {
                bindKg ("VCA ATTACK (00-99)",  s950::KeygroupParam::VcaAttack,  0, 99);
                bindKg ("VCA DECAY (00-99)",   s950::KeygroupParam::VcaDecay,   0, 99);
                bindKg ("VCA SUSTAIN (00-99)", s950::KeygroupParam::VcaSustain, 0, 99);
                bindKg ("VCA RELEASE (00-99)", s950::KeygroupParam::VcaRelease, 0, 99);
            }
            else if (activePage == 8)
            {
                bindKg ("VCF ATTACK (00-99)",  s950::KeygroupParam::VcfAttack,  0, 99);
                bindKg ("VCF DECAY (00-99)",   s950::KeygroupParam::VcfDecay,   0, 99);
                bindKg ("VCF SUSTAIN (00-99)", s950::KeygroupParam::VcfSustain, 0, 99);
                bindKg ("VCF RELEASE (00-99)", s950::KeygroupParam::VcfRelease, 0, 99);
                bindKg ("VCF ENV AMT (-50..+50)", s950::KeygroupParam::VcfAmount, -50, 50);
            }
            else if (activePage == 9)
            {
                bindKg ("VEL -> LOUDNESS (-50..+50)", s950::KeygroupParam::VelToLoudness, -50, 50);
                bindKg ("VEL -> FILTER (-50..+50)",   s950::KeygroupParam::VelToFilter,   -50, 50);
                bindKg ("KEY -> FILTER (-50..+50)",   s950::KeygroupParam::KeyToFilter,   -50, 50);
            }
            else if (activePage == 12)
            {
                bindKg ("LFO RATE (00-99)",  s950::KeygroupParam::LfoRate,  0, 99);
                bindKg ("LFO DEPTH (00-99)", s950::KeygroupParam::LfoDepth, 0, 99);
                bindKg ("LFO DELAY (00-99)", s950::KeygroupParam::LfoDelay, 0, 99);
                bindApvts ("LFO -> FILTER TRIM", "lfoToFilter");
            }
            else if (activePage == 3 || activePage == 4)
            {
                bindKg ("LOW KEY (0-127)",  s950::KeygroupParam::LowKey,  0, 127);
                bindKg ("HIGH KEY (0-127)", s950::KeygroupParam::HighKey, 0, 127);
                bindKg ("ZONE FILTER (00-99)", s950::KeygroupParam::Zone1Filter, 0, 99);
                bindKg ("ZONE LOUD (-50..+50)", s950::KeygroupParam::Zone1Loudness, -50, 50);
            }
            else
            {
                // Default EDIT PROGRAM 06: Filter / Loudness / Env Amount
                bindKg ("FILTER CUTOFF (00-99)",  s950::KeygroupParam::Zone1Filter,   0, 99);
                bindKg ("LOUDNESS (-50..+50)",    s950::KeygroupParam::Zone1Loudness, -50, 50);
                bindKg ("VCF ENV AMT (-50..+50)", s950::KeygroupParam::VcfAmount,    -50, 50);
                bindKg ("KEY -> FILTER (-50..+50)", s950::KeygroupParam::KeyToFilter, -50, 50);
            }
            break;
        }

        case Mode::Play:
        {
            bindApvts ("CUTOFF TRIM (-50..+50)", "vcfCutoff");
            bindApvts ("VCF AMT TRIM",           "vcfAmount");
            bindApvts ("VCA ATTACK TRIM",        "vcaAttack");
            bindApvts ("VCA RELEASE TRIM",       "vcaRelease");
            bindApvts ("RESONANCE (00-99)",      "resonance");
            bindApvts ("POLYPHONY (1-8)",        "voices");

            const auto progs = processor.getProgramNames();
            if (! progs.isEmpty())
            {
                programCombo.clear (juce::dontSendNotification);
                for (int i = 0; i < progs.size(); ++i)
                    programCombo.addItem (progs[i], i + 1);
                programCombo.setSelectedItemIndex (juce::jmax (0, processor.getSelectedProgram()), juce::dontSendNotification);
                programCombo.setVisible (true);
            }
            break;
        }

        case Mode::Midi:
        {
            bindApvts ("PITCH BEND RANGE (ST)", "bendRange");
            bindApvts ("POLYPHONY LIMIT (1-8)", "voices");
            bindApvts ("VEL -> FILTER TRIM",    "velToFilter");
            bindApvts ("VEL -> LOUDNESS TRIM",  "velToLoudness");

            actionBtn1.setButtonText ("MIDI TEST: TRIGGER C3 (VEL 100)");
            actionBtn1.onClick = [this]
            {
                processor.triggerPreviewNote (60, 100);
                juce::Timer::callAfterDelay (300, [safe = juce::Component::SafePointer<VirtualS950Editor> (this)]
                {
                    if (safe != nullptr) safe->processor.releasePreviewNote (60);
                });
            };
            actionBtn1.setVisible (true);
            break;
        }

        case Mode::EditSample:
        {
            const auto kg = processor.getActiveKeygroupSnapshot (selectedKeygroup);
            juce::String info = "SAMPLE: ";
            if (kg.sound != nullptr)
            {
                info += juce::String (kg.sound->name)
                      + "  |  RATE: " + juce::String (kg.sound->sourceRate) + " Hz"
                      + "  |  LEN: " + juce::String (static_cast<int> (kg.sound->audio.size())) + " frames"
                      + "  |  ROOT: " + midiNoteName (static_cast<int> (std::llround (kg.sound->rootPitch)))
                      + "  |  LOOP: " + (kg.sound->alternates ? "ALT" : (kg.sound->loops ? "ON" : "ONE-SHOT"));
            }
            else
            {
                info += "NONE LOADED (Use DISK 01 to load IR v2 JSON or WAV)";
            }
            inspectorNoteLabel.setText (info, juce::dontSendNotification);
            inspectorNoteLabel.setVisible (true);

            actionBtn1.setButtonText ("IMPORT WAV SAMPLE (DISK 01)");
            actionBtn1.onClick = [this] { triggerDiskLoad(); };
            actionBtn1.setVisible (true);
            break;
        }

        case Mode::Rec:
        {
            inspectorNoteLabel.setText (
                "12-BIT ADC INPUT STAGE: Configure DAC mode, MF6 saturation, and analog output drive in the left Hardware Bay, or import WAVs via DISK 01.",
                juce::dontSendNotification);
            inspectorNoteLabel.setVisible (true);
            actionBtn1.setButtonText ("IMPORT WAV INTO SAMPLE POOL");
            actionBtn1.onClick = [this] { triggerDiskLoad(); };
            actionBtn1.setVisible (true);
            break;
        }

        case Mode::MasterTune:
        {
            bindApvts ("OUTPUT GAIN", "gain");
            bindApvts ("WIDE DETUNE (CENTS)", "wideDetune");
            bindApvts ("WIDE SPREAD (%)", "wideSpread");
            break;
        }

        case Mode::Utility:
        {
            inspectorNoteLabel.setText (
                "UTILITY 01-04 (ME35T External Drum Trigger Converter): Omitted by design in docs/ir/akai-s-series-capabilities.json.",
                juce::dontSendNotification);
            inspectorNoteLabel.setVisible (true);
            break;
        }
    }

    syncInspectorFromProcessor();
    resized();
}

void VirtualS950Editor::syncInspectorFromProcessor()
{
    const auto kg = processor.getActiveKeygroupSnapshot (selectedKeygroup);

    for (auto& ip : inspectorParams)
    {
        if (! ip.active || ! ip.isKeygroupParam) continue;
        int val = 0;
        switch (ip.kgParam)
        {
            case s950::KeygroupParam::Zone1Filter:   val = kg.zoneFilter; break;
            case s950::KeygroupParam::Zone1Loudness: val = kg.zoneLoudness; break;
            case s950::KeygroupParam::VcfAmount:     val = kg.vcfAmount; break;
            case s950::KeygroupParam::VcaAttack:     val = kg.vcaAttack; break;
            case s950::KeygroupParam::VcaDecay:      val = kg.vcaDecay; break;
            case s950::KeygroupParam::VcaSustain:    val = kg.vcaSustain; break;
            case s950::KeygroupParam::VcaRelease:    val = kg.vcaRelease; break;
            case s950::KeygroupParam::VcfAttack:     val = kg.vcfAttack; break;
            case s950::KeygroupParam::VcfDecay:      val = kg.vcfDecay; break;
            case s950::KeygroupParam::VcfSustain:    val = kg.vcfSustain; break;
            case s950::KeygroupParam::VcfRelease:    val = kg.vcfRelease; break;
            case s950::KeygroupParam::LfoRate:       val = kg.lfoRate; break;
            case s950::KeygroupParam::LfoDepth:      val = kg.lfoDepth; break;
            case s950::KeygroupParam::LfoDelay:      val = kg.lfoDelay; break;
            case s950::KeygroupParam::VelToFilter:   val = kg.velToFilter; break;
            case s950::KeygroupParam::VelToLoudness: val = kg.velToLoudness; break;
            case s950::KeygroupParam::KeyToFilter:   val = kg.keyToFilter; break;
            case s950::KeygroupParam::LowKey:        val = kg.lowKey; break;
            case s950::KeygroupParam::HighKey:       val = kg.highKey; break;
            default: break;
        }
        ip.slider.setValue (static_cast<double> (val), juce::dontSendNotification);
    }
}

void VirtualS950Editor::updateLcdText()
{
    if (statusBanner.isNotEmpty())
    {
        lcdLine1 = "ATLANTIS S950  [IR v" + processor.getActiveSchemaVersion() + "]";
        lcdLine2 = statusBanner.substring (0, 40);
        return;
    }

    const juce::String progName = processor.getPatchName().isNotEmpty()
                                    ? processor.getPatchName().toUpperCase().substring (0, 12)
                                    : "NO PROGRAM";
    const juce::String kgTag = editAllScope
                                 ? "ALL "
                                 : ("KG" + juce::String (selectedKeygroup + 1).paddedLeft ('0', 2) + " ");
    const auto kg = processor.getActiveKeygroupSnapshot (selectedKeygroup);

    switch (activeMode)
    {
        case Mode::EditProgram:
            lcdLine1 = "EDIT PROG " + juce::String (activePage).paddedLeft ('0', 2) + "  " + progName;
            if (activePage == 7)
                lcdLine2 = kgTag + "VCA A:" + juce::String (kg.vcaAttack).paddedLeft ('0', 2)
                         + " D:" + juce::String (kg.vcaDecay).paddedLeft ('0', 2)
                         + " S:" + juce::String (kg.vcaSustain).paddedLeft ('0', 2)
                         + " R:" + juce::String (kg.vcaRelease).paddedLeft ('0', 2);
            else if (activePage == 8)
                lcdLine2 = kgTag + "VCF A:" + juce::String (kg.vcfAttack).paddedLeft ('0', 2)
                         + " D:" + juce::String (kg.vcfDecay).paddedLeft ('0', 2)
                         + " S:" + juce::String (kg.vcfSustain).paddedLeft ('0', 2)
                         + " AMT:" + juce::String (kg.vcfAmount);
            else if (activePage == 12)
                lcdLine2 = kgTag + "LFO RATE:" + juce::String (kg.lfoRate).paddedLeft ('0', 2)
                         + " DPTH:" + juce::String (kg.lfoDepth).paddedLeft ('0', 2)
                         + " DLY:" + juce::String (kg.lfoDelay).paddedLeft ('0', 2);
            else if (activePage == 3 || activePage == 4)
                lcdLine2 = kgTag + "SPAN:" + midiNoteName (kg.lowKey) + "-" + midiNoteName (kg.highKey)
                         + " VEL:" + juce::String (kg.velocityFrom) + "-" + juce::String (kg.velocityTo);
            else
                lcdLine2 = kgTag + "FILT:" + juce::String (kg.zoneFilter).paddedLeft ('0', 2)
                         + " LOUD:" + (kg.zoneLoudness >= 0 ? "+" : "") + juce::String (kg.zoneLoudness)
                         + " ENV:" + (kg.vcfAmount >= 0 ? "+" : "") + juce::String (kg.vcfAmount);
            break;

        case Mode::Disk:
            lcdLine1 = "DISK " + juce::String (activePage).paddedLeft ('0', 2) + "  ATLANTIS IR v2 / WAV / HFE";
            lcdLine2 = "01:LOAD  02:SAVE JSON  03:CLEAR  [" + progName + "]";
            break;

        case Mode::EditSample:
            lcdLine1 = "EDIT SAMPLE " + juce::String (activePage).paddedLeft ('0', 2) + "  "
                     + (kg.sound != nullptr ? juce::String (kg.sound->name).toUpperCase().substring (0, 12) : "EMPTY");
            lcdLine2 = kg.sound != nullptr
                         ? ("SR:" + juce::String (kg.sound->sourceRate) + "Hz  LEN:" + juce::String (static_cast<int> (kg.sound->audio.size())) + "  ROOT:" + midiNoteName (static_cast<int> (std::llround (kg.sound->rootPitch))))
                         : "USE DISK 01 TO LOAD WAV OR IR v2 JSON";
            break;

        case Mode::Play:
            lcdLine1 = "PLAY  " + progName + "  DAC:" + (processor.getDacMode() == 1 ? "ZOH" : "LIN");
            lcdLine2 = "VOICES:" + juce::String (processor.getActiveVoices()) + "/8  KGs:" + juce::String (processor.getActiveKeygroupCount());
            break;

        case Mode::Midi:
            lcdLine1 = "MIDI " + juce::String (activePage).paddedLeft ('0', 2) + "  CH:OMNI  BEND:" + juce::String (static_cast<int> (bendRangeSlider.getValue())) + "ST";
            lcdLine2 = "PRESS ENT/PLAY OR MIDI TEST TO AUDITION";
            break;

        case Mode::Rec:
            lcdLine1 = "REC 01  12-BIT ADC / ANALOG STAGE";
            lcdLine2 = "MF6 SAT:" + juce::String (static_cast<int> (mf6SatSlider.getValue())) + "%  OUT DRV:" + juce::String (static_cast<int> (outDriveSlider.getValue())) + "%";
            break;

        case Mode::MasterTune:
            lcdLine1 = "MASTER TUNE  00.0 CENTS  A=440.0Hz";
            lcdLine2 = "MODEL: AKAI S950  ENGINE: ATLANTIS";
            break;

        case Mode::Utility:
            lcdLine1 = "UTILITY  (ME35T EXTERNAL TRIGGER)";
            lcdLine2 = "OMITTED BY DESIGN IN S-SERIES CAP MAP";
            break;
    }
}

void VirtualS950Editor::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop (40);
    s950PillRect  = juce::Rectangle<int> (header.getCentreX() - 132, 8, 124, 24);
    s1000PillRect = juce::Rectangle<int> (header.getCentreX() + 8,   8, 124, 24);

    // Faceplate: y = 40..424 (height 384)
    auto faceplate = area.removeFromTop (384);
    auto inner = faceplate.reduced (22, 10);

    // Left column (Hardware Bay + Rig Knobs): width 276
    auto leftCol = inner.removeFromLeft (276);
    leftCol.removeFromTop (52); // S950 brand header

    auto bayArea = leftCol.removeFromTop (158).reduced (6, 4);
    bayArea.removeFromTop (20); // bay title
    auto bayTop = bayArea.removeFromTop (44);
    dacModeLbl.setBounds (bayTop.removeFromTop (14));
    dacModeBox.setBounds (bayTop.reduced (8, 3));

    auto bayKnobs = bayArea.reduced (4, 2);
    auto kSat = bayKnobs.removeFromLeft (bayKnobs.getWidth() / 2);
    mf6SatLbl.setBounds (kSat.removeFromTop (14));
    mf6SatSlider.setBounds (kSat);
    outDriveLbl.setBounds (bayKnobs.removeFromTop (14));
    outDriveSlider.setBounds (bayKnobs);

    leftCol.removeFromTop (8);
    auto rigRow1 = leftCol.removeFromTop (72);
    auto r1a = rigRow1.removeFromLeft (rigRow1.getWidth() / 2);
    outputGainLbl.setBounds (r1a.removeFromTop (14));
    outputGainSlider.setBounds (r1a);
    bendRangeLbl.setBounds (rigRow1.removeFromTop (14));
    bendRangeSlider.setBounds (rigRow1);

    auto rigRow2 = leftCol.removeFromTop (72);
    auto r2a = rigRow2.removeFromLeft (rigRow2.getWidth() / 2);
    cutoffTrimLbl.setBounds (r2a.removeFromTop (14));
    cutoffTrimSlider.setBounds (r2a);
    resoTrimLbl.setBounds (rigRow2.removeFromTop (14));
    resoTrimSlider.setBounds (rigRow2);

    // Right column (Slate Keypad + CONTROL Jog Wheel): width 236
    auto rightCol = inner.removeFromRight (236);
    auto keypad = rightCol.removeFromTop (172).reduced (8, 8);
    const int kw = (keypad.getWidth() - 12) / 3;
    const int kh = 42;
    keyPageUpRect   = { keypad.getX(),            keypad.getY(),      kw, kh };
    keyPageDownRect = { keypad.getX() + kw + 6,   keypad.getY(),      kw, kh };
    keyAllRect      = { keypad.getX() + 2*(kw+6), keypad.getY(),      kw, kh };
    keyLeftRect     = { keypad.getX(),            keypad.getY() + 52, kw, kh };
    keyRightRect    = { keypad.getX() + kw + 6,   keypad.getY() + 52, kw, kh };
    keyEntPlayRect  = { keypad.getX() + 2*(kw+6), keypad.getY() + 52, kw, kh };

    jogWheelRect = rightCol.reduced (26, 8);
    const int jSide = juce::jmin (jogWheelRect.getWidth(), jogWheelRect.getHeight());
    jogWheelRect = jogWheelRect.withSizeKeepingCentre (jSide, jSide);

    // Center column: LCD + 8 Mode Buttons + 3-Column Chart
    auto centerCol = inner.reduced (10, 4);
    lcdRect = centerCol.removeFromTop (74);

    centerCol.removeFromTop (8);
    auto modeRow = centerCol.removeFromTop (44);
    const int mbW = (modeRow.getWidth() - 7 * 4) / 8;
    for (size_t i = 0; i < modeButtons.size(); ++i)
        modeButtons[i].bounds = { modeRow.getX() + static_cast<int> (i) * (mbW + 4), modeRow.getY(), mbW, 42 };

    centerCol.removeFromTop (10);
    auto chartArea = centerCol;
    const int colW = chartArea.getWidth() / 3;
    const int rowH = 22;
    for (size_t i = 0; i < chartRows.size(); ++i)
    {
        const int col = static_cast<int> (i) / 8;
        const int row = static_cast<int> (i) % 8;
        chartRows[i].bounds = { chartArea.getX() + col * colW + 4,
                                chartArea.getY() + 22 + row * rowH,
                                colW - 8,
                                rowH - 2 };
    }

    // Lower Capability-Checked Page Inspector (y = 424..650)
    auto inspector = area.reduced (16, 8);
    auto kgStrip = inspector.removeFromTop (32);
    kgPadRects.clear();
    const int numPads = juce::jlimit (1, 16, processor.getActiveKeygroupCount()) + 1; // ALL + KG01..KGN
    const int padW = juce::jmin (58, (kgStrip.getWidth() - (numPads - 1) * 4) / numPads);
    for (int i = 0; i < numPads; ++i)
        kgPadRects.push_back ({ kgStrip.getX() + i * (padW + 4), kgStrip.getY(), padW, 26 });

    inspector.removeFromTop (6);
    auto ctrlArea = inspector.reduced (8, 4);

    if (activeMode == Mode::Disk)
    {
        auto btnRow = ctrlArea.removeFromTop (46);
        const int bw = (btnRow.getWidth() - 20) / 3;
        actionBtn1.setBounds (btnRow.removeFromLeft (bw));
        btnRow.removeFromLeft (10);
        actionBtn2.setBounds (btnRow.removeFromLeft (bw));
        btnRow.removeFromLeft (10);
        actionBtn3.setBounds (btnRow);

        ctrlArea.removeFromTop (10);
        inspectorNoteLabel.setBounds (ctrlArea.removeFromTop (36));
    }
    else
    {
        if (programCombo.isVisible())
            programCombo.setBounds (ctrlArea.removeFromTop (28).removeFromLeft (260));

        if (inspectorNoteLabel.isVisible())
            inspectorNoteLabel.setBounds (ctrlArea.removeFromTop (34));

        if (actionBtn1.isVisible())
            actionBtn1.setBounds (ctrlArea.removeFromTop (34).removeFromLeft (280));

        // Layout active sliders in a crisp 2-column grid
        int activeCount = 0;
        for (const auto& ip : inspectorParams)
            if (ip.active) ++activeCount;

        if (activeCount > 0)
        {
            const int halfW = (ctrlArea.getWidth() - 24) / 2;
            int idx = 0;
            for (auto& ip : inspectorParams)
            {
                if (! ip.active) continue;
                const int col = idx % 2;
                const int row = idx / 2;
                juce::Rectangle<int> cell (ctrlArea.getX() + col * (halfW + 24),
                                           ctrlArea.getY() + row * 42,
                                           halfW, 38);
                ip.label.setBounds (cell.removeFromTop (15));
                ip.slider.setBounds (cell);
                ++idx;
            }
        }
    }
}

void VirtualS950Editor::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds();
    drawRackHeader (g, bounds.removeFromTop (40));
    drawFaceplate (g, bounds.removeFromTop (384));
    drawInspectorFrame (g, bounds);
}

void VirtualS950Editor::drawRackHeader (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour (kHeaderBg);
    g.fillRect (area);
    g.setColour (kHeaderBorder);
    g.drawHorizontalLine (area.getBottom() - 1, 0.0f, static_cast<float> (area.getWidth()));

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText ("ATLANTIS  ·  AKAI S-SERIES ENGINE", 18, 0, 320, area.getHeight(), juce::Justification::centredLeft);

    // Model class pills
    g.setColour (kLcdScreen);
    g.fillRoundedRectangle (s950PillRect.toFloat(), 4.0f);
    g.setColour (kMintAccent);
    g.drawRoundedRectangle (s950PillRect.toFloat(), 4.0f, 1.2f);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText ("S950 (ACTIVE)", s950PillRect, juce::Justification::centred);

    g.setColour (juce::Colour (0xff232933));
    g.fillRoundedRectangle (s1000PillRect.toFloat(), 4.0f);
    g.setColour (juce::Colour (0xff495668));
    g.drawRoundedRectangle (s1000PillRect.toFloat(), 4.0f, 1.0f);
    g.setColour (juce::Colour (0xff8a99ad));
    g.drawText ("S1000 (CLASS)", s1000PillRect, juce::Justification::centred);

    // Right status badges
    const juce::String badge = processor.getPatchName().isNotEmpty()
                                 ? processor.getPatchName().toUpperCase()
                                 : "PLACEHOLDER";
    const juce::String irTag = processor.isJsonProgramActive()
                                 ? ("IR v" + processor.getActiveSchemaVersion())
                                 : (processor.getDiskName().isNotEmpty() ? "DISK IMG" : "SYNTH");
    const juce::String voices = "VOICES " + juce::String (processor.getActiveVoices()) + "/8";

    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.setColour (kLcdText);
    g.drawText (badge + "   [" + irTag + "]   " + voices,
                area.getWidth() - 360, 0, 342, area.getHeight(), juce::Justification::centredRight);
}

void VirtualS950Editor::drawFaceplate (juce::Graphics& g, juce::Rectangle<int> area)
{
    // Rack ears
    g.setColour (kRackEarBg);
    g.fillRect (area);

    auto plate = area.reduced (16, 4);
    juce::ColourGradient grad (kFaceplateTop, 0.0f, static_cast<float> (plate.getY()),
                               kFaceplateBot, 0.0f, static_cast<float> (plate.getBottom()), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (plate.toFloat(), 4.0f);
    g.setColour (juce::Colour (0xff99a3ae));
    g.drawRoundedRectangle (plate.toFloat(), 4.0f, 1.5f);

    // Rack mounting screw slots
    g.setColour (juce::Colour (0xff0e1115));
    for (int side : { 4, area.getWidth() - 12 })
        for (int sy : { area.getY() + 34, area.getBottom() - 48 })
            g.fillRoundedRectangle (static_cast<float> (side), static_cast<float> (sy), 8.0f, 16.0f, 3.0f);

    // Brand logo top-left
    g.setColour (juce::Colour (0xffc92a2a));
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    g.drawText ("AKAI", plate.getX() + 14, plate.getY() + 10, 60, 18, juce::Justification::centredLeft);
    g.setColour (kFaceplateMuted);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("professional", plate.getX() + 58, plate.getY() + 12, 90, 16, juce::Justification::centredLeft);

    g.setColour (kFaceplateInk);
    g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    g.drawText ("S950", plate.getX() + 14, plate.getY() + 26, 95, 28, juce::Justification::centredLeft);
    g.setColour (kFaceplateMuted);
    g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
    g.drawText ("MIDI DIGITAL SAMPLER", plate.getX() + 102, plate.getY() + 36, 165, 16, juce::Justification::centredLeft);

    // Hardware · Analog & Converter Bay frame
    juce::Rectangle<int> bay (plate.getX() + 10, plate.getY() + 60, 266, 152);
    g.setColour (kBayBg);
    g.fillRoundedRectangle (bay.toFloat(), 5.0f);
    g.setColour (kBayBorder);
    g.drawRoundedRectangle (bay.toFloat(), 5.0f, 1.2f);
    g.setColour (kMintAccent);
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    g.drawText ("HARDWARE · ANALOG & CONVERTER BAY", bay.getX() + 8, bay.getY() + 4, bay.getWidth() - 16, 16, juce::Justification::centredLeft);

    drawLcdScreen (g, lcdRect);
    drawModeButtons (g);
    drawFrontPanelChart (g, { lcdRect.getX(), modeButtons[0].bounds.getBottom() + 10, lcdRect.getWidth(), 202 });
    drawKeypadAndJogWheel (g, { lcdRect.getRight() + 10, plate.getY() + 6, 236, plate.getHeight() - 12 });
}

void VirtualS950Editor::drawLcdScreen (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour (kLcdBezel);
    g.fillRoundedRectangle (area.toFloat(), 5.0f);

    auto screen = area.reduced (8, 8);
    auto ledZone = screen.removeFromRight (52);

    g.setColour (kLcdScreen);
    g.fillRoundedRectangle (screen.toFloat(), 3.0f);
    g.setColour (juce::Colour (0xff1c5749));
    g.drawRoundedRectangle (screen.toFloat(), 3.0f, 1.0f);

    // Monospace 40x2 backlit EL LCD text
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 14.5f, juce::Font::bold));
    g.setColour (kLcdText);
    g.drawText (lcdLine1, screen.reduced (10, 6).removeFromTop (22), juce::Justification::centredLeft, false);
    g.drawText (lcdLine2, screen.reduced (10, 6).removeFromBottom (22), juce::Justification::centredLeft, false);

    // MIDI RECEIVE LED
    const bool ledOn = (midiLedTicks > 0);
    g.setColour (ledOn ? kLedRedOn : kLedRedOff);
    g.fillEllipse (static_cast<float> (ledZone.getCentreX() - 5), static_cast<float> (ledZone.getY() + 10), 10.0f, 10.0f);
    if (ledOn)
    {
        g.setColour (kLedRedOn.withAlpha (0.35f));
        g.fillEllipse (static_cast<float> (ledZone.getCentreX() - 9), static_cast<float> (ledZone.getY() + 6), 18.0f, 18.0f);
    }
    g.setColour (juce::Colour (0xff9aa5b4));
    g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
    g.drawText ("MIDI", ledZone.withY (ledZone.getY() + 26).withHeight (12), juce::Justification::centred);
    g.drawText ("RCV",  ledZone.withY (ledZone.getY() + 37).withHeight (12), juce::Justification::centred);
}

void VirtualS950Editor::drawModeButtons (juce::Graphics& g)
{
    for (const auto& mb : modeButtons)
    {
        const bool isActive = (mb.mode == activeMode);
        const auto r = mb.bounds.toFloat();

        g.setColour (mb.omitted ? juce::Colour (0xffc3c9d0) : (isActive ? juce::Colour (0xff2b323b) : juce::Colour (0xff3d4550)));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (isActive ? kMintAccent : juce::Colour (0xff22272e));
        g.drawRoundedRectangle (r, 3.0f, isActive ? 1.5f : 1.0f);

        // Red hardware LED
        g.setColour (isActive ? kLedRedOn : kLedRedOff);
        g.fillEllipse (r.getCentreX() - 3.5f, r.getY() + 5.0f, 7.0f, 7.0f);

        g.setColour (mb.omitted ? juce::Colour (0xff6e7782) : juce::Colours::white);
        g.setFont (juce::FontOptions (8.8f, juce::Font::bold));
        g.drawText (mb.label, mb.bounds.withTrimmedTop (14), juce::Justification::centred);
    }
}

void VirtualS950Editor::drawFrontPanelChart (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour (juce::Colour (0xffe0e4e8));
    g.fillRoundedRectangle (area.toFloat(), 4.0f);
    g.setColour (juce::Colour (0xffb2bac4));
    g.drawRoundedRectangle (area.toFloat(), 4.0f, 1.0f);

    const int colW = area.getWidth() / 3;
    static const char* headers[3] = { "EDIT SAMPLE", "EDIT PROGRAM", "DISK / MIDI / REC" };
    for (int c = 0; c < 3; ++c)
    {
        juce::Rectangle<int> hdr (area.getX() + c * colW + 4, area.getY() + 3, colW - 8, 16);
        g.setColour (kKeySlate);
        g.fillRoundedRectangle (hdr.toFloat(), 2.0f);
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        g.drawText (headers[c], hdr, juce::Justification::centred);
    }

    for (const auto& row : chartRows)
    {
        const bool selected = (row.mode == activeMode && row.page == activePage);
        if (selected)
        {
            g.setColour (kLcdScreen);
            g.fillRoundedRectangle (row.bounds.toFloat(), 2.5f);
            g.setColour (kLcdText);
        }
        else
        {
            g.setColour (row.supported ? kFaceplateInk : kFaceplateMuted.withAlpha (0.55f));
        }

        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 10.0f, selected ? juce::Font::bold : juce::Font::plain));
        g.drawText (juce::String (row.code) + " " + row.label, row.bounds.reduced (4, 0), juce::Justification::centredLeft);
    }
}

void VirtualS950Editor::drawKeypadAndJogWheel (juce::Graphics& g, juce::Rectangle<int> /*area*/)
{
    auto drawKey = [&] (juce::Rectangle<int> r, const char* txt, juce::Colour bg, bool active = false)
    {
        g.setColour (active ? kLcdScreen : bg);
        g.fillRoundedRectangle (r.toFloat(), 4.0f);
        g.setColour (active ? kMintAccent : bg.darker (0.35f));
        g.drawRoundedRectangle (r.toFloat(), 4.0f, active ? 1.5f : 1.0f);
        g.setColour (active ? kLcdText : juce::Colours::white);
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText (txt, r, juce::Justification::centred);
    };

    drawKey (keyPageUpRect,   "PAGE ▲",   kKeySlate);
    drawKey (keyPageDownRect, "PAGE ▼",   kKeySlate);
    drawKey (keyAllRect,      "ALL KG",   kKeySlateHi, editAllScope);
    drawKey (keyLeftRect,     "◄ KG",     kKeySlate);
    drawKey (keyRightRect,    "KG ►",     kKeySlate);
    drawKey (keyEntPlayRect,  "ENT/PLAY", kKeyAccent, previewNote >= 0);

    // Brushed CONTROL Jog Wheel
    const auto jr = jogWheelRect.toFloat();
    g.setColour (juce::Colour (0xff232830));
    g.fillEllipse (jr);
    g.setColour (juce::Colour (0xff56606d));
    g.drawEllipse (jr, 2.5f);

    const auto inner = jr.reduced (12.0f);
    g.setColour (juce::Colour (0xff313842));
    g.fillEllipse (inner);
    g.setColour (juce::Colour (0xff707b8a));
    g.drawEllipse (inner, 1.2f);

    // Finger dimple rotates with jogAngle
    const float rad = inner.getWidth() * 0.30f;
    const float dx  = inner.getCentreX() + std::cos (jogAngle) * rad;
    const float dy  = inner.getCentreY() + std::sin (jogAngle) * rad;
    g.setColour (juce::Colour (0xff191d23));
    g.fillEllipse (dx - 11.0f, dy - 11.0f, 22.0f, 22.0f);
    g.setColour (kMintAccent.withAlpha (0.75f));
    g.drawEllipse (dx - 11.0f, dy - 11.0f, 22.0f, 22.0f, 1.2f);

    g.setColour (kFaceplateInk);
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    g.drawText ("CONTROL", jogWheelRect.getX(), jogWheelRect.getBottom() + 2, jogWheelRect.getWidth(), 14, juce::Justification::centred);
}

void VirtualS950Editor::drawInspectorFrame (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour (kInspectorBg);
    g.fillRect (area);

    auto card = area.reduced (12, 6);
    g.setColour (kInspectorCard);
    g.fillRoundedRectangle (card.toFloat(), 6.0f);
    g.setColour (kBayBorder);
    g.drawRoundedRectangle (card.toFloat(), 6.0f, 1.0f);

    // Draw Keygroup Strip pads (ALL + KG01..KGN)
    for (size_t i = 0; i < kgPadRects.size(); ++i)
    {
        const auto& r = kgPadRects[i];
        const bool isAll = (i == 0);
        const int  kgIdx = static_cast<int> (i) - 1;
        const bool sel   = isAll ? editAllScope : (! editAllScope && selectedKeygroup == kgIdx);
        const bool hit   = (! isAll) && processor.getKeygroupActivity (kgIdx).sounding;

        g.setColour (hit ? kAmberAccent : (sel ? kLcdScreen : juce::Colour (0xff2a313c)));
        g.fillRoundedRectangle (r.toFloat(), 4.0f);
        g.setColour (sel ? kMintAccent : kBayBorder);
        g.drawRoundedRectangle (r.toFloat(), 4.0f, sel ? 1.5f : 1.0f);

        g.setColour (hit ? juce::Colours::black : (sel ? kLcdText : juce::Colour (0xffc4ceda)));
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText (isAll ? "ALL" : ("KG" + juce::String (kgIdx + 1).paddedLeft ('0', 2)),
                    r, juce::Justification::centred);
    }
}

void VirtualS950Editor::mouseDown (const juce::MouseEvent& e)
{
    const auto pt = e.getPosition();

    // S1000 Class Pill
    if (s1000PillRect.contains (pt))
    {
        statusBanner = "S1000 40x8 CLASS LAYOUT: ROADMAP READY";
        statusBannerTicks = 72;
        updateLcdText();
        repaint();
        return;
    }

    // 8 Hardware Mode Buttons
    for (const auto& mb : modeButtons)
    {
        if (mb.bounds.contains (pt))
        {
            int defaultPage = 1;
            if (mb.mode == Mode::EditProgram) defaultPage = 6;
            selectModeAndPage (mb.mode, defaultPage);
            return;
        }
    }

    // 3-Column Front-Panel Chart
    for (const auto& row : chartRows)
    {
        if (row.bounds.contains (pt))
        {
            selectModeAndPage (row.mode, row.page);
            if (row.mode == Mode::Disk && row.page == 1) triggerDiskLoad();
            if (row.mode == Mode::Disk && row.page == 2) triggerDiskSaveJson();
            if (row.mode == Mode::Disk && row.page == 3) triggerDiskClear();
            return;
        }
    }

    // Slate Keypad
    if (keyPageUpRect.contains (pt))   { stepPage (-1); return; }
    if (keyPageDownRect.contains (pt)) { stepPage (+1); return; }
    if (keyLeftRect.contains (pt))     { stepKeygroup (-1); return; }
    if (keyRightRect.contains (pt))    { stepKeygroup (+1); return; }
    if (keyAllRect.contains (pt))
    {
        editAllScope = ! editAllScope;
        updateLcdText();
        repaint();
        return;
    }
    if (keyEntPlayRect.contains (pt))
    {
        const auto kg = processor.getActiveKeygroupSnapshot (selectedKeygroup);
        previewNote = (kg.lowKey <= kg.highKey && kg.lowKey > 0) ? kg.lowKey : 60;
        processor.triggerPreviewNote (previewNote, 110);
        repaint();
        return;
    }

    // Keygroup Strip Pads
    for (size_t i = 0; i < kgPadRects.size(); ++i)
    {
        if (kgPadRects[i].contains (pt))
        {
            if (i == 0)
            {
                editAllScope = true;
            }
            else
            {
                editAllScope = false;
                selectedKeygroup = static_cast<int> (i) - 1;
            }
            syncInspectorFromProcessor();
            updateLcdText();
            repaint();
            return;
        }
    }

    // CONTROL Jog Wheel
    if (jogWheelRect.contains (pt))
    {
        draggingJog = true;
        jogLastY    = static_cast<float> (pt.y);
        jogAccum    = 0.0f;
    }
}

void VirtualS950Editor::mouseDrag (const juce::MouseEvent& e)
{
    if (! draggingJog) return;
    const float dy = jogLastY - static_cast<float> (e.getPosition().y);
    jogLastY = static_cast<float> (e.getPosition().y);
    jogAngle += dy * 0.04f;
    jogAccum += dy;

    const int steps = static_cast<int> (jogAccum / 5.0f);
    if (steps != 0)
    {
        jogAccum -= static_cast<float> (steps) * 5.0f;
        nudgePrimaryParam (steps);
    }
    repaint (jogWheelRect);
}

void VirtualS950Editor::mouseUp (const juce::MouseEvent&)
{
    draggingJog = false;
    if (previewNote >= 0)
    {
        processor.releasePreviewNote (previewNote);
        previewNote = -1;
        repaint (keyEntPlayRect);
    }
}

void VirtualS950Editor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (jogWheelRect.contains (e.getPosition()))
    {
        const int dir = wheel.deltaY > 0.0f ? 1 : (wheel.deltaY < 0.0f ? -1 : 0);
        if (dir != 0)
        {
            jogAngle += dir * 0.25f;
            nudgePrimaryParam (dir);
            repaint (jogWheelRect);
        }
    }
}
