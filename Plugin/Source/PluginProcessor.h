#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_devices/juce_audio_devices.h>

#include "S950/Engine.h"
#include "S950/Disk.h"
#include "S950/SynthPatch.h"
#include "S950/Recorder.h"
#include "S1000/Disk.h"
#include "Demo.h"
#include "Mesa/MesaScsiProtocol.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <thread>

/*
 * The plugin.
 *
 * Thin on purpose. Everything that decides how the instrument sounds is in Source/S950,
 * which knows nothing about JUCE and is checked against the C# engine it was ported from.
 * What is left here is the three things a host actually needs: give me a block, here are
 * the notes that happen inside it, and remember this when you save.
 */
class VirtualS950Processor : public juce::AudioProcessor,
                             private juce::Timer
{
public:
    VirtualS950Processor();
    ~VirtualS950Processor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }

    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;

    /*
     * The disk's programmes, as the host's own program list.
     *
     * This is what surfaces them outside this window. The wrapper turns the list into a
     * "Program" parameter, which Ableton shows in the device itself - unfold it, or hit
     * Configure to put it on the panel - so a programme can be picked, mapped to a macro,
     * drawn on an automation lane or sent as a MIDI program change, none of which needs the
     * plugin window open.
     *
     * The count is fixed and the names are not. getNumPrograms says why that is the only
     * arrangement a host can actually see.
     *
     * It is the same list the combo box shows, from the same place; neither is a copy.
     */
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ----------------------------------------------------------------- for the editor

    juce::AudioProcessorValueTreeState parameters;

    /// How many voices are sounding. Read by the editor on a timer; approximate by nature.
    int getActiveVoices() const;

    /// What is loaded, for the editor to name.
    juce::String getPatchName() const;

    /*
     * One keygroup's envelope, for the editor to draw.
     *
     * A programme's keygroups each have their own, and the controls move all of them
     * together - so a graph can only ever show one of them. This is the first keygroup that
     * has a sample, which is the one a picture of "the" envelope should be of: it is what
     * the lowest keys play, and in most of the library the keygroups agree anyway.
     *
     * Message thread only, and a snapshot: the editor redraws from it rather than holding a
     * pointer into a patch that may be replaced under it.
     */
    struct EnvelopeShape
    {
        int  attack = 0, decay = 0, sustain = 99, release = 0;

        /// False for an S900 programme, whose four filter bytes were never written.
        bool written = true;

        /// Both envelopes have all four stages now. Kept so the graph asks rather than
        /// assumes, since it was not always true.
        bool hasRelease = true;
    };

    EnvelopeShape getEnvelope (bool filter) const;

    // ------------------------------------------------------------------------- disks

    /*
     * Open an image and load its first programme.
     *
     * Message thread only. Decoding a disk allocates and takes long enough to matter, which
     * is exactly why the engine takes a finished patch rather than a disk: none of this can
     * happen anywhere near the audio thread.
     *
     * Every Perform setting goes back to where it starts - see resetPerformance - and a
     * Synth-tab render still queued or running is dropped, so it cannot land afterwards and
     * replace the disk just opened.
     */
    bool loadDisk (const juce::File& file, juce::String& error);

    /*
     * Every Perform setting to its default: the offsets to zero, and the additions - glide,
     * wide, resonance, polyphony, the LFO's shape and sync - off or back to their starts.
     *
     * A new disk is a new instrument, and an offset dialled in for the last one is a guess
     * about this one; carried across, it reads as the disk being wrong. Gain and bend range
     * stay: they belong to the rig rather than to the sound.
     */
    void resetPerformance();

    /// The programmes on the disk that is open, in directory order.
    juce::StringArray getProgramNames() const;

    /// Play one of them. Out of range does nothing.
    void selectProgram (int index);

    int getSelectedProgram() const { return selectedProgram; }

    /// The disk that is open, or an empty string.
    juce::String getDiskName() const;

    /*
     * Where that disk was read from, or an empty string.
     *
     * The editor opens its file browser next to it, the next disk being nearly always on
     * the same shelf as the last. Message thread only: this is written when a disk is
     * loaded and when the host restores a saved set, both of which happen there.
     */
    juce::String getDiskPath() const { return diskPath; }

    /// How the recovery went, for a disk read out of an .hfe. Zero for a plain image.
    int getBadSectors() const;
    int getMissingSectors() const;

    /*
     * Bumped whenever the loaded disk or programme changes, however it changed.
     *
     * The editor watches this on the timer it already runs. Without it, a set restored by
     * the host would leave an editor that had been built first showing an empty list, and
     * an editor built afterwards showing the right one - which is the same class of bug as
     * the list not surviving a window being closed.
     */
    int getDiskGeneration() const { return diskGeneration.load (std::memory_order_relaxed); }

    // --------------------------------------------------------- editing the programme

    /*
     * The loaded programme's keygroups, read and changed in place on the disk image.
     *
     * Absolute values in the panel's own units - the PROGRAM half of the window - as
     * against the trims, which are offsets and never touch the disk. An edit is written into
     * the image the plugin holds, so it is saved with the host's project like everything
     * else about the disk, and goes out with it when the disk is saved as a file.
     *
     * `keygroup` is 0-based; -1 means every keygroup of the programme at once. All of this is
     * message thread only. Nothing here is available with no disk loaded: the placeholder
     * saw is not on a disk and has nowhere to write to.
     */
    int  getKeygroupCount() const;
    int  getKeygroupValue (int keygroup, s950::KeygroupParam p) const;
    void setKeygroupValue (int keygroup, s950::KeygroupParam p, int value);

    /// An S900 programme's filter envelope, left as four spaces. See Disk::vcfBlank.
    bool isVcfBlank (int keygroup) const;

    /// The sample a keygroup's zone plays - 1 soft, 2 loud - or an empty string.
    juce::String getZoneSample (int keygroup, int zone) const;

    /// Bumped by every edit, so the window can redraw what it shows.
    int getEditRevision() const { return editRevision; }

    /*
     * What a keygroup is doing right now, for the strip that lights them up as they play.
     *
     * `hits` counts the notes it has answered since the engine was built - a window keeps
     * the last count it saw and flashes the keygroup when the count moves, which catches a
     * note too short to be seen sounding. `sounding` is whether a voice is playing it this
     * instant; `lastNote` is the key it last answered. Approximate by nature, like the
     * voice count.
     */
    struct KeygroupActivity { unsigned hits = 0; int lastNote = -1; bool sounding = false; };
    KeygroupActivity getKeygroupActivity (int keygroup) const;

    /// Whether a key is held down over MIDI right now - for the dots on the Program tab's
    /// keyboard. Written on the audio thread, read on the message thread, one bit a key.
    /// Demo mode's audio half - scheduled MIDI in, rendered audio out. Idle unless the
    /// standalone was started with --demo. See Demo.h.
    demo::Tap demoTap;

    bool isNoteHeld (int note) const
    {
        if (note < 0 || note > 127) return false;
        return ((heldNotes[note >> 6].load (std::memory_order_relaxed) >> (note & 63)) & 1u) != 0;
    }

    /// Which tab the window last showed - 0 Program, 1 Perform, 2 Synth - so reopening it,
    /// which a host does every time the window is closed, comes back where it was. Not saved.
    int editorTab = 0;

    // ---------------------------------------------------------------- the synth

    /*
     * The Synth tab's recipe, and its rendering to a disk. See S950/SynthPatch.h.
     *
     * Rendering a full kit takes up to half a second, so it runs on a thread of its own
     * and lands through the timer; the tab says "rendering" meanwhile. A knob turned
     * while one is running queues one more, with the newest recipe, so a knob dragged
     * fast costs two renders rather than fifty. The rendered disk then replaces whatever
     * disk was loaded - it is a disk like any other from there on.
     *
     * Message thread, all of it.
     */
    const s950::synth::Recipe& getRecipe() const { return recipe; }

    /// Keep this recipe, and render it shortly.
    void setRecipe (const s950::synth::Recipe& r);

    bool isRendering() const { return renderThread != nullptr; }
    juce::String getRenderError() const { return renderError; }

    /// True while the loaded disk is the synth's own rendering rather than a file.
    bool diskIsSynth() const { return synthDisk; }

    /*
     * The disk as it now stands, edits and all, written as a plain sector image - which is
     * what a Gotek or an HxC emulator, the Studio, and this plugin all open.
     */
    bool saveDiskAs (const juce::File& file, juce::String& error) const;

    // ----------------------------------------- Atlantis IR v2 JSON & S950 Hardware UI API
    bool loadJsonFile (const juce::File& file, juce::String& error);
    bool saveJsonFile (const juce::File& file, juce::String& error);
    bool importWavFile (const juce::File& file, juce::String& error);
    void clearActiveProgram();

    void  setHardwareParams (int dacMode, int dacOversample, float filterSat, float outputDrive);
    int   getDacMode() const          { return jsonDacMode.load (std::memory_order_relaxed); }
    int   getDacOversample() const    { return jsonDacOversample.load (std::memory_order_relaxed); }
    float getFilterSaturation() const { return jsonFilterSaturation.load (std::memory_order_relaxed); }
    float getOutputDrive() const      { return jsonOutputDrive.load (std::memory_order_relaxed); }

    bool         isJsonProgramActive() const { return ! jsonProgramState.empty(); }
    juce::String getActiveModelName() const  { return activeModelName; }
    void         setActiveModelName (const juce::String& model);
    juce::String getActiveSchemaVersion() const { return activeSchemaVersion; }
    int          getActiveKeygroupCount() const;
    s950::KeygroupPatch getActiveKeygroupSnapshot (int index) const;
    void         setActiveKeygroupValue (int keygroup, s950::KeygroupParam p, int value);
    void         getActiveSampleWaveform (int keygroup, std::vector<float>& outPeaks, int numBins) const;

    // S1000 multi-partition / multi-volume disk browsing
    bool         loadS1000Disk (const juce::File& file, juce::String& error);
    bool         hasS1000Disk() const { return s1000Disk != nullptr; }
    juce::String getS1000VolumeLabel() const;
    void         stepS1000Volume (int delta);

    /** What the S1000 DISK page shows for the current volume: media, partition, volume and its files. */
    struct S1000DiskView
    {
        struct File { juce::String name; char type = 0; int bytes = 0; };
        juce::String      media;          // FLOPPYH, FLOPPYL or HARD, as the S1000 names them
        juce::String      partition;      // partition letter on HARD, empty on a floppy
        juce::String      volume;
        int               volumeIndex = 0, volumeCount = 0;
        std::vector<File> files;
    };
    /** False when no S1000 disk is loaded. Call on the message thread, like the other disk accessors. */
    bool getS1000DiskView (S1000DiskView& out) const;

    void triggerPreviewNote (int note, int velocity);
    void releasePreviewNote (int note);
    unsigned getMidiActivityCount() const { return midiActivityCounter.load (std::memory_order_relaxed); }

    bool isPoweredOn() const { return poweredOn.load (std::memory_order_relaxed); }
    void setPoweredOn (bool on);

    // Authentic S950/S1000 hardware controls (Manual Pass 1)
    bool  getPositionalCrossfade() const;
    void  setPositionalCrossfade (bool on);
    int   getMasterTuneCents() const          { return masterTuneCents.load (std::memory_order_relaxed); }
    void  setMasterTuneCents (int cents);
    int   getMidiBaseChannel() const          { return midiBaseChannel.load (std::memory_order_relaxed); }
    void  setMidiBaseChannel (int ch)         { midiBaseChannel.store (juce::jlimit (1, 16, ch), std::memory_order_relaxed); }
    bool  getMidiOmni() const                 { return midiOmni.load (std::memory_order_relaxed); }
    void  setMidiOmni (bool on)               { midiOmni.store (on, std::memory_order_relaxed); }
    bool  getMidiProgChange() const           { return midiProgChange.load (std::memory_order_relaxed); }
    void  setMidiProgChange (bool on)         { midiProgChange.store (on, std::memory_order_relaxed); }
    bool  getMidiCc7Loudness() const          { return midiCc7Loudness.load (std::memory_order_relaxed); }
    void  setMidiCc7Loudness (bool on)        { midiCc7Loudness.store (on, std::memory_order_relaxed); }
    int   getMidiTestChannel() const          { return midiTestChannel.load (std::memory_order_relaxed); }
    void  setMidiTestChannel (int ch)         { midiTestChannel.store (juce::jlimit (1, 16, ch), std::memory_order_relaxed); }
    int   getMidiTestKey() const              { return midiTestKey.load (std::memory_order_relaxed); }
    void  setMidiTestKey (int key)            { midiTestKey.store (juce::jlimit (0, 127, key), std::memory_order_relaxed); }
    int   getMidiTestVel() const              { return midiTestVel.load (std::memory_order_relaxed); }
    void  setMidiTestVel (int vel)            { midiTestVel.store (juce::jlimit (1, 127, vel), std::memory_order_relaxed); }
    int   getLastMidiRxChannel() const        { return lastMidiRxChannel.load (std::memory_order_relaxed); }
    int   getLastMidiRxKey() const            { return lastMidiRxKey.load (std::memory_order_relaxed); }
    int   getLastMidiRxVel() const            { return lastMidiRxVel.load (std::memory_order_relaxed); }
    float getRecInputLevel() const            { return recInputLevel.load (std::memory_order_relaxed); }
    void  setRecInputLevel (float v)          { recInputLevel.store (juce::jlimit (0.0f, 1.0f, v), std::memory_order_relaxed); }
    float getMonitorLevel() const             { return monitorLevel.load (std::memory_order_relaxed); }

    /// The loudest input sample since the last call, 0..1+, for the input meter. Resets on read.
    float takeInputPeak()                     { return inputPeak.exchange (0.0f, std::memory_order_relaxed); }
    /// Channels the host or standalone has given the recording input; 0 when it is off.
    int   getInputChannelCount() const        { return getTotalNumInputChannels(); }
    void  setMonitorLevel (float v)           { monitorLevel.store (juce::jlimit (0.0f, 1.0f, v), std::memory_order_relaxed); }

    // ---------------------------------------------------------------- recording

    /*
     * What the next recording will be. The editor's REC pages edit this directly; message
     * thread only. Defaults, and why:
     *   bandwidthHz  S950: 16000 Hz, which makes the sampling rate 40 kHz (the S950 samples
     *                at 2.5 x the bandwidth, manual p. 17), the rate most of its library uses.
     *                S1000: 20000 Hz, the 44.1 kHz setting on REC1.
     *   triggerDb    -20 dB, the S1000's REC2 default.
     *   seconds      4.0 s: two bars at 120 BPM, a typical break. Limit kMaxRecordSeconds.
     *   rootNote     60 (C3), both machines' default "original pitch".
     * The machines' memory limits are not applied; a take is limited only by seconds.
     */
    struct RecordSetup
    {
        int    bandwidthHz = 16000;
        bool   stereo      = false;   // S1000 only; the S950 records mono
        int    start       = s950::Recorder::OnLevel;
        float  triggerDb   = -20.0f;
        double seconds     = 4.0;
        int    rootNote    = 60;
        bool   fromOutput  = false;   // resample: record the sampler's own output, not the input
    };
    RecordSetup recordSetup;

    /// Longest take, seconds. A parameter: 60 s of stereo at 96 kHz is 46 MB of floats,
    /// allocated at arm time, which is the cost this bounds.
    static constexpr double kMaxRecordSeconds = 60.0;

    /// Arm with recordSetup. Returns an empty string, or why it could not arm.
    juce::String armRecording();
    /// Keep what has been captured and finish the take.
    void stopRecording()   { recorder.requestStop(); }
    /// Drop the take.
    void cancelRecording() { recorder.cancel(); }
    s950::Recorder::State getRecordState() const { return recorder.getState(); }
    /// 0..1 of the take's length captured so far.
    float getRecordProgress() const;

    /// Every take recorded since the plugin was opened or the project restored, oldest first.
    int          getTakeCount() const           { return static_cast<int> (takes.size()); }
    juce::String getTakeName (int index) const;
    /// The take the MONITOR programme is playing, or -1 when a disk or file programme is.
    int          getMonitoredTake() const       { return monitoredTake; }
    /// Play a take across the whole keyboard as the MONITOR programme.
    void         monitorTake (int index);

    // Pass 2: Real EDIT SAMPLE DSP operations (S950 pp. 01-14 & S1000 TRIM/LOOP/REV/TIME/RATE)
    void  setSampleReplayMode (int keygroup, int mode); // 0=OneShot, 1=Looping, 2=Alternating
    void  setSampleNominalPitch (int keygroup, int midiNote);
    bool  reverseActiveSample (int keygroup);
    /// Sets the sample's start and end points in frames (-1 leaves one as it is). Nothing is cut.
    bool  setSamplePlayRange (int keygroup, int startFrame, int endFrame);
    /// CUT: discards the audio outside the start and end points.
    bool  trimActiveSample (int keygroup);
    /// Sets the loop as the S1000 states it, in frames: `at` is the point playback loops back
    /// from and `length` how far back it goes (-1 leaves one as it is). Turns looping on.
    bool  setSampleLoopRange (int keygroup, int at, int length, bool autoZeroCross);
    bool  crossfadeLoopActiveSample (int keygroup, int xfadeSamples);
    bool  resampleActiveSample (int keygroup, double rateRatio);
    bool  timestretchActiveSample (int keygroup, double ratio, bool intelligent,
                                   int cycleSamples, int width, int qual, bool cleanLag);

    // Pass 3: S1000 program/keygroup parameters (Pan, Pan LFO2, ENV2->Pitch, VXFADE, Polyphony, Transpose)
    void  setS1000KeygroupPan (int keygroup, int panMinus50To50);
    void  setS1000PanLfo (int keygroup, int rate, int depth, int delay);
    void  setS1000Env2ToPitch (int keygroup, int amount);
    void  setS1000VelocityCrossfade (int keygroup, bool on);
    void  setS1000Polyphony (int voices1To16);
    int   getS1000Polyphony() const           { return s1000Polyphony.load (std::memory_order_relaxed); }
    int   getMasterTranspose() const          { return masterTransposeSt.load (std::memory_order_relaxed); }
    void  setMasterTranspose (int semitones);

    int   getMesaScsiPort() const             { return mesaScsiServer.getPort(); }
    int   getMesaScsiId() const               { return mesaScsiServer.getScsiId(); }
    /** The standalone app opens an audio input, and so asks for the microphone, only if this file exists. */
    static juce::File audioInputFlag();

    void  launchMesaCompanion();

private:
    /// The directory entry of the programme that is playing, or nullptr.
    const s950::Disk::Entry* selectedEntry() const;

    /*
     * Give the engine `patch`, now or on a later timer tick.
     *
     * The engine refuses while it has not yet taken the last one - see
     * Engine::trySetPatch - so this remembers that one is owed and the timer pays it. The
     * newest patch is always the one handed over, so a burst of edits costs one exchange.
     */
    void sendPatch();
    bool patchOwed = false;

    int editRevision = 0;

    // the synth's rendering, see setRecipe
    s950::synth::Recipe    recipe;
    s950::synth::WaveCache waveCache;       // touched only by the render thread
    bool   synthDisk    = false;
    bool   renderWanted = false;

    // The keys held over MIDI, one bit each: set on note-on, cleared on note-off and by
    // all-notes-off. See isNoteHeld.
    std::atomic<std::uint64_t> heldNotes[2] { {0}, {0} };

    void holdNote (int note, bool down)
    {
        if (note < 0 || note > 127) return;
        const std::uint64_t bit = std::uint64_t (1) << (note & 63);
        if (down) heldNotes[note >> 6].fetch_or  (bit,  std::memory_order_relaxed);
        else      heldNotes[note >> 6].fetch_and (~bit, std::memory_order_relaxed);
    }
    double renderDueAt  = 0.0;

    std::unique_ptr<std::thread> renderThread;
    std::atomic<bool>            renderDone { false };
    bool                         renderDropped = false;   // a disk was opened while it ran
    std::unique_ptr<s950::Disk>  rendered;
    std::string                  renderFailure;
    juce::String                 renderError;

    void startRender();
    void finishRender();

    void timerCallback() override;
    void timerWork();

    /*
     * Held by the timer, by reading and writing the state, and by prepareToPlay. A host may ask
     * for the state on a thread of its own: on Linux the plugin's timer has its own thread, and
     * without this both could finish the same take at once and crash. It is never taken on the
     * audio thread.
     */
    juce::CriticalSection stateLock;

    static juce::AudioProcessorValueTreeState::ParameterLayout describeParameters();

    /*
     * A sound to play until disks can be read.
     *
     * Eight cycles of a sawtooth, looped, so a key transposes it the way a keygroup
     * transposes a sample. It is a placeholder and says so in the editor - but it means the
     * whole chain from the host's MIDI to the speakers can be judged before AkaiS950List is
     * ported, which is worth more than an instrument that is silent until everything works.
     */
    static s950::PatchPtr makePlaceholderPatch();

    /*
     * The engine is rebuilt when the host changes the sample rate, because a voice works
     * out its pitch and its filter from the rate it was started at.
     */
    std::unique_ptr<s950::Engine> engine;
    s950::PatchPtr               patch;

    /*
     * The disk that is open, if one is.
     *
     * Kept whole rather than only the programme built from it, so the programme can be
     * changed without reading the file again - and so that saving the plugin's state can
     * one day put the entire 800K image in the host's project, which is what stops a saved
     * song from ever losing the sound it was made with.
     */
    /*
     * Take a disk that is already in memory - from a file just read, or from a host's
     * saved project. Fills in the programme list and plays the first one.
     */
    bool adoptDisk (std::unique_ptr<s950::Disk> opened, juce::String& error);

    std::unique_ptr<s950::Disk>  disk;
    std::unique_ptr<s1000::Disk> s1000Disk;
    int                          s1000PartIdx = 0;
    int                          s1000VolIdx  = 0;
    juce::String                diskPath;        // where it came from, for the label only
    juce::StringArray           programNames;
    int                         selectedProgram = -1;
    std::atomic<int>            diskGeneration { 0 };

    /*
     * True while the host is the one choosing.
     *
     * A programme the host asked for does not need announcing back to it, and announcing it
     * would mean editing the parameter while the host is still inside the call that set it.
     * A change made in this plugin's own window has no such caller, and does need announcing.
     */
    bool                        hostIsChoosing = false;

    /// The host chose an empty slot; the timer puts its chooser back. See setCurrentProgram.
    std::atomic<bool>           hostProgramOutOfStep { false };

    /// The engine renders one channel; the host usually wants two. Sized in prepareToPlay,
    /// because processBlock is not allowed to allocate.
    juce::AudioBuffer<float> mono;

    std::atomic<float>* gainParameter = nullptr;
    std::atomic<float>* bendRangeParameter = nullptr;

    /*
     * Portamento, which the machine never had - see Engine::glide.
     *
     * Not rows in trimControls: those are offsets that land in the engine's trims, and these
     * are an absolute switch and an absolute time with nothing on the disk to offset.
     */
    std::atomic<float>*         glideParameter     = nullptr;
    std::atomic<float>*         glideTimeParameter = nullptr;
    juce::RangedAudioParameter* glideControl       = nullptr;
    juce::RangedAudioParameter* glideTimeControl   = nullptr;

    /// What the engine was last told glide is: 0, 1, or -1 for not yet. Audio thread only.
    int glidePosted = -1;

    /// The voice count, 1..8 (1 is mono), and what the engine was last told it is.
    std::atomic<float>*         voicesParameter = nullptr;
    juce::RangedAudioParameter* voicesControl   = nullptr;
    int                         voicesPosted    = -1;

    /// Wide, which the machine never had either - see Engine::wide.
    std::atomic<float>*         wideParameter       = nullptr;
    std::atomic<float>*         wideDetuneParameter = nullptr;
    std::atomic<float>*         wideSpreadParameter = nullptr;
    std::atomic<float>*         wideOffsetParameter = nullptr;
    juce::RangedAudioParameter* wideControl         = nullptr;
    juce::RangedAudioParameter* wideDetuneControl   = nullptr;
    juce::RangedAudioParameter* wideSpreadControl   = nullptr;
    juce::RangedAudioParameter* wideOffsetControl   = nullptr;
    int                         widePosted          = -1;

    void applySwitch (juce::RangedAudioParameter* p, bool on);

    /*
     * One player's control: a parameter, the continuous controller that moves it, and the
     * engine field it ends up in.
     *
     * All three in one row on purpose. These have to agree - a parameter nothing reads, or
     * an engine field nothing writes, is a control that silently does nothing - and keeping
     * them apart is how that happens. Adding another means adding a row.
     *
     * The controller numbers are the General MIDI sound-controller assignments, so a
     * keyboard with knobs labelled "cutoff" and "attack" reaches the right ones with no
     * mapping: 72-79 are the standard set - including 76, 77 and 78 for vibrato rate, depth
     * and delay, which is what this machine's LFO is - and 102-105 are undefined ones taken
     * for the filter envelope, which GM has no numbers for.
     */
    struct TrimControl
    {
        int         cc;
        const char* id;

        /// Which field of the engine's trims this one lands in.
        std::atomic<float> s950::Engine::AtomicTrims::* target;

        /// Filled in by the constructor, from the parameter tree.
        std::atomic<float>*         value   = nullptr;
        juce::RangedAudioParameter* control = nullptr;
    };

    static constexpr int NumTrims = 20;
    TrimControl trimControls[NumTrims];

    /*
     * A continuous controller moving a parameter, from the audio thread.
     *
     * Bipolar: 0 is the bottom of the range, 127 the top, and 64 - where a controller's
     * centre detent sits - is close enough to zero to count as "as the disk has it".
     */
    void applyController (juce::RangedAudioParameter* p, int value);

    // Plain UTF-8 JSON program state (for Spotify Pedalboard raw_state / headless WAV slicing).
    bool loadProgramJson (const std::string& jsonText);
    std::string          jsonProgramState;
    juce::String         activeModelName     { "s950" };
    juce::String         activeSchemaVersion { "2.0.0" };
    std::vector<std::string> activeSamplePaths;
    std::atomic<int>     jsonDacMode          { 1 }; // S950 default: ZOH variable-rate DAC
    std::atomic<int>     jsonDacOversample    { 2 };
    std::atomic<float>   jsonFilterSaturation { 0.0f };
    std::atomic<float>   jsonOutputDrive      { 0.0f };
    std::atomic<unsigned> midiActivityCounter { 0 };
    std::atomic<bool>    poweredOn            { true };

    // Authentic S950/S1000 MIDI, Master Tune, and REC/Monitor state
    std::atomic<int>     masterTuneCents      { 0 };
    std::atomic<int>     midiBaseChannel      { 1 };
    std::atomic<bool>    midiOmni             { true };
    std::atomic<bool>    midiProgChange       { true };
    std::atomic<bool>    midiCc7Loudness      { false };
    std::atomic<int>     midiTestChannel      { 1 };
    std::atomic<int>     midiTestKey          { 60 };
    std::atomic<int>     midiTestVel          { 110 };
    std::atomic<int>     lastMidiRxChannel    { 1 };
    std::atomic<int>     lastMidiRxKey        { 60 };
    std::atomic<int>     lastMidiRxVel        { 0 };
    std::atomic<float>   recInputLevel        { 0.5f };
    std::atomic<float>   monitorLevel         { 0.5f };
    std::atomic<float>   inputPeak            { 0.0f };   // audio thread raises, editor takes

    // Recording. See RecordSetup and Recorder.h.
    s950::Recorder recorder;
    double         recordHostRate = 0.0;    // the rate the armed take is captured at
    std::atomic<bool> recordFromOutput { false };   // set at arm time; read by the audio thread
    bool              recordArmPending = false;     // a record command came before audio started
    juce::String      recordError;                  // why the last arm failed, for scripts

    /// A JSON state of the form {"record": {...}}: set up and arm. See AGENT_API.md.
    bool handleRecordCommand (const std::string& jsonText);
    bool           recordModelS1000 = false;
    RecordSetup    recordArmedWith;         // the setup at arm time, used when it finishes

    struct Take
    {
        juce::String                 name;
        s950::SoundPtr               sound;
        juce::String                 encoded;   // gzip + base64 of 16-bit frames, made once, for the saved project
    };
    std::vector<Take> takes;
    int               monitoredTake = -1;

    /// The timer's: turn a finished capture into a take and play it.
    void finishTake();
    /// The MONITOR programme's sample, if an edit has replaced it, becomes the take.
    void adoptEditedTake();
    void saveTakes (juce::XmlElement& parent) const;
    void restoreTakes (const juce::XmlElement& node);
    std::atomic<int>     s1000Polyphony       { 16 };
    std::atomic<int>     masterTransposeSt    { 0 };
    std::atomic<int>     sysexExChannel       { 0 };
    std::atomic<int>     pendingProgChange    { -1 };
    std::atomic<float>   sysexCutoffOverride  { -1000.0f }; // >-200 when SysEx KDATA wrote cutoff in real time
    std::atomic<float>   sysexGainScale       { 1.0f };  // real-time loudness scale from SysEx PDATA/KDATA

    // Lock-free SPSC preview queue: GUI thread produces, audio thread drains in processBlock.
    struct PreviewEvent { uint8_t note = 60; uint8_t velocity = 0; bool isOn = false; };
    static constexpr int PreviewQueueSize = 64;
    PreviewEvent         previewQueue[PreviewQueueSize] {};
    std::atomic<int>     previewWrite { 0 };
    std::atomic<int>     previewRead  { 0 };

    /*
     * The Standalone's own MIDI ports: "Atlantis MIDI In" for notes and SysEx, "Atlantis MIDI Out"
     * for the replies to SysEx. The CoreMIDI thread writes each message into a lock-free queue
     * that the audio thread drains at the top of processBlock.
     *
     * A slot holds 1024 bytes: a whole S1000 programme, keygroup or sample header (150 bytes,
     * 300 as nibbles, plus its frame) and any Sample Dump Standard packet (127). A longer message,
     * or one arriving when the queue is full, is counted in midiDropped rather than vanishing.
     */
    static constexpr int RawMidiBytes = 1024;
    struct RawMidiSlot { uint8_t data[RawMidiBytes] {}; uint16_t len = 0; bool standInSet = false; };
    static constexpr int ExtMidiQueueSize = 128;
    RawMidiSlot          extMidiQueue[ExtMidiQueueSize] {};
    std::atomic<int>     extMidiWrite { 0 };
    std::atomic<int>     extMidiRead  { 0 };
    std::atomic<int>     midiDropped  { 0 };
    int                  midiDroppedReported = 0;

    struct VirtualMidiReceiver final : public juce::MidiInputCallback
    {
        VirtualS950Processor& owner;
        explicit VirtualMidiReceiver (VirtualS950Processor& o) : owner (o) {}
        void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& msg) override
        {
            const int sz = msg.getRawDataSize();
            if (sz <= 0) return;
            const int w = owner.extMidiWrite.load (std::memory_order_relaxed);
            const int next = (w + 1) % ExtMidiQueueSize;
            if (sz > RawMidiBytes || next == owner.extMidiRead.load (std::memory_order_acquire))
            {
                owner.midiDropped.fetch_add (1, std::memory_order_relaxed);
                return;
            }
            std::memcpy (owner.extMidiQueue[w].data, msg.getRawData(), static_cast<size_t> (sz));
            owner.extMidiQueue[w].len = static_cast<uint16_t> (sz);
            owner.extMidiWrite.store (next, std::memory_order_release);
        }
    };
    VirtualMidiReceiver               virtualMidiReceiver { *this };
    std::unique_ptr<juce::MidiInput>  virtualMidiInput;
    std::unique_ptr<juce::MidiOutput> virtualMidiOutput;

    /*
     * SysEx on its way from the audio thread to the message thread.
     *
     * The full Akai handler (akai::sysex::handleMessage) copies the patch and builds a reply, so
     * it allocates and cannot run where the audio does. processBlock puts each SysEx message
     * here and the timer applies them, in order, to `patch` - the same road an edit from the
     * front panel takes - so a keygroup's envelope written over MIDI is heard on the next notes.
     */
    static constexpr int SysExQueueSize = 64;
    RawMidiSlot          sysexQueue[SysExQueueSize] {};
    std::atomic<int>     sysexWrite { 0 };
    std::atomic<int>     sysexRead  { 0 };
    void applyQueuedSysEx();

    // MESA II Virtual SCSI server & in-memory resident program/sample bank (message thread only).
    std::vector<s950::PatchPtr> residentPrograms;
    std::vector<s950::SoundPtr> residentSamples;
    int                         activeResidentProgram = 0;
    int                         lastSyncedDiskGen     = -1;
    const s950::Patch*          lastSyncedPatchPtr    = nullptr;
    mesa::scsi::Server          mesaScsiServer;
    struct MesaPoll : public juce::Timer
    {
        explicit MesaPoll (VirtualS950Processor& o) : owner (o) {}
        ~MesaPoll() override { stopTimer(); }
        void timerCallback() override { owner.pollMesaServer(); }
        VirtualS950Processor& owner;
    } mesaPoll { *this };
    void pollMesaServer();

    void syncResidentBank();
    void handleMesaScsiRequest (mesa::scsi::Opcode op, const uint8_t* data, size_t len, std::vector<uint8_t>& reply);

    // How the audio thread learns whether a message thread is there to hand SysEx to: the
    // timer counts its ticks, and processBlock counts the audio since it last saw one.
    std::atomic<juce::uint32> timerTicks { 0 };
    juce::uint32              timerTicksSeen    = 0;                              // audio thread
    juce::int64               samplesSinceTimer = static_cast<juce::int64> (1) << 40;
    bool                      firstBlock        = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VirtualS950Processor)
};
