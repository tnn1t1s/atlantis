#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"
#include "NativeFileDialog.h"

#include <array>
#include <memory>
#include <vector>

/**
 * Faithful Akai S950 Hardware-Driven AU/VST3 Plugin Editor
 *
 * Grounded in the official Akai S950 Owner's Manual and driven by the
 * Akai S-Series JSON IR v2 capability manifest (docs/ir/akai-s-series-capabilities.json).
 * Designed for the S-Series UI class (S950 40x2 LCD active today; S1000 40x8 class slot ready).
 */
class VirtualS950Editor : public juce::AudioProcessorEditor,
                          private juce::Timer
{
public:
    explicit VirtualS950Editor (VirtualS950Processor&);
    ~VirtualS950Editor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    enum class Mode
    {
        Play = 0,
        Rec,
        EditSample,
        EditProgram,
        Midi,
        Utility,
        Disk,
        MasterTune
    };

    struct ChartRow
    {
        Mode        mode;
        int         page;
        const char* code;
        const char* label;
        bool        supported;
        juce::Rectangle<int> bounds;
    };

    struct ModeButtonArea
    {
        Mode                 mode;
        const char*          label;
        bool                 omitted;
        juce::Rectangle<int> bounds;
    };

    void timerCallback() override;
    void selectModeAndPage (Mode m, int page);
    void stepPage (int delta);
    void stepKeygroup (int delta);
    void nudgePrimaryParam (int delta);

    void rebuildInspectorControls();
    void syncInspectorFromProcessor();
    void updateLcdText();

    void triggerDiskLoad();
    void triggerDiskSaveJson();
    void triggerDiskClear();

    void drawRackHeader (juce::Graphics& g, juce::Rectangle<int> area);
    void drawFaceplate (juce::Graphics& g, juce::Rectangle<int> area);
    void drawLcdScreen (juce::Graphics& g, juce::Rectangle<int> area);
    void drawModeButtons (juce::Graphics& g);
    void drawFrontPanelChart (juce::Graphics& g, juce::Rectangle<int> area);
    void drawKeypadAndJogWheel (juce::Graphics& g, juce::Rectangle<int> area);
    void drawInspectorFrame (juce::Graphics& g, juce::Rectangle<int> area);

    VirtualS950Processor& processor;

    // Active Akai S950 navigation state
    Mode activeMode       = Mode::EditProgram;
    int  activePage       = 6;   // EDIT PROGRAM 06: Filter / Loudness
    int  selectedKeygroup = 0;   // 0-based index, or -1 for ALL
    bool editAllScope     = false;

    // Live LCD lines (40x2 hardware display)
    juce::String lcdLine1;
    juce::String lcdLine2;
    juce::String statusBanner;
    int          statusBannerTicks = 0;

    // Live telemetry
    unsigned lastMidiCounter = 0;
    int      midiLedTicks    = 0;
    int      lastDiskGen     = -1;
    int      lastEditRev     = -1;

    // Interactive hardware regions
    std::array<ModeButtonArea, 8> modeButtons;
    std::vector<ChartRow>         chartRows;
    juce::Rectangle<int>          lcdRect;
    juce::Rectangle<int>          jogWheelRect;
    juce::Rectangle<int>          keyPageUpRect, keyPageDownRect;
    juce::Rectangle<int>          keyLeftRect, keyRightRect;
    juce::Rectangle<int>          keyEntPlayRect, keyAllRect;
    juce::Rectangle<int>          s950PillRect, s1000PillRect;
    std::vector<juce::Rectangle<int>> kgPadRects;

    // Jog wheel drag state
    bool  draggingJog  = false;
    float jogAngle     = 0.0f;
    float jogLastY     = 0.0f;
    float jogAccum     = 0.0f;
    int   previewNote  = -1;

    // Always-visible Hardware · Analog & Converter Bay + Rig Controls
    juce::ComboBox dacModeBox;
    juce::Slider   mf6SatSlider, outDriveSlider;
    juce::Slider   outputGainSlider, bendRangeSlider, cutoffTrimSlider, resoTrimSlider;
    juce::Label    dacModeLbl, mf6SatLbl, outDriveLbl, outputGainLbl, bendRangeLbl, cutoffTrimLbl, resoTrimLbl;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> gainAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> bendAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> cutoffAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> resoAttach;

    // Dynamic lower Page Inspector controls (up to 6 parameter sliders + 3 action buttons)
    struct InspectorParam
    {
        juce::Slider      slider;
        juce::Label       label;
        s950::KeygroupParam kgParam = s950::KeygroupParam::Zone1Filter;
        juce::String      apvtsId;
        bool              isKeygroupParam = false;
        bool              active          = false;
    };
    std::array<InspectorParam, 6> inspectorParams;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 6> inspectorAttachments;

    juce::TextButton actionBtn1, actionBtn2, actionBtn3;
    juce::ComboBox   programCombo;
    juce::Label      inspectorNoteLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VirtualS950Editor)
};
