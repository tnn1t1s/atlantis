#pragma once

#include "MesaClient.h"
#include "MesaLookAndFeel.h"

#include <array>
#include <functional>
#include <memory>
#include <vector>

namespace mesa::ui
{
    juce::String midiNoteToName (int note);
    int          nameToMidiNote (const juce::String& text, int fallback);

    /**
     * Program Selector Strip (Manual p. 21):
     * Program dropdown, Solo toggle, Keygroups +/- buttons, and Keygroups-to-Edit [∞] [1] [2] ...
     */
    class ProgramSelectorBar : public juce::Component,
                               public MesaClient::Listener
    {
    public:
        explicit ProgramSelectorBar (MesaClient& c);
        ~ProgramSelectorBar() override;

        void mesaStateChanged() override;
        void paint (juce::Graphics& g) override;
        void resized() override;

    private:
        void rebuildKeygroupButtons();

        MesaClient&      client;
        juce::ComboBox   programBox;
        juce::TextButton soloBtn { "Solo" };
        juce::TextButton minusKgBtn { "-" }, plusKgBtn { "+" };
        juce::Label      kgCountLabel;
        juce::TextButton allKgBtn { "All" };
        juce::OwnedArray<juce::TextButton> kgBtns;
        bool             updating = false;
    };

    /**
     * Control Center Window Content (Cmd+1, Manual pp. 22-27):
     * Multi-slot modular rack panel with swappable section cards, color-coded MesaKnobs,
     * and interactive ADSR breakpoint envelope graphs.
     */
    class ControlCenterContent : public juce::Component,
                                 public MesaClient::Listener
    {
    public:
        enum SectionId
        {
            SecOutputLevels = 1,
            SecMidiSetup    = 2,
            SecTuningBend   = 3,
            SecFilter1      = 4,
            SecModulation   = 5,
            SecLfo1         = 6,
            SecLfo2         = 7,
            SecVelocityZone = 8,
            SecEnvelope1    = 9,
            SecEnvelope2    = 10,
            SecTemperament  = 11,
            SecBlank        = 12
        };

        explicit ControlCenterContent (MesaClient& c);
        ~ControlCenterContent() override;

        void mesaStateChanged() override;
        void paint (juce::Graphics& g) override;
        void resized() override;

    private:
        class SectionSlot;
        MesaClient&         client;
        ProgramSelectorBar  selectorBar;
        juce::OwnedArray<SectionSlot> slots;
    };

    /**
     * Sample Assign & Key Span Window Content (Cmd+2, Manual p. 28):
     * Top audition piano keyboard (C0..G8) + per-keygroup draggable span bars & sample selectors.
     */
    class SampleAssignKeySpanContent : public juce::Component,
                                       public MesaClient::Listener
    {
    public:
        explicit SampleAssignKeySpanContent (MesaClient& c);
        ~SampleAssignKeySpanContent() override;

        void mesaStateChanged() override;
        void paint (juce::Graphics& g) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent& e) override;
        void mouseDrag (const juce::MouseEvent& e) override;
        void mouseUp (const juce::MouseEvent& e) override;

    private:
        static constexpr int FirstNote = 24;  // C0
        static constexpr int LastNote  = 127; // G8
        static constexpr int LeftColsW = 228; // kg | lo | hi | sample
        static constexpr int RightColsW = 112; // vel lo | vel hi | track/const

        juce::Rectangle<int> pianoRect() const;
        juce::Rectangle<int> gridRect() const;
        float noteToX (int note) const;
        int   xToNote (float x) const;

        enum DragMode { DragNone, DragPiano, DragLow, DragHigh, DragMove };

        MesaClient&  client;
        DragMode     dragMode   = DragNone;
        int          dragKg     = -1;
        int          dragAnchorNote = 60;
        int          dragOrigLow = 24, dragOrigHigh = 127;
        int          activePianoNote = -1;
        juce::String dragNoteReadout;
        juce::TextButton addKgBtn { "+ Keygroup" }, dupKgBtn { "Duplicate KG" }, delKgBtn { "- Keygroup" }, vxfadeBtn { "Vel XFade" };
    };

    /**
     * Memory Window Content (Cmd+3, Manual p. 29):
     * Resident Programs & Samples in RAM, Free Memory readout, Speaker audition,
     * Finder drag-and-drop WAV/AIFF/ISO/JSON import, and double-click to open Audio Editor.
     */
    class MemoryContent : public juce::Component,
                          public juce::FileDragAndDropTarget,
                          public MesaClient::Listener
    {
    public:
        std::function<void (int sampleIndex)> onOpenSampleInAudioEditor;

        explicit MemoryContent (MesaClient& c);
        ~MemoryContent() override;

        void mesaStateChanged() override;
        void paint (juce::Graphics& g) override;
        void resized() override;

        bool isInterestedInFileDrag (const juce::StringArray& files) override;
        void filesDropped (const juce::StringArray& files, int x, int y) override;

    private:
        struct ProgramListModel;
        struct SampleListModel;

        void auditionSelected (bool down);
        void importAudioDialog();
        void exportAudioDialog();
        void newProgramDialog();
        void renameProgramDialog();

        MesaClient&                       client;
        std::unique_ptr<ProgramListModel> progModel;
        std::unique_ptr<SampleListModel>  sampModel;
        juce::ListBox                     progList { "Programs" }, sampList { "Samples" };
        juce::TextButton                  speakerBtn { "Play" };
        juce::TextButton                  newProgBtn { "New Prog..." }, dupProgBtn { "Dup Prog" }, delProgBtn { "Del Prog" };
        juce::TextButton                  importSampBtn { "Import WAV/AIFF..." }, editWaveBtn { "Edit Wave" }, exportSampBtn { "Export..." }, delSampBtn { "Del Samp" };
        int                               auditionNote = -1;
        std::unique_ptr<juce::FileChooser> activeChooser;
    };

    /**
     * Disk Window Content (Cmd+4, Manual p. 30):
     * Floppy / SCSI HD & CD-ROM toggle, Partition (A..R) & Volume browser,
     * and Programs / Samples directory columns with one-click or double-click load to Memory.
     */
    class DiskContent : public juce::Component,
                        public juce::FileDragAndDropTarget,
                        public MesaClient::Listener
    {
    public:
        explicit DiskContent (MesaClient& c);
        ~DiskContent() override;

        void mesaStateChanged() override;
        void paint (juce::Graphics& g) override;
        void resized() override;

        bool isInterestedInFileDrag (const juce::StringArray& files) override;
        void filesDropped (const juce::StringArray& files, int x, int y) override;

    private:
        struct VolumeListModel;
        struct FileColModel;

        void rebuildLists();
        void openDiskDialog();
        void loadSelectedToMemory();

        MesaClient&                      client;
        juce::TextButton                 floppyBtn { "Floppy" }, scsiBtn { "SCSI / ISO" }, mountBtn { "Mount Image..." }, loadBtn { "Load -> Memory" };
        juce::ComboBox                   partitionBox;
        std::unique_ptr<VolumeListModel> volModel;
        std::unique_ptr<FileColModel>    progColModel, sampColModel;
        juce::ListBox                    volList { "Volumes" }, progList { "DiskPrograms" }, sampList { "DiskSamples" };
        int                              selectedPart = 0;
        int                              selectedVol  = 0;
        bool                             updating     = false;
        std::unique_ptr<juce::FileChooser> activeChooser;
    };

    /**
     * Quick Access Spreadsheet Mixer Window Content (Cmd+5, Manual p. 31).
     */
    class QuickAccessContent : public juce::Component,
                               public MesaClient::Listener
    {
    public:
        explicit QuickAccessContent (MesaClient& c);
        ~QuickAccessContent() override;

        void mesaStateChanged() override;
        void paint (juce::Graphics& g) override;
        void mouseDown (const juce::MouseEvent& e) override;

    private:
        void adjustField (int kgIdx, int colIdx, int delta);

        MesaClient& client;
        int         selectedKg  = 0;
        int         selectedCol = 0;
    };

    /**
     * Mute Groups 32-Channel Choke Matrix Window Content (Cmd+6, Manual p. 31).
     */
    class MuteGroupsContent : public juce::Component,
                              public MesaClient::Listener
    {
    public:
        explicit MuteGroupsContent (MesaClient& c);
        ~MuteGroupsContent() override;

        void mesaStateChanged() override;
        void paint (juce::Graphics& g) override;
        void mouseDown (const juce::MouseEvent& e) override;

    private:
        MesaClient& client;
    };
}
