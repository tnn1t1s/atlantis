#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"
#include "NativeFileDialog.h"

#include <array>
#include <memory>
#include <vector>

/**
 * Exact 1:1 Flat Vector Akai S950 Plugin UI
 *
 * Implements two selectable flat, zero-3D visual themes derived directly from:
 *  - Version 1 (Hardware Flat): docs/ui/atlantis-s950-v1-flat.svg
 *  - Version 2 (1988 Manual Print, ghostlike B&W only): docs/ui/atlantis-s950-v2-manual-print.svg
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
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    enum class Theme { V1FlatHardware = 0, V2ManualPrint = 1 };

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

    struct Palette
    {
        juce::Colour bg;
        juce::Colour earBg;
        juce::Colour plate;
        juce::Colour ink;
        juce::Colour inkMuted;
        juce::Colour brandRed;
        juce::Colour lcdBezel;
        juce::Colour lcdScreen;
        juce::Colour lcdText;
        juce::Colour ledOn;
        juce::Colour ledOff;
        juce::Colour modeCap;
        juce::Colour chartHeaderBg;
        juce::Colour chartHeaderInk;
        juce::Colour chartGrid;
        juce::Colour keypadBg;
        juce::Colour keypadNumCap;
        juce::Colour keypadNavCap;
        juce::Colour keypadText;
        juce::Colour wheelFill;
        juce::Colour wheelDimple;
        juce::Colour knobFill;
        juce::Colour knobRecBar;
        juce::Colour knobMonBar;
        juce::Colour knobOutBar;
        juce::Colour floppyBg;
        juce::Colour floppySlot;
        juce::Colour barBg;
        juce::Colour barFill;
        bool         isManualPrint = false;
    };

    struct ModeKey
    {
        Mode                 mode;
        const char*          line1;
        const char*          line2;
        bool                 hasLed;
        bool                 omitted;
        juce::Rectangle<int> bounds;
    };

    struct ChartRow
    {
        Mode                 mode;
        int                  page;
        const char*          label;
        const char*          code;
        juce::Rectangle<int> bounds;
    };

    struct KeypadBtn
    {
        int                  id;      // 0..9 digits, 10=ON/+, 11=OFF/-, 12=LEFT, 13=RIGHT, 14=PG_UP, 15=PG_DN, 16=SPACE, 17=LETTER, 18=ENT, 19=PB
        const char*          label;
        bool                 isBlue;
        juce::Rectangle<int> bounds;
    };

    struct FlatParam
    {
        enum class Kind { Keygroup = 0, Apvts, Custom };

        juce::String         name;
        Kind                 kind    = Kind::Keygroup;
        s950::KeygroupParam  kgParam = s950::KeygroupParam::Zone1Filter;
        juce::String         apvtsId;
        double               minV    = 0.0;
        double               maxV    = 99.0;
        double               value   = 0.0;
        bool                 isBool  = false;
        juce::Rectangle<int> bounds;
    };

    Palette activePalette() const;

    void timerCallback() override;
    void selectModeAndPage (Mode m, int page);
    void stepPage (int delta);
    void stepKeygroup (int delta);
    void rebuildPageParams();
    void syncParamsFromProcessor();
    void setParamValue (size_t idx, double newVal);
    void updateLcdText();

    void triggerDiskLoad();
    void triggerDiskSaveJson();
    void triggerDiskClear();
    void cycleDacMode();
    void executeActiveSampleAction();
    /// ENT on the record page: arm when idle, stop when armed or recording.
    void toggleRecording();
    /// A short message on the LCD for a few seconds.
    void flashStatus (const juce::String& text);
    void showSettingsMenu();

    void drawTopBar (juce::Graphics& g, const Palette& pal, juce::Rectangle<int> area);
    void drawFaceplate (juce::Graphics& g, const Palette& pal, juce::Rectangle<int> area);
    void drawS1000Faceplate (juce::Graphics& g, const Palette& pal, juce::Rectangle<int> area);
    void drawBackPanel (juce::Graphics& g, const Palette& pal, juce::Rectangle<int> area);
    void drawS950Logo (juce::Graphics& g, const Palette& pal, float x, float y);
    void drawS1000Logo (juce::Graphics& g, const Palette& pal, float x, float y);
    void drawFlatKnob (juce::Graphics& g, const Palette& pal, juce::Point<float> centre, float radius,
                       float norm01, juce::Colour pointerCol, const char* title, const char* subtitle, bool showMinMax);
    void drawFlatJack (juce::Graphics& g, const Palette& pal, juce::Point<float> centre, const char* label);
    bool isPointOnFrontControl (juce::Point<int> pt) const;
    bool isPointOnBackControl (juce::Point<int> pt) const;
    bool isS1000Model() const { return processor.getActiveModelName() == "s1000"; }
    void handleS1000Softkey (int fIdx);

    VirtualS950Processor& processor;

    std::unique_ptr<juce::MenuBarModel> fileMenu;   // macOS menu bar, standalone app only
    Theme theme            = Theme::V1FlatHardware;
    bool  showingBack      = false;
    Mode  activeMode       = Mode::EditProgram;
    int   activePage       = 6;
    int   selectedKeygroup = 0;
    bool  editAllScope     = false;
    int   selectedParamIdx = 0;
    float lcdContrast      = 0.85f;

    juce::String lcdLine1;
    juce::String lcdLine2;
    juce::String statusBanner;
    int          statusBannerTicks = 0;

    unsigned lastMidiCounter = 0;
    int      midiLedTicks    = 0;
    float    inputMeter      = 0.0f;
    int      lastTakeCount   = 0;      // rebuild the REC pages when a take lands
    int      lastRecState    = 0;   // input peak, decayed on the timer; drawn on the S10000 input panel
    int      lastDiskGen     = -1;
    int      lastEditRev     = -1;
    int      previewNote     = -1;

    // Authentic S950 keypad 2-digit page entry & SPACE 2-page bookmark (Manual p. 10)
    int      pendingPageDigit  = -1;
    int      pendingPageTicks  = 0;
    Mode     bookmarkMode      = Mode::Play;
    int      bookmarkPage      = 1;
    bool     hasBookmark       = false;

    // Pass 2: EDIT SAMPLE live parameters (S950 pp. 01-14 & S1000 TRIM/LOOP/REV/TIME/RATE)
    /// Which digit of a sample-position field the cursor is on (0 = units); DATA steps by it.
    int      frameDigit        = 0;
    double   fieldStep (size_t idx) const;
    void     putCursorOnTopDigit();
    void     turnS1000Cursor (int dir);
    float    cursorScroll      = 0.0f;
    int      xfadeLenSamples   = 1000;
    int      stretchPct        = 150;
    int      stretchCycle      = 1000;
    int      stretchWidth      = 2;
    int      stretchQual       = 40;
    bool     stretchIntell     = false;
    int      resamplePreset    = 0; // 0=1/2 BW, 1=2/3 (-7st), 2=3/4 (-5st)

    // Hit-test rectangles
    juce::Rectangle<int> settingsBtnRect;
    juce::Rectangle<int> powerRect, contrastRect, floppyRect, lcdRect;
    juce::Rectangle<int> jogRect, recKnobRect, monKnobRect, outKnobRect;
    juce::Rectangle<int> micJackRect, lineJackRect, trigJackRect;
    juce::Rectangle<int> s1kLcdRect, s1kCursorWheelRect, s1kDataWheelRect, s1kEntRect;
    std::array<juce::Rectangle<int>, 8> s1kSoftkeyRects;
    std::array<juce::Rectangle<int>, 8> s1kModeRects;
    // S10000 keypad (4x4 under the wheels) and the boxed input panel to its right.
    // Key ids: 0-9 digits, 10 +/<, 11 -/>, 20 MARK, 21 JUMP, 22 NAME, 23 ENT/PLAY.
    std::vector<KeypadBtn> s1kKeypad;
    juce::Rectangle<int>   s1kInputPanelRect, s1kXlrLeftRect, s1kXlrRightRect, s1kRecGainRect;
    bool                   layoutIsS1000 = false;   // which model resized() last laid out
    juce::String           s1kTyped;                // digits typed into the cursor field so far
    bool                   s1kHasMark = false;      // MARK/JUMP page bookmark
    Mode                   s1kMarkMode = Mode::Play;
    int                    s1kMarkPage = 1, s1kMarkSub = 0;
    void handleS1000Key (int id);
    int s1kSubPage = 0; // active F1..F8 sub-page in S1000 mode
    std::array<ModeKey, 8>  modeKeys;
    std::vector<ChartRow>   chartRows;
    std::vector<KeypadBtn>  keypadBtns;
    std::vector<juce::Rectangle<int>> kgPadRects;
    std::vector<FlatParam>  pageParams;
    std::array<juce::Rectangle<int>, 3> diskActionRects;

    // Drag tracking (completely flat direct manipulation, zero JUCE chrome)
    enum class DragTarget { None, JogWheel, ContrastKnob, RecKnob, MonKnob, OutKnob, ParamBar };
    DragTarget dragTarget     = DragTarget::None;
    int        dragParamIndex = -1;
    float      dragStartY     = 0.0f;
    double     dragStartVal   = 0.0;
    float      jogAngle       = -0.65f;
    float      jogAccum       = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VirtualS950Editor)
};
