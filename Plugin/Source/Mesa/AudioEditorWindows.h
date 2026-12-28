#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include "MesaClient.h"
#include "MesaLookAndFeel.h"

#include <atomic>
#include <functional>
#include <memory>
#include <vector>

namespace mesa::ui
{
    enum class WaveTool
    {
        Arrow     = 0,
        Selection = 1,
        Zoom      = 2,
        Speaker   = 3,
        DragSend  = 4,
        Pencil    = 5
    };

    enum class RulerUnit
    {
        SamplePoints = 0,
        Seconds      = 1,
        Milliseconds = 2
    };

    enum class ChannelEditMask
    {
        Both      = 0,
        LeftOnly  = 1,
        RightOnly = 2
    };

    /**
     * MESA II Audio Editor Window Content (Manual pp. 41-51):
     * Overview waveform + zoomed Stereo/Mono yellow-on-teal waveform canvas,
     * Red Start/End markers, Blue Loop markers, local Mac playback, Undo, and full DSP suite.
     */
    class AudioEditorContent : public juce::Component,
                               public juce::AudioIODeviceCallback,
                               private juce::Timer
    {
    public:
        std::function<void()> onInfoChanged;

        explicit AudioEditorContent (MesaClient& c);
        ~AudioEditorContent() override;

        void loadBuffer (SampleAudioBuffer newBuf);
        const SampleAudioBuffer& getBuffer() const { return buffer; }

        // Tool & View state (shared with Tool Bar, Info Bar, and View/Edit/DSP menus)
        WaveTool  getTool() const { return currentTool; }
        void      setTool (WaveTool t);
        RulerUnit getRulerUnit() const { return rulerUnit; }
        void      setRulerUnit (RulerUnit u);
        bool      isRulerVisible() const { return showRuler; }
        void      setRulerVisible (bool on);
        bool      isLoopEnabled() const { return buffer.loops; }
        void      toggleLoopEnabled();

        ChannelEditMask getChannelMask() const { return channelMask; }
        void            setChannelMask (ChannelEditMask m) { channelMask = m; repaint(); }

        void zoomHorizontal (float factor);
        void zoomVertical (float factor);
        void zoomToFit();

        int  getSelectionStart() const { return selStart; }
        int  getSelectionEnd() const   { return selEnd; }
        int  getCursorFrame() const    { return cursorFrame; }
        bool hasSelection() const      { return selEnd > selStart; }

        // Direct numeric setters used by Info Bar (Manual p. 51)
        void setSampleMetadata (const juce::String& name, int rate, int note,
                                int startF, int endF, int lpSt, int lpEnd, int sSt, int sEnd);

        // Transport
        bool isPlaying() const { return playing.load (std::memory_order_relaxed); }
        void togglePlayback();
        void startPlaybackFrom (int frame);
        void stopPlayback();
        bool pushToSamplerMemory();

        // Edit Menu operations (Manual p. 42)
        void undo();
        void copySelection();
        void pasteAtCursor (bool merge);
        void clearSelectionToSilence();
        void selectAll();
        void selectNone();
        void addRightChannel();
        void mergeToMono();
        void cutOutsideSelection();

        // DSP Menu operations (Manual pp. 44-46)
        void dspGainDb (float db);
        void dspShowWaterfallFft();
        void dspShowGraphicEq();
        void dspShowFadeDialog();
        void dspShowFilterDialog (int mode); // 0=HPF, 1=LPF, 2=Quick
        void dspInvert();
        void dspAddNoise();
        void dspNormalise();
        void dspReverse();
        void dspShowTimeStretchDialog();

        // Component & AudioIODeviceCallback
        void paint (juce::Graphics& g) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress& key) override;
        void mouseMove (const juce::MouseEvent& e) override;
        void mouseDown (const juce::MouseEvent& e) override;
        void mouseDrag (const juce::MouseEvent& e) override;
        void mouseUp (const juce::MouseEvent& e) override;

        void audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                               float* const* outputChannelData, int numOutputChannels,
                                               int numSamples, const juce::AudioIODeviceCallbackContext&) override;
        void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
        void audioDeviceStopped() override {}

    private:
        void timerCallback() override;
        void pushUndo();
        std::pair<int, int> targetRange() const;
        template <typename Fn> void applyToTargetChannels (Fn&& fn);

        juce::Rectangle<int> headerBarRect() const;
        juce::Rectangle<int> overviewRect() const;
        juce::Rectangle<int> editAreaRect() const;
        int   xToFrame (float x, juce::Rectangle<int> area, int viewStart, int viewLen) const;
        float frameToX (int frame, juce::Rectangle<int> area, int viewStart, int viewLen) const;
        void  drawWaveform (juce::Graphics& g, juce::Rectangle<int> area, int startF, int countF, bool isOverview);

        enum DragKind { DragIdle, DragStartMarker, DragEndMarker, DragLoopStart, DragLoopEnd, DragViewport, DragSelect, DragZoomBox, DragSpeaker, DragPencil };

        MesaClient&              client;
        SampleAudioBuffer        buffer;
        SampleAudioBuffer        undoBuffer;
        bool                     hasUndo = false;
        static SampleAudioBuffer clipboard;

        WaveTool        currentTool = WaveTool::Selection;
        RulerUnit       rulerUnit   = RulerUnit::SamplePoints;
        ChannelEditMask channelMask = ChannelEditMask::Both;
        bool            showRuler   = true;

        int   viewStartFrame = 0;
        int   viewFrameCount = 1024;
        float verticalGain   = 1.0f;

        int   selStart    = 0;
        int   selEnd      = 0;
        int   cursorFrame = 0;

        DragKind dragKind        = DragIdle;
        int      dragAnchorFrame = 0;
        int      lastPencilFrame = -1;

        juce::AudioDeviceManager audioDeviceManager;
        bool                     audioInitialized = false;
        double                   deviceSampleRate = 44100.0;
        std::atomic<bool>        playing  { false };
        std::atomic<double>      playHead { 0.0 };
        std::atomic<int>         playLimitEnd { 0 };

        juce::TextButton sendToSamplerBtn { "Send -> Sampler Memory" };
        juce::TextButton playBtn          { "Play (Space)" };
    };

    /**
     * Floating 2x7 MESA II Audio Tool Bar Window Content (Manual pp. 49-50).
     */
    class AudioToolBarContent : public juce::Component
    {
    public:
        explicit AudioToolBarContent (AudioEditorContent& editor);
        void refreshState();
        void paint (juce::Graphics& g) override;
        void resized() override;

    private:
        AudioEditorContent&                editor;
        juce::OwnedArray<juce::TextButton> btns;
    };

    /**
     * Floating MESA II Info Bar Window Content (Manual p. 51):
     * Direct click-to-type numeric fields for Sample Name, Rate, Note, Length, Start, End, Loop, Selection.
     */
    class AudioInfoBarContent : public juce::Component
    {
    public:
        explicit AudioInfoBarContent (AudioEditorContent& editor);
        void refreshFromEditor();
        void paint (juce::Graphics& g) override;
        void resized() override;

    private:
        void commitEdits();

        AudioEditorContent&           editor;
        juce::OwnedArray<juce::Label> fields;
        bool                          updating = false;
    };

    /**
     * MESA II Record Window Content (Manual p. 52).
     */
    class RecordWindowContent : public juce::Component,
                                public MesaClient::Listener
    {
    public:
        std::function<void()> onRecordingFinished;

        explicit RecordWindowContent (MesaClient& c);
        ~RecordWindowContent() override;

        void mesaStateChanged() override;
        void paint (juce::Graphics& g) override;
        void resized() override;

    private:
        MesaClient&      client;
        juce::TextButton rate44Btn { "44100 Hz" }, rate22Btn { "22050 Hz" };
        juce::TextButton monoBtn { "Mono" }, stereoBtn { "Stereo" }, resampleBtn { "Resample Output" };
        juce::TextEditor secsBox, nameBox;
        juce::TextButton recBtn { "Record" }, stopBtn { "Stop" };
        int              chosenRate = 44100;
        bool             chosenStereo = true;
        bool             wasRecording = false;
    };

    /**
     * MESA II MIDI Keyboard Window Content (Cmd+K, Manual p. 53):
     * C1..C5 keyboard, MIDI Ch 1..16 buttons, Velocity, All Notes Off (!), Sustain, Rand.
     */
    class MidiKeyboardContent : public juce::Component
    {
    public:
        explicit MidiKeyboardContent (MesaClient& c);
        ~MidiKeyboardContent() override;

        void paint (juce::Graphics& g) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent& e) override;
        void mouseDrag (const juce::MouseEvent& e) override;
        void mouseUp (const juce::MouseEvent& e) override;

    private:
        static constexpr int FirstKey = 36; // C1
        static constexpr int LastKey  = 96; // C6
        juce::Rectangle<int> keysArea() const;
        int noteAtPoint (juce::Point<int> pt) const;

        MesaClient&                        client;
        juce::OwnedArray<juce::TextButton> chanBtns;
        juce::Label                        velBox;
        juce::TextButton                   panicBtn   { "!  All Notes Off" };
        juce::TextButton                   sustainBtn { "Sustain" };
        juce::TextButton                   randBtn    { "Rand" };
        int                                midiChannel = 1;
        int                                velocity    = 100;
        int                                heldNote    = -1;
    };
}
