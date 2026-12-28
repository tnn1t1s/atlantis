#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ProgramLoader.h"
#include "InputStage.h"
#include "S950/AkaiSysEx.h"
#include <unordered_map>

#include <cmath>

namespace
{
    constexpr double Pi = 3.14159265358979323846;
}

// ------------------------------------------------------------------------ parameters

juce::AudioProcessorValueTreeState::ParameterLayout
VirtualS950Processor::describeParameters()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    /*
     * One parameter for now, and it is the one that matters: eight voices of a hot sample
     * with a zone trim will clip, which is what the machine's own master level is for.
     *
     * Everything else about the sound comes off the disk rather than out of a slider, which
     * is the whole point of the instrument - so the automatable surface stays small until
     * there is a reason for it to grow.
     */
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "gain", 1 },
        "Gain",
        juce::NormalisableRange<float> (0.0f, 2.0f, 0.0f, 0.5f),
        0.7f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int) { return juce::String (v, 2); })));

    /*
     * How far the pitch wheel bends, in semitones.
     *
     * The machine has this on its MIDI page with a range of 1 to 12, and it belongs to the
     * MACHINE rather than to a programme - so it is not on any disk we could read it from.
     * The OVERALL SETTINGS file that would hold it is written only when somebody saves it
     * deliberately, and none of the calibration disks has one.
     *
     * An integer parameter because the panel's is: the machine offers whole semitones and
     * nothing between, so a continuous control would invite settings the hardware cannot
     * hold. Two is the default here because it is what almost everything defaults to; the
     * one real unit to hand is set to seven, and 80 of the 99 OVERALL SETTINGS files in the
     * library read 7 at the byte that is most likely to be this - which is suggestive but
     * not yet measured, so it does not get to pick the default.
     */
    layout.add (std::make_unique<juce::AudioParameterInt> (
        juce::ParameterID { "bendRange", 1 },
        "Bend Range",
        1, 12, 2,
        juce::AudioParameterIntAttributes().withStringFromValueFunction (
            [] (int v, int) { return juce::String (v) + (v == 1 ? " semitone" : " semitones"); })));

    /*
     * The two filter trims, which apply to every keygroup of whatever programme is playing.
     *
     * Offsets rather than absolute settings, and centred on zero. A programme carries its
     * own cutoff and envelope amount per keygroup - often quite different ones across the
     * keyboard - and an absolute control would flatten all of that to a single value the
     * moment it was touched. An offset keeps the programme's shape and moves the whole of
     * it, which is what "brighter" means on an instrument like this.
     *
     * They are in the panel's own 0..99 and -50..+50 units, so the numbers on screen are the
     * numbers the machine shows, and the measured cutoff curve is applied after the offset
     * rather than before.
     */
    /*
     * Every trim reads as a signed whole number: "+12", "-40", "0".
     *
     * Said here rather than on the slider, because the host shows these too - in an
     * automation lane, on a control surface, in a generic editor - and a lane reading
     * "12.4179993" is no use to anyone. A slider attachment overwrites whatever the slider
     * itself was told, so the parameter is the only place this actually sticks.
     */
    auto addRange = [&layout] (const char* id, const char* name, float lo, float hi)
    {
        auto asOffset = [] (float v, int)
        {
            return juce::String (v >= 0.0f ? "+" : "") + juce::String (juce::roundToInt (v));
        };

        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 },
            name,
            juce::NormalisableRange<float> (lo, hi, 0.0f),
            0.0f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (asOffset)));
    };

    /// Symmetric: an offset that can go either way from what the disk says.
    auto addTrim = [&addRange] (const char* id, const char* name, float span)
    {
        addRange (id, name, -span, span);
    };

    /*
     * "Filter", not "Cutoff" - the S950 has no control by that name.
     *
     * What this shifts is the per-SAMPLE filter value, byte 44 for the soft zone and 66 for
     * the hard one, and a keygroup can hold two different ones: 54% of the library's 168
     * two-zone keygroups set them apart, usually by a few units and sometimes by a lot.
     * Shifting both by the same amount keeps whatever relationship the programmer chose,
     * which is why this is one control rather than two.
     *
     * The parameter ID stays vcfCutoff. Changing it would silently drop the setting out of
     * every session already saved with this plugin in it.
     */
    addTrim ("vcfCutoff", "VCF Filter", 99.0f);

    /*
     * The amount reads -50..+50, which is the range printed on the machine.
     *
     * It briefly reached +-100, on the reasoning that an offset has to cover twice a range
     * to reach either end of it from anywhere - which is true, and is why the envelope
     * stages do. It is the wrong trade here. Across the library's 250 multi-keygroup
     * programmes the VCF amount is the SAME in every keygroup of every one of them bar a
     * single drum kit, so there is no spread for an offset to preserve: shifting them all
     * by n and setting them all to n differ only in where the knob starts.
     *
     * Which leaves the range free to match the panel, and it should - a control that reads
     * +70 when the machine only goes to 50 is a control that has to be explained.
     *
     *     VCF amount   100% of programmes use one value      cutoff  74%
     *     VCF sustain  100%                                  VCA decay  62%
     *     VCF decay     99%                                  VCA release 56%
     *
     * The one thing given up is inverting a keygroup that already sits at +50, which needs
     * an offset of -100. Thirty-four keygroups in the library are there.
     */
    addTrim ("vcfAmount", "VCF Amnt", 50.0f);

    /*
     * The two envelopes, as offsets on the panel's 0..99 for each stage.
     *
     * A span of 99 either way means a control can reach the whole of its travel whatever
     * the programme started at: a keygroup with a decay of 80 can still be taken to 0, and
     * one at 5 can still be taken to 99. The cost is that the middle of the knob is not the
     * middle of the range, which is the right way round - the middle is "as recorded", and
     * that is the value anyone wants to find again.
     */
    addTrim ("vcaAttack",  "VCA Attack",  99.0f);
    addTrim ("vcaDecay",   "VCA Decay",   99.0f);
    addTrim ("vcaSustain", "VCA Sustain", 99.0f);
    addTrim ("vcaRelease", "VCA Release", 99.0f);

    addTrim ("vcfAttack",  "VCF Attack",  99.0f);
    addTrim ("vcfDecay",   "VCF Decay",   99.0f);
    addTrim ("vcfSustain", "VCF Sustain", 99.0f);
    addTrim ("vcfRelease", "VCF Release", 99.0f);

    /*
     * The LFO, in the same 0..99 the panel uses, and as offsets like everything else here.
     *
     * Unlike the filter and the envelopes, the LFO on this machine is genuinely per-keygroup
     * and programmes do vary it across the keyboard - so an offset is doing real work rather
     * than standing in for an absolute control.
     *
     * Rate is linear in hertz, not exponential: 1.79 Hz at zero and about 0.089 Hz a unit,
     * measured on eight rungs with an r2 of 0.99998. That makes the knob feel unlike an
     * envelope knob, and it should - a unit is a fixed number of hertz wherever you are.
     *
     * Delay is a fade-in rather than a wait: at 0 the wobble is at full depth within a
     * twentieth of a second, and at 99 it climbs for seven and a half. Turning it up on a
     * held note does not restart anything, because the fade keeps its place.
     *
     * DEPTH ONLY GOES UP; RATE AND DELAY GO BOTH WAYS, AND ALL THREE REACH PAST THE MACHINE
     *
     * Almost every programme in the library leaves the LFO off, at a depth of 0, so a
     * symmetric depth knob would spend its lower half asking for less than nothing. Depth
     * runs 0..99 and adds.
     *
     * Rate and delay once did the same, and it made the LFO hard to hear. A rate that only
     * adds cannot go slower than the S950's slowest, 1.8 Hz; a delay that only adds cannot
     * take away a programme's slow fade-in, so short notes never got any vibrato at all.
     * They are -99..+99 now, and below the machine's own range they carry on: rate down to
     * 0.1 Hz, delay down to no fade at all. Depth likewise carries on past +50 to a whole
     * octave. See the lfo namespace in Voice.h - each is the machine's curve over the
     * machine's range and an addition past it.
     *
     * The parameter IDs stay, so a session saved with these at 0..99 plays as it did - bar
     * a depth past +50, which is now deeper, as it was meant to be.
     */
    /*
     * Rate reads as what it does - a multiplier on the programme's own rate, "x0.25" to
     * "x4.00" - because the trim is octaves, not units: see lfo::rateHz. "+40" said nothing
     * about how much faster.
     */
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "lfoRate", 1 },
        "LFO Rate",
        juce::NormalisableRange<float> (-99.0f, 99.0f, 0.0f),
        0.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int)
            {
                const double octaves = v / 99.0 * (v > 0.0f ? s950::lfo::RateOctavesUp
                                                            : s950::lfo::RateOctavesDown);
                const double times = std::pow (2.0, octaves);
                return juce::String (juce::CharPointer_UTF8 ("\xc3\x97"))
                       + (times >= 10.0 ? juce::String (juce::roundToInt (times))
                                        : juce::String (times, 2));
            })));
    addRange ("lfoDepth", "LFO Pitch Depth", 0.0f, 99.0f);     // named for what it moves; the ID stays
    addTrim  ("lfoDelay", "LFO Delay", 99.0f);

    /*
     * The LFO to the filter, 0..99 for up to three octaves either way. Not the S950's: its
     * LFO reaches the pitch and nothing else. It shares the LFO's rate, shape and delay, and
     * its depth is its own, so the pitch can stay still while the filter moves.
     */
    addRange ("lfoToFilter", "LFO Filter Depth", 0.0f, 99.0f);

    /*
     * Tempo sync. While on, the LFO runs at a division of the host's tempo instead of at
     * Rate, and with the transport playing it is locked to the grid - see Engine::render.
     * Off by default, like every addition here.
     */
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "lfoSync", 1 }, "LFO Sync", false));

    {
        juce::StringArray names;
        for (const auto& d : s950::lfo::Divisions) names.add (d.name);

        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "lfoSyncDiv", 1 }, "LFO Sync Division",
            names, s950::lfo::DefaultDivision));
    }

    /*
     * The LFO's shape - sine being the S950's, and the default; the other three are
     * additions. Absolute, not an offset: there is nothing on the disk to offset it from.
     * Its raw value is the choice's index, which is what the engine's trims carry.
     */
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "lfoShape", 1 }, "LFO Shape",
        juce::StringArray { "Sine", "Saw", "Square", "S&H" }, 0));

    /*
     * How hard you play, and what it reaches: the filter's frequency and the loudness.
     *
     * 0..99 and adding, for the same reason as the LFO - these are depths, and a depth below
     * zero is nothing. Across the six-disk library velocity reaches loudness in all 181
     * keygroups and the filter in 95 of them, so unlike the LFO there usually IS something
     * here already; the knob adds sensitivity to whatever the programme chose.
     *
     * Only these two. The machine's keygroup also carries velocity to attack (byte 9) and to
     * release (byte 10), and nothing in the library sets either - 0 in all 181 - so no engine
     * has ever modelled them and there is no measurement of what they would do. Controls for
     * those would be controls over invented behaviour.
     */
    addRange ("velToFilter",   "Vel Freq",     0.0f, 99.0f);
    addRange ("velToLoudness", "Vel Loudness", 0.0f, 99.0f);

    /*
     * Resonance - another control the S950 never had: its filter is a plain Butterworth
     * with no peak at all. See Butterworth::setCutoff.
     *
     * Absolute, 0..100 percent, and off by default, so a programme plays as the disk has
     * it until somebody turns it up. A row in trimControls all the same, because it lands
     * in the engine's trims and every voice reads it each block, so it moves held notes.
     */
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "resonance", 1 },
        "VCF Resonance",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.0f),
        0.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int) { return juce::String (juce::roundToInt (v)) + "%"; })));

    /*
     * Portamento - the one control here the S950 never had. See Engine::glide.
     *
     * Absolute settings rather than offsets, because there is nothing on the disk for them
     * to be offset from. Off by default, so a programme plays as the disk has it until
     * somebody asks for more.
     *
     * The time is in milliseconds rather than a 0..99, since there is no panel value it
     * would be pretending to be. Zero is no glide at all and the top is three seconds, so
     * CC 5 reads 0 as "off" and 127 as the longest swoop. Skewed so a controller's middle
     * lands near half a second: most of the travel goes on the short glides that get
     * played, and the last stretch reaches the long ones.
     */
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "glide", 1 }, "Glide", false));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "glideTime", 1 },
        "Glide Time",
        juce::NormalisableRange<float> (0.0f, 3000.0f, 0.0f, 0.4f),
        120.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int)
            {
                // Under half a millisecond Voice::start does not glide at all, so say so.
                if (v <= 0.5f) return juce::String ("no glide");

                return v < 1000.0f ? juce::String (juce::roundToInt (v)) + " ms"
                                   : juce::String (v / 1000.0f, 2) + " s";
            })));

    /*
     * How many voices, 1 to 8 - also not the machine's, which always has eight. One is
     * mono, which is where glide plays like a monosynth's: see Engine::setVoiceLimit.
     */
    layout.add (std::make_unique<juce::AudioParameterInt> (
        juce::ParameterID { "voices", 1 },
        "Polyphony",        // not "Voices": on a synth that reads as unison, which this is not
        1, s950::Engine::Polyphony, s950::Engine::Polyphony,
        juce::AudioParameterIntAttributes().withStringFromValueFunction (
            [] (int v, int) { return v == 1 ? juce::String ("mono") : juce::String (v); })));

    /*
     * Wide - not the S950's either. See Engine::wide. Two voices a note, detuned apart by the
     * same amount either way and spread across the stereo field; four notes at most, being
     * the machine's eight voices two at a time.
     *
     * Detune is per half, so 10 puts the two 20 cents apart. Fifty is a quarter-tone each
     * way and past where anything but an effect wants to be; five to fifteen is a chorus.
     */
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "wide", 1 }, "Wide", false));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "wideDetune", 1 },
        "Wide Detune",
        juce::NormalisableRange<float> (0.0f, 50.0f, 0.0f),
        10.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int)
            {
                return juce::String (juce::CharPointer_UTF8 ("\xc2\xb1")) + juce::String (v, 1) + " ct";
            })));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "wideSpread", 1 },
        "Wide Spread",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.0f),
        70.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int) { return juce::String (juce::roundToInt (v)) + "%"; })));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "wideOffset", 1 }, "Wide Offset", true));

    return layout;
}

// ---------------------------------------------------------------------- the placeholder

s950::PatchPtr VirtualS950Processor::makePlaceholderPatch()
{
    auto sound = std::make_shared<s950::Sound>();
    sound->name       = "SAW";
    sound->sourceRate = 48000;
    sound->rootPitch  = 60.0;

    /*
     * Eight cycles rather than one, so the loop length is a whole number of samples AND a
     * whole number of cycles. 48000 / 261.626 is 183.49 samples for middle C: rounding that
     * to 183 would put the placeholder five cents flat, where eight cycles rounded to 1468
     * is out by three hundredths of one.
     */
    const int cycles = 8;
    const int words  = 1468;

    sound->audio.resize (static_cast<size_t> (words));

    for (int i = 0; i < words; ++i)
    {
        const double phase = std::fmod (i * cycles / static_cast<double> (words), 1.0);
        sound->audio[static_cast<size_t> (i)] = static_cast<float> (phase * 2.0 - 1.0);
    }

    sound->loops    = true;
    sound->loopFrom = 0;
    sound->loopTo   = words;

    auto p = std::make_shared<s950::Patch>();
    p->name = "Placeholder saw";

    s950::KeygroupPatch kg;
    kg.lowKey        = 0;
    kg.highKey       = 127;
    kg.keygroupIndex = 0;
    kg.sound         = sound;

    kg.vcaAttack  = 0;
    kg.vcaDecay   = 0;
    kg.vcaSustain = 99;
    kg.vcaRelease = 25;

    kg.zoneFilter  = 70;        // something to hear the filter doing its job
    kg.keyToFilter = 50;        // measured: 50 is one-for-one tracking
    kg.lfoDesync   = true;

    p->keygroups.push_back (kg);
    return p;
}

// ------------------------------------------------------------------------ the plugin

VirtualS950Processor::VirtualS950Processor()
    : AudioProcessor (BusesProperties().withOutput ("Output",
                                                    juce::AudioChannelSet::stereo(),
                                                    true)
                                       /*
                                        * The recording input. Off in a plugin host unless
                                        * the host turns it on, so a host that only wants an
                                        * instrument sees one, as before. On in the standalone
                                        * app, which has no other way to turn it on: left off,
                                        * it came back off at every launch, whatever the audio
                                        * settings said.
                                        */
                                       .withInput ("Input",
                                                   juce::AudioChannelSet::stereo(),
                                                   juce::PluginHostType::getPluginLoadedAs()
                                                           == juce::AudioProcessor::wrapperType_Standalone
                                                       && audioInputFlag().existsAsFile())),
      parameters (*this, nullptr, "state", describeParameters())
{
    gainParameter = parameters.getRawParameterValue ("gain");
    bendRangeParameter = parameters.getRawParameterValue ("bendRange");

    glideParameter     = parameters.getRawParameterValue ("glide");
    glideTimeParameter = parameters.getRawParameterValue ("glideTime");
    glideControl       = parameters.getParameter ("glide");
    glideTimeControl   = parameters.getParameter ("glideTime");
    jassert (glideParameter != nullptr && glideTimeParameter != nullptr);

    voicesParameter = parameters.getRawParameterValue ("voices");
    voicesControl   = parameters.getParameter ("voices");
    jassert (voicesParameter != nullptr && voicesControl != nullptr);

    wideParameter       = parameters.getRawParameterValue ("wide");
    wideDetuneParameter = parameters.getRawParameterValue ("wideDetune");
    wideSpreadParameter = parameters.getRawParameterValue ("wideSpread");
    wideOffsetParameter = parameters.getRawParameterValue ("wideOffset");
    wideControl         = parameters.getParameter ("wide");
    wideDetuneControl   = parameters.getParameter ("wideDetune");
    wideSpreadControl   = parameters.getParameter ("wideSpread");
    wideOffsetControl   = parameters.getParameter ("wideOffset");
    jassert (wideParameter != nullptr && wideDetuneParameter != nullptr
             && wideSpreadParameter != nullptr && wideOffsetParameter != nullptr);

    using AT = s950::Engine::AtomicTrims;

    trimControls[0] = {  74, "vcfCutoff",  &AT::cutoff     };
    trimControls[1] = {  70, "vcfAmount",  &AT::amount     };
    trimControls[2] = {  73, "vcaAttack",  &AT::vcaAttack  };
    trimControls[3] = {  75, "vcaDecay",   &AT::vcaDecay   };
    trimControls[4] = {  79, "vcaSustain", &AT::vcaSustain };
    trimControls[5] = {  72, "vcaRelease", &AT::vcaRelease };
    trimControls[6] = { 102, "vcfAttack",  &AT::vcfAttack  };
    trimControls[7] = { 103, "vcfDecay",   &AT::vcfDecay   };
    trimControls[8] = { 104, "vcfSustain", &AT::vcfSustain };
    trimControls[9] = { 105, "vcfRelease", &AT::vcfRelease };

    // 76, 77 and 78 are the General MIDI sound controllers for vibrato rate, depth and
    // delay, which is exactly what these are.
    trimControls[10] = { 76, "lfoRate",  &AT::lfoRate  };
    trimControls[11] = { 77, "lfoDepth", &AT::lfoDepth };
    trimControls[12] = { 78, "lfoDelay", &AT::lfoDelay };

    // 109 and 112 are undefined controllers, taken for velocity sensitivity - GM has no
    // numbers for it, the same reason 102-105 were taken for the filter envelope.
    trimControls[13] = { 109, "velToFilter",   &AT::velToFilter   };
    trimControls[14] = { 112, "velToLoudness", &AT::velToLoudness };

    // 71 is General MIDI's "harmonic content", which is what every synth maps resonance to.
    trimControls[15] = { 71, "resonance", &AT::resonance };

    // 113, undefined in General MIDI, for the LFO's shape: four equal bands of 32.
    trimControls[16] = { 113, "lfoShape", &AT::lfoShape };

    // 114, undefined, for how far the LFO moves the filter.
    trimControls[17] = { 114, "lfoToFilter", &AT::lfoToFilter };

    // 115 switches tempo sync (64 and up is on) and 116 picks the division, fifteen bands
    // slowest first - both undefined in General MIDI.
    trimControls[18] = { 115, "lfoSync",    &AT::lfoSync    };
    trimControls[19] = { 116, "lfoSyncDiv", &AT::lfoSyncDiv };

    for (auto& t : trimControls)
    {
        t.value   = parameters.getRawParameterValue (t.id);
        t.control = parameters.getParameter (t.id);

        // A row naming a parameter that does not exist is a control that does nothing, and
        // it would do nothing quietly. Better to know here than to wonder later.
        jassert (t.value != nullptr && t.control != nullptr);
    }

    patch = makePlaceholderPatch();

    if (const char* autoPath = std::getenv ("ATLANTIS_AUTOLOAD"))
    {
        const juce::File f (autoPath);
        if (f.existsAsFile())
        {
            juce::String err;
            const auto ext = f.getFileExtension().toLowerCase();
            if      (ext == ".json") loadJsonFile (f, err);
            else if (ext == ".wav")  importWavFile (f, err);
            else if (ext == ".iso" || ext == ".hda" || ext == ".bin") loadS1000Disk (f, err);
            else                     loadDisk (f, err);
        }
    }

    /*
     * The engine hands a replaced programme back to be freed, and it must be freed on this
     * thread rather than in the audio callback. Nothing else would ever ask.
     */
    // Thirty times a second: often enough that an edit owed to the engine (see sendPatch)
    // is heard while the knob is still moving. Everything the timer does is a compare when
    // there is nothing to do.
    startTimer (33);
}

VirtualS950Processor::~VirtualS950Processor()
{
    mesaScsiServer.stop();
    if (virtualMidiInput != nullptr)
    {
        virtualMidiInput->stop();
        virtualMidiInput.reset();
    }
    stopTimer();

    // A render still running holds copies of its own; let it finish rather than tear the
    // cache out from under it.
    if (renderThread != nullptr && renderThread->joinable())
        renderThread->join();
}

void VirtualS950Processor::timerCallback()
{
    timerTicks.fetch_add (1, std::memory_order_relaxed);

    if (engine != nullptr)
        engine->collectRetiredPatch();

    const int pc = pendingProgChange.exchange (-1, std::memory_order_relaxed);
    if (pc >= 0 && pc < programNames.size())
        selectProgram (pc);

    applyQueuedSysEx();

    if (! mesaScsiServer.isRunning())
        mesaScsiServer.start (juce::AudioProcessor::getWrapperTypeDescription (wrapperType), this);
    // The editor's requests are served on a faster timer: at this one's 33 ms
    // every request waited for a tick, and an edit is several requests.
    if (const int every = mesaScsiServer.hasConnectedClients() ? 4 : 33; mesaPoll.getTimerInterval() != every)
        mesaPoll.startTimer (every);

    if (patchOwed)
        sendPatch();

    if (recorder.getState() == s950::Recorder::Finished)
        finishTake();
    adoptEditedTake();

    // The synth: collect a finished render, or start one that is due.
    if (renderThread != nullptr)
    {
        if (renderDone.load (std::memory_order_acquire))
            finishRender();
    }
    else if (renderWanted && juce::Time::getMillisecondCounterHiRes() >= renderDueAt)
    {
        startRender();
    }

    /*
     * The host chose one of the empty slots. Saying what is current instead puts its chooser
     * back on the programme that is actually sounding. See setCurrentProgram for why this
     * waits for the timer rather than answering on the spot.
     */
    if (hostProgramOutOfStep.exchange (false, std::memory_order_relaxed))
        updateHostDisplay (juce::AudioProcessorListener::ChangeDetails {}.withProgramChanged (true));
}

void VirtualS950Processor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    /*
     * Rebuilt rather than retuned: a voice works out its pitch, its filter ceiling and its
     * LFO step from the rate it was started at, so there is no honest way to change the rate
     * under a sounding note. The host only calls this while stopped.
     */
    engine = std::make_unique<s950::Engine> (sampleRate);
    engine->setPatch (patch);

    // A take running at another rate would come out at the wrong pitch, so it is dropped. A take
    // that is armed but has captured nothing is armed again at the new rate with the settings it
    // was armed with: Pedalboard prepares at 44.1 kHz when state is set, then again at the rate
    // it processes at. Preparing again at the same rate leaves an armed take alone.
    if (recorder.getState() != s950::Recorder::Idle && recordHostRate != sampleRate)
    {
        const bool nothingCaptured = recorder.getState() == s950::Recorder::Armed;
        recorder.cancel();
        if (nothingCaptured)
        {
            recordSetup      = recordArmedWith;
            recordArmPending = true;
        }
    }
    if (recordArmPending)
    {
        recordArmPending = false;
        recordError = armRecording();
    }

   #if JUCE_MAC || JUCE_LINUX
    if (wrapperType == wrapperType_Standalone && virtualMidiInput == nullptr)
    {
        virtualMidiInput = juce::MidiInput::createNewDevice ("Atlantis MIDI In", &virtualMidiReceiver);
        if (virtualMidiInput != nullptr)
            virtualMidiInput->start();
        if (virtualMidiOutput == nullptr)
            virtualMidiOutput = juce::MidiOutput::createNewDevice ("Atlantis MIDI Out");
    }
   #endif

    // A new engine starts with glide off, whatever the parameter says; this makes the next
    // block tell it.
    firstBlock        = true;
    samplesSinceTimer = static_cast<juce::int64> (1) << 40;

    glidePosted  = -1;
    voicesPosted = -1;
    widePosted   = -1;

    // processBlock must not allocate, so the scratch buffer is sized here. A little over,
    // because some hosts hand over a longer block than they promised.
    // Two channels: a keygroup can be sent to LEFT or RIGHT, so the engine fills both.
    mono.setSize (2, juce::jmax (samplesPerBlock, 1024), false, true, true);
}

bool VirtualS950Processor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in  = layouts.getMainInputChannelSet();
    const bool outOk = out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
    const bool inOk  = in.isDisabled() || in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
    return outOk && inOk;
}

double VirtualS950Processor::getTailLengthSeconds() const
{
    // The longest release the machine can be told to do, so a host does not cut a note off.
    return s950::cal::envSeconds (99);
}

/*
 * A controller moving a parameter.
 *
 * setValueNotifyingHost rather than writing the value straight into the engine, so that the
 * knob in the window follows the controller, the host sees the move for automation, and
 * there is one control with three ways in rather than three that disagree.
 *
 * The value is normalised, 0..1, which is what the host's side of a parameter always is -
 * so 0 is the bottom of the range, 127 the top, and a controller's centre detent at 64 lands
 * within a step of the middle, where the trim is zero and the programme plays as written.
 *
 * This runs on the audio thread. It is what every plugin with hard-wired CCs does, and it
 * allocates nothing; the host takes the value and gets out of the way.
 */
void VirtualS950Processor::applyController (juce::RangedAudioParameter* p, int value)
{
    if (p == nullptr)
        return;

    const float normalised = juce::jlimit (0.0f, 1.0f, value / 127.0f);

    if (p->getValue() != normalised)
        p->setValueNotifyingHost (normalised);
}

/// A switch moved by a controller: set only if it differs, so a held pedal does not spam.
void VirtualS950Processor::applySwitch (juce::RangedAudioParameter* p, bool on)
{
    if (p != nullptr && (p->getValue() >= 0.5f) != on)
        p->setValueNotifyingHost (on ? 1.0f : 0.0f);
}

/// The frame of the first note-on in a block, or -1: what a recorder waiting for a note needs.
static int firstNoteOn (const juce::MidiBuffer& midi)
{
    for (const auto meta : midi)
        if (meta.getMessage().isNoteOn())
            return meta.samplePosition;
    return -1;
}

void VirtualS950Processor::processBlock (juce::AudioBuffer<float>& buffer,
                                         juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const int count = buffer.getNumSamples();

    /*
     * The recording input arrives in the first channels of the buffer, which is also where
     * the output goes. Read it before the clear below, or it is lost.
     */
    {
        const int inChannels = std::min (getTotalNumInputChannels(), buffer.getNumChannels());

        /*
         * REC LEVEL is the input gain, ahead of the meter and the recorder, so the meter
         * shows what will be recorded. 0..1 on the knob spans kRecLevelSpanDb, 0 dB at the
         * centre. A parameter: +-24 dB covers a quiet microphone to a hot line source.
         */
        constexpr float kRecLevelSpanDb = 48.0f;
        const float recGain = juce::Decibels::decibelsToGain ((recInputLevel.load (std::memory_order_relaxed) - 0.5f) * kRecLevelSpanDb);
        for (int ch = 0; ch < inChannels; ++ch)
            buffer.applyGain (ch, 0, count, recGain);

        float peak = 0.0f;
        for (int ch = 0; ch < inChannels; ++ch)
            peak = std::max (peak, buffer.getMagnitude (ch, 0, count));
        float held = inputPeak.load (std::memory_order_relaxed);
        while (peak > held && ! inputPeak.compare_exchange_weak (held, peak, std::memory_order_relaxed)) {}

        if (! recordFromOutput.load (std::memory_order_relaxed))
            recorder.process (buffer.getArrayOfReadPointers(), inChannels, count, firstNoteOn (midi));
    }

    buffer.clear();

    if (engine == nullptr || count <= 0 || ! poweredOn.load (std::memory_order_relaxed))
        return;

    // Demo mode only (see Demo.h): the script's notes, at their samples, among the host's.
    demoTap.addDueMidi (midi, count);

    /*
     * Is there a message thread running the timer? Counted in audio rather than by the clock:
     * a tick seen between two blocks sets the count to zero, and every block adds its length.
     * The first block after prepareToPlay proves nothing - the ticks before it happened while
     * the host was loading - so it only notes where the counter stands.
     */
    {
        const auto ticks = timerTicks.load (std::memory_order_relaxed);
        if (ticks != timerTicksSeen && ! firstBlock)
            samplesSinceTimer = 0;
        timerTicksSeen = ticks;
        firstBlock     = false;
    }

    // Drain Standalone CoreMIDI virtual input ("Atlantis MIDI In") into this block's MIDI buffer
    {
        int r = extMidiRead.load (std::memory_order_relaxed);
        const int w = extMidiWrite.load (std::memory_order_acquire);
        while (r != w)
        {
            const auto& slot = extMidiQueue[r];
            r = (r + 1) % ExtMidiQueueSize;
            if (slot.len > 0)
                midi.addEvent (slot.data, static_cast<int> (slot.len), 0);
        }
        extMidiRead.store (r, std::memory_order_release);
    }

    const float baseGain = (gainParameter != nullptr ? gainParameter->load() : 0.7f)
                         * sysexGainScale.load (std::memory_order_relaxed);
    engine->gain.store (baseGain, std::memory_order_relaxed);
    engine->dacMode.store (jsonDacMode.load (std::memory_order_relaxed), std::memory_order_relaxed);
    engine->dacOversample.store (jsonDacOversample.load (std::memory_order_relaxed), std::memory_order_relaxed);
    engine->filterSaturation.store (jsonFilterSaturation.load (std::memory_order_relaxed), std::memory_order_relaxed);
    engine->outputDrive.store (jsonOutputDrive.load (std::memory_order_relaxed), std::memory_order_relaxed);

    // Before the messages, so a bend arriving in this block is read against the range the
    // host has set for it rather than the one from last time.
    engine->bendRange.store (bendRangeParameter != nullptr ? bendRangeParameter->load() : 2.0f,
                             std::memory_order_relaxed);

    /*
     * Glide's switch, from the parameter - which is where the button, the host's automation
     * and a restored session all arrive. Posted at the start of the block and only when it
     * has changed, so it goes ahead of this block's notes and costs nothing when idle. CC 65
     * below posts its own, at the sample it arrived on.
     */
    {
        const int wanted = (glideParameter != nullptr && glideParameter->load() >= 0.5f) ? 1 : 0;

        if (wanted != glidePosted)
        {
            engine->glide (wanted != 0, 0);
            glidePosted = wanted;
        }
    }

    // The voice count, the same way and for the same reasons. CC 106 posts its own below.
    {
        const int wanted = voicesParameter != nullptr
                             ? juce::roundToInt (voicesParameter->load())
                             : s950::Engine::Polyphony;

        if (wanted != voicesPosted)
        {
            engine->setVoiceLimit (wanted, 0);
            voicesPosted = wanted;
        }
    }

    // Wide's switch, the same way again. CC 107 posts its own below.
    {
        const int wanted = (wideParameter != nullptr && wideParameter->load() >= 0.5f) ? 1 : 0;

        if (wanted != widePosted)
        {
            engine->wide (wanted != 0, 0);
            widePosted = wanted;
        }
    }

    // Drain thread-safe GUI preview notes on the audio thread (keeps Engine's ring strictly SPSC)
    {
        int r = previewRead.load (std::memory_order_relaxed);
        const int w = previewWrite.load (std::memory_order_acquire);
        while (r != w)
        {
            const PreviewEvent ev = previewQueue[r];
            r = (r + 1) % PreviewQueueSize;
            if (ev.isOn)
            {
                engine->noteOn (ev.note, ev.velocity, 0);
                holdNote (ev.note, true);
                midiActivityCounter.fetch_add (1, std::memory_order_relaxed);
            }
            else
            {
                engine->noteOff (ev.note, 0);
                holdNote (ev.note, false);
            }
        }
        previewRead.store (r, std::memory_order_release);
    }

    /*
     * Every message, with where in this block it happens.
     *
     * This is what the sample offsets in Engine were added for. JUCE hands each message
     * over with its position already worked out, so passing it on costs nothing and a note
     * lands where the host put it rather than on the block boundary.
     */
    const bool omniOn  = midiOmni.load (std::memory_order_relaxed);
    const int  baseCh  = midiBaseChannel.load (std::memory_order_relaxed);
    const bool cc7On   = midiCc7Loudness.load (std::memory_order_relaxed);

    /*
     * SysEx goes to the full Akai handler, which writes the keygroup it names and nothing
     * else. Played live, the timer runs it on the message thread. Offline there may be no
     * timer (Pedalboard runs none, and does not say it is offline, so "live" has to be seen:
     * see samplesSinceTimer). Then it runs here, before this block is rendered: nothing is
     * waiting for the block, so the handler may allocate.
     */
    const bool live = ! isNonRealtime()
                   && samplesSinceTimer < static_cast<juce::int64> (getSampleRate() * 0.5);
    bool applyNow = false;

    for (const auto meta : midi)
    {
        const auto m  = meta.getMessage();
        const int  at = meta.samplePosition;

        if (m.isSysEx())
        {
            const auto edit = akai::sysex::inspectFastRealtimeEdit (
                m.getSysExData(), static_cast<size_t> (m.getSysExDataSize()), -1);

            if (edit.valid)
            {
                if (edit.hasPolyphony)
                {
                    engine->setVoiceLimit (edit.polyphony, at);
                    voicesPosted = edit.polyphony;
                }
                if (edit.hasBasicCh)
                    midiBaseChannel.store (edit.basicCh, std::memory_order_relaxed);
                if (edit.hasOmni)
                    midiOmni.store (edit.omni, std::memory_order_relaxed);
                midiActivityCounter.fetch_add (1, std::memory_order_relaxed);
            }

            const int sz = m.getRawDataSize();
            if (sz <= 0 || sz > RawMidiBytes)
            {
                midiDropped.fetch_add (1, std::memory_order_relaxed);
                continue;
            }
            int w = sysexWrite.load (std::memory_order_relaxed);
            if ((w + 1) % SysExQueueSize == sysexRead.load (std::memory_order_acquire) && ! live)
                applyQueuedSysEx();   // offline: make room
            if ((w + 1) % SysExQueueSize == sysexRead.load (std::memory_order_acquire))
                midiDropped.fetch_add (1, std::memory_order_relaxed);
            else
            {
                std::memcpy (sysexQueue[w].data, m.getRawData(), static_cast<size_t> (sz));
                sysexQueue[w].len = static_cast<uint16_t> (sz);
                sysexWrite.store ((w + 1) % SysExQueueSize, std::memory_order_release);
                applyNow = applyNow || ! live;
            }
            continue;
        }

        if (! omniOn && m.getChannel() > 0 && m.getChannel() != baseCh)
            continue;

        if (m.isNoteOn())
        {
            engine->noteOn (m.getNoteNumber(), m.getVelocity(), at);
            holdNote (m.getNoteNumber(), true);
            lastMidiRxChannel.store (m.getChannel(), std::memory_order_relaxed);
            lastMidiRxKey.store (m.getNoteNumber(), std::memory_order_relaxed);
            lastMidiRxVel.store (m.getVelocity(), std::memory_order_relaxed);
            midiActivityCounter.fetch_add (1, std::memory_order_relaxed);
        }
        else if (m.isNoteOff())
        {
            engine->noteOff (m.getNoteNumber(), at);
            holdNote (m.getNoteNumber(), false);
        }
        else if (m.isProgramChange())
        {
            if (midiProgChange.load (std::memory_order_relaxed))
                pendingProgChange.store (m.getProgramChangeNumber(), std::memory_order_relaxed);
            midiActivityCounter.fetch_add (1, std::memory_order_relaxed);
        }
        else if (m.isController() && m.getControllerNumber() == 64)
        {
            engine->sustainPedal (m.getControllerValue() >= 64, at);
        }
        else if (m.isController() && m.getControllerNumber() == 67)
        {
            engine->softPedal (m.getControllerValue() >= 64, at);
        }
        else if (m.isController() && m.getControllerNumber() == 10)
        {
            const float pan = (static_cast<float> (m.getControllerValue()) - 64.0f) / 63.0f;
            engine->stereoPanBias.store (juce::jlimit (-1.0f, 1.0f, pan), std::memory_order_relaxed);
        }
        else if (m.isController() && m.getControllerNumber() == 121)
        {
            engine->modwheel (0, at);
            engine->aftertouch (0, at);
            engine->pitchBend (8192, at);
            engine->sustainPedal (false, at);
            engine->softPedal (false, at);
            engine->stereoPanBias.store (0.0f, std::memory_order_relaxed);
            sysexCutoffOverride.store (-1000.0f, std::memory_order_relaxed);
            sysexGainScale.store (1.0f, std::memory_order_relaxed);
        }
        else if (m.isController() && m.getControllerNumber() == 124)
        {
            midiOmni.store (false, std::memory_order_relaxed);
        }
        else if (m.isController() && m.getControllerNumber() == 125)
        {
            midiOmni.store (true, std::memory_order_relaxed);
        }
        else if (cc7On && m.isController() && m.getControllerNumber() == 7)
        {
            engine->gain.store ((static_cast<float> (m.getControllerValue()) / 127.0f) * 1.4f,
                                std::memory_order_relaxed);
        }
        else if (m.isController() && m.getControllerNumber() == 1)
            engine->modwheel (m.getControllerValue(), at);
        else if (m.isPitchWheel())
            engine->pitchBend (m.getPitchWheelValue(), at);

        // Channel pressure drives keygroup byte 21, the LFO's aftertouch depth. The
        // machine has no polyphonic pressure input, so only the channel message counts.
        else if (m.isChannelPressure())
            engine->aftertouch (m.getChannelPressureValue(), at);
        else if (m.isAllNotesOff() || m.isAllSoundOff())
        {
            engine->allNotesOff (at);
            heldNotes[0].store (0, std::memory_order_relaxed);
            heldNotes[1].store (0, std::memory_order_relaxed);
        }

        /*
         * 65 and 5 are General MIDI's own portamento switch and portamento time, so a
         * keyboard or a sequencer with a glide control reaches these with no mapping.
         *
         * The switch goes to the engine at its own sample, AND moves the parameter so the
         * button follows and the host can record it. glidePosted is set here too, so the top
         * of the next block sees the parameter already agrees and posts nothing twice.
         */
        else if (m.isController() && m.getControllerNumber() == 65)
        {
            const bool on = m.getControllerValue() >= 64;

            engine->glide (on, at);
            glidePosted = on ? 1 : 0;

            if (glideControl != nullptr && (glideControl->getValue() >= 0.5f) != on)
                glideControl->setValueNotifyingHost (on ? 1.0f : 0.0f);
        }
        else if (m.isController() && m.getControllerNumber() == 5)
            applyController (glideTimeControl, m.getControllerValue());

        /*
         * 106, undefined in General MIDI, for the voice count. Eight equal bands of sixteen
         * - 0-15 is mono, 112-127 all eight - rather than the parameter's own rounding, which
         * would give the two ends half the width of the rest.
         */
        else if (m.isController() && m.getControllerNumber() == 106)
        {
            const int notes = 1 + m.getControllerValue() * s950::Engine::Polyphony / 128;

            engine->setVoiceLimit (notes, at);
            voicesPosted = notes;

            if (voicesControl != nullptr)
            {
                const float normalised = voicesControl->convertTo0to1 (static_cast<float> (notes));

                if (voicesControl->getValue() != normalised)
                    voicesControl->setValueNotifyingHost (normalised);
            }
        }

        /*
         * Wide: 107 switches it, 108 is the detune, 110 the spread, 111 the start offset -
         * all undefined in General MIDI. 109 is velocity-to-filter already, hence the gap.
         */
        else if (m.isController() && m.getControllerNumber() == 107)
        {
            const bool on = m.getControllerValue() >= 64;

            engine->wide (on, at);
            widePosted = on ? 1 : 0;
            applySwitch (wideControl, on);
        }
        else if (m.isController() && m.getControllerNumber() == 108)
            applyController (wideDetuneControl, m.getControllerValue());
        else if (m.isController() && m.getControllerNumber() == 110)
            applyController (wideSpreadControl, m.getControllerValue());
        else if (m.isController() && m.getControllerNumber() == 111)
            applySwitch (wideOffsetControl, m.getControllerValue() >= 64);
        else if (m.isController())
        {
            for (const auto& t : trimControls)
                if (t.cc == m.getControllerNumber())
                {
                    applyController (t.control, m.getControllerValue());
                    break;
                }
        }
    }

    /*
     * The trims, after the messages rather than before.
     *
     * The controllers move these parameters in the loop above, and the engine reads them as
     * it renders - which is below. Storing them first would have every controller move heard
     * a block late.
     *
     * A block is the resolution, where notes get sample-accurate placement. That is the
     * right trade: a note in the wrong place is heard as bad timing, whereas a knob arriving
     * 5 ms late is not heard at all, and threading offsets through would mean a second event
     * queue for something nobody could detect.
     */
    for (const auto& t : trimControls)
        if (t.value != nullptr)
            (engine->trims.*(t.target)).store (t.value->load(), std::memory_order_relaxed);

    if (applyNow)
        applyQueuedSysEx();
    else if (! live && patchOwed)
        sendPatch();

    samplesSinceTimer = juce::jmin (samplesSinceTimer + count, static_cast<juce::int64> (1) << 40);

    // Apply real-time Akai SysEx cutoff override if active (from S950/S1000 KDATA SysEx)
    const float sxCut = sysexCutoffOverride.load (std::memory_order_relaxed);
    if (sxCut > -200.0f)
        engine->trims.cutoff.store (sxCut, std::memory_order_relaxed);

    // After the messages for the same reason as the trims: CC 5 in this block is heard in it.
    if (glideTimeParameter != nullptr)
        engine->glideSeconds.store (glideTimeParameter->load() / 1000.0,
                                    std::memory_order_relaxed);

    // And wide's three continuous settings, likewise.
    if (wideDetuneParameter != nullptr)
        engine->wideCents.store (wideDetuneParameter->load(), std::memory_order_relaxed);
    if (wideSpreadParameter != nullptr)
        engine->wideSpread.store (wideSpreadParameter->load() / 100.0, std::memory_order_relaxed);
    if (wideOffsetParameter != nullptr)
        engine->wideOffset.store (wideOffsetParameter->load() >= 0.5f, std::memory_order_relaxed);

    /*
     * Two channels, because a keygroup can be sent to LEFT or RIGHT.
     *
     * This used to render once and copy the same signal to both, which is right for almost
     * every programme - the machine is mono through its main pair unless a keygroup says
     * otherwise. 38 keygroups across four library programmes do say otherwise: TUBULAR 2
     * spreads its bells L L L L R R R R and came out dead centre here.
     *
     * The scratch buffer is two channels now and the engine fills both. A host that hands us
     * one channel still works: it gets the left side, which is what a mono host would get out
     * of the machine's left socket.
     */
    if (mono.getNumSamples() < count || mono.getNumChannels() < 2)
        mono.setSize (2, count, false, true, true);     // only if a host broke its promise

    /*
     * The host's tempo and position, for the LFO's tempo sync. A host with no play head -
     * the standalone - leaves the engine at 120 and running free, which is also what a
     * stopped transport does.
     */
    if (auto* head = getPlayHead())
    {
        if (const auto pos = head->getPosition())
        {
            const auto ppq = pos->getPpqPosition();
            const auto sig = pos->getTimeSignature();

            engine->setTransport (pos->getBpm().orFallback (120.0),
                                  ppq.orFallback (0.0),
                                  pos->getIsPlaying() && ppq.hasValue(),
                                  sig.hasValue() && sig->denominator > 0
                                      ? sig->numerator * 4.0 / sig->denominator : 4.0);
        }
    }

    float* leftScratch  = mono.getWritePointer (0);
    float* rightScratch = mono.getWritePointer (1);
    engine->render (leftScratch, rightScratch, count);

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        buffer.copyFrom (ch, 0, ch == 1 ? rightScratch : leftScratch, count);

    // Resampling: the sampler's own output, after everything above, into the recorder.
    if (recordFromOutput.load (std::memory_order_relaxed))
        recorder.process (buffer.getArrayOfReadPointers(), buffer.getNumChannels(), count, firstNoteOn (midi));

    // Demo mode only: what was just rendered, into the recording.
    demoTap.capture (buffer, count);
}

// ------------------------------------------------------------------------- the state

/*
 * WHAT A SAVED PROJECT CARRIES
 *
 * The whole disk, not a path to it.
 *
 * A path is smaller and it is what most plugins store, and it breaks: the library gets
 * moved or renamed, the project goes to somebody else, the drive letter changes, and the
 * song opens silent. For a sampler that is worse than for most plugins, because the sound
 * IS the disk - there is nothing to fall back on.
 *
 * An S950 floppy is 800 x 1024 bytes. Compressed and encoded it comes to a few hundred
 * kilobytes inside the project, which is nothing beside the audio a session already holds,
 * and it means a saved song can never lose the sound it was made with - on this machine or
 * any other.
 *
 * The sectors are stored rather than the .hfe they may have arrived in: decoding is
 * deterministic and one way, so keeping the result means reopening does no MFM work and
 * cannot come out differently from the day it was saved.
 */
bool VirtualS950Processor::loadProgramJson (const std::string& jsonText)
{
    s950::headless::Json prog;
    std::string error;
    if (! s950::headless::parseJson (jsonText, prog, error) || ! prog.isObject())
        return false;

    std::unordered_map<std::string, s950::headless::MemorySampleView> emptyMem;
    s950::headless::LoadedProgram loaded;
    if (! s950::headless::loadProgramFromJson (prog, emptyMem, loaded, error) || loaded.patch == nullptr)
        return false;

    monitoredTake = -1;

    jsonDacMode.store (loaded.dacMode, std::memory_order_relaxed);
    jsonDacOversample.store (loaded.dacOversample, std::memory_order_relaxed);
    jsonFilterSaturation.store (loaded.filterSaturation, std::memory_order_relaxed);
    jsonOutputDrive.store (loaded.outputDrive, std::memory_order_relaxed);

    auto setParam = [&] (const char* paramId, float plainVal)
    {
        if (auto* p = parameters.getParameter (paramId))
            p->setValueNotifyingHost (p->convertTo0to1 (plainVal));
    };

    if (loaded.hasGain)
        setParam ("gain", static_cast<float> (loaded.gain));
    if (loaded.hasBendRange)
        setParam ("bendRange", static_cast<float> (loaded.bendRange));
    if (loaded.hasVoiceLimit)
        setParam ("voices", static_cast<float> (loaded.voiceLimit));
    if (loaded.hasGlide)
    {
        setParam ("glide", loaded.glideEnabled ? 1.0f : 0.0f);
        setParam ("glideTime", static_cast<float> (loaded.glideSeconds * 1000.0));
    }
    if (loaded.hasWide)
    {
        setParam ("wide", loaded.wideEnabled ? 1.0f : 0.0f);
        setParam ("wideDetune", static_cast<float> (loaded.wideCents));
        setParam ("wideSpread", static_cast<float> (loaded.wideSpread * 100.0));
        setParam ("wideOffset", loaded.wideOffset ? 1.0f : 0.0f);
    }

    const auto& tr = loaded.trims;
    auto syncTrim = [&] (const s950::headless::LoadedProgram::TrimValue& tv, const char* paramId)
    {
        if (tv.present)
            setParam (paramId, tv.value);
    };

    syncTrim (tr.cutoff,        "vcfCutoff");
    syncTrim (tr.amount,        "vcfAmount");
    syncTrim (tr.resonance,     "resonance");
    syncTrim (tr.vcaAttack,     "vcaAttack");
    syncTrim (tr.vcaDecay,      "vcaDecay");
    syncTrim (tr.vcaSustain,    "vcaSustain");
    syncTrim (tr.vcaRelease,    "vcaRelease");
    syncTrim (tr.vcfAttack,     "vcfAttack");
    syncTrim (tr.vcfDecay,      "vcfDecay");
    syncTrim (tr.vcfSustain,    "vcfSustain");
    syncTrim (tr.vcfRelease,    "vcfRelease");
    syncTrim (tr.lfoRate,       "lfoRate");
    syncTrim (tr.lfoDepth,      "lfoDepth");
    syncTrim (tr.lfoDelay,      "lfoDelay");
    syncTrim (tr.lfoShape,      "lfoShape");
    syncTrim (tr.lfoToFilter,   "lfoToFilter");
    syncTrim (tr.lfoSync,       "lfoSync");
    syncTrim (tr.lfoSyncDiv,    "lfoSyncDiv");
    syncTrim (tr.velToFilter,   "velToFilter");
    syncTrim (tr.velToLoudness, "velToLoudness");

    activeModelName     = juce::String (loaded.model);
    activeSchemaVersion = juce::String (loaded.schemaVersion);
    activeSamplePaths.clear();
    for (const auto& sm : loaded.samples)
        activeSamplePaths.push_back (sm.sourceUri);

    jsonProgramState = jsonText;
    disk.reset();
    programNames.clear();
    selectedProgram = -1;
    patch = loaded.patch;
    sendPatch();
    ++editRevision;
    diskGeneration.fetch_add (1, std::memory_order_relaxed);
    return true;
}

namespace
{
    // Rewrites each relative sample path that names a file beside the program to its full path.
    // The session state keeps the text of the program without the file, so it must not depend on
    // where the file was. A "sample" that is an ID, not a file, is left alone.
    bool makeSamplePathsAbsolute (juce::var& node, const juce::File& dir)
    {
        bool changed = false;
        if (auto* array = node.getArray())
            for (auto& item : *array)
                changed |= makeSamplePathsAbsolute (item, dir);

        if (auto* object = node.getDynamicObject())
        {
            auto& properties = object->getProperties();
            for (int i = 0; i < properties.size(); ++i)
            {
                const auto name = properties.getName (i);
                auto value = properties.getValueAt (i);
                if (value.isString() && (name.toString() == "sample" || name.toString() == "uri" || name.toString() == "uri_right"))
                {
                    const auto ref = value.toString();
                    if (ref.isNotEmpty() && ! juce::File::isAbsolutePath (ref) && dir.getChildFile (ref).existsAsFile())
                    {
                        object->setProperty (name, dir.getChildFile (ref).getFullPathName());
                        changed = true;
                    }
                }
                else if (makeSamplePathsAbsolute (value, dir))
                    changed = true;
            }
        }
        return changed;
    }
}

bool VirtualS950Processor::loadJsonFile (const juce::File& file, juce::String& error)
{
    if (! file.existsAsFile())
    {
        error = "File not found";
        return false;
    }
    std::string text = file.loadFileAsString().toStdString();
    juce::var tree = juce::JSON::parse (file);
    if (makeSamplePathsAbsolute (tree, file.getParentDirectory()))
        text = juce::JSON::toString (tree).toStdString();
    if (! loadProgramJson (text))
    {
        error = "Invalid Atlantis IR JSON program";
        return false;
    }
    diskPath = file.getFullPathName();
    return true;
}

/*
 * SAVE writes the program as it stands in memory: the program file, and beside it a folder
 * "<name>_samples" holding every sample as it now is (cut, reversed, crossfaded, stretched)
 * with its loop and its trim points. Loading the file brings back what was heard. The saved
 * program then becomes the session, so quitting and reopening returns to it.
 */
bool VirtualS950Processor::saveJsonFile (const juce::File& file, juce::String& error)
{
    if (patch == nullptr)
    {
        error = "No active program to save";
        return false;
    }

    const juce::File sampleDir = file.getSiblingFile (file.getFileNameWithoutExtension() + "_samples");
    if (! sampleDir.isDirectory() && ! sampleDir.createDirectory())
    {
        error = "Could not create the samples folder";
        return false;
    }

    // One file for each sound, however many keygroups share it.
    std::vector<std::pair<const s950::Sound*, std::string>> written;
    auto fileFor = [&] (const s950::Sound& snd, std::string& path) -> bool
    {
        for (const auto& w : written)
            if (w.first == &snd) { path = w.second; return true; }

        // A sample loaded from a file can carry that file's whole path as its name.
        juce::String shown = juce::String (snd.name).trim();
        if (shown.containsChar ('/') || shown.containsChar ('\\'))
            shown = shown.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false);
        juce::String stem = juce::File::createLegalFileName (shown).replaceCharacter (' ', '_');
        if (stem.isEmpty()) stem = "SAMPLE";
        const juce::File dest = sampleDir.getChildFile (juce::String (static_cast<int> (written.size()) + 1).paddedLeft ('0', 2) + "_" + stem + ".wav");
        const bool stereo = snd.audioR.size() == snd.audio.size() && ! snd.audioR.empty();
        std::string why;
        if (! s950::headless::writeWav (dest.getFullPathName().toStdString(), snd.audio.data(),
                                        stereo ? snd.audioR.data() : nullptr,
                                        static_cast<int> (snd.audio.size()), snd.sourceRate, true, why))
        {
            error = juce::String (why);
            return false;
        }
        path = dest.getFullPathName().toStdString();
        written.emplace_back (&snd, path);
        return true;
    };

    std::vector<s950::headless::LoadedProgram::SampleMeta> metas;
    std::vector<std::string> newPaths;
    metas.reserve (patch->keygroups.size());
    for (size_t i = 0; i < patch->keygroups.size(); ++i)
    {
        const auto& kg = patch->keygroups[i];
        s950::headless::LoadedProgram::SampleMeta m;
        m.id           = "SAMPLE_" + std::to_string (i + 1);
        m.name         = kg.sound != nullptr ? kg.sound->name : m.id;
        m.sourceUri    = m.name;
        if (kg.sound != nullptr && ! kg.sound->audio.empty())
        {
            if (! fileFor (*kg.sound, m.sourceUri))
                return false;
            m.writeRate    = true;
            m.loopFrom     = kg.sound->loopFrom;
            m.loopTo       = kg.sound->loopTo;
            m.loopSmoothed = kg.sound->loopSmoothed;
            m.playFrom     = kg.sound->playFrom;
            m.playTo       = kg.sound->playTo;
        }
        newPaths.push_back (m.sourceUri);
        m.nominalPitch = kg.sound != nullptr ? kg.sound->rootPitch : 60.0;
        m.sourceRate   = kg.sound != nullptr ? kg.sound->sourceRate : 44100;
        m.endFrame     = kg.sound != nullptr ? static_cast<int> (kg.sound->audio.size()) : 0;
        m.loops        = kg.sound != nullptr && kg.sound->loops;
        m.alternates   = kg.sound != nullptr && kg.sound->alternates;
        metas.push_back (std::move (m));
    }

    const s950::Trims currentTrims = engine != nullptr ? engine->trims.read() : s950::Trims {};
    const double sr   = engine != nullptr ? engine->getSampleRate() : 44100.0;
    const double g    = gainParameter != nullptr ? static_cast<double> (gainParameter->load()) : 0.7;
    const double bend = bendRangeParameter != nullptr ? static_cast<double> (bendRangeParameter->load()) : 2.0;

    const std::string jsonOut = s950::headless::serializeProgramV2 (
        *patch, metas, sr, g,
        jsonDacMode.load (std::memory_order_relaxed),
        jsonDacOversample.load (std::memory_order_relaxed),
        jsonFilterSaturation.load (std::memory_order_relaxed),
        jsonOutputDrive.load (std::memory_order_relaxed),
        bend, 0.0, currentTrims, activeModelName.toStdString());

    // The file names its samples relative to itself, so the two can be moved together.
    auto fileMetas = metas;
    const auto samplePrefix = (sampleDir.getFullPathName() + juce::File::getSeparatorString()).toStdString();
    for (auto& m : fileMetas)
    {
        if (m.sourceUri.rfind (samplePrefix, 0) == 0)
            m.sourceUri = sampleDir.getFileName().toStdString() + "/" + m.sourceUri.substr (samplePrefix.size());
        // A sample loaded from a file can be named by its whole path; the file keeps only its name.
        const juce::String name (m.name);
        if (juce::File::isAbsolutePath (name))
            m.name = juce::File (name).getFileNameWithoutExtension().toStdString();
    }

    const std::string fileOut = s950::headless::serializeProgramV2 (
        *patch, fileMetas, sr, g,
        jsonDacMode.load (std::memory_order_relaxed),
        jsonDacOversample.load (std::memory_order_relaxed),
        jsonFilterSaturation.load (std::memory_order_relaxed),
        jsonOutputDrive.load (std::memory_order_relaxed),
        bend, 0.0, currentTrims);

    if (! file.replaceWithText (fileOut))
    {
        error = "Could not write JSON file";
        return false;
    }

    activeSamplePaths = std::move (newPaths);
    jsonProgramState  = jsonOut;
    diskPath          = file.getFullPathName();
    return true;
}

bool VirtualS950Processor::importWavFile (const juce::File& file, juce::String& error)
{
    s950::headless::WavData wd;
    std::string why;
    if (! s950::headless::readWav (file.getFullPathName().toStdString(), wd, true, why))
    {
        error = juce::String (why);
        return false;
    }

    monitoredTake = -1;

    auto sound = std::make_shared<s950::Sound>();
    sound->name       = file.getFileNameWithoutExtension().toUpperCase().substring (0, 12).toStdString();
    sound->audio      = std::move (wd.samples);
    sound->sourceRate = wd.sampleRate;
    sound->rootPitch  = 60.0;
    sound->loopFrom   = 0;
    sound->loopTo     = static_cast<int> (sound->audio.size());
    sound->loops      = false;

    auto newPatch = std::make_shared<s950::Patch>();
    newPatch->name = sound->name;

    s950::KeygroupPatch kg;
    kg.keygroupIndex = 0;
    kg.lowKey        = 0;
    kg.highKey       = 127;
    kg.velocityFrom  = 0;
    kg.velocityTo    = 127;
    kg.sound         = sound;
    kg.zoneFilter    = 99;
    kg.oneShot       = false;
    newPatch->keygroups.push_back (std::move (kg));

    disk.reset();
    programNames.clear();
    selectedProgram = -1;
    diskPath = file.getFullPathName();
    activeModelName     = "s950";
    activeSchemaVersion = "2.0.0";
    activeSamplePaths   = { file.getFullPathName().toStdString() };

    patch = newPatch;
    sendPatch();

    // Sync jsonProgramState so host state save preserves the imported WAV reference
    const s950::Trims currentTrims = engine != nullptr ? engine->trims.read() : s950::Trims {};
    std::vector<s950::headless::LoadedProgram::SampleMeta> metas (1);
    metas[0].id           = sound->name;
    metas[0].name         = sound->name;
    metas[0].sourceUri    = activeSamplePaths[0];
    metas[0].nominalPitch = 60.0;
    metas[0].sourceRate   = sound->sourceRate;
    metas[0].endFrame     = static_cast<int> (sound->audio.size());
    jsonProgramState = s950::headless::serializeProgramV2 (
        *patch, metas, 44100.0,
        gainParameter != nullptr ? static_cast<double> (gainParameter->load()) : 0.7,
        jsonDacMode.load(), jsonDacOversample.load(),
        jsonFilterSaturation.load(), jsonOutputDrive.load(),
        bendRangeParameter != nullptr ? static_cast<double> (bendRangeParameter->load()) : 2.0,
        0.0, currentTrims, activeModelName.toStdString());

    ++editRevision;
    diskGeneration.fetch_add (1, std::memory_order_relaxed);
    return true;
}

void VirtualS950Processor::clearActiveProgram()
{
    monitoredTake = -1;
    disk.reset();
    programNames.clear();
    selectedProgram = -1;
    diskPath.clear();
    jsonProgramState.clear();
    activeSamplePaths.clear();
    patch = makePlaceholderPatch();
    sendPatch();
    ++editRevision;
    diskGeneration.fetch_add (1, std::memory_order_relaxed);
}

void VirtualS950Processor::setHardwareParams (int dacMode, int dacOversample, float filterSat, float outputDrive)
{
    jsonDacMode.store (dacMode, std::memory_order_relaxed);
    jsonDacOversample.store (dacOversample, std::memory_order_relaxed);
    jsonFilterSaturation.store (juce::jlimit (0.0f, 1.0f, filterSat), std::memory_order_relaxed);
    jsonOutputDrive.store (juce::jlimit (0.0f, 1.0f, outputDrive), std::memory_order_relaxed);
    ++editRevision;
}

int VirtualS950Processor::getActiveKeygroupCount() const
{
    if (disk != nullptr) return getKeygroupCount();
    return patch != nullptr ? static_cast<int> (patch->keygroups.size()) : 0;
}

s950::KeygroupPatch VirtualS950Processor::getActiveKeygroupSnapshot (int index) const
{
    if (patch == nullptr || patch->keygroups.empty())
        return {};
    const int clamped = juce::jlimit (0, static_cast<int> (patch->keygroups.size()) - 1, index);
    return patch->keygroups[static_cast<size_t> (clamped)];
}

void VirtualS950Processor::setActiveKeygroupValue (int keygroup, s950::KeygroupParam p, int value)
{
    if (disk != nullptr)
    {
        setKeygroupValue (keygroup, p, value);
        return;
    }
    if (patch == nullptr || patch->keygroups.empty())
        return;

    auto copy = std::make_shared<s950::Patch> (*patch);
    const int count = static_cast<int> (copy->keygroups.size());
    const int from  = keygroup < 0 ? 0 : juce::jlimit (0, count - 1, keygroup);
    const int to    = keygroup < 0 ? count : juce::jmin (from + 1, count);

    for (int k = from; k < to; ++k)
    {
        auto& kg = copy->keygroups[static_cast<size_t> (k)];
        switch (p)
        {
            case s950::KeygroupParam::Zone1Filter:       kg.zoneFilter       = juce::jlimit (0, 99, value); break;
            case s950::KeygroupParam::Zone1Loudness:     kg.zoneLoudness     = juce::jlimit (-50, 50, value); break;
            case s950::KeygroupParam::Zone1Transpose:
            {
                const double fine = kg.zoneTranspose - std::round (kg.zoneTranspose);
                kg.zoneTranspose = static_cast<double> (juce::jlimit (-50, 50, value)) + fine;
                break;
            }
            case s950::KeygroupParam::Zone1Fine:
            {
                const double semi = std::round (kg.zoneTranspose);
                kg.zoneTranspose = semi + static_cast<double> (juce::jlimit (-50, 50, value)) * 0.01;
                break;
            }
            case s950::KeygroupParam::Zone2Filter:       kg.zoneFilter       = juce::jlimit (0, 99, value); break;
            case s950::KeygroupParam::Zone2Loudness:     kg.zoneLoudness     = juce::jlimit (-50, 50, value); break;
            case s950::KeygroupParam::Zone2Transpose:    kg.zoneTranspose    = static_cast<double> (juce::jlimit (-50, 50, value)); break;
            case s950::KeygroupParam::Zone2Fine:         kg.zoneTranspose    = std::round (kg.zoneTranspose) + static_cast<double> (juce::jlimit (-50, 50, value)) * 0.01; break;
            case s950::KeygroupParam::VelocitySwitch:    kg.velocityTo       = juce::jlimit (0, 128, value); break;
            case s950::KeygroupParam::VcfAmount:         kg.vcfAmount        = juce::jlimit (-50, 50, value); kg.vcfWritten = true; break;
            case s950::KeygroupParam::VcaAttack:         kg.vcaAttack        = juce::jlimit (0, 99, value); break;
            case s950::KeygroupParam::VcaDecay:          kg.vcaDecay         = juce::jlimit (0, 99, value); break;
            case s950::KeygroupParam::VcaSustain:        kg.vcaSustain       = juce::jlimit (0, 99, value); break;
            case s950::KeygroupParam::VcaRelease:        kg.vcaRelease       = juce::jlimit (0, 99, value); break;
            case s950::KeygroupParam::VcfAttack:         kg.vcfAttack        = juce::jlimit (0, 99, value); kg.vcfWritten = true; break;
            case s950::KeygroupParam::VcfDecay:          kg.vcfDecay         = juce::jlimit (0, 99, value); kg.vcfWritten = true; break;
            case s950::KeygroupParam::VcfSustain:        kg.vcfSustain       = juce::jlimit (0, 99, value); kg.vcfWritten = true; break;
            case s950::KeygroupParam::VcfRelease:        kg.vcfRelease       = juce::jlimit (0, 99, value); kg.vcfWritten = true; break;
            case s950::KeygroupParam::LfoRate:           kg.lfoRate          = juce::jlimit (0, 99, value); break;
            case s950::KeygroupParam::LfoDepth:          kg.lfoDepth         = juce::jlimit (0, 99, value); break;
            case s950::KeygroupParam::LfoDelay:          kg.lfoDelay         = juce::jlimit (0, 99, value); break;
            case s950::KeygroupParam::LfoDesync:         kg.lfoDesync        = (value != 0); break;
            case s950::KeygroupParam::LfoAftertouch:     kg.lfoAftertouchDepth = juce::jlimit (0, 99, value); break;
            case s950::KeygroupParam::LfoModwheel:       kg.lfoModwheelDepth   = juce::jlimit (0, 99, value); break;
            case s950::KeygroupParam::VelToFilter:       kg.velToFilter      = juce::jlimit (-50, 50, value); break;
            case s950::KeygroupParam::VelToLoudness:     kg.velToLoudness    = juce::jlimit (-50, 50, value); break;
            case s950::KeygroupParam::VelToAttack:       kg.velToAttack      = juce::jlimit (0, 99, value); break;
            case s950::KeygroupParam::VelToRelease:      kg.velToRelease     = juce::jlimit (-50, 50, value); break;
            case s950::KeygroupParam::VelocityReleaseOn: kg.velocityReleaseOn = (value != 0); break;
            case s950::KeygroupParam::KeyToFilter:       kg.keyToFilter      = juce::jlimit (-50, 50, value); break;
            case s950::KeygroupParam::WarpVelocity:      kg.warpVelocity     = juce::jlimit (0, 99, value); break;
            case s950::KeygroupParam::WarpTime:          kg.warpTime         = juce::jlimit (0, 99, value); break;
            case s950::KeygroupParam::WarpDepth:         kg.warpDepth        = juce::jlimit (-50, 50, value); break;
            case s950::KeygroupParam::ConstantPitch:     kg.constantPitch    = (value != 0); break;
            case s950::KeygroupParam::OneShot:           kg.oneShot          = (value != 0); break;
            case s950::KeygroupParam::OutputPort:        kg.outputPort       = juce::jlimit (0, 10, value); break;
            case s950::KeygroupParam::LowKey:            kg.lowKey           = juce::jlimit (0, 127, value); break;
            case s950::KeygroupParam::HighKey:           kg.highKey          = juce::jlimit (0, 127, value); break;
            default: break;
        }
    }

    patch = copy;
    sendPatch();
    ++editRevision;
    updateHostDisplay (juce::AudioProcessorListener::ChangeDetails {}.withNonParameterStateChanged (true));
}

void VirtualS950Processor::triggerPreviewNote (int note, int velocity)
{
    if (! poweredOn.load (std::memory_order_relaxed))
        return;
    const int w = previewWrite.load (std::memory_order_relaxed);
    const int next = (w + 1) % PreviewQueueSize;
    if (next == previewRead.load (std::memory_order_acquire))
        return;
    previewQueue[w] = { static_cast<uint8_t> (juce::jlimit (0, 127, note)),
                        static_cast<uint8_t> (juce::jlimit (1, 127, velocity)),
                        true };
    previewWrite.store (next, std::memory_order_release);
}

void VirtualS950Processor::releasePreviewNote (int note)
{
    const int w = previewWrite.load (std::memory_order_relaxed);
    const int next = (w + 1) % PreviewQueueSize;
    if (next == previewRead.load (std::memory_order_acquire))
        return;
    previewQueue[w] = { static_cast<uint8_t> (juce::jlimit (0, 127, note)), 0, false };
    previewWrite.store (next, std::memory_order_release);
}

void VirtualS950Processor::setPoweredOn (bool on)
{
    poweredOn.store (on, std::memory_order_relaxed);
    if (! on && engine != nullptr)
    {
        engine->allNotesOff (0);
        heldNotes[0].store (0, std::memory_order_relaxed);
        heldNotes[1].store (0, std::memory_order_relaxed);
    }
}

void VirtualS950Processor::setActiveModelName (const juce::String& model)
{
    const juce::String m = (model == "s1000") ? "s1000" : "s950";
    if (activeModelName == m) return;
    activeModelName = m;

    // Hardware-authentic DAC & filter defaults: S950 = ZOH 2x + 36 dB/oct MF6; S1000 = 16-bit VLSI + 18 dB/oct digital
    jsonDacMode.store (m == "s1000" ? 0 : 1, std::memory_order_relaxed);
    jsonDacOversample.store (2, std::memory_order_relaxed);
    jsonFilterSaturation.store (0.0f, std::memory_order_relaxed);
    jsonOutputDrive.store (0.0f, std::memory_order_relaxed);

    if (patch != nullptr)
    {
        auto copy = std::make_shared<s950::Patch> (*patch);
        copy->filterTopology   = (m == "s1000") ? s950::FilterTopology::Digital18dB : s950::FilterTopology::Analog36dB;
        copy->defaultPolyphony = (m == "s1000") ? 16 : 8;
        patch = copy;
        sendPatch();
    }
    ++editRevision;
}

bool VirtualS950Processor::getPositionalCrossfade() const
{
    return patch != nullptr && patch->positionalCrossfade;
}

void VirtualS950Processor::setPositionalCrossfade (bool on)
{
    if (patch == nullptr) return;
    auto copy = std::make_shared<s950::Patch> (*patch);
    copy->positionalCrossfade = on;
    patch = copy;
    sendPatch();
    ++editRevision;
}

void VirtualS950Processor::setMasterTuneCents (int cents)
{
    const int clamped = juce::jlimit (-50, 50, cents);
    const int prev    = masterTuneCents.exchange (clamped, std::memory_order_relaxed);
    const int delta   = clamped - prev;
    if (delta == 0 || patch == nullptr) return;

    auto copy = std::make_shared<s950::Patch> (*patch);
    for (auto& kg : copy->keygroups)
        kg.zoneTranspose += static_cast<double> (delta) * 0.01;
    patch = copy;
    sendPatch();
    ++editRevision;
}

void VirtualS950Processor::setMasterTranspose (int semitones)
{
    const int clamped = juce::jlimit (-9, 9, semitones);
    const int prev    = masterTransposeSt.exchange (clamped, std::memory_order_relaxed);
    const int delta   = clamped - prev;
    if (delta == 0 || patch == nullptr) return;

    auto copy = std::make_shared<s950::Patch> (*patch);
    for (auto& kg : copy->keygroups)
        kg.zoneTranspose += static_cast<double> (delta);
    patch = copy;
    sendPatch();
    ++editRevision;
}

namespace
{
    template <typename Fn>
    bool mutateKeygroupSound (s950::PatchPtr& patch, int keygroup, Fn&& fn)
    {
        if (patch == nullptr || patch->keygroups.empty()) return false;
        const int idx = juce::jlimit (0, static_cast<int> (patch->keygroups.size()) - 1, keygroup);
        const auto oldSound = patch->keygroups[static_cast<size_t> (idx)].sound;
        if (oldSound == nullptr || oldSound->audio.empty()) return false;

        auto nextSound = std::make_shared<s950::Sound> (*oldSound);
        if (! fn (*nextSound)) return false;
        nextSound->fingerprint ^= 0x9e3779b97f4a7c15ULL;

        auto copy = std::make_shared<s950::Patch> (*patch);
        for (auto& kg : copy->keygroups)
            if (kg.sound == oldSound)
                kg.sound = nextSound;
        patch = copy;
        return true;
    }

    int findNearestZeroCrossing (const std::vector<float>& buf, int target, int radius)
    {
        const int n = static_cast<int> (buf.size());
        if (n < 4) return juce::jlimit (0, std::max (0, n - 1), target);
        const int lo = std::max (1, target - radius);
        const int hi = std::min (n - 2, target + radius);
        int best = juce::jlimit (lo, hi, target);
        float bestScore = 1e9f;
        for (int i = lo; i <= hi; ++i)
        {
            const bool crosses = (buf[static_cast<size_t> (i - 1)] <= 0.0f && buf[static_cast<size_t> (i)] >= 0.0f);
            const float score = std::abs (buf[static_cast<size_t> (i)]) + (crosses ? 0.0f : 1.0f);
            if (score < bestScore)
            {
                bestScore = score;
                best = i;
            }
        }
        return best;
    }
}

void VirtualS950Processor::setSampleReplayMode (int keygroup, int mode)
{
    if (! mutateKeygroupSound (patch, keygroup, [&] (s950::Sound& s)
    {
        const int n = static_cast<int> (s.audio.size());
        if (mode <= 0)      { s.loops = false; s.alternates = false; }
        else if (mode == 1) { s.loops = true;  s.alternates = false; }
        else                { s.loops = true;  s.alternates = true;  }
        if (s.loops && (s.loopTo <= s.loopFrom || s.loopTo > n))
        {
            s.loopFrom = std::min (n / 4, std::max (0, n - 64));
            s.loopTo   = n;
        }
        return true;
    })) return;

    sendPatch();
    ++editRevision;
}

void VirtualS950Processor::setSampleNominalPitch (int keygroup, int midiNote)
{
    if (! mutateKeygroupSound (patch, keygroup, [&] (s950::Sound& s)
    {
        s.rootPitch = static_cast<double> (juce::jlimit (0, 127, midiNote));
        return true;
    })) return;

    sendPatch();
    ++editRevision;
}

bool VirtualS950Processor::reverseActiveSample (int keygroup)
{
    if (! mutateKeygroupSound (patch, keygroup, [] (s950::Sound& s)
    {
        std::reverse (s.audio.begin(), s.audio.end());
        if (! s.audioR.empty())
            std::reverse (s.audioR.begin(), s.audioR.end());
        return true;
    })) return false;

    sendPatch();
    ++editRevision;
    return true;
}

bool VirtualS950Processor::setSamplePlayRange (int keygroup, int startFrame, int endFrame)
{
    if (! mutateKeygroupSound (patch, keygroup, [&] (s950::Sound& s)
    {
        const int n = static_cast<int> (s.audio.size());
        if (n < 64) return false;
        int from = startFrame >= 0 ? startFrame : s.playFrom;
        int to   = endFrame   >= 0 ? endFrame   : s.playEnd();
        from = juce::jlimit (0, n - 32, from);
        to   = juce::jlimit (32, n, to);
        if (startFrame >= 0) from = std::min (from, to - 32);   // the point being moved gives way
        else                 to   = std::max (to, from + 32);
        s.playFrom = from;
        s.playTo   = to >= n ? 0 : to;
        return true;
    })) return false;

    sendPatch();
    ++editRevision;
    return true;
}

bool VirtualS950Processor::trimActiveSample (int keygroup)
{
    if (! mutateKeygroupSound (patch, keygroup, [&] (s950::Sound& s)
    {
        const int n = static_cast<int> (s.audio.size());
        if (n < 64) return false;
        const int i0 = juce::jlimit (0, n - 32, s.playFrom);
        const int i1 = juce::jlimit (i0 + 32, n, s.playEnd());
        if (i0 == 0 && i1 == n) return false;
        s.playFrom = 0;
        s.playTo   = 0;
        s.audio.assign (s.audio.begin() + i0, s.audio.begin() + i1);
        if (static_cast<int> (s.audioR.size()) == n)
            s.audioR.assign (s.audioR.begin() + i0, s.audioR.begin() + i1);
        const int newN = static_cast<int> (s.audio.size());
        s.loopFrom = juce::jlimit (0, std::max (0, newN - 16), s.loopFrom - i0);
        s.loopTo   = juce::jlimit (s.loopFrom + 16, newN, s.loopTo - i0);
        return true;
    })) return false;

    sendPatch();
    ++editRevision;
    return true;
}

bool VirtualS950Processor::setSampleLoopRange (int keygroup, int at, int length, bool autoZeroCross)
{
    if (! mutateKeygroupSound (patch, keygroup, [&] (s950::Sound& s)
    {
        const int n = static_cast<int> (s.audio.size());
        if (n < 64) return false;
        const bool has = s.loopTo > s.loopFrom && s.loopTo <= n;
        int lEnd   = juce::jlimit (32, n, at >= 0 ? at : (has ? s.loopTo : n));
        int lLen   = juce::jlimit (32, lEnd, length >= 0 ? length : (has ? s.loopTo - s.loopFrom : n - n / 4));
        int lStart = lEnd - lLen;
        if (autoZeroCross)
        {
            lStart = findNearestZeroCrossing (s.audio, lStart, std::min (512, n / 8));
            lEnd   = findNearestZeroCrossing (s.audio, lEnd,   std::min (512, n / 8));
            if (lEnd <= lStart + 32) lEnd = std::min (n, lStart + 32);
        }
        s.loops    = true;
        s.loopFrom = lStart;
        s.loopTo   = lEnd;
        return true;
    })) return false;

    sendPatch();
    ++editRevision;
    return true;
}

bool VirtualS950Processor::crossfadeLoopActiveSample (int keygroup, int xfadeSamples)
{
    if (! mutateKeygroupSound (patch, keygroup, [&] (s950::Sound& s)
    {
        const int n = static_cast<int> (s.audio.size());
        if (! s.loops || s.loopTo <= s.loopFrom + 32 || s.loopTo > n) return false;
        const int loopLen = s.loopTo - s.loopFrom;
        const int xf = juce::jlimit (16, std::min (loopLen / 2, std::max (16, s.loopFrom)), xfadeSamples);
        auto applyXf = [&] (std::vector<float>& buf)
        {
            for (int i = 0; i < xf; ++i)
            {
                const float t = static_cast<float> (i) / static_cast<float> (xf);
                const int dstIdx = s.loopTo - xf + i;
                const int srcIdx = s.loopFrom - xf + i;
                if (dstIdx >= 0 && dstIdx < static_cast<int> (buf.size())
                    && srcIdx >= 0 && srcIdx < static_cast<int> (buf.size()))
                {
                    buf[static_cast<size_t> (dstIdx)] = buf[static_cast<size_t> (dstIdx)] * (1.0f - t)
                                                      + buf[static_cast<size_t> (srcIdx)] * t;
                }
            }
        };
        applyXf (s.audio);
        if (! s.audioR.empty()) applyXf (s.audioR);
        s.loopSmoothed = xf;
        return true;
    })) return false;

    sendPatch();
    ++editRevision;
    return true;
}

bool VirtualS950Processor::resampleActiveSample (int keygroup, double rateRatio)
{
    const double ratio = juce::jlimit (0.25, 0.95, rateRatio);
    if (! mutateKeygroupSound (patch, keygroup, [&] (s950::Sound& s)
    {
        const int inLen = static_cast<int> (s.audio.size());
        const int outLen = std::max (32, static_cast<int> (std::llround (inLen * ratio)));
        auto decimate = [&] (const std::vector<float>& in)
        {
            // Simple 1-pole pre-filter + linear resampling to suppress foldback
            std::vector<float> filtered (in.size(), 0.0f);
            const float alpha = static_cast<float> (juce::jlimit (0.05, 0.95, ratio));
            float z = 0.0f;
            for (size_t i = 0; i < in.size(); ++i)
            {
                z += alpha * (in[i] - z);
                filtered[i] = z;
            }
            std::vector<float> out (static_cast<size_t> (outLen), 0.0f);
            for (int o = 0; o < outLen; ++o)
            {
                const double pos = static_cast<double> (o) / ratio;
                const int i0 = juce::jlimit (0, inLen - 1, static_cast<int> (pos));
                const int i1 = juce::jlimit (0, inLen - 1, i0 + 1);
                const float f = static_cast<float> (pos - i0);
                out[static_cast<size_t> (o)] = filtered[static_cast<size_t> (i0)] * (1.0f - f)
                                             + filtered[static_cast<size_t> (i1)] * f;
            }
            return out;
        };
        s.audio = decimate (s.audio);
        if (! s.audioR.empty()) s.audioR = decimate (s.audioR);
        s.sourceRate = std::max (7500, static_cast<int> (std::llround (s.sourceRate * ratio)));
        s.loopFrom   = juce::jlimit (0, std::max (0, outLen - 16), static_cast<int> (std::llround (s.loopFrom * ratio)));
        s.loopTo     = juce::jlimit (s.loopFrom + 16, outLen, static_cast<int> (std::llround (s.loopTo * ratio)));
        return true;
    })) return false;

    sendPatch();
    ++editRevision;
    return true;
}

bool VirtualS950Processor::timestretchActiveSample (int keygroup, double ratio, bool intelligent,
                                                    int cycleSamples, int width, int qual, bool cleanLag)
{
    s950::headless::TimeStretchConfig cfg;
    cfg.enabled      = true;
    cfg.intelligent  = intelligent;
    cfg.ratio        = juce::jlimit (0.25, 4.0, ratio);
    cfg.cycleSamples = juce::jlimit (40, 4000, cycleSamples);
    cfg.width        = juce::jlimit (0, 100, width);
    cfg.qual         = juce::jlimit (0, 100, qual);
    cfg.cleanLag     = cleanLag;

    if (! mutateKeygroupSound (patch, keygroup, [&] (s950::Sound& s)
    {
        if (s.audio.size() < 64) return false;
        const double oldLen = static_cast<double> (s.audio.size());
        std::vector<float> stretched;
        s950::headless::processTimeStretch (s.audio, s.sourceRate, cfg, stretched);
        const double scale = static_cast<double> (stretched.size()) / std::max (1.0, oldLen);
        s.audio = std::move (stretched);
        if (! s.audioR.empty())
        {
            std::vector<float> stretchedR;
            s950::headless::processTimeStretch (s.audioR, s.sourceRate, cfg, stretchedR);
            s.audioR = std::move (stretchedR);
        }
        const int newN = static_cast<int> (s.audio.size());
        s.loopFrom = juce::jlimit (0, std::max (0, newN - 16), static_cast<int> (std::llround (s.loopFrom * scale)));
        s.loopTo   = juce::jlimit (s.loopFrom + 16, newN, static_cast<int> (std::llround (s.loopTo * scale)));
        return true;
    })) return false;

    sendPatch();
    ++editRevision;
    return true;
}

void VirtualS950Processor::setS1000KeygroupPan (int keygroup, int panMinus50To50)
{
    if (patch == nullptr || patch->keygroups.empty()) return;
    auto copy = std::make_shared<s950::Patch> (*patch);
    const int count = static_cast<int> (copy->keygroups.size());
    const int from  = keygroup < 0 ? 0 : juce::jlimit (0, count - 1, keygroup);
    const int to    = keygroup < 0 ? count : juce::jmin (from + 1, count);
    const float pan = static_cast<float> (juce::jlimit (-50, 50, panMinus50To50)) / 50.0f;
    for (int k = from; k < to; ++k)
    {
        copy->keygroups[static_cast<size_t> (k)].usePan = true;
        copy->keygroups[static_cast<size_t> (k)].pan    = pan;
    }
    patch = copy;
    sendPatch();
    ++editRevision;
}

void VirtualS950Processor::setS1000PanLfo (int keygroup, int rate, int depth, int delay)
{
    if (patch == nullptr || patch->keygroups.empty()) return;
    auto copy = std::make_shared<s950::Patch> (*patch);
    const int count = static_cast<int> (copy->keygroups.size());
    const int from  = keygroup < 0 ? 0 : juce::jlimit (0, count - 1, keygroup);
    const int to    = keygroup < 0 ? count : juce::jmin (from + 1, count);
    for (int k = from; k < to; ++k)
    {
        auto& kg = copy->keygroups[static_cast<size_t> (k)];
        kg.usePan      = true;
        if (rate  >= 0) kg.panLfoRate  = juce::jlimit (0, 99, rate);
        if (depth >= 0) kg.panLfoDepth = juce::jlimit (0, 99, depth);
        if (delay >= 0) kg.panLfoDelay = juce::jlimit (0, 99, delay);
    }
    patch = copy;
    sendPatch();
    ++editRevision;
}

void VirtualS950Processor::setS1000Env2ToPitch (int keygroup, int amount)
{
    if (patch == nullptr || patch->keygroups.empty()) return;
    auto copy = std::make_shared<s950::Patch> (*patch);
    const int count = static_cast<int> (copy->keygroups.size());
    const int from  = keygroup < 0 ? 0 : juce::jlimit (0, count - 1, keygroup);
    const int to    = keygroup < 0 ? count : juce::jmin (from + 1, count);
    for (int k = from; k < to; ++k)
        copy->keygroups[static_cast<size_t> (k)].env2ToPitch = juce::jlimit (-50, 50, amount);
    patch = copy;
    sendPatch();
    ++editRevision;
}

void VirtualS950Processor::setS1000VelocityCrossfade (int keygroup, bool on)
{
    if (patch == nullptr || patch->keygroups.empty()) return;
    auto copy = std::make_shared<s950::Patch> (*patch);
    const int count = static_cast<int> (copy->keygroups.size());
    const int from  = keygroup < 0 ? 0 : juce::jlimit (0, count - 1, keygroup);
    const int to    = keygroup < 0 ? count : juce::jmin (from + 1, count);
    for (int k = from; k < to; ++k)
        copy->keygroups[static_cast<size_t> (k)].velocityCrossfade = on;
    patch = copy;
    sendPatch();
    ++editRevision;
}

void VirtualS950Processor::setS1000Polyphony (int voices1To16)
{
    const int v = juce::jlimit (1, 16, voices1To16);
    s1000Polyphony.store (v, std::memory_order_relaxed);
    if (engine != nullptr)
        engine->setVoiceLimit (v, 0);
    if (patch != nullptr)
    {
        auto copy = std::make_shared<s950::Patch> (*patch);
        copy->defaultPolyphony = v;
        patch = copy;
        sendPatch();
    }
    ++editRevision;
}

void VirtualS950Processor::getActiveSampleWaveform (int keygroup, std::vector<float>& outPeaks, int numBins) const
{
    outPeaks.assign (static_cast<size_t> (juce::jmax (1, numBins)), 0.0f);
    if (patch == nullptr || patch->keygroups.empty() || numBins <= 0)
        return;

    const int idx = juce::jlimit (0, static_cast<int> (patch->keygroups.size()) - 1, keygroup);
    const auto& snd = patch->keygroups[static_cast<size_t> (idx)].sound;
    if (snd == nullptr || snd->audio.empty())
        return;

    const size_t total = snd->audio.size();
    for (int b = 0; b < numBins; ++b)
    {
        const size_t s0 = (static_cast<size_t> (b) * total) / static_cast<size_t> (numBins);
        const size_t s1 = std::max (s0 + 1, (static_cast<size_t> (b + 1) * total) / static_cast<size_t> (numBins));
        float peak = 0.0f;
        const size_t step = std::max<size_t> (1, (s1 - s0) / 32);
        for (size_t i = s0; i < s1 && i < total; i += step)
            peak = std::max (peak, std::abs (snd->audio[i]));
        outPeaks[static_cast<size_t> (b)] = peak;
    }
}

bool VirtualS950Processor::loadS1000Disk (const juce::File& file, juce::String& error)
{
    auto opened = std::make_unique<s1000::Disk>();
    std::string why;
    if (! opened->loadFile (file.getFullPathName().toStdString(), why))
    {
        error = juce::String (why);
        return false;
    }

    return adoptS1000Disk (std::move (opened), file.getFullPathName(), error);
}

bool VirtualS950Processor::adoptS1000Disk (std::unique_ptr<s1000::Disk> opened, const juce::String& path, juce::String& error)
{
    // Find first partition & volume containing a program
    int foundP = -1, foundV = -1;
    const s1000::Disk::FileEntry* foundProg = nullptr;
    for (const auto& part : opened->getPartitions())
    {
        for (size_t vi = 0; vi < part.volumes.size(); ++vi)
        {
            for (const auto& f : part.volumes[vi].files)
            {
                if (f.type == 'p')
                {
                    foundP = part.index;
                    foundV = static_cast<int> (vi);
                    foundProg = &f;
                    break;
                }
            }
            if (foundProg != nullptr) break;
        }
        if (foundProg != nullptr) break;
    }

    if (foundProg == nullptr)
    {
        error = "Disk contains no S10000 programs";
        return false;
    }

    auto built = opened->buildPatch (foundP, foundV, *foundProg);
    if (built == nullptr || built->keygroups.empty())
    {
        error = "Could not build S10000 program patch";
        return false;
    }

    monitoredTake = -1;
    disk.reset();
    programNames.clear();
    selectedProgram = -1;
    jsonProgramState.clear();
    s1000Disk           = std::move (opened);
    s1000PartIdx        = foundP;
    s1000VolIdx         = foundV;
    diskPath            = path;
    activeModelName     = "s1000";
    activeSchemaVersion = "2.1.0";
    jsonDacMode.store (0, std::memory_order_relaxed); // S1000 16-bit VLSI linear DAC
    patch               = built;
    sendPatch();
    ++editRevision;
    diskGeneration.fetch_add (1, std::memory_order_relaxed);
    return true;
}

void VirtualS950Processor::restoreS1000Disk (const juce::XmlElement& saved)
{
    const auto path = saved.getStringAttribute ("path");
    const auto encoded = saved.getAllSubText().trim();
    juce::String error;
    bool loaded = false;

    // The copy in the project first, so that a floppy reopens on any machine.
    juce::MemoryOutputStream packed;
    if (encoded.isNotEmpty() && juce::Base64::convertFromBase64 (packed, encoded))
    {
        juce::MemoryInputStream source (packed.getData(), packed.getDataSize(), false);
        juce::GZIPDecompressorInputStream unzip (source);
        juce::MemoryOutputStream sectors;
        sectors.writeFromInputStream (unzip, -1);
        const auto* first = static_cast<const unsigned char*> (sectors.getData());

        auto image = std::make_unique<s1000::Disk>();
        std::string why;
        if (sectors.getDataSize() > 0
            && image->loadBytes (juce::File (path).getFileName().toStdString(),
                                 std::vector<unsigned char> (first, first + sectors.getDataSize()), why))
            loaded = adoptS1000Disk (std::move (image), path, error);
    }

    if (! loaded && juce::File::isAbsolutePath (path) && juce::File (path).existsAsFile())
        loaded = loadS1000Disk (juce::File (path), error);

    if (! loaded)
    {
        juce::Logger::writeToLog ("Atlantis: could not reopen the S1000 disk " + path);
        return;
    }

    // Back to the volume and program that were playing.
    const auto& parts = s1000Disk->getPartitions();
    const int p = saved.getIntAttribute ("partition", 0);
    const int v = saved.getIntAttribute ("volume", 0);
    if (p < 0 || p >= static_cast<int> (parts.size())
        || v < 0 || v >= static_cast<int> (parts[static_cast<size_t> (p)].volumes.size()))
        return;

    s1000PartIdx = p;
    s1000VolIdx  = v;
    const auto wanted = akai::sysex::trimUpper (saved.getStringAttribute ("program").toStdString());
    s950::PatchPtr chosen;
    for (const auto& f : parts[static_cast<size_t> (p)].volumes[static_cast<size_t> (v)].files)
    {
        if (f.type != 'p') continue;
        if (auto built = s1000Disk->buildPatch (p, v, f))
        {
            const bool match = akai::sysex::trimUpper (built->name) == wanted;
            if (chosen == nullptr || match) chosen = built;
            if (match) break;
        }
    }
    if (chosen != nullptr)
    {
        patch = chosen;
        sendPatch();
        ++editRevision;
        diskGeneration.fetch_add (1, std::memory_order_relaxed);
    }
}

juce::String VirtualS950Processor::getS1000VolumeLabel() const
{
    if (s1000Disk == nullptr || s1000PartIdx < 0 || s1000PartIdx >= static_cast<int> (s1000Disk->getPartitions().size()))
        return "NO S10000 VOL";
    const auto& part = s1000Disk->getPartitions()[static_cast<size_t> (s1000PartIdx)];
    if (s1000VolIdx < 0 || s1000VolIdx >= static_cast<int> (part.volumes.size()))
        return "NO S10000 VOL";
    return juce::String::charToString (part.letter) + ":" + juce::String (part.volumes[static_cast<size_t> (s1000VolIdx)].name);
}

bool VirtualS950Processor::getS1000DiskView (S1000DiskView& out) const
{
    out = {};
    if (s1000Disk == nullptr || s1000Disk->getPartitions().empty())
        return false;

    switch (s1000Disk->getMediaKind())
    {
        case s1000::Disk::MediaKind::FloppyHD:      out.media = "FLOPPYH"; break;
        case s1000::Disk::MediaKind::FloppyDD:      out.media = "FLOPPYL"; break;
        case s1000::Disk::MediaKind::HardDiskOrIso: out.media = "HARD";    break;
        default:                                    out.media = "DISK";    break;
    }

    const auto& parts = s1000Disk->getPartitions();
    const auto& part  = parts[static_cast<size_t> (juce::jlimit (0, static_cast<int> (parts.size()) - 1, s1000PartIdx))];
    if (s1000Disk->getMediaKind() == s1000::Disk::MediaKind::HardDiskOrIso)
        out.partition = juce::String::charToString (part.letter);
    out.volumeCount = static_cast<int> (part.volumes.size());
    if (part.volumes.empty())
        return true;

    out.volumeIndex  = juce::jlimit (0, out.volumeCount - 1, s1000VolIdx);
    const auto& vol  = part.volumes[static_cast<size_t> (out.volumeIndex)];
    out.volume       = juce::String (vol.name);
    for (const auto& f : vol.files)
        out.files.push_back ({ juce::String (f.name), f.type, f.length });
    return true;
}

void VirtualS950Processor::stepS1000Volume (int delta)
{
    if (s1000Disk == nullptr || s1000Disk->getPartitions().empty()) return;
    const auto& part = s1000Disk->getPartitions()[static_cast<size_t> (s1000PartIdx)];
    if (part.volumes.empty()) return;

    const int n = static_cast<int> (part.volumes.size());
    s1000VolIdx = (s1000VolIdx + delta + n) % n;

    const auto& vol = part.volumes[static_cast<size_t> (s1000VolIdx)];
    for (const auto& f : vol.files)
    {
        if (f.type == 'p')
        {
            if (auto built = s1000Disk->buildPatch (s1000PartIdx, s1000VolIdx, f))
            {
                patch = built;
                sendPatch();
                ++editRevision;
                diskGeneration.fetch_add (1, std::memory_order_relaxed);
            }
            break;
        }
    }
}

void VirtualS950Processor::getStateInformation (juce::MemoryBlock& destination)
{
    // Without a message loop (a script driving the plugin) the timer never runs, so a
    // finished take is collected here too, before the state that should contain it.
    if (recorder.getState() == s950::Recorder::Finished)
        finishTake();

    // A JSON programme alone saves as plain JSON (the Pedalboard raw_state path). With takes
    // as well it rides inside the XML below, so neither is lost.
    if (! jsonProgramState.empty() && takes.empty())
    {
        destination.replaceAll (jsonProgramState.data(), jsonProgramState.size());
        return;
    }

    auto state = parameters.copyState();
    auto xml   = state.createXml();

    if (xml == nullptr)
        return;

    if (disk != nullptr && ! programNames.isEmpty())
    {
        auto* node = xml->createNewChildElement ("DISK");

        node->setAttribute ("name",    juce::String (disk->getName()));
        node->setAttribute ("path",    diskPath);
        node->setAttribute ("program", selectedProgram);

        // Also by name: if a disk is ever replaced by an edited version with the
        // programmes in a different order, the name is what the musician meant.
        if (selectedProgram >= 0 && selectedProgram < programNames.size())
            node->setAttribute ("programName", programNames[selectedProgram]);

        const auto& image = disk->getImage();

        juce::MemoryOutputStream packed;
        {
            juce::GZIPCompressorOutputStream zip (packed, 9);
            zip.write (image.data(), image.size());
        }

        node->setAttribute ("bytes",  static_cast<int> (image.size()));
        node->addTextElement (juce::Base64::toBase64 (packed.getData(), packed.getDataSize()));
    }

    if (s1000Disk != nullptr)
    {
        auto* node = xml->createNewChildElement ("S1000DISK");
        node->setAttribute ("path",      diskPath);
        node->setAttribute ("partition", s1000PartIdx);
        node->setAttribute ("volume",    s1000VolIdx);
        if (patch != nullptr)
            node->setAttribute ("program", juce::String (patch->name));

        // A floppy rides in the project, as an S900/S950 disk does. A hard disk or CD-ROM
        // image is too large for that, so only its path is kept.
        if (s1000Disk->getMediaKind() != s1000::Disk::MediaKind::HardDiskOrIso)
        {
            const auto& image = s1000Disk->getImage();
            juce::MemoryOutputStream packed;
            {
                juce::GZIPCompressorOutputStream zip (packed, 9);
                zip.write (image.data(), image.size());
            }
            node->addTextElement (juce::Base64::toBase64 (packed.getData(), packed.getDataSize()));
        }
    }

    // The Synth tab's recipe, so its knobs come back as they were. The disk it rendered
    // rides above like any other disk, so the SOUND comes back even before it is re-rendered.
    auto* synth = xml->createNewChildElement ("SYNTH");
    synth->setAttribute ("recipe", juce::String (s950::synth::toText (recipe)));
    synth->setAttribute ("active", synthDisk);

    // Which machine, so a project with takes reopens as the one it was made on.
    xml->createNewChildElement ("MODEL")->setAttribute ("name", activeModelName);

    if (! jsonProgramState.empty())
        xml->createNewChildElement ("JSONPROGRAM")->addTextElement (juce::String::fromUTF8 (jsonProgramState.c_str()));

    saveTakes (*xml);

    copyXmlToBinary (*xml, destination);
}

void VirtualS950Processor::setStateInformation (const void* data, int size)
{
    // Plain UTF-8 JSON state path (for Spotify Pedalboard plugin.raw_state = json_bytes).
    if (data != nullptr && size > 0)
    {
        const char* p = static_cast<const char*> (data);
        int i = 0;
        while (i < size && std::isspace (static_cast<unsigned char> (p[i]))) ++i;
        if (i < size && p[i] == '{')
        {
            const std::string text (p, static_cast<size_t> (size));
            if (handleRecordCommand (text))
                return;
            if (loadProgramJson (text))
                return;
        }
    }

    jsonProgramState.clear();
    takes.clear();
    monitoredTake = -1;
    auto xml = getXmlFromBinary (data, size);

    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;

    /*
     * The disk rides as a child of the parameter tree, so what is wanted is copied out and
     * the element taken away before the rest is handed to the APVTS - which knows nothing
     * about it and would only carry it around inside the parameter state for ever.
     */
    juce::String diskName, savedPath, wantedProgram, encoded;
    int  savedIndex = 0;
    bool haveDisk   = false;

    if (auto* found = xml->getChildByName ("DISK"))
    {
        diskName      = found->getStringAttribute ("name");
        savedPath     = found->getStringAttribute ("path");
        wantedProgram = found->getStringAttribute ("programName");
        savedIndex    = found->getIntAttribute ("program", 0);
        encoded       = found->getAllSubText().trim();
        haveDisk      = true;

        xml->removeChildElement (found, true);
    }

    std::unique_ptr<juce::XmlElement> s1000Saved;
    if (auto* found = xml->getChildByName ("S1000DISK"))
    {
        s1000Saved = std::make_unique<juce::XmlElement> (*found);
        xml->removeChildElement (found, true);
    }

    bool synthWasActive = false;
    if (auto* synth = xml->getChildByName ("SYNTH"))
    {
        recipe         = s950::synth::fromText (synth->getStringAttribute ("recipe").toStdString());
        synthWasActive = synth->getBoolAttribute ("active", false);
        xml->removeChildElement (synth, true);
    }

    juce::String savedModel;
    if (auto* md = xml->getChildByName ("MODEL"))
    {
        savedModel = md->getStringAttribute ("name");
        xml->removeChildElement (md, true);
    }

    std::string savedJson;
    if (auto* js = xml->getChildByName ("JSONPROGRAM"))
    {
        savedJson = js->getAllSubText().toStdString();
        xml->removeChildElement (js, true);
    }

    int savedMonitor = -1;
    if (auto* tk = xml->getChildByName ("TAKES"))
    {
        savedMonitor = tk->getIntAttribute ("monitor", -1);
        restoreTakes (*tk);
        xml->removeChildElement (tk, true);
    }

    parameters.replaceState (juce::ValueTree::fromXml (*xml));

    // After the disk (below) has been put back: a JSON programme, then the take that was
    // playing, each replacing what plays, in the order they were last chosen in.
    struct Afterwards
    {
        VirtualS950Processor& self; juce::String model; std::string json; int monitor;
        ~Afterwards()
        {
            if (model.isNotEmpty()) self.setActiveModelName (model);
            if (! json.empty())     self.loadProgramJson (json);
            if (monitor >= 0)       self.monitorTake (monitor);
        }
    } afterwards { *this, savedModel, savedJson, savedMonitor };

    if (s1000Saved != nullptr)
    {
        restoreS1000Disk (*s1000Saved);
        return;
    }

    if (! haveDisk || encoded.isEmpty())
        return;

    juce::MemoryOutputStream packed;
    if (! juce::Base64::convertFromBase64 (packed, encoded))
        return;

    juce::MemoryInputStream          source (packed.getData(), packed.getDataSize(), false);
    juce::GZIPDecompressorInputStream unzip (source);

    juce::MemoryOutputStream sectors;
    sectors.writeFromInputStream (unzip, -1);

    if (sectors.getDataSize() == 0)
        return;

    const auto* first = static_cast<const unsigned char*> (sectors.getData());
    std::vector<unsigned char> bytes (first, first + sectors.getDataSize());

    auto restored = std::make_unique<s950::Disk>();
    std::string why;

    if (! restored->loadBytes (diskName.toStdString(), std::move (bytes), why))
        return;

    juce::String error;
    if (! adoptDisk (std::move (restored), error))
        return;

    diskPath  = savedPath;
    synthDisk = synthWasActive;

    /*
     * Back to the programme that was playing.
     *
     * By name first: a disk edited since the song was saved can have its programmes in a
     * different order, and the name is what was meant. The index is the fallback, for a
     * programme that has since been renamed.
     */
    const int index = programNames.indexOf (wantedProgram);

    selectProgram (index >= 0 ? index : savedIndex);

    /*
     * A Synth-tab disk saved before v0.5.0 was written with the zone tuning read the old way
     * - whole semitones plus 256ths, where the machine counts sixteenths - so it plays out of
     * tune: a 5-cent detune comes back nearly a semitone flat, an octave sixteen semitones
     * out. It is rendered again from the recipe saved beside it, which writes the tuning the
     * right way and keeps every setting a render keeps. Only a disk carrying exactly the old
     * bytes is redone; tuning set by hand on the Program tab is left as it is.
     */
    /*
     * Likewise a Synth-tab disk from before the oscillators were mixed into one loop: a
     * keygroup each, so a three-oscillator patch took three voices a note and mono sounded
     * only the first. Rendered again it is one keygroup, and its Program tab settings come
     * across from the first oscillator's - see synth::render.
     */
    if (synthDisk && disk != nullptr
        && (s950::synth::hasOldTuning (recipe, *disk) || s950::synth::hasSeparateOscillators (recipe, *disk)))
        setRecipe (recipe);
}

// ---------------------------------------------------------------------------- disks

bool VirtualS950Processor::loadDisk (const juce::File& file, juce::String& error)
{
    // Auto-detect S1000 ISO/HD/floppy images before falling back to S900/S950 floppy
    const auto ext = file.getFileExtension().toLowerCase();
    if (ext == ".iso" || ext == ".hda" || ext == ".bin")
        return loadS1000Disk (file, error);

    auto opened = std::make_unique<s950::Disk>();

    std::string why;
    if (! opened->loadFile (file.getFullPathName().toStdString(), why))
    {
        // Try S1000 floppy loader if S950 rejected it
        juce::String s1kErr;
        if (loadS1000Disk (file, s1kErr))
            return true;
        error = juce::String (why);
        return false;
    }

    if (! adoptDisk (std::move (opened), error))
    {
        juce::String s1kErr;
        if (loadS1000Disk (file, s1kErr))
            return true;
        return false;
    }

    s1000Disk.reset();
    activeModelName = "s950";
    diskPath        = file.getFullPathName();
    synthDisk       = false;

    // A render asked for before this disk was opened would land on top of it.
    renderWanted  = false;
    renderDropped = renderThread != nullptr;

    resetPerformance();
    return true;
}

void VirtualS950Processor::resetPerformance()
{
    for (auto* p : getParameters())
    {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p);
        if (ranged == nullptr) continue;

        const auto id = ranged->getParameterID();
        if (id == "gain" || id == "bendRange") continue;

        // Through the host, so an automation lane or a control surface follows.
        ranged->beginChangeGesture();
        ranged->setValueNotifyingHost (ranged->getDefaultValue());
        ranged->endChangeGesture();
    }
}

bool VirtualS950Processor::adoptDisk (std::unique_ptr<s950::Disk> opened, juce::String& error)
{
    if (opened == nullptr) { error = "no disk"; return false; }

    juce::StringArray names;
    for (const auto& e : opened->getEntries())
        if (e.type == 'P')
            names.add (juce::String (e.name));

    if (names.isEmpty())
    {
        error = "that disk has no programmes on it";
        return false;
    }

    disk            = std::move (opened);
    diskPath        = {};
    programNames    = names;
    selectedProgram = -1;

    selectProgram (0);
    diskGeneration.fetch_add (1, std::memory_order_relaxed);

    /*
     * A new disk is a new set of names on the same sixty-four slots.
     *
     * The count cannot change - see getNumPrograms for why it must not - so there is no new
     * parameter for the host to find. What it does need telling is that the names it last
     * read are stale: parameterInfoChanged is what makes it read them again, and
     * programChanged says which slot is now current.
     */
    updateHostDisplay (juce::AudioProcessorListener::ChangeDetails {}
                           .withProgramChanged (true)
                           .withParameterInfoChanged (true));

    return true;
}

juce::StringArray VirtualS950Processor::getProgramNames() const
{
    return programNames;
}

// --------------------------------------------------- the disk's programmes, as the host's

/*
 * The whole directory, always, whether a disk is loaded or not.
 *
 * This has to be a constant, and the reason is in the VST3 wrapper. The program parameter
 * the host drives is built once, while the plugin is being constructed, and only if this
 * returns more than one. A count that starts at one and grows when a disk is loaded is
 * therefore never seen: the parameter was never made, and no amount of telling the host
 * afterwards can make one. That is why the programmes only ever appeared in this window.
 *
 * The names stay live - the wrapper calls getProgramName for a slot every time it draws it -
 * so a fixed set of slots wearing changing names is exactly the shape a host wants.
 *
 * Sixty-four is the format's own limit rather than a number picked for being large: block 0
 * holds a 64-entry directory, so no disk can have more programmes than there are slots.
 */
int VirtualS950Processor::getNumPrograms()
{
    return s950::Disk::DirEntries;
}

int VirtualS950Processor::getCurrentProgram()
{
    return juce::jmax (0, selectedProgram);
}

void VirtualS950Processor::setCurrentProgram (int index)
{
    /*
     * The host can land on any of the sixty-four, including the empty ones past the end of a
     * small disk. selectProgram rightly ignores those - there is nothing to play - but that
     * would leave the host's chooser naming a slot that is not sounding, so have the timer
     * tell it what is and it snaps back.
     *
     * Not from here, though. This is the host's own call into the plugin, and answering
     * inside it means editing a parameter while the host is still in the middle of setting
     * it - which is a re-entrancy worth stepping around rather than finding out about.
     */
    if (! juce::isPositiveAndBelow (index, programNames.size()))
    {
        hostProgramOutOfStep.store (true, std::memory_order_relaxed);
        return;
    }

    const juce::ScopedValueSetter<bool> choosing (hostIsChoosing, true);
    selectProgram (index);
}

const juce::String VirtualS950Processor::getProgramName (int index)
{
    if (juce::isPositiveAndBelow (index, programNames.size()))
        return programNames[index];

    /*
     * A slot past the end of this disk. There are always sixty-four and most disks fill a
     * dozen, so the rest have to read as empty rather than as nothing: a host draws an empty
     * name as a blank row, which looks like a fault rather than like a free slot.
     */
    if (programNames.isEmpty())
        return index == 0 ? "Placeholder saw" : "- no disk -";

    return "-";
}

juce::String VirtualS950Processor::getDiskName() const
{
    return disk != nullptr ? juce::String (disk->getName()) : juce::String();
}

int VirtualS950Processor::getBadSectors() const
{
    return disk != nullptr ? disk->getBadCrcSectors() : 0;
}

int VirtualS950Processor::getMissingSectors() const
{
    return disk != nullptr ? disk->getMissingSectors() : 0;
}

void VirtualS950Processor::selectProgram (int index)
{
    if (disk == nullptr || index < 0 || index >= programNames.size())
        return;

    // The nth programme in directory order, which is the order getProgramNames built.
    const s950::Disk::Entry* entry = nullptr;
    int seen = 0;

    for (const auto& e : disk->getEntries())
    {
        if (e.type != 'P') continue;
        if (seen++ == index) { entry = &e; break; }
    }

    if (entry == nullptr) return;

    // Reusing the current patch's samples where the bytes are the same: a programme change
    // decodes only what is new, and a note held through a Synth-tab re-render keeps its
    // sample object, which is what lets it follow the new settings without restarting.
    auto built = disk->buildPatch (*entry, patch.get());
    if (built == nullptr || built->keygroups.empty())
        return;                                    // leave what is playing alone

    selectedProgram = index;
    monitoredTake   = -1;
    patch = built;
    sendPatch();

    diskGeneration.fetch_add (1, std::memory_order_relaxed);

    /*
     * And tell the host, so its own chooser follows the one in this window rather than
     * disagreeing with it. This is also the gesture Ableton listens for in Configure mode,
     * which is how Program gets onto the device panel without hunting for it in a list two
     * thousand long.
     *
     * Unless the host is where the change came from, in which case it already knows, and
     * saying so from inside its own call is the re-entrancy setCurrentProgram avoids.
     */
    if (! hostIsChoosing)
        updateHostDisplay (juce::AudioProcessorListener::ChangeDetails {}.withProgramChanged (true));
}

// ---------------------------------------------------------- editing the programme

void VirtualS950Processor::applyQueuedSysEx()
{
    // Called by the timer, and by processBlock offline. Whoever holds it does the work.
    const juce::ScopedTryLock only (sysexApplyLock);
    if (! only.isLocked())
        return;

    // A message that would not fit, or found a queue full, was counted where it was dropped.
    // Said here, once per burst, so that it is not lost without a word.
    const int dropped = midiDropped.load (std::memory_order_relaxed);
    if (dropped != midiDroppedReported)
    {
        juce::Logger::writeToLog ("Atlantis: " + juce::String (dropped - midiDroppedReported)
                                  + " MIDI message(s) dropped: over " + juce::String (RawMidiBytes)
                                  + " bytes, or the queue was full");
        midiDroppedReported = dropped;
    }

    int r = sysexRead.load (std::memory_order_relaxed);
    const int w = sysexWrite.load (std::memory_order_acquire);
    if (r == w)
        return;

    syncResidentBank();

    akai::sysex::SamplerState st;
    st.patch            = &patch;
    st.programs         = &residentPrograms;
    st.activeProgramIdx = activeResidentProgram;
    st.samples          = &residentSamples;
    st.exclusiveChannel = sysexExChannel.load (std::memory_order_relaxed);
    st.midiBaseChannel  = midiBaseChannel.load (std::memory_order_relaxed);
    st.midiOmni         = midiOmni.load (std::memory_order_relaxed);
    st.masterTuneCents  = masterTuneCents.load (std::memory_order_relaxed);
    st.masterTranspose  = masterTransposeSt.load (std::memory_order_relaxed);
    st.bendRange        = bendRangeParameter != nullptr ? static_cast<int> (std::lround (bendRangeParameter->load())) : 2;
    for (const auto& pr : residentPrograms)
        if (pr != nullptr) st.programNames.push_back (pr->name);

    const int tuneBefore      = st.masterTuneCents;
    const int transposeBefore = st.masterTranspose;
    const int bendBefore      = st.bendRange;
    bool mutated = false;
    std::vector<uint8_t> reply;

    while (r != w)
    {
        const auto& slot = sysexQueue[r];
        r = (r + 1) % SysExQueueSize;

        /*
         * SAVE, asked for over MIDI. This is Atlantis's own message, not an Akai one - the
         * S1000 has no such command - so it goes under the non-commercial manufacturer id:
         *
         *     F0 7D 41 54 4C 01 <path, ASCII> F7        "ATL", 01 = save the program here
         *
         * and is answered on Atlantis MIDI Out with
         *
         *     F0 7D 41 54 4C 41 01 <00 saved | 01 failed> F7
         *
         * The path is absolute and ends in .json; the samples go in the folder beside it.
         */
        if (slot.len >= 8 && slot.data[0] == 0xF0 && slot.data[1] == 0x7D
            && slot.data[2] == 'A' && slot.data[3] == 'T' && slot.data[4] == 'L' && slot.data[5] == 0x01)
        {
            const juce::String path (reinterpret_cast<const char*> (slot.data + 6), static_cast<size_t> (slot.len - 7));
            juce::String err;
            const bool ok = juce::File::isAbsolutePath (path) && path.endsWithIgnoreCase (".json")
                         && saveJsonFile (juce::File (path), err);
            if (! ok)
                juce::Logger::writeToLog ("Atlantis: save over MIDI failed: " + (err.isEmpty() ? juce::String ("bad path") : err));
            const uint8_t ack[] = { 0xF0, 0x7D, 'A', 'T', 'L', 0x41, 0x01, static_cast<uint8_t> (ok ? 0 : 1), 0xF7 };
            if (virtualMidiOutput != nullptr)
                virtualMidiOutput->sendMessageNow (juce::MidiMessage (ack, sizeof (ack)));
            continue;
        }

        st.patchMutated   = false;
        st.programDeleted = false;
        if (akai::sysex::handleMessage (slot.data, slot.len, st, reply))
        {
            if (st.programDeleted && residentPrograms.size() > 1
                && st.deletedProgramIdx >= 0 && st.deletedProgramIdx < static_cast<int> (residentPrograms.size()))
            {
                residentPrograms.erase (residentPrograms.begin() + st.deletedProgramIdx);
                activeResidentProgram = juce::jlimit (0, static_cast<int> (residentPrograms.size()) - 1, activeResidentProgram);
                patch = residentPrograms[static_cast<size_t> (activeResidentProgram)];
                st.patchMutated = true;
            }
            mutated = mutated || st.patchMutated;
            if (! reply.empty() && virtualMidiOutput != nullptr)
                virtualMidiOutput->sendMessageNow (juce::MidiMessage (reply.data(), static_cast<int> (reply.size())));
        }
    }
    sysexRead.store (r, std::memory_order_release);

    sysexExChannel.store (st.exclusiveChannel, std::memory_order_relaxed);
    midiBaseChannel.store (st.midiBaseChannel, std::memory_order_relaxed);
    midiOmni.store (st.midiOmni, std::memory_order_relaxed);
    if (st.masterTuneCents != tuneBefore)
        setMasterTuneCents (st.masterTuneCents);
    if (st.masterTranspose != transposeBefore)
        setMasterTranspose (st.masterTranspose);
    if (st.bendRange != bendBefore && bendRangeParameter != nullptr)
        if (auto* param = parameters.getParameter ("bend_range"))
            param->setValueNotifyingHost (param->convertTo0to1 (static_cast<float> (juce::jlimit (0, 12, st.bendRange))));

    if (mutated)
    {
        lastSyncedPatchPtr = patch.get();
        if (patch != nullptr)
            s1000Polyphony.store (juce::jlimit (1, 16, patch->defaultPolyphony), std::memory_order_relaxed);
        sendPatch();
        ++editRevision;
    }
}

void VirtualS950Processor::sendPatch()
{
    // No engine yet is not a debt: prepareToPlay hands the current patch to the one it builds.
    if (engine == nullptr)
    {
        patchOwed = false;
        return;
    }

    patchOwed = ! engine->trySetPatch (patch);
}

const s950::Disk::Entry* VirtualS950Processor::selectedEntry() const
{
    if (disk == nullptr || selectedProgram < 0)
        return nullptr;

    int seen = 0;
    for (const auto& e : disk->getEntries())
    {
        if (e.type != 'P') continue;
        if (seen++ == selectedProgram) return &e;
    }

    return nullptr;
}

int VirtualS950Processor::getKeygroupCount() const
{
    const auto* entry = selectedEntry();
    return entry != nullptr ? s950::Disk::keygroupCount (*entry) : 0;
}

int VirtualS950Processor::getKeygroupValue (int keygroup, s950::KeygroupParam p) const
{
    const auto* entry = selectedEntry();
    return entry != nullptr ? disk->getKeygroupParam (*entry, keygroup, p) : 0;
}

bool VirtualS950Processor::isVcfBlank (int keygroup) const
{
    const auto* entry = selectedEntry();
    return entry != nullptr && disk->vcfBlank (*entry, keygroup);
}

juce::String VirtualS950Processor::getZoneSample (int keygroup, int zone) const
{
    const auto* entry = selectedEntry();
    if (entry == nullptr) return {};

    const auto groups = disk->keygroups (*entry);
    if (! juce::isPositiveAndBelow (keygroup, (int) groups.size())) return {};

    const auto& z = zone == 2 ? groups[(size_t) keygroup].zone2 : groups[(size_t) keygroup].zone1;
    return z.inUse() ? juce::String (z.name) : juce::String();
}

void VirtualS950Processor::setKeygroupValue (int keygroup, s950::KeygroupParam p, int value)
{
    const auto* entry = selectedEntry();
    if (entry == nullptr) return;

    const int count = s950::Disk::keygroupCount (*entry);
    const int from  = keygroup < 0 ? 0 : keygroup;
    const int to    = keygroup < 0 ? count : juce::jmin (keygroup + 1, count);

    for (int k = from; k < to; ++k)
    {
        /*
         * The one place this parts from the Studio. An S900 programme with a blank filter
         * envelope ignores its VCF amount - there is no envelope for the amount to scale - so
         * an amount dialled in here would do nothing at all, silently. Writing the flat
         * 0/0/99/0 under it first gives the amount something to act on, which is what turning
         * that knob plainly asks for. The Studio leaves the envelope blank in this case.
         */
        if (p == s950::KeygroupParam::VcfAmount && disk->vcfBlank (*entry, k))
            disk->setKeygroupParam (*entry, k, s950::KeygroupParam::VcfSustain, 99);

        disk->setKeygroupParam (*entry, k, p, value);
    }

    /*
     * Rebuilt from the disk rather than patched in memory, so what plays is always exactly
     * what a reload would give - there is one route from bytes to sound, not two that could
     * drift. Reusing the current patch's samples keeps it cheap and keeps held notes
     * following the edit; see Disk::buildPatch.
     */
    auto rebuilt = disk->buildPatch (*entry, patch.get());
    if (rebuilt != nullptr && ! rebuilt->keygroups.empty())
    {
        patch = rebuilt;
        sendPatch();
    }

    ++editRevision;

    /*
     * Tell the host the project has changed. An edit moves no parameter - it changes the
     * disk, which the host only ever sees as a blob at save time - so without this Live
     * would close a set with an edited programme in it and never ask whether to save. The
     * VST3 wrapper turns this into its "mark dirty" flag and nothing else.
     */
    updateHostDisplay (juce::AudioProcessorListener::ChangeDetails {}.withNonParameterStateChanged (true));
}

VirtualS950Processor::KeygroupActivity VirtualS950Processor::getKeygroupActivity (int keygroup) const
{
    KeygroupActivity a;
    if (engine == nullptr) return a;

    a.hits     = engine->getKeygroupHits (keygroup);
    a.lastNote = engine->getKeygroupLastNote (keygroup);

    for (int i = 0; i < s950::Engine::Polyphony; ++i)
    {
        const auto& v = engine->getVoice (i);
        if (v.isActive() && v.getKeygroupIndex() == keygroup) { a.sounding = true; break; }
    }

    return a;
}

// ---------------------------------------------------------------- the synth

void VirtualS950Processor::setRecipe (const s950::synth::Recipe& r)
{
    recipe       = r;
    renderWanted = true;

    // A tenth of a second after the last change: long enough that a knob mid-drag does not
    // render every step, short enough to feel like the knob did it. The render itself is
    // a few milliseconds when no wave changed, since waves are cached and unchanged
    // samples are not decoded again.
    renderDueAt  = juce::Time::getMillisecondCounterHiRes() + 100.0;
}

void VirtualS950Processor::startRender()
{
    renderWanted = false;
    renderDone.store (false, std::memory_order_relaxed);

    /*
     * The thread gets copies: the recipe as it is now, and the disk it will replace - for
     * the settings it keeps, see synth::render - so nothing the message thread does
     * meanwhile can reach it. The wave cache is not copied; only this thread uses it, and
     * there is only ever one of these threads.
     */
    auto wanted   = recipe;
    auto previous = disk != nullptr ? std::make_unique<s950::Disk> (*disk) : nullptr;

    renderThread = std::make_unique<std::thread> ([this, wanted, previous = std::move (previous)] () mutable
    {
        s950::Disk  out;
        std::string why;

        if (s950::synth::render (wanted, waveCache, previous.get(), out, why))
            rendered = std::make_unique<s950::Disk> (std::move (out));
        else
            rendered.reset();

        renderFailure = why;
        renderDone.store (true, std::memory_order_release);
    });
}

void VirtualS950Processor::finishRender()
{
    if (renderThread->joinable())
        renderThread->join();
    renderThread.reset();

    renderError = juce::String (renderFailure);

    // A disk was opened while this ran: that is what was asked for last, so it stays.
    if (renderDropped)
    {
        renderDropped = false;
        rendered.reset();
    }

    if (rendered != nullptr)
    {
        juce::String why;
        if (adoptDisk (std::move (rendered), why))
        {
            synthDisk = true;
            diskPath  = {};
        }
        else
            renderError = why;

        rendered.reset();
    }

    ++editRevision;      // the Program tab shows the new disk's settings
}

bool VirtualS950Processor::saveDiskAs (const juce::File& file, juce::String& error) const
{
    if (disk == nullptr) { error = "no disk is loaded"; return false; }

    const auto& image = disk->getImage();

    if (! file.replaceWithData (image.data(), image.size()))
    {
        error = "could not write " + file.getFullPathName();
        return false;
    }

    return true;
}

// ------------------------------------------------------------------- for the editor

int VirtualS950Processor::getActiveVoices() const
{
    return engine != nullptr ? engine->getActiveVoices() : 0;
}

// ------------------------------------------------------------------------ recording

bool VirtualS950Processor::handleRecordCommand (const std::string& jsonText)
{
    s950::headless::Json root;
    std::string why;
    if (! s950::headless::parseJson (jsonText, root, why) || ! root.isObject() || root.obj.size() != 1)
        return false;
    const auto* cmd = root.get ("record");
    if (cmd == nullptr || ! cmd->isObject())
        return false;

    auto& rs = recordSetup;
    rs.seconds     = cmd->getNumber ("seconds", rs.seconds);
    rs.triggerDb   = static_cast<float> (cmd->getNumber ("trigger_db", rs.triggerDb));
    rs.rootNote    = static_cast<int> (cmd->getNumber ("root_note", rs.rootNote));
    rs.bandwidthHz = static_cast<int> (cmd->getNumber ("bandwidth_hz", rs.bandwidthHz));
    rs.stereo      = cmd->getBool ("stereo", rs.stereo);
    const auto start  = cmd->getString ("start", "");
    const auto source = cmd->getString ("source", "");
    if (start == "level")   rs.start = s950::Recorder::OnLevel;
    if (start == "note")    rs.start = s950::Recorder::OnNote;
    if (start == "at_once") rs.start = s950::Recorder::AtOnce;
    if (source == "input")  rs.fromOutput = false;
    if (source == "output") rs.fromOutput = true;
    const auto model = cmd->getString ("model", "");
    if (! model.empty())
        setActiveModelName (juce::String (model));

    // Arm now if audio is running, else when prepareToPlay next runs.
    if (engine == nullptr)
        recordArmPending = true;
    else
        recordError = armRecording();
    return true;
}

void VirtualS950Processor::pollMesaServer()
{
    mesaScsiServer.poll ([this] (mesa::scsi::Opcode op, const uint8_t* d, size_t n, std::vector<uint8_t>& rep)
    {
        handleMesaScsiRequest (op, d, n, rep);
    });
}

juce::File VirtualS950Processor::audioInputFlag()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("Application Support/Atlantis/audio-input-on");
}

juce::String VirtualS950Processor::armRecording()
{
    if (engine == nullptr || engine->getSampleRate() <= 0.0)
        return "Audio is not running";
    if (! recordSetup.fromOutput && getTotalNumInputChannels() <= 0)
        return "Input is off: right-click, allow audio input, reopen";
    if (recorder.getState() != s950::Recorder::Idle)
        return "Already recording";

    recordArmedWith  = recordSetup;
    recordModelS1000 = activeModelName == "s1000";
    recordHostRate   = engine->getSampleRate();

    const double seconds = juce::jlimit (0.25, kMaxRecordSeconds, recordArmedWith.seconds);
    const int    frames  = static_cast<int> (std::ceil (seconds * recordHostRate));
    const bool   stereo  = recordModelS1000 && recordArmedWith.stereo;
    const float  thresh  = juce::Decibels::decibelsToGain (recordArmedWith.triggerDb);

    recordFromOutput.store (recordArmedWith.fromOutput, std::memory_order_relaxed);
    if (! recorder.arm (frames, stereo, static_cast<s950::Recorder::Start> (recordArmedWith.start), thresh))
        return "Could not arm";
    return {};
}

float VirtualS950Processor::getRecordProgress() const
{
    const int cap = recorder.capacity();
    return cap > 0 ? static_cast<float> (recorder.framesCaptured()) / static_cast<float> (cap) : 0.0f;
}

juce::String VirtualS950Processor::getTakeName (int index) const
{
    return index >= 0 && index < getTakeCount() ? takes[static_cast<size_t> (index)].name : juce::String();
}

namespace
{
    /*
     * A take's audio for the saved project: 16-bit frames, interleaved when stereo, gzipped
     * and base64'd. 16 bits holds an S950 take (12-bit) and an S1000 take (16-bit) exactly,
     * since both have been through the machine's converter by the time this is called.
     */
    juce::String encodeTakeAudio (const s950::Sound& s)
    {
        const bool   stereo = ! s.audioR.empty();
        const size_t n      = s.audio.size();
        juce::MemoryOutputStream packed;
        {
            juce::GZIPCompressorOutputStream zip (packed, 9);
            for (size_t i = 0; i < n; ++i)
            {
                zip.writeShort (static_cast<short> (juce::jlimit (-32768, 32767, juce::roundToInt (s.audio[i] * 32768.0f))));
                if (stereo)
                    zip.writeShort (static_cast<short> (juce::jlimit (-32768, 32767, juce::roundToInt (s.audioR[i] * 32768.0f))));
            }
        }
        return juce::Base64::toBase64 (packed.getData(), packed.getDataSize());
    }

    bool decodeTakeAudio (const juce::String& encoded, int frames, bool stereo, s950::Sound& s)
    {
        juce::MemoryOutputStream packed;
        if (! juce::Base64::convertFromBase64 (packed, encoded))
            return false;
        juce::MemoryInputStream           source (packed.getData(), packed.getDataSize(), false);
        juce::GZIPDecompressorInputStream unzip (source);
        s.audio.assign (static_cast<size_t> (frames), 0.0f);
        s.audioR.assign (stereo ? static_cast<size_t> (frames) : 0u, 0.0f);
        for (int i = 0; i < frames; ++i)
        {
            s.audio[static_cast<size_t> (i)] = unzip.readShort() / 32768.0f;
            if (stereo)
                s.audioR[static_cast<size_t> (i)] = unzip.readShort() / 32768.0f;
        }
        return ! unzip.isExhausted() || frames > 0;
    }
}

void VirtualS950Processor::finishTake()
{
    const int frames = recorder.framesCaptured();
    if (frames <= 0)
    {
        recorder.release();
        return;
    }

    /*
     * The machine's converter, after the fact: anti-alias filter, resample to the
     * machine's rate and quantise to its word length (Headless/InputStage.h). The S950
     * samples at 2.5 x the bandwidth (manual p. 17) in 12 bits; the S1000 at 22.05 or
     * 44.1 kHz (REC1 bandwidth 10 or 20 kHz) in 16 bits. The S1000's converter has not been
     * measured, so its take is clean 16-bit: no drive, hard clip only at full scale.
     */
    s950::headless::InputStageConfig cfg;
    cfg.enabled = true;
    if (recordModelS1000)
    {
        cfg.targetSampleRate = recordArmedWith.bandwidthHz >= 12000 ? 44100.0 : 22050.0;
        cfg.bitDepth         = 16;
        cfg.clipKnee         = 0.0;
    }
    else
    {
        cfg.targetSampleRate = juce::jlimit (7500.0, 48000.0, 2.5 * recordArmedWith.bandwidthHz);
        cfg.bitDepth         = 12;
    }

    auto sound = std::make_shared<s950::Sound>();
    int  rate  = 0;
    s950::headless::processInputStage (recorder.takeLeft().data(), frames, juce::roundToInt (recordHostRate), cfg, sound->audio, rate);
    if (recorder.stereo())
    {
        int rateR = 0;
        s950::headless::processInputStage (recorder.takeRight().data(), frames, juce::roundToInt (recordHostRate), cfg, sound->audioR, rateR);
    }
    recorder.release();

    // Every take gets its own name, so none overwrites another; the machines default to
    // one name (TONE, NEW SAMPLE) and overwrite unless renamed.
    const int number = static_cast<int> (takes.size()) + 1;
    sound->name        = ("TAKE " + juce::String (number).paddedLeft ('0', 2)).toStdString();
    sound->sourceRate  = rate;
    sound->rootPitch   = recordArmedWith.rootNote;
    sound->loopFrom    = 0;
    sound->loopTo      = static_cast<int> (sound->audio.size());
    sound->loops       = false;
    sound->fingerprint = 0x7a6b0000ULL + static_cast<unsigned long long> (number);

    Take t;
    t.name    = juce::String (sound->name);
    t.sound   = sound;
    t.encoded = encodeTakeAudio (*sound);
    takes.push_back (std::move (t));

    monitorTake (static_cast<int> (takes.size()) - 1);
}

void VirtualS950Processor::monitorTake (int index)
{
    if (index < 0 || index >= getTakeCount())
        return;

    const auto& take = takes[static_cast<size_t> (index)];

    /*
     * The MONITOR programme: the take on one keygroup across the keyboard, which is what
     * both machines play a new sample through until it is put in a programme of its own.
     * The disk stays loaded; picking one of its programmes leaves MONITOR.
     */
    auto monitor = std::make_shared<s950::Patch>();
    monitor->name             = "MONITOR";
    monitor->filterTopology   = activeModelName == "s1000" ? s950::FilterTopology::Digital18dB : s950::FilterTopology::Analog36dB;
    monitor->defaultPolyphony = activeModelName == "s1000" ? 16 : 8;

    s950::KeygroupPatch kg;
    kg.keygroupIndex = 0;
    kg.lowKey        = 0;
    kg.highKey       = 127;
    kg.velocityFrom  = 0;
    kg.velocityTo    = 127;
    kg.sound         = take.sound;
    kg.zoneFilter    = 99;
    kg.oneShot       = true;   // a recording plays through once, as a fresh sample does
    monitor->keygroups.push_back (std::move (kg));

    jsonProgramState.clear();
    selectedProgram = -1;
    monitoredTake   = index;
    patch = monitor;
    sendPatch();
    ++editRevision;
    diskGeneration.fetch_add (1, std::memory_order_relaxed);
}

void VirtualS950Processor::adoptEditedTake()
{
    // TRIM, LOOP, REV and the rest replace the keygroup's Sound with an edited copy
    // (mutateKeygroupSound). On MONITOR that copy is the take now: keep it, and encode it
    // again for the project. Compared by pointer, so this costs one encode per edit.
    if (monitoredTake < 0 || monitoredTake >= getTakeCount() || patch == nullptr || patch->keygroups.empty())
        return;
    auto& take = takes[static_cast<size_t> (monitoredTake)];
    const auto& now = patch->keygroups.front().sound;
    if (now == nullptr || now == take.sound)
        return;
    take.sound   = now;
    take.encoded = encodeTakeAudio (*now);
}

void VirtualS950Processor::saveTakes (juce::XmlElement& parent) const
{
    if (takes.empty())
        return;
    auto* node = parent.createNewChildElement ("TAKES");
    node->setAttribute ("monitor", monitoredTake);
    for (const auto& t : takes)
    {
        auto* e = node->createNewChildElement ("TAKE");
        e->setAttribute ("name",     t.name);
        e->setAttribute ("rate",     t.sound->sourceRate);
        e->setAttribute ("root",     t.sound->rootPitch);
        e->setAttribute ("frames",   static_cast<int> (t.sound->audio.size()));
        e->setAttribute ("channels", t.sound->audioR.empty() ? 1 : 2);
        e->setAttribute ("loops",      t.sound->loops);
        e->setAttribute ("alternates", t.sound->alternates);
        e->setAttribute ("loopFrom",   t.sound->loopFrom);
        e->setAttribute ("loopTo",     t.sound->loopTo);
        e->addTextElement (t.encoded);
    }
}

void VirtualS950Processor::restoreTakes (const juce::XmlElement& node)
{
    for (auto* e : node.getChildWithTagNameIterator ("TAKE"))
    {
        auto sound = std::make_shared<s950::Sound>();
        const int  frames = e->getIntAttribute ("frames");
        const bool stereo = e->getIntAttribute ("channels", 1) == 2;
        const auto encoded = e->getAllSubText().trim();
        if (frames <= 0 || ! decodeTakeAudio (encoded, frames, stereo, *sound))
            continue;
        sound->name        = e->getStringAttribute ("name").toStdString();
        sound->sourceRate  = e->getIntAttribute ("rate", 44100);
        sound->rootPitch   = e->getDoubleAttribute ("root", 60.0);
        sound->loops       = e->getBoolAttribute ("loops", false);
        sound->alternates  = e->getBoolAttribute ("alternates", false);
        sound->loopFrom    = juce::jlimit (0, frames, e->getIntAttribute ("loopFrom", 0));
        sound->loopTo      = juce::jlimit (sound->loopFrom, frames, e->getIntAttribute ("loopTo", frames));
        sound->fingerprint = 0x7a6b0000ULL + static_cast<unsigned long long> (takes.size() + 1);

        Take t;
        t.name    = e->getStringAttribute ("name");
        t.sound   = sound;
        t.encoded = encoded;
        takes.push_back (std::move (t));
    }
}

juce::String VirtualS950Processor::getPatchName() const
{
    return patch != nullptr ? juce::String (patch->name) : juce::String ("nothing loaded");
}

VirtualS950Processor::EnvelopeShape VirtualS950Processor::getEnvelope (bool filter) const
{
    EnvelopeShape shape;

    if (patch == nullptr)
        return shape;

    for (const auto& kg : patch->keygroups)
    {
        if (kg.sound == nullptr || kg.sound->audio.empty())
            continue;

        if (filter)
        {
            // A programme with no filter envelope of its own is drawn as the flat one the
            // engine gives it - no attack, no decay, full sustain - so the graph shows what
            // the trims are actually shaping. See Voice::applyTrims.
            shape.written = kg.vcfWritten;
            shape.attack  = kg.vcfWritten ? kg.vcfAttack  : 0;
            shape.decay   = kg.vcfWritten ? kg.vcfDecay   : 0;
            shape.sustain = kg.vcfWritten ? kg.vcfSustain : 99;
            shape.release = kg.vcfWritten ? kg.vcfRelease : 0;
        }
        else
        {
            shape.attack  = kg.vcaAttack;
            shape.decay   = kg.vcaDecay;
            shape.sustain = kg.vcaSustain;
            shape.release = kg.vcaRelease;
        }

        break;
    }

    return shape;
}

juce::AudioProcessorEditor* VirtualS950Processor::createEditor()
{
    return new VirtualS950Editor (*this);
}

// ------------------------------------------------------------ MESA II Virtual SCSI

void VirtualS950Processor::syncResidentBank()
{
    const int gen = diskGeneration.load (std::memory_order_relaxed);
    auto addUniqueSamples = [&] (const s950::PatchPtr& pat)
    {
        if (pat == nullptr) return;
        for (const auto& kg : pat->keygroups)
        {
            if (kg.sound == nullptr) continue;
            const std::string want = akai::sysex::trimUpper (kg.sound->name);
            bool found = false;
            for (auto& existing : residentSamples)
            {
                if (existing == kg.sound)
                {
                    found = true;
                    break;
                }
                if (existing != nullptr && akai::sysex::trimUpper (existing->name) == want)
                {
                    existing = kg.sound; // reflect trimmed/looped/stretched SoundPtr replacement
                    found = true;
                    break;
                }
            }
            if (! found)
                residentSamples.push_back (kg.sound);
        }
    };

    if (gen != lastSyncedDiskGen)
    {
        lastSyncedDiskGen = gen;
        residentPrograms.clear();
        residentSamples.clear();
        activeResidentProgram = 0;

        if (disk != nullptr)
        {
            for (const auto& e : disk->getEntries())
            {
                if (e.type != 'P') continue;
                if (auto built = disk->buildPatch (e, patch.get()))
                {
                    addUniqueSamples (built);
                    residentPrograms.push_back (built);
                }
            }
            if (selectedProgram >= 0 && selectedProgram < static_cast<int> (residentPrograms.size()))
            {
                activeResidentProgram = selectedProgram;
                if (patch != nullptr)
                    residentPrograms[static_cast<size_t> (activeResidentProgram)] = patch;
            }
        }
        else if (s1000Disk != nullptr && s1000PartIdx >= 0 && s1000PartIdx < static_cast<int> (s1000Disk->getPartitions().size()))
        {
            const auto& part = s1000Disk->getPartitions()[static_cast<size_t> (s1000PartIdx)];
            if (s1000VolIdx >= 0 && s1000VolIdx < static_cast<int> (part.volumes.size()))
            {
                const auto& vol = part.volumes[static_cast<size_t> (s1000VolIdx)];
                for (const auto& f : vol.files)
                {
                    if (f.type != 'p') continue;
                    if (auto built = s1000Disk->buildPatch (s1000PartIdx, s1000VolIdx, f))
                    {
                        if (patch != nullptr && akai::sysex::trimUpper (built->name) == akai::sysex::trimUpper (patch->name))
                        {
                            activeResidentProgram = static_cast<int> (residentPrograms.size());
                            residentPrograms.push_back (patch);
                            addUniqueSamples (patch);
                        }
                        else
                        {
                            addUniqueSamples (built);
                            residentPrograms.push_back (built);
                        }
                    }
                }
            }
        }

        if (residentPrograms.empty() && patch != nullptr)
        {
            residentPrograms.push_back (patch);
            activeResidentProgram = 0;
            addUniqueSamples (patch);
        }

        for (const auto& t : takes)
        {
            if (t.sound == nullptr) continue;
            bool seen = false;
            for (const auto& s : residentSamples)
                if (s == t.sound) { seen = true; break; }
            if (! seen) residentSamples.push_back (t.sound);
        }
        lastSyncedPatchPtr = patch.get();
        return;
    }

    if (patch.get() != lastSyncedPatchPtr)
    {
        if (residentPrograms.empty() && patch != nullptr)
        {
            residentPrograms.push_back (patch);
            activeResidentProgram = 0;
        }
        else if (patch != nullptr && activeResidentProgram >= 0 && activeResidentProgram < static_cast<int> (residentPrograms.size()))
        {
            residentPrograms[static_cast<size_t> (activeResidentProgram)] = patch;
        }
        addUniqueSamples (patch);
        for (const auto& t : takes)
        {
            if (t.sound == nullptr) continue;
            bool seen = false;
            for (const auto& s : residentSamples)
                if (s == t.sound) { seen = true; break; }
            if (! seen) residentSamples.push_back (t.sound);
        }
        lastSyncedPatchPtr = patch.get();
    }
}

void VirtualS950Processor::handleMesaScsiRequest (mesa::scsi::Opcode op, const uint8_t* data, size_t len, std::vector<uint8_t>& reply)
{
    reply.clear();
    syncResidentBank();

    auto writeJsonReply = [&] (const juce::var& v)
    {
        const auto txt = juce::JSON::toString (v, true);
        const auto* utf = txt.toRawUTF8();
        const size_t n  = std::strlen (utf);
        reply.assign (reinterpret_cast<const uint8_t*> (utf), reinterpret_cast<const uint8_t*> (utf) + n);
    };

    switch (op)
    {
        case mesa::scsi::Opcode::Ping:
        {
            juce::DynamicObject::Ptr obj = new juce::DynamicObject();
            obj->setProperty ("scsiId",         mesaScsiServer.getScsiId());
            obj->setProperty ("model",          activeModelName);
            obj->setProperty ("wrapper",        juce::AudioProcessor::getWrapperTypeDescription (wrapperType));
            obj->setProperty ("programName",    getPatchName());
            obj->setProperty ("editRevision",   editRevision);
            obj->setProperty ("diskGeneration", getDiskGeneration());
            obj->setProperty ("activeVoices",   getActiveVoices());
            writeJsonReply (juce::var (obj.get()));
            return;
        }

        case mesa::scsi::Opcode::SysEx:
        {
            akai::sysex::SamplerState st;
            st.patch            = &patch;
            st.programs         = &residentPrograms;
            st.activeProgramIdx = activeResidentProgram;
            st.samples          = &residentSamples;
            st.exclusiveChannel = sysexExChannel.load (std::memory_order_relaxed);
            st.midiBaseChannel  = midiBaseChannel.load (std::memory_order_relaxed);
            st.midiOmni         = midiOmni.load (std::memory_order_relaxed);
            st.masterTuneCents  = masterTuneCents.load (std::memory_order_relaxed);
            st.masterTranspose  = masterTransposeSt.load (std::memory_order_relaxed);
            st.bendRange        = bendRangeParameter != nullptr ? static_cast<int> (std::lround (bendRangeParameter->load())) : 2;
            for (const auto& pr : residentPrograms)
                if (pr != nullptr) st.programNames.push_back (pr->name);

            const int tuneBefore      = st.masterTuneCents;
            const int transposeBefore = st.masterTranspose;
            const int bendBefore      = st.bendRange;

            akai::sysex::handleMessage (data, len, st, reply);

            if (st.programDeleted && residentPrograms.size() > 1
                && st.deletedProgramIdx >= 0 && st.deletedProgramIdx < static_cast<int> (residentPrograms.size()))
            {
                residentPrograms.erase (residentPrograms.begin() + st.deletedProgramIdx);
                activeResidentProgram = juce::jlimit (0, static_cast<int> (residentPrograms.size()) - 1, activeResidentProgram);
                patch = residentPrograms[static_cast<size_t> (activeResidentProgram)];
                st.patchMutated = true;
            }

            sysexExChannel.store (st.exclusiveChannel, std::memory_order_relaxed);
            midiBaseChannel.store (st.midiBaseChannel, std::memory_order_relaxed);
            midiOmni.store (st.midiOmni, std::memory_order_relaxed);
            if (st.masterTuneCents != tuneBefore)
                setMasterTuneCents (st.masterTuneCents);
            if (st.masterTranspose != transposeBefore)
                setMasterTranspose (st.masterTranspose);
            if (st.bendRange != bendBefore)
                if (auto* param = parameters.getParameter ("bend_range"))
                    param->setValueNotifyingHost (param->convertTo0to1 (static_cast<float> (juce::jlimit (0, 12, st.bendRange))));

            if (st.patchMutated)
            {
                lastSyncedPatchPtr = patch.get();
                if (patch != nullptr)
                    s1000Polyphony.store (juce::jlimit (1, 16, patch->defaultPolyphony), std::memory_order_relaxed);
                sendPatch();
                ++editRevision;
            }
            return;
        }

        case mesa::scsi::Opcode::ShortMidi:
        {
            if (len >= 1 && len <= 3 && data != nullptr)
            {
                const int w = extMidiWrite.load (std::memory_order_relaxed);
                const int next = (w + 1) % ExtMidiQueueSize;
                if (next != extMidiRead.load (std::memory_order_acquire))
                {
                    std::memcpy (extMidiQueue[w].data, data, len);
                    extMidiQueue[w].len = static_cast<uint16_t> (len);
                    extMidiWrite.store (next, std::memory_order_release);
                }
            }
            reply = { 0x00 };
            return;
        }

        case mesa::scsi::Opcode::GetSnapshot:
        {
            juce::DynamicObject::Ptr root = new juce::DynamicObject();
            root->setProperty ("scsiId",         mesaScsiServer.getScsiId());
            root->setProperty ("model",          activeModelName);
            root->setProperty ("wrapper",        juce::AudioProcessor::getWrapperTypeDescription (wrapperType));
            root->setProperty ("editRevision",   editRevision);
            root->setProperty ("diskGeneration", getDiskGeneration());
            root->setProperty ("activeVoices",   getActiveVoices());
            root->setProperty ("activeProgram",  activeResidentProgram);
            root->setProperty ("midiChannel",    midiBaseChannel.load (std::memory_order_relaxed));
            root->setProperty ("midiOmni",       midiOmni.load (std::memory_order_relaxed));
            root->setProperty ("masterTune",     masterTuneCents.load (std::memory_order_relaxed));
            root->setProperty ("masterTranspose",masterTransposeSt.load (std::memory_order_relaxed));
            root->setProperty ("bendRange",      bendRangeParameter != nullptr ? static_cast<int> (std::lround (bendRangeParameter->load())) : 2);
            root->setProperty ("recordState",    static_cast<int> (getRecordState()));
            root->setProperty ("recordProgress", static_cast<double> (getRecordProgress()));

            uint64_t usedBytes = 0;
            for (const auto& s : residentSamples)
                if (s != nullptr) usedBytes += (s->audio.size() + s->audioR.size()) * 2ULL;
            const int totalKb = (activeModelName == "s1000") ? 32768 : 2250;
            const int usedKb  = static_cast<int> ((usedBytes + 1023ULL) / 1024ULL);
            root->setProperty ("totalRamKb", totalKb);
            root->setProperty ("freeRamKb",  std::max (0, totalKb - usedKb));

            juce::Array<juce::var> progsArr;
            for (size_t i = 0; i < residentPrograms.size(); ++i)
            {
                const auto& pr = residentPrograms[i];
                if (pr == nullptr) continue;
                juce::DynamicObject::Ptr po = new juce::DynamicObject();
                po->setProperty ("name",      juce::String (pr->name));
                po->setProperty ("progNum",   static_cast<int> (i + 1));
                po->setProperty ("polyphony", pr->defaultPolyphony);
                po->setProperty ("posXfade",  pr->positionalCrossfade);
                po->setProperty ("keygroups", static_cast<int> (pr->keygroups.size()));
                progsArr.add (juce::var (po.get()));
            }
            root->setProperty ("programs", progsArr);

            juce::Array<juce::var> kgsArr;
            if (patch != nullptr)
            {
                for (size_t i = 0; i < patch->keygroups.size(); ++i)
                {
                    const auto& kg = patch->keygroups[i];
                    const auto act = getKeygroupActivity (static_cast<int> (i));
                    const int semi = static_cast<int> (std::floor (kg.zoneTranspose));
                    const int cent = static_cast<int> (std::lround ((kg.zoneTranspose - semi) * 100.0));
                    juce::DynamicObject::Ptr ko = new juce::DynamicObject();
                    ko->setProperty ("lowKey",       kg.lowKey);
                    ko->setProperty ("highKey",      kg.highKey);
                    ko->setProperty ("velLo",        kg.velocityFrom);
                    ko->setProperty ("velHi",        kg.velocityTo);
                    ko->setProperty ("sample",       kg.sound != nullptr ? juce::String (kg.sound->name) : juce::String());
                    ko->setProperty ("semi",         semi);
                    ko->setProperty ("cent",         cent);
                    ko->setProperty ("tuneFrac256",  static_cast<int> (std::lround ((kg.zoneTranspose - semi) * 256.0)));
                    ko->setProperty ("filter",       kg.zoneFilter);
                    ko->setProperty ("keyToFilter",  kg.keyToFilter);
                    ko->setProperty ("velToFilter",  kg.velToFilter);
                    ko->setProperty ("vcfAmount",    kg.vcfAmount);
                    ko->setProperty ("env2ToPitch",  kg.env2ToPitch);
                    ko->setProperty ("vcaA",         kg.vcaAttack);
                    ko->setProperty ("vcaD",         kg.vcaDecay);
                    ko->setProperty ("vcaS",         kg.vcaSustain);
                    ko->setProperty ("vcaR",         kg.vcaRelease);
                    ko->setProperty ("velToA",       kg.velToAttack);
                    ko->setProperty ("velToR",       kg.velToRelease);
                    ko->setProperty ("velRelOn",     kg.velocityReleaseOn);
                    ko->setProperty ("vcfA",         kg.vcfAttack);
                    ko->setProperty ("vcfD",         kg.vcfDecay);
                    ko->setProperty ("vcfS",         kg.vcfSustain);
                    ko->setProperty ("vcfR",         kg.vcfRelease);
                    ko->setProperty ("lfo1Rate",     kg.lfoRate);
                    ko->setProperty ("lfo1Depth",    kg.lfoDepth);
                    ko->setProperty ("lfo1Delay",    kg.lfoDelay);
                    ko->setProperty ("lfo1Mw",       kg.lfoModwheelDepth);
                    ko->setProperty ("lfo1Press",    kg.lfoAftertouchDepth);
                    ko->setProperty ("lfo1Desync",   kg.lfoDesync);
                    ko->setProperty ("lfo2Rate",     kg.panLfoRate);
                    ko->setProperty ("lfo2Depth",    kg.panLfoDepth);
                    ko->setProperty ("lfo2Delay",    kg.panLfoDelay);
                    ko->setProperty ("loudness",     kg.zoneLoudness);
                    ko->setProperty ("velToLoud",    kg.velToLoudness);
                    ko->setProperty ("pan",          kg.usePan ? static_cast<int> (std::lround (kg.pan * 50.0f)) : 0);
                    ko->setProperty ("oneShot",      kg.oneShot);
                    ko->setProperty ("constPitch",   kg.constantPitch);
                    ko->setProperty ("outputPort",   kg.outputPort);
                    ko->setProperty ("velXfade",     kg.velocityCrossfade);
                    ko->setProperty ("chokeGroup",   kg.chokeGroup);
                    ko->setProperty ("sounding",     act.sounding);
                    ko->setProperty ("lastNote",     act.lastNote);
                    kgsArr.add (juce::var (ko.get()));
                }
            }
            root->setProperty ("keygroups", kgsArr);

            juce::Array<juce::var> sampsArr;
            for (const auto& s : residentSamples)
            {
                if (s == nullptr) continue;
                bool used = false;
                if (patch != nullptr)
                    for (const auto& kg : patch->keygroups)
                        if (kg.sound == s || (kg.sound != nullptr && akai::sysex::trimUpper (kg.sound->name) == akai::sysex::trimUpper (s->name)))
                        { used = true; break; }
                juce::DynamicObject::Ptr so = new juce::DynamicObject();
                so->setProperty ("name",       juce::String (s->name));
                so->setProperty ("frames",     static_cast<int> (s->audio.size()));
                so->setProperty ("channels",   s->audioR.empty() ? 1 : 2);
                so->setProperty ("rate",       s->sourceRate);
                so->setProperty ("rootPitch",  s->rootPitch);
                so->setProperty ("playFrom",   s->playFrom);
                so->setProperty ("playTo",     s->playEnd());
                so->setProperty ("loops",      s->loops);
                so->setProperty ("alternates", s->alternates);
                so->setProperty ("loopFrom",   s->loopFrom);
                so->setProperty ("loopTo",     s->loopTo);
                so->setProperty ("used",       used);
                sampsArr.add (juce::var (so.get()));
            }
            root->setProperty ("samples", sampsArr);

            juce::DynamicObject::Ptr diskObj = new juce::DynamicObject();
            diskObj->setProperty ("path", diskPath);
            if (s1000Disk != nullptr)
            {
                diskObj->setProperty ("mounted",    true);
                diskObj->setProperty ("kind",       s1000Disk->getMediaKind() == s1000::Disk::MediaKind::HardDiskOrIso ? "SCSI" : "FLOPPY");
                diskObj->setProperty ("activePart", s1000PartIdx);
                diskObj->setProperty ("activeVol",  s1000VolIdx);
                juce::Array<juce::var> partsArr;
                for (const auto& part : s1000Disk->getPartitions())
                {
                    juce::DynamicObject::Ptr pObj = new juce::DynamicObject();
                    pObj->setProperty ("letter", juce::String::charToString (part.letter));
                    pObj->setProperty ("blocks", part.blockCount);
                    juce::Array<juce::var> volsArr;
                    for (const auto& vol : part.volumes)
                    {
                        juce::DynamicObject::Ptr vObj = new juce::DynamicObject();
                        vObj->setProperty ("name", juce::String (vol.name));
                        juce::Array<juce::var> filesArr;
                        for (const auto& f : vol.files)
                        {
                            juce::DynamicObject::Ptr fObj = new juce::DynamicObject();
                            fObj->setProperty ("name",  juce::String (f.name));
                            fObj->setProperty ("type",  juce::String::charToString (f.type));
                            fObj->setProperty ("bytes", f.length);
                            filesArr.add (juce::var (fObj.get()));
                        }
                        vObj->setProperty ("files", filesArr);
                        volsArr.add (juce::var (vObj.get()));
                    }
                    pObj->setProperty ("volumes", volsArr);
                    partsArr.add (juce::var (pObj.get()));
                }
                diskObj->setProperty ("partitions", partsArr);
            }
            else if (disk != nullptr)
            {
                diskObj->setProperty ("mounted",    true);
                diskObj->setProperty ("kind",       "FLOPPY");
                diskObj->setProperty ("activePart", 0);
                diskObj->setProperty ("activeVol",  0);
                juce::Array<juce::var> filesArr;
                for (const auto& e : disk->getEntries())
                {
                    juce::DynamicObject::Ptr fObj = new juce::DynamicObject();
                    fObj->setProperty ("name",  juce::String (e.name));
                    fObj->setProperty ("type",  e.type == 'P' ? "p" : "s");
                    fObj->setProperty ("bytes", e.length);
                    filesArr.add (juce::var (fObj.get()));
                }
                juce::DynamicObject::Ptr vObj = new juce::DynamicObject();
                vObj->setProperty ("name",  juce::String (disk->getName()));
                vObj->setProperty ("files", filesArr);
                juce::Array<juce::var> volsArr; volsArr.add (juce::var (vObj.get()));
                juce::DynamicObject::Ptr pObj = new juce::DynamicObject();
                pObj->setProperty ("letter",  "A");
                pObj->setProperty ("blocks",  800);
                pObj->setProperty ("volumes", volsArr);
                juce::Array<juce::var> partsArr; partsArr.add (juce::var (pObj.get()));
                diskObj->setProperty ("partitions", partsArr);
            }
            else
            {
                diskObj->setProperty ("mounted", false);
            }
            root->setProperty ("disk", juce::var (diskObj.get()));
            writeJsonReply (juce::var (root.get()));
            return;
        }

        case mesa::scsi::Opcode::GetSamplePcm:
        {
            if (len < 2 || data == nullptr) return;
            const uint16_t idx = akai::sysex::rdLe16 (data);
            if (idx >= residentSamples.size() || residentSamples[idx] == nullptr) return;
            const auto& s = *residentSamples[idx];

            const uint32_t frames   = static_cast<uint32_t> (s.audio.size());
            const bool     stereo   = ! s.audioR.empty() && s.audioR.size() == s.audio.size();
            const uint16_t channels = stereo ? 2u : 1u;
            const uint32_t rate     = static_cast<uint32_t> (std::max (4000, s.sourceRate));
            const double   rootP    = s.rootPitch;
            const uint32_t pFrom    = static_cast<uint32_t> (std::max (0, s.playFrom));
            const uint32_t pTo      = static_cast<uint32_t> (std::max (0, s.playEnd()));
            const uint32_t lFrom    = static_cast<uint32_t> (std::max (0, s.loopFrom));
            const uint32_t lTo      = static_cast<uint32_t> (std::max (0, s.loopTo));
            const uint8_t  flags    = static_cast<uint8_t> ((s.loops ? 1u : 0u) | (s.alternates ? 2u : 0u));

            // 56-byte fixed header + planar int16 LE channels
            reply.assign (56u + static_cast<size_t> (frames) * channels * 2u, 0);
            akai::sysex::wrLe32 (reply.data() + 0,  frames);
            akai::sysex::wrLe16 (reply.data() + 4,  channels);
            akai::sysex::wrLe16 (reply.data() + 6,  idx);
            akai::sysex::wrLe32 (reply.data() + 8,  rate);
            std::memcpy (reply.data() + 12, &rootP, 8);
            akai::sysex::wrLe32 (reply.data() + 20, pFrom);
            akai::sysex::wrLe32 (reply.data() + 24, pTo);
            akai::sysex::wrLe32 (reply.data() + 28, lFrom);
            akai::sysex::wrLe32 (reply.data() + 32, lTo);
            reply[36] = flags;
            std::memset (reply.data() + 40, 0, 16);
            std::memcpy (reply.data() + 40, s.name.data(), std::min<size_t> (15, s.name.size()));

            auto encodeCh = [&] (const std::vector<float>& ch, size_t byteOff)
            {
                for (uint32_t i = 0; i < frames; ++i)
                {
                    const float v = std::max (-1.0f, std::min (1.0f, ch[i]));
                    const int16_t w = static_cast<int16_t> (std::lround (v * 32767.0f));
                    akai::sysex::wrLe16 (reply.data() + byteOff + i * 2u, static_cast<uint16_t> (w));
                }
            };
            encodeCh (s.audio, 56u);
            if (stereo)
                encodeCh (s.audioR, 56u + static_cast<size_t> (frames) * 2u);
            return;
        }

        case mesa::scsi::Opcode::PutSamplePcm:
        {
            if (len < 56 || data == nullptr) { reply = { 1 }; return; }
            const uint32_t frames   = akai::sysex::rdLe32 (data + 0);
            const uint16_t channels = akai::sysex::rdLe16 (data + 4);
            const uint16_t idx      = akai::sysex::rdLe16 (data + 6);
            const uint32_t rate     = akai::sysex::rdLe32 (data + 8);
            double rootP = 60.0;
            std::memcpy (&rootP, data + 12, 8);
            const uint32_t pFrom    = akai::sysex::rdLe32 (data + 20);
            const uint32_t pTo      = akai::sysex::rdLe32 (data + 24);
            const uint32_t lFrom    = akai::sysex::rdLe32 (data + 28);
            const uint32_t lTo      = akai::sysex::rdLe32 (data + 32);
            const uint8_t  flags    = data[36];
            char rawName[17] {};
            std::memcpy (rawName, data + 40, 16);

            if (channels < 1 || channels > 2 || frames > 48000u * 120u
                || len < 56u + static_cast<size_t> (frames) * channels * 2u)
            {
                reply = { 1 };
                return;
            }

            auto snd = std::make_shared<s950::Sound>();
            snd->name       = std::string (rawName);
            if (snd->name.empty()) snd->name = "SAMPLE";
            snd->sourceRate = static_cast<int> (std::max (4000u, std::min (96000u, rate)));
            snd->rootPitch  = std::max (0.0, std::min (127.0, rootP));
            snd->playFrom   = static_cast<int> (std::min (pFrom, frames));
            snd->playTo     = (pTo == 0 || pTo >= frames) ? 0 : static_cast<int> (pTo);
            snd->loopFrom   = static_cast<int> (std::min (lFrom, frames));
            snd->loopTo     = static_cast<int> (std::min (lTo, frames));
            snd->loops      = (flags & 1u) != 0u;
            snd->alternates = (flags & 2u) != 0u;
            snd->fingerprint = static_cast<unsigned long long> (juce::Time::getHighResolutionTicks());

            snd->audio.resize (frames);
            for (uint32_t i = 0; i < frames; ++i)
                snd->audio[i] = static_cast<float> (static_cast<int16_t> (akai::sysex::rdLe16 (data + 56u + i * 2u))) / 32768.0f;
            if (channels == 2)
            {
                const size_t rOff = 56u + static_cast<size_t> (frames) * 2u;
                snd->audioR.resize (frames);
                for (uint32_t i = 0; i < frames; ++i)
                    snd->audioR[i] = static_cast<float> (static_cast<int16_t> (akai::sysex::rdLe16 (data + rOff + i * 2u))) / 32768.0f;
            }

            s950::SoundPtr oldSnd;
            if (idx < residentSamples.size())
            {
                oldSnd = residentSamples[idx];
                residentSamples[idx] = snd;
            }
            else
            {
                int match = -1;
                for (size_t i = 0; i < residentSamples.size(); ++i)
                    if (residentSamples[i] != nullptr && akai::sysex::trimUpper (residentSamples[i]->name) == akai::sysex::trimUpper (snd->name))
                    { match = static_cast<int> (i); break; }
                if (match >= 0)
                {
                    oldSnd = residentSamples[static_cast<size_t> (match)];
                    residentSamples[static_cast<size_t> (match)] = snd;
                }
                else
                {
                    residentSamples.push_back (snd);
                }
            }

            auto rebind = [&] (s950::PatchPtr& patPtr)
            {
                if (patPtr == nullptr) return;
                bool hit = false;
                for (const auto& kg : patPtr->keygroups)
                    if (kg.sound == oldSnd || (kg.sound != nullptr && akai::sysex::trimUpper (kg.sound->name) == akai::sysex::trimUpper (snd->name)))
                    { hit = true; break; }
                if (! hit) return;
                auto copy = std::make_shared<s950::Patch> (*patPtr);
                for (auto& kg : copy->keygroups)
                    if (kg.sound == oldSnd || (kg.sound != nullptr && akai::sysex::trimUpper (kg.sound->name) == akai::sysex::trimUpper (snd->name)))
                        kg.sound = snd;
                patPtr = copy;
            };
            for (auto& pr : residentPrograms) rebind (pr);
            rebind (patch);
            lastSyncedPatchPtr = patch.get();
            sendPatch();
            ++editRevision;
            reply = { 0 };
            return;
        }

        case mesa::scsi::Opcode::SamplerAction:
        {
            const auto cmdText = juce::String::fromUTF8 (reinterpret_cast<const char*> (data), static_cast<int> (len));
            const auto parsed  = juce::JSON::parse (cmdText);
            auto* obj          = parsed.getDynamicObject();
            juce::DynamicObject::Ptr res = new juce::DynamicObject();
            if (obj == nullptr)
            {
                res->setProperty ("ok", false);
                writeJsonReply (juce::var (res.get()));
                return;
            }

            const juce::String action = obj->getProperty ("action").toString();
            bool ok = false;
            juce::String err;

            if (action == "select_program")
            {
                const int idx = static_cast<int> (obj->getProperty ("index"));
                if (idx >= 0 && idx < static_cast<int> (residentPrograms.size()) && residentPrograms[static_cast<size_t> (idx)] != nullptr)
                {
                    activeResidentProgram = idx;
                    if (disk != nullptr && idx < programNames.size())
                        selectedProgram = idx;
                    patch = residentPrograms[static_cast<size_t> (idx)];
                    lastSyncedPatchPtr = patch.get();
                    sendPatch();
                    ++editRevision;
                    ok = true;
                }
            }
            else if (action == "new_program")
            {
                auto fresh = std::make_shared<s950::Patch>();
                const juce::String nm = obj->getProperty ("name").toString().trim().toUpperCase().substring (0, 12);
                fresh->name = nm.isEmpty() ? "NEW PROGRAM" : nm.toStdString();
                fresh->defaultPolyphony = (activeModelName == "s1000") ? 16 : 8;
                fresh->filterTopology   = (activeModelName == "s1000") ? s950::FilterTopology::Digital18dB : s950::FilterTopology::Analog36dB;
                s950::KeygroupPatch kg;
                kg.keygroupIndex = 0;
                kg.lowKey        = 24;
                kg.highKey       = 127;
                kg.zoneFilter    = 99;
                if (! residentSamples.empty())
                    kg.sound = residentSamples[0];
                fresh->keygroups.push_back (std::move (kg));
                residentPrograms.push_back (fresh);
                activeResidentProgram = static_cast<int> (residentPrograms.size()) - 1;
                patch = fresh;
                lastSyncedPatchPtr = patch.get();
                sendPatch();
                ++editRevision;
                ok = true;
            }
            else if (action == "duplicate_program")
            {
                const int idx = juce::jlimit (0, std::max (0, static_cast<int> (residentPrograms.size()) - 1),
                                              static_cast<int> (obj->getProperty ("index")));
                if (idx < static_cast<int> (residentPrograms.size()) && residentPrograms[static_cast<size_t> (idx)] != nullptr)
                {
                    auto copy = std::make_shared<s950::Patch> (*residentPrograms[static_cast<size_t> (idx)]);
                    const juce::String nm = obj->getProperty ("name").toString().trim().toUpperCase().substring (0, 12);
                    copy->name = nm.isNotEmpty() ? nm.toStdString() : (copy->name.substr (0, 9) + " CP");
                    residentPrograms.push_back (copy);
                    activeResidentProgram = static_cast<int> (residentPrograms.size()) - 1;
                    patch = copy;
                    lastSyncedPatchPtr = patch.get();
                    sendPatch();
                    ++editRevision;
                    ok = true;
                }
            }
            else if (action == "rename_program")
            {
                const int idx = juce::jlimit (0, std::max (0, static_cast<int> (residentPrograms.size()) - 1),
                                              static_cast<int> (obj->getProperty ("index")));
                const juce::String nm = obj->getProperty ("name").toString().trim().toUpperCase().substring (0, 12);
                if (! nm.isEmpty() && idx < static_cast<int> (residentPrograms.size()) && residentPrograms[static_cast<size_t> (idx)] != nullptr)
                {
                    auto copy = std::make_shared<s950::Patch> (*residentPrograms[static_cast<size_t> (idx)]);
                    copy->name = nm.toStdString();
                    residentPrograms[static_cast<size_t> (idx)] = copy;
                    if (idx == activeResidentProgram)
                    {
                        patch = copy;
                        lastSyncedPatchPtr = patch.get();
                        sendPatch();
                    }
                    ++editRevision;
                    ok = true;
                }
            }
            else if (action == "set_loop")
            {
                const int idx = static_cast<int> (obj->getProperty ("sample"));
                if (idx >= 0 && idx < static_cast<int> (residentSamples.size()) && residentSamples[static_cast<size_t> (idx)] != nullptr)
                {
                    const auto old = residentSamples[static_cast<size_t> (idx)];
                    auto snd = std::make_shared<s950::Sound> (*old);
                    const int total = static_cast<int> (snd->audio.size());
                    snd->loopFrom   = juce::jlimit (0, total, static_cast<int> (obj->getProperty ("from")));
                    snd->loopTo     = juce::jlimit (snd->loopFrom, total, static_cast<int> (obj->getProperty ("to")));
                    snd->loops      = static_cast<bool> (obj->getProperty ("loops"));
                    snd->alternates = static_cast<bool> (obj->getProperty ("alternates"));
                    snd->fingerprint = static_cast<unsigned long long> (juce::Time::getHighResolutionTicks());
                    residentSamples[static_cast<size_t> (idx)] = snd;

                    auto rebind = [&] (s950::PatchPtr& target)
                    {
                        if (target == nullptr) return;
                        auto copy = std::make_shared<s950::Patch> (*target);
                        bool hit = false;
                        for (auto& kg : copy->keygroups)
                            if (kg.sound == old) { kg.sound = snd; hit = true; }
                        if (hit) target = copy;
                    };
                    for (auto& pr : residentPrograms) rebind (pr);
                    rebind (patch);
                    lastSyncedPatchPtr = patch.get();
                    sendPatch();
                    ++editRevision;
                    ok = true;
                }
            }
            else if (action == "duplicate_keygroup")
            {
                if (patch != nullptr && ! patch->keygroups.empty() && patch->keygroups.size() < 99)
                {
                    const int idx = juce::jlimit (0, static_cast<int> (patch->keygroups.size()) - 1,
                                                  static_cast<int> (obj->getProperty ("index")));
                    auto copy = std::make_shared<s950::Patch> (*patch);
                    auto dup  = copy->keygroups[static_cast<size_t> (idx)];
                    dup.keygroupIndex = static_cast<int> (copy->keygroups.size());
                    copy->keygroups.push_back (std::move (dup));
                    patch = copy;
                    if (activeResidentProgram >= 0 && activeResidentProgram < static_cast<int> (residentPrograms.size()))
                        residentPrograms[static_cast<size_t> (activeResidentProgram)] = patch;
                    lastSyncedPatchPtr = patch.get();
                    sendPatch();
                    ++editRevision;
                    ok = true;
                }
            }
            else if (action == "load_disk_image")
            {
                const juce::File f (obj->getProperty ("path").toString());
                if (f.existsAsFile())
                {
                    const auto ext = f.getFileExtension().toLowerCase();
                    if (ext == ".json")     ok = loadJsonFile (f, err);
                    else if (ext == ".wav") ok = importWavFile (f, err);
                    else if (ext == ".iso" || ext == ".hda" || ext == ".bin")
                        ok = loadS1000Disk (f, err);
                    else
                        ok = loadS1000Disk (f, err) || loadDisk (f, err);
                    syncResidentBank();
                }
                else
                {
                    err = "File not found";
                }
            }
            else if (action == "load_disk_item")
            {
                const int pIdx = static_cast<int> (obj->getProperty ("part"));
                const int vIdx = static_cast<int> (obj->getProperty ("vol"));
                const std::string itemName = akai::sysex::trimUpper (obj->getProperty ("name").toString().toStdString());
                const juce::String itemType = obj->getProperty ("type").toString();

                if (s1000Disk != nullptr && pIdx >= 0 && pIdx < static_cast<int> (s1000Disk->getPartitions().size()))
                {
                    const auto& part = s1000Disk->getPartitions()[static_cast<size_t> (pIdx)];
                    if (vIdx >= 0 && vIdx < static_cast<int> (part.volumes.size()))
                    {
                        s1000PartIdx = pIdx;
                        s1000VolIdx  = vIdx;
                        const auto& vol = part.volumes[static_cast<size_t> (vIdx)];
                        for (const auto& fe : vol.files)
                        {
                            if (akai::sysex::trimUpper (fe.name) != itemName) continue;
                            if (itemType == "p" && fe.type == 'p')
                            {
                                if (auto built = s1000Disk->buildPatch (pIdx, vIdx, fe))
                                {
                                    for (const auto& kg : built->keygroups)
                                    {
                                        if (kg.sound == nullptr) continue;
                                        bool seen = false;
                                        for (const auto& s : residentSamples)
                                            if (s != nullptr && akai::sysex::trimUpper (s->name) == akai::sysex::trimUpper (kg.sound->name))
                                            { seen = true; break; }
                                        if (! seen) residentSamples.push_back (kg.sound);
                                    }
                                    residentPrograms.push_back (built);
                                    activeResidentProgram = static_cast<int> (residentPrograms.size()) - 1;
                                    patch = built;
                                    lastSyncedPatchPtr = patch.get();
                                    sendPatch();
                                    ++editRevision;
                                    ok = true;
                                    break;
                                }
                            }
                            else if (itemType == "s" && fe.type == 's')
                            {
                                const auto words = s1000Disk->sampleWords16 (pIdx, fe);
                                if (! words.empty())
                                {
                                    auto s = std::make_shared<s950::Sound>();
                                    s->name       = fe.name;
                                    s->sourceRate = fe.sampleHeader.valid ? fe.sampleHeader.sampleRate : 44100;
                                    s->rootPitch  = fe.sampleHeader.valid ? static_cast<double> (fe.sampleHeader.rootPitch) : 60.0;
                                    s->audio.resize (words.size());
                                    for (size_t i = 0; i < words.size(); ++i)
                                        s->audio[i] = static_cast<float> (words[i]) / 32768.0f;
                                    if (fe.sampleHeader.valid && fe.sampleHeader.activeLoops > 0 && fe.sampleHeader.playType <= 1)
                                    {
                                        const auto& lp = fe.sampleHeader.loops[static_cast<size_t> (fe.sampleHeader.firstLoop)];
                                        if (lp.length > 0 && lp.loopAt <= s->audio.size())
                                        {
                                            s->loops    = true;
                                            s->loopTo   = static_cast<int> (lp.loopAt);
                                            s->loopFrom = std::max (0, s->loopTo - static_cast<int> (lp.length));
                                        }
                                    }
                                    residentSamples.push_back (s);
                                    ++editRevision;
                                    ok = true;
                                    break;
                                }
                            }
                        }
                    }
                }
            }
            else if (action == "save_program_json")
            {
                const juce::File f (obj->getProperty ("path").toString());
                ok = saveJsonFile (f, err);
            }
            else if (action == "set_model")
            {
                setActiveModelName (obj->getProperty ("model").toString());
                ok = true;
            }
            else if (action == "arm_record")
            {
                recordSetup.bandwidthHz = static_cast<int> (obj->getProperty ("rate")) >= 30000 ? 20000 : 10000;
                recordSetup.stereo      = static_cast<bool> (obj->getProperty ("stereo"));
                recordSetup.seconds     = juce::jlimit (0.25, kMaxRecordSeconds, static_cast<double> (obj->getProperty ("seconds")));
                recordSetup.fromOutput  = static_cast<bool> (obj->getProperty ("resample"));
                recordSetup.start       = s950::Recorder::AtOnce;
                err = armRecording();
                ok  = err.isEmpty();
            }
            else if (action == "stop_record")
            {
                stopRecording();
                ok = true;
            }

            res->setProperty ("ok", ok);
            if (err.isNotEmpty()) res->setProperty ("error", err);
            writeJsonReply (juce::var (res.get()));
            return;
        }
    }
}

void VirtualS950Processor::launchMesaCompanion()
{
    if (! mesaScsiServer.isRunning())
        mesaScsiServer.start (juce::AudioProcessor::getWrapperTypeDescription (wrapperType), this);

    const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    // Walk up from Contents/MacOS/Atlantis to find sibling MESA.app in build tree or /Applications
    const juce::File bundleDir = exe.getParentDirectory().getParentDirectory().getParentDirectory();
    const juce::File candidates[] = {
        bundleDir.getSiblingFile ("Atlantis Editor.app"),
        bundleDir.getParentDirectory().getSiblingFile ("AtlantisMESA_artefacts").getChildFile ("Release").getChildFile ("Atlantis Editor.app"),
        bundleDir.getParentDirectory().getSiblingFile ("AtlantisMESA_artefacts").getChildFile ("Debug").getChildFile ("Atlantis Editor.app"),
        bundleDir.getParentDirectory().getParentDirectory().getChildFile ("AtlantisMESA_artefacts").getChildFile ("Release").getChildFile ("Atlantis Editor.app"),
        // The build tree: build/VirtualS950_artefacts/<config>/Standalone/Atlantis.app
        bundleDir.getParentDirectory().getParentDirectory().getParentDirectory().getParentDirectory()
                 .getChildFile ("AtlantisMESA_artefacts").getChildFile ("Release").getChildFile ("Atlantis Editor.app"),
        juce::File ("/Applications/Atlantis Editor.app")
    };

    for (const auto& app : candidates)
    {
        const auto bin = app.getChildFile ("Contents/MacOS/Atlantis Editor");
        if (bin.existsAsFile())
        {
            juce::ChildProcess proc;
            juce::StringArray args { "/usr/bin/open", "-a", app.getFullPathName(), "--args",
                                     "--scsi-port", juce::String (mesaScsiServer.getPort()) };
            proc.start (args);
            return;
        }
    }
}

// -------------------------------------------------------------------------- the hook

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VirtualS950Processor();
}
