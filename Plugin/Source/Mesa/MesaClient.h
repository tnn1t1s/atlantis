#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "MesaScsiProtocol.h"
#include "../S950/AkaiSysEx.h"
#include "../S950/Disk.h"
#include "../S1000/Disk.h"

#include <array>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace mesa
{
    enum class TransportMode
    {
        Scsi = 0, // Virtual SCSI local high-speed bus (works with Standalone + DAW AU/VST3)
        Midi = 1  // Pure CoreMIDI Akai 48h SysEx + Channel Voice MIDI ("Atlantis MIDI In" / hardware)
    };

    struct ProgramSummary
    {
        juce::String name;
        int          progNum   = 1;
        int          polyphony = 16;
        bool         posXfade  = false;
        int          keygroups = 1;
    };

    struct KeygroupState
    {
        int          lowKey      = 24;
        int          highKey     = 127;
        int          velLo       = 0;
        int          velHi       = 127;
        juce::String sample;
        int          semi        = 0;
        int          cent        = 0;
        int          tuneFrac256 = 0;
        int          filter      = 99;
        int          keyToFilter = 0;
        int          velToFilter = 0;
        int          vcfAmount   = 0;
        int          env2ToPitch = 0;
        int          vcaA = 0, vcaD = 0, vcaS = 99, vcaR = 15;
        int          velToA = 0, velToR = 0;
        bool         velRelOn    = false;
        int          vcfA = 0, vcfD = 30, vcfS = 80, vcfR = 25;
        int          lfo1Rate = 50, lfo1Depth = 0, lfo1Delay = 0, lfo1Mw = 30, lfo1Press = 0;
        bool         lfo1Desync  = true;
        int          lfo2Rate = 0, lfo2Depth = 0, lfo2Delay = 0;
        int          loudness    = 0;
        int          velToLoud   = 20;
        int          pan         = 0;   // -50..+50
        bool         oneShot     = false;
        bool         constPitch  = false;
        int          outputPort  = 0;   // 0 = L+R, 1..8 = Out 1..8
        bool         velXfade    = false;
        int          chokeGroup  = 0;   // 0 = off, 1..32 = Mute Group 0..31
        bool         sounding    = false;
        int          lastNote    = -1;
    };

    struct SampleSummary
    {
        juce::String name;
        int          frames     = 0;
        int          channels   = 1;
        int          rate       = 44100;
        double       rootPitch  = 60.0;
        int          playFrom   = 0;
        int          playTo     = 0;
        bool         loops      = false;
        bool         alternates = false;
        int          loopFrom   = 0;
        int          loopTo     = 0;
        bool         used       = false;
    };

    struct DiskFileEntry
    {
        juce::String name;
        juce::String type;  // "p" program, "s" sample, etc.
        int          bytes = 0;
    };

    struct DiskVolumeEntry
    {
        juce::String               name;
        std::vector<DiskFileEntry> files;
    };

    struct DiskPartitionEntry
    {
        juce::String                 letter = "A";
        int                          blocks = 0;
        std::vector<DiskVolumeEntry> volumes;
    };

    struct DiskBrowserState
    {
        bool                            mounted    = false;
        juce::String                    path;
        juce::String                    kind       = "SCSI"; // "FLOPPY" or "SCSI"
        int                             activePart = 0;
        int                             activeVol  = 0;
        std::vector<DiskPartitionEntry> partitions;
    };

    struct SampleAudioBuffer
    {
        juce::String       name      = "UNTITLED";
        int                sampleIdx = -1;
        int                rate      = 44100;
        double             rootPitch = 60.0;
        int                playFrom  = 0;
        int                playTo    = 0;
        bool               loops     = false;
        bool               alternates = false;
        int                loopFrom  = 0;
        int                loopTo    = 0;
        std::vector<float> left;
        std::vector<float> right;    // empty when mono

        bool isStereo() const { return ! right.empty() && right.size() == left.size(); }
        int  numFrames() const { return static_cast<int> (left.size()); }
    };

    struct SamplerSnapshot
    {
        bool                        connected       = false;
        int                         scsiId          = 6;
        juce::String                model           = "s1000";
        juce::String                wrapper         = "Standalone";
        int                         editRevision    = -1;
        int                         diskGeneration  = -1;
        int                         activeVoices    = 0;
        int                         activeProgram   = 0;
        int                         midiChannel     = 1;
        bool                        midiOmni        = true;
        int                         masterTune      = 0;
        int                         masterTranspose = 0;
        int                         bendRange       = 2;
        int                         softPedalVol    = 20;
        int                         totalRamKb      = 32768;
        int                         freeRamKb       = 32768;
        int                         recordState     = 0;
        double                      recordProgress  = 0.0;
        std::array<int, 12>         temperament {};
        std::vector<ProgramSummary> programs;
        std::vector<KeygroupState>  keygroups;
        std::vector<SampleSummary>  samples;
        DiskBrowserState            disk;
    };

    /**
     * Dual-transport (Virtual SCSI + CoreMIDI Akai 48h SysEx/CC) MESA II Client & State Model.
     */
    class MesaClient : private juce::Timer,
                       private juce::MidiInputCallback
    {
    public:
        struct Listener
        {
            virtual ~Listener() = default;
            virtual void mesaStateChanged() = 0;
        };

        MesaClient();
        ~MesaClient() override;

        void addListener (Listener* l);
        void removeListener (Listener* l);

        // ---- Connection & Transport ----
        TransportMode getTransportMode() const { return transportMode; }
        void          setTransportMode (TransportMode mode);

        bool getSendContinuousData() const { return sendContinuous; }
        void setSendContinuousData (bool on) { sendContinuous = on; }

        bool         isConnected() const { return snapshot.connected; }
        juce::String getConnectionSummary() const;

        bool connectScsiPort (int port, int scsiId = 6);
        bool autoConnect (int preferredPort = 0);
        bool connectMidiPorts (const juce::String& midiOutIdentifier, const juce::String& midiInIdentifier);
        void refreshFromSampler();

        // ---- Current Snapshot & Keygroup Selection (Single / Shift-Multi / ∞ Batch) ----
        const SamplerSnapshot& getSnapshot() const { return snapshot; }

        bool                 isEditingAllKeygroups() const { return editAllKeygroups; }
        void                 setEditAllKeygroups (bool all);
        const std::set<int>& getSelectedKeygroups() const { return selectedKeygroups; }
        int                  getPrimaryKeygroup() const;
        void                 selectKeygroup (int index, bool addToSelection);
        std::vector<int>     getTargetKeygroups() const;

        // ---- Real Akai 48h SysEx Parameter & Patch Edits ----
        void writeProgramParam (uint16_t byteOffset, const std::vector<uint8_t>& rawBytes);
        void writeKeygroupParam (uint16_t byteOffset, const std::vector<uint8_t>& rawBytes, int specificKg = -1);
        void writeSampleParam (int sampleIdx, uint16_t byteOffset, const std::vector<uint8_t>& rawBytes);
        void writeMasterParam (uint16_t byteOffset, const std::vector<uint8_t>& rawBytes);

        // ---- Program / Keygroup / Sample Librarian Actions ----
        void selectProgram (int index);
        void createNewProgram (const juce::String& name);
        void duplicateCurrentProgram (const juce::String& name);
        void renameProgram (int index, const juce::String& newName);
        void deleteProgram (int index);

        void addKeygroup();
        void duplicateKeygroup (int index);
        void deleteKeygroup (int index);
        void assignKeygroupSample (int kgIdx, const juce::String& sampleName);

        /** Loop points in frames, `to` exclusive. */
        void setSampleLoop (int sampleIdx, int from, int to, bool loops, bool alternates);

        void deleteSample (int sampleIdx);

        // ---- Sample Audio Transfer & Local File Import/Export ----
        bool fetchSampleAudio (int sampleIdx, SampleAudioBuffer& outBuf);
        bool uploadSampleAudio (const SampleAudioBuffer& buf, int replaceSampleIdx = -1);
        bool importAudioFileToBuffer (const juce::File& file, SampleAudioBuffer& outBuf, juce::String& error);
        bool exportBufferToAudioFile (const SampleAudioBuffer& buf, const juce::File& file, juce::String& error);

        // ---- Disk Mounting & Browsing ----
        bool mountDiskFile (const juce::File& file, juce::String& error);
        bool loadDiskItemToMemory (int partIdx, int volIdx, const juce::String& name, const juce::String& type);
        bool saveActiveProgramJson (const juce::File& file);

        // ---- Sampler Recording ----
        bool armSamplerRecording (int rate, bool stereo, double seconds, bool resample);
        void stopSamplerRecording();

        // ---- Live MIDI Notes & Controllers ----
        void sendNoteOn (int channel1To16, int note, int velocity);
        void sendNoteOff (int channel1To16, int note);
        void sendControlChange (int channel1To16, int cc, int value);
        void sendAllNotesOff (int channel1To16);

    private:
        void timerCallback() override;
        void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& msg) override;

        bool sendSysExTransaction (const std::vector<uint8_t>& frame, std::vector<uint8_t>& reply, bool expectReply);
        bool sendScsiAction (const juce::DynamicObject::Ptr& obj);
        bool pollScsiSnapshot();
        bool pollMidiSnapshot();
        void notifyListeners();

        TransportMode                         transportMode    = TransportMode::Scsi;
        bool                                  sendContinuous   = true;
        uint8_t                               exclusiveChannel = 0;

        std::unique_ptr<juce::StreamingSocket> scsiSocket;
        int                                    connectedPort   = 0;

        std::unique_ptr<juce::MidiOutput>      midiOut;
        std::unique_ptr<juce::MidiInput>       midiIn;
        std::mutex                             midiReplyMutex;
        std::vector<std::vector<uint8_t>>      midiReplies;

        juce::AudioFormatManager               formatManager;
        SamplerSnapshot                        snapshot;

        bool                                   editAllKeygroups = false;
        std::set<int>                          selectedKeygroups { 0 };
        juce::ListenerList<Listener>           listeners;
    };
}
