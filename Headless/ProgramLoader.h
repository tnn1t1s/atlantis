#pragma once

#include "InputStage.h"
#include "MiniJson.h"
#include "TimeStretch.h"
#include "WavIO.h"

#include "../Plugin/Source/S950/Engine.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace s950::headless
{
    struct MemorySampleView
    {
        const float* data       = nullptr;
        int          length     = 0;
        int          sampleRate = 44100;
    };

    struct LoadedProgram
    {
        s950::PatchPtr patch;
        std::string    schemaVersion = "1.0.0";
        std::string    model         = "s950";
        bool           isV2          = false;

        double sampleRate       = 44100.0;
        bool   hasGain          = false;
        double gain             = 0.7;
        bool   hasBendRange     = false;
        double bendRange        = 2.0;
        double masterTuneCents  = 0.0;

        int    dacMode          = 0;     // 0 = linear, 1 = zoh
        int    dacOversample    = 2;
        float  filterSaturation = 0.0f;
        float  outputDrive      = 0.0f;

        bool   hasVoiceLimit    = false;
        int    voiceLimit       = s950::Engine::Polyphony;

        bool   hasGlide         = false;
        bool   glideEnabled     = false;
        double glideSeconds     = 0.12;

        bool   hasWide          = false;
        bool   wideEnabled      = false;
        double wideCents        = 10.0;
        double wideSpread       = 0.7;
        bool   wideOffset       = true;

        int    midiBasicChannel = 1;
        bool   midiOmni         = true;
        int    midiProgramNum   = 1;

        struct TrimValue
        {
            bool  present = false;
            float value   = 0.0f;
        };

        struct LoadedTrims
        {
            TrimValue cutoff, amount, resonance;
            TrimValue vcaAttack, vcaDecay, vcaSustain, vcaRelease;
            TrimValue vcfAttack, vcfDecay, vcfSustain, vcfRelease;
            TrimValue lfoRate, lfoDepth, lfoDelay, lfoShape, lfoToFilter, lfoSync, lfoSyncDiv;
            TrimValue velToFilter, velToLoudness;
        } trims;

        struct SampleMeta
        {
            std::string id;
            std::string name;
            std::string sourceUri;
            int         startFrame = 0;
            int         endFrame   = 0;
            int         sourceRate = 44100;
            double      nominalPitch = 60.0;
            bool        reverse    = false;
            bool        loops      = false;
            bool        alternates = false;
            // Written by a save of the sample as it stands in memory; -1 leaves a field out.
            int         loopFrom = -1, loopTo = -1, loopSmoothed = 0;
            int         playFrom = 0, playTo = 0;
            bool        writeRate = false;
        };
        std::vector<SampleMeta> samples;
    };

    namespace detail
    {
        inline void parseInputStageObj (const Json* obj, InputStageConfig& cfg)
        {
            if (obj == nullptr || ! obj->isObject()) return;
            cfg.enabled = obj->getBool ("enabled", true);
            if (obj->has ("sample_rate_hz"))
                cfg.targetSampleRate = obj->getNumber ("sample_rate_hz", cfg.targetSampleRate);
            else
                cfg.targetSampleRate = obj->getNumber ("sample_rate", cfg.targetSampleRate);
            cfg.inputGainDb     = obj->getNumber ("input_gain_db", cfg.inputGainDb);
            cfg.clipKnee        = obj->getNumber ("clip_knee", cfg.clipKnee);
            cfg.asymmetry       = obj->getNumber ("asymmetry", cfg.asymmetry);
            cfg.antiAliasFilter = obj->getBool   ("anti_alias", cfg.antiAliasFilter);
            cfg.bitDepth        = obj->getInt    ("bit_depth", cfg.bitDepth);
            cfg.noiseFloorDb    = obj->getNumber ("noise_floor_db", cfg.noiseFloorDb);
        }

        inline void parseTimeStretchObj (const Json* obj, TimeStretchConfig& cfg)
        {
            if (obj == nullptr || ! obj->isObject()) return;
            cfg.enabled = obj->getBool ("enabled", true);
            const std::string mode = obj->getString ("mode", cfg.intelligent ? "intell" : "cyclic");
            cfg.intelligent  = (mode == "intell" || mode == "intelligent");
            cfg.ratio        = obj->getNumber ("ratio", cfg.ratio);
            cfg.cycleSamples = obj->getInt    ("cycle_samples", cfg.cycleSamples);
            cfg.width        = obj->getInt    ("width", cfg.width);
            cfg.qual         = obj->getInt    ("qual", cfg.qual);
            cfg.cleanLag     = obj->getBool   ("clean", cfg.cleanLag);
        }

        inline float parseLfoShapeValue (const Json* v)
        {
            if (v == nullptr) return 0.0f;
            if (v->isNumber()) return static_cast<float> (v->num);
            if (v->isString())
            {
                if (v->str == "triangle" || v->str == "tri") return 1.0f;
                if (v->str == "square"   || v->str == "sqr") return 2.0f;
                if (v->str == "s&h"      || v->str == "random" || v->str == "sh") return 3.0f;
            }
            return 0.0f;
        }

        inline void parseTrimsObj (const Json* tr, LoadedProgram::LoadedTrims& out)
        {
            if (tr == nullptr || ! tr->isObject()) return;

            auto readNum = [&] (const char* key, LoadedProgram::TrimValue& dst)
            {
                if (const Json* v = tr->get (key); v != nullptr && v->isNumber())
                {
                    dst.present = true;
                    dst.value   = static_cast<float> (v->num);
                }
            };

            readNum ("cutoff",          out.cutoff);
            readNum ("amount",          out.amount);
            readNum ("resonance",       out.resonance);
            readNum ("vca_attack",      out.vcaAttack);
            readNum ("vca_decay",       out.vcaDecay);
            readNum ("vca_sustain",     out.vcaSustain);
            readNum ("vca_release",     out.vcaRelease);
            readNum ("vcf_attack",      out.vcfAttack);
            readNum ("vcf_decay",       out.vcfDecay);
            readNum ("vcf_sustain",     out.vcfSustain);
            readNum ("vcf_release",     out.vcfRelease);
            readNum ("lfo_rate",        out.lfoRate);
            readNum ("lfo_depth",       out.lfoDepth);
            readNum ("lfo_delay",       out.lfoDelay);
            readNum ("lfo_to_filter",   out.lfoToFilter);
            readNum ("lfo_sync_div",    out.lfoSyncDiv);
            readNum ("vel_to_filter",   out.velToFilter);
            readNum ("vel_to_loudness", out.velToLoudness);

            if (const Json* v = tr->get ("lfo_shape"))
            {
                out.lfoShape.present = true;
                out.lfoShape.value   = parseLfoShapeValue (v);
            }
            if (const Json* v = tr->get ("lfo_sync"))
            {
                out.lfoSync.present = true;
                out.lfoSync.value   = v->isBool() ? (v->b ? 1.0f : 0.0f) : static_cast<float> (v->num);
            }
        }

        inline std::string jsonEscape (const std::string& s)
        {
            std::string out;
            out.reserve (s.size() + 8);
            for (char c : s)
            {
                switch (c)
                {
                    case '"':  out += "\\\""; break;
                    case '\\': out += "\\\\"; break;
                    case '\n': out += "\\n";  break;
                    case '\r': out += "\\r";  break;
                    case '\t': out += "\\t";  break;
                    default:   out += c;      break;
                }
            }
            return out;
        }
    }

    /**
     * A sample path as the program wrote it, resolved against the folder the program file is in.
     * An absolute path, an empty baseDir (a program passed as text) and a path with nothing at
     * baseDir are returned unchanged, so those open from the working directory as before.
     */
    inline std::string resolveSamplePath (const std::string& ref, const std::string& baseDir)
    {
        const bool absolute = ! ref.empty() && (ref[0] == '/' || ref[0] == '\\' || (ref.size() > 1 && ref[1] == ':'));
        if (absolute || ref.empty() || baseDir.empty())
            return ref;
        const std::string joined = baseDir + "/" + ref;
        return std::ifstream (joined).good() ? joined : ref;
    }

    /**
     * Unified Akai S-Series IR v1 + IR v2 loader.
     * Shared by both Headless/S950Headless.cpp and Plugin/Source/PluginProcessor.cpp
     * so offline rendering and AU/VST3 playback are guaranteed 100% identical.
     */
    inline bool loadProgramFromJson (const Json& prog,
                                     const std::unordered_map<std::string, MemorySampleView>& memorySamples,
                                     LoadedProgram& out,
                                     std::string& error,
                                     const std::string& baseDir = {})
    {
        if (! prog.isObject())
        {
            error = "Program JSON root must be an object";
            return false;
        }

        out = LoadedProgram {};

        // Cache disk WAVs so multiple samples or slices from one file read it once.
        std::unordered_map<std::string, WavData> wavCache;

        auto resolveSample = [&] (const std::string& ref, const float*& ptr, int& len, int& sr) -> bool
        {
            auto mit = memorySamples.find (ref);
            if (mit != memorySamples.end())
            {
                ptr = mit->second.data;
                len = mit->second.length;
                sr  = mit->second.sampleRate;
                return true;
            }

            auto wit = wavCache.find (ref);
            if (wit == wavCache.end())
            {
                WavData wd;
                if (! readWav (resolveSamplePath (ref, baseDir), wd, true, error))
                    return false;
                wit = wavCache.emplace (ref, std::move (wd)).first;
            }

            ptr = wit->second.samples.data();
            len = static_cast<int> (wit->second.samples.size());
            sr  = wit->second.sampleRate;
            return true;
        };

        const std::string schemaVer = prog.getString ("schema_version", "");
        const bool isV2 = (! schemaVer.empty() && schemaVer[0] == '2')
                       || prog.has ("samples")
                       || prog.has ("program");

        out.isV2          = isV2;
        out.schemaVersion = isV2 ? (schemaVer.empty() ? "2.0.0" : schemaVer) : "1.0.0";
        out.model         = prog.getString ("model", "s950");

        auto patch = std::make_shared<s950::Patch>();

        if (isV2)
        {
            // ---- Hardware section ----
            if (const Json* hw = prog.get ("hardware"); hw != nullptr && hw->isObject())
            {
                out.sampleRate       = hw->getNumber ("sample_rate_hz", hw->getNumber ("sample_rate", 44100.0));
                if (hw->has ("output_gain")) { out.hasGain = true; out.gain = hw->getNumber ("output_gain", 0.7); }
                else if (hw->has ("gain"))   { out.hasGain = true; out.gain = hw->getNumber ("gain", 0.7); }
                out.dacMode          = (hw->getString ("dac_mode", "linear") == "zoh") ? 1 : 0;
                out.dacOversample    = hw->getInt ("dac_oversample", 2);
                out.filterSaturation = static_cast<float> (hw->getNumber ("filter_saturation", 0.0));
                out.outputDrive      = static_cast<float> (hw->getNumber ("output_drive", 0.0));
                if (hw->getString ("filter_topology", "") == "digital_18db_lowpass" || out.model == "s1000")
                    patch->filterTopology = s950::FilterTopology::Digital18dB;
                if (hw->has ("polyphony"))
                    patch->defaultPolyphony = std::max (1, std::min (s950::Engine::Polyphony, hw->getInt ("polyphony", 16)));
                else if (out.model == "s1000")
                    patch->defaultPolyphony = 16;
            }
            else if (out.model == "s1000")
            {
                patch->filterTopology   = s950::FilterTopology::Digital18dB;
                patch->defaultPolyphony = 16;
                out.sampleRate = prog.getNumber ("sample_rate", 44100.0);
                if (prog.has ("gain")) { out.hasGain = true; out.gain = prog.getNumber ("gain", 0.7); }
                out.dacMode          = (prog.getString ("dac_mode", "linear") == "zoh") ? 1 : 0;
                out.dacOversample    = prog.getInt ("dac_oversample", 2);
                out.filterSaturation = static_cast<float> (prog.getNumber ("filter_saturation", 0.0));
                out.outputDrive      = static_cast<float> (prog.getNumber ("output_drive", 0.0));
            }
            else
            {
                out.sampleRate = prog.getNumber ("sample_rate", 44100.0);
                if (prog.has ("gain")) { out.hasGain = true; out.gain = prog.getNumber ("gain", 0.7); }
                out.dacMode          = (prog.getString ("dac_mode", "linear") == "zoh") ? 1 : 0;
                out.dacOversample    = prog.getInt ("dac_oversample", 2);
                out.filterSaturation = static_cast<float> (prog.getNumber ("filter_saturation", 0.0));
                out.outputDrive      = static_cast<float> (prog.getNumber ("output_drive", 0.0));
            }

            // ---- MIDI section ----
            if (const Json* midi = prog.get ("midi"); midi != nullptr && midi->isObject())
            {
                out.midiBasicChannel = midi->getInt ("basic_channel", 1);
                out.midiOmni         = midi->getBool ("omni", true);
                if (midi->has ("pitch_bend_range_semitones"))
                {
                    out.hasBendRange = true;
                    out.bendRange    = midi->getNumber ("pitch_bend_range_semitones", 2.0);
                }
            }

            // ---- Global section ----
            if (const Json* glob = prog.get ("global"); glob != nullptr && glob->isObject())
            {
                out.masterTuneCents = glob->getNumber ("master_tune_cents", 0.0);
            }

            // ---- Extensions section ----
            if (const Json* ext = prog.get ("extensions"); ext != nullptr && ext->isObject())
            {
                if (ext->has ("voice_limit"))
                {
                    out.hasVoiceLimit = true;
                    out.voiceLimit    = ext->getInt ("voice_limit", s950::Engine::Polyphony);
                }
                if (const Json* gl = ext->get ("glide"); gl != nullptr && gl->isObject())
                {
                    out.hasGlide     = true;
                    out.glideEnabled = gl->getBool ("enabled", false);
                    out.glideSeconds = gl->getNumber ("time_ms", 120.0) * 0.001;
                }
                if (const Json* wd = ext->get ("wide"); wd != nullptr && wd->isObject())
                {
                    out.hasWide     = true;
                    out.wideEnabled = wd->getBool ("enabled", false);
                    out.wideCents   = wd->getNumber ("detune_cents", 10.0);
                    out.wideSpread  = wd->getNumber ("spread_pct", 70.0) * 0.01;
                    out.wideOffset  = wd->getBool ("start_offset", true);
                }
            }

            // ---- Global trims ----
            detail::parseTrimsObj (prog.get ("global_trims"), out.trims);
            detail::parseTrimsObj (prog.get ("trims"),        out.trims);

            // ---- Samples pool (first-class shared SoundPtr map) ----
            struct CompiledSample
            {
                s950::SoundPtr sound;
                double         finePitchCents = 0.0;
                int            loudness       = 0;
            };
            std::unordered_map<std::string, CompiledSample> samplePool;

            InputStageConfig defaultInputStage;
            detail::parseInputStageObj (prog.get ("input_stage"), defaultInputStage);
            TimeStretchConfig defaultStretch;
            detail::parseTimeStretchObj (prog.get ("timestretch"), defaultStretch);

            const Json* samplesArr = prog.get ("samples");
            if (samplesArr == nullptr || ! samplesArr->isArray())
            {
                error = "IR v2 program JSON must contain a 'samples' array";
                return false;
            }

            for (size_t si = 0; si < samplesArr->arr.size(); ++si)
            {
                const Json& s = samplesArr->arr[si];
                if (! s.isObject())
                {
                    error = "Each entry in 'samples' must be a JSON object";
                    return false;
                }

                const std::string id = s.getString ("id", "SAMPLE_" + std::to_string (si + 1));
                std::string uri;
                std::string uriRight;
                if (const Json* src = s.get ("source"); src != nullptr && src->isObject())
                {
                    uri      = src->getString ("uri", src->getString ("name", ""));
                    uriRight = src->getString ("uri_right", "");
                }
                if (uri.empty())
                    uri = s.getString ("uri", s.getString ("sample", ""));

                if (uri.empty())
                {
                    error = "Sample '" + id + "' missing source uri";
                    return false;
                }

                const float* srcPtr = nullptr;
                int srcLen = 0, srcRate = 44100;
                if (! resolveSample (uri, srcPtr, srcLen, srcRate))
                    return false;

                const int startFrame = std::max (0, std::min (srcLen, s.getInt ("start_frame", 0)));
                const int endFrame   = s.has ("end_frame")
                                         ? std::max (startFrame, std::min (srcLen, s.getInt ("end_frame", srcLen)))
                                         : srcLen;

                InputStageConfig sInput = defaultInputStage;
                detail::parseInputStageObj (s.get ("input_stage"), sInput);
                TimeStretchConfig sStretch = defaultStretch;
                detail::parseTimeStretchObj (s.get ("timestretch"), sStretch);

                auto sound = std::make_shared<s950::Sound>();
                sound->name      = s.getString ("name", id);
                sound->rootPitch = s.getNumber ("nominal_pitch", s.getNumber ("root_pitch", 60.0));

                int effectiveRate = srcRate;
                if (sInput.enabled)
                {
                    processInputStage (srcPtr + startFrame, endFrame - startFrame, srcRate,
                                       sInput, sound->audio, effectiveRate);
                }
                else
                {
                    sound->audio.assign (srcPtr + startFrame, srcPtr + endFrame);
                }

                // Optional S1000 stereo right channel (uri_right)
                if (! uriRight.empty())
                {
                    const float* rPtr = nullptr;
                    int rLen = 0, rRate = 44100;
                    if (resolveSample (uriRight, rPtr, rLen, rRate))
                    {
                        const int rStart = std::max (0, std::min (rLen, startFrame));
                        const int rEnd   = std::max (rStart, std::min (rLen, endFrame));
                        sound->audioR.assign (rPtr + rStart, rPtr + rEnd);
                        if (sound->audioR.size() != sound->audio.size())
                            sound->audioR.resize (sound->audio.size(), 0.0f);
                    }
                }

                double stretchScale = 1.0;
                if (sStretch.enabled && std::abs (sStretch.ratio - 1.0) >= 1e-4)
                {
                    std::vector<float> stretched;
                    processTimeStretch (sound->audio, effectiveRate, sStretch, stretched);
                    stretchScale = static_cast<double> (stretched.size())
                                 / static_cast<double> (std::max<size_t> (1, sound->audio.size()));
                    sound->audio = std::move (stretched);
                }

                // EDIT SAMPLE 05: Time Direction (normal / reverse)
                const bool isReverse = (s.getString ("time_direction", "normal") == "reverse")
                                    || s.getBool ("reverse", false);
                if (isReverse && ! sound->audio.empty())
                    std::reverse (sound->audio.begin(), sound->audio.end());

                sound->sourceRate = s.getInt ("source_rate", effectiveRate);

                const int sliceLen = static_cast<int> (sound->audio.size());
                const double loopScale = (sInput.enabled && srcRate > 0
                                           ? static_cast<double> (effectiveRate) / static_cast<double> (srcRate)
                                           : 1.0) * stretchScale;

                const std::string replayMode = s.getString ("replay_mode", "");
                if (! replayMode.empty())
                {
                    sound->loops      = (replayMode == "loop" || replayMode == "alternating");
                    sound->alternates = (replayMode == "alternating");
                }
                else
                {
                    sound->loops      = s.getBool ("loops", false);
                    sound->alternates = s.getBool ("alternates", false);
                }

                if (const Json* lp = s.get ("loop"); lp != nullptr && lp->isObject())
                {
                    if (lp->has ("length_frames") && ! lp->has ("from_frame"))
                    {
                        const int loopLen = std::max (0, static_cast<int> (std::llround (lp->getInt ("length_frames", 0) * loopScale)));
                        sound->loopTo   = sliceLen;
                        sound->loopFrom = std::max (0, sliceLen - loopLen);
                    }
                    else
                    {
                        sound->loopFrom = std::max (0, std::min (sliceLen, static_cast<int> (std::llround (lp->getInt ("from_frame", 0) * loopScale))));
                        sound->loopTo   = lp->has ("to_frame")
                                            ? std::max (sound->loopFrom, std::min (sliceLen, static_cast<int> (std::llround (lp->getInt ("to_frame", endFrame - startFrame) * loopScale))))
                                            : sliceLen;
                    }
                    sound->loopSmoothed = std::max (0, lp->getInt ("crossfade_frames", 0));
                }
                else
                {
                    sound->loopFrom     = 0;
                    sound->loopTo       = sliceLen;
                    sound->loopSmoothed = 0;
                }

                // Trim start and end points: settings of the sample, nothing is cut.
                sound->playFrom = std::max (0, std::min (sliceLen, s.getInt ("play_from", 0)));
                sound->playTo   = std::max (0, std::min (sliceLen, s.getInt ("play_to", 0)));

                CompiledSample cs;
                cs.sound          = sound;
                cs.finePitchCents = s.getNumber ("fine_pitch_cents", 0.0);
                cs.loudness       = s.getInt ("loudness", 0);
                samplePool[id]    = cs;

                LoadedProgram::SampleMeta meta;
                meta.id           = id;
                meta.name         = sound->name;
                meta.sourceUri    = uri;
                meta.startFrame   = startFrame;
                meta.endFrame     = endFrame;
                meta.sourceRate   = sound->sourceRate;
                meta.nominalPitch = sound->rootPitch;
                meta.reverse      = isReverse;
                meta.loops        = sound->loops;
                meta.alternates   = sound->alternates;
                out.samples.push_back (std::move (meta));
            }

            // ---- Program & Keygroups ----
            const Json* progObj = prog.get ("program");
            if (progObj == nullptr || ! progObj->isObject())
            {
                error = "IR v2 program JSON must contain a 'program' object";
                return false;
            }

            patch->name                = progObj->getString ("name", "ATLANTIS");
            patch->positionalCrossfade = progObj->getBool ("positional_crossfade", false);
            out.midiProgramNum         = progObj->getInt ("midi_program_number", 1);
            if (progObj->has ("polyphony"))
                patch->defaultPolyphony = std::max (1, std::min (s950::Engine::Polyphony, progObj->getInt ("polyphony", patch->defaultPolyphony)));

            const int progPan = progObj->getInt ("pan", 0);
            int progPanRate = 0, progPanDepth = 0, progPanDelay = 0;
            if (const Json* l2 = progObj->get ("lfo2_pan"); l2 != nullptr && l2->isObject())
            {
                progPanRate  = l2->getInt ("rate", 0);
                progPanDepth = l2->getInt ("depth", 0);
                progPanDelay = l2->getInt ("delay", 0);
            }

            const Json* kgs = progObj->get ("keygroups");
            if (kgs == nullptr || ! kgs->isArray())
            {
                error = "IR v2 'program' must contain a 'keygroups' array";
                return false;
            }

            int kgIdx = 0;
            for (const Json& k : kgs->arr)
            {
                if (! k.isObject())
                {
                    error = "Each keygroup must be a JSON object";
                    return false;
                }

                const int thisKgIdx = kgIdx++;

                s950::KeygroupPatch base;
                base.keygroupIndex = thisKgIdx;
                base.lowKey        = k.getInt ("low_key", 0);
                base.highKey       = k.getInt ("high_key", 127);

                if (const Json* vca = k.get ("vca_env"); vca != nullptr && vca->isObject())
                {
                    base.vcaAttack  = vca->getInt ("attack", 0);
                    base.vcaDecay   = vca->getInt ("decay", 0);
                    base.vcaSustain = vca->getInt ("sustain", 99);
                    base.vcaRelease = vca->getInt ("release", 0);
                }
                if (const Json* vcf = k.get ("vcf_env"); vcf != nullptr && vcf->isObject())
                {
                    base.vcfAttack  = vcf->getInt ("attack", 0);
                    base.vcfDecay   = vcf->getInt ("decay", 0);
                    base.vcfSustain = vcf->getInt ("sustain", 99);
                    base.vcfRelease = vcf->getInt ("release", 0);
                    base.vcfAmount  = vcf->getInt ("amount", 0);
                    base.vcfWritten = vcf->getBool ("written", true);
                }
                if (const Json* vel = k.get ("velocity_sens"); vel != nullptr && vel->isObject())
                {
                    base.velToLoudness     = vel->getInt ("loudness", 0);
                    base.velToFilter       = vel->getInt ("filter", 0);
                    base.velToAttack       = vel->getInt ("attack", 0);
                    base.velToRelease      = vel->getInt ("release", 0);
                    base.velocityReleaseOn = vel->getBool ("release_on", false);
                }
                if (const Json* wp = k.get ("warp"); wp != nullptr && wp->isObject())
                {
                    base.warpVelocity = wp->getInt ("velocity", 0);
                    base.warpTime     = wp->getInt ("time", 0);
                    base.warpDepth    = wp->getInt ("attack_offset", wp->getInt ("depth", 0));
                }
                if (const Json* lfo = k.get ("lfo"); lfo != nullptr && lfo->isObject())
                {
                    base.lfoDepth           = lfo->getInt ("depth", 0);
                    base.lfoRate            = lfo->getInt ("rate", 0);
                    base.lfoDelay           = lfo->getInt ("delay", 0);
                    base.lfoDesync          = lfo->getBool ("desync", true);
                    base.lfoAftertouchDepth = lfo->getInt ("aftertouch_depth", 0);
                    base.lfoModwheelDepth   = lfo->getInt ("modwheel_depth", 0);
                }

                base.keyToFilter       = k.getInt ("key_to_filter", 0);
                base.constantPitch     = k.getBool ("constant_pitch", false);
                base.oneShot           = k.getBool ("one_shot", false);
                base.endFade           = k.getBool ("end_fade", prog.getBool ("end_fade", false));
                base.outputPort        = k.getInt ("output_port", 0);
                base.velocityCrossfade = k.getBool ("velocity_crossfade", false);
                base.panLfoRate        = progPanRate;
                base.panLfoDepth       = progPanDepth;
                base.panLfoDelay       = progPanDelay;
                if (const Json* e2 = k.get ("env2"); e2 != nullptr && e2->isObject())
                {
                    base.vcfAmount   = e2->getInt ("to_filter", base.vcfAmount);
                    base.env2ToPitch = e2->getInt ("to_pitch", 0);
                }

                if (const Json* kext = k.get ("extensions"); kext != nullptr && kext->isObject())
                    base.chokeGroup = kext->getInt ("choke_group", 0);
                else
                    base.chokeGroup = k.getInt ("choke_group", 0);

                const Json* zones = k.get ("zones");
                if (zones == nullptr || ! zones->isArray() || zones->arr.empty())
                {
                    error = "Keygroup " + std::to_string (thisKgIdx) + " missing non-empty 'zones' array";
                    return false;
                }

                auto emitZone = [&] (const Json& z, int velFrom, int velTo) -> bool
                {
                    if (! z.isObject()) return true;
                    const std::string sid = z.getString ("sample_id", "");
                    if (sid.empty()) return true;
                    auto sit = samplePool.find (sid);
                    if (sit == samplePool.end())
                    {
                        error = "Keygroup " + std::to_string (thisKgIdx) + " references unknown sample_id '" + sid + "'";
                        return false;
                    }

                    s950::KeygroupPatch entry = base;
                    entry.velocityFrom  = std::max (0, std::min (127, velFrom));
                    entry.velocityTo    = std::max (entry.velocityFrom, std::min (127, velTo));
                    entry.sound         = sit->second.sound;
                    entry.zoneFilter    = z.getInt ("filter", 99);
                    entry.zoneLoudness  = z.getInt ("loudness", 0) + sit->second.loudness;
                    entry.zoneTranspose = z.getNumber ("transpose_semitones", 0.0)
                                        + (z.getNumber ("fine_cents", 0.0) + sit->second.finePitchCents + out.masterTuneCents) * 0.01;
                    if (out.model == "s1000" || z.has ("pan") || progPan != 0 || progPanDepth > 0)
                    {
                        entry.usePan = true;
                        entry.pan    = std::max (-1.0f, std::min (1.0f, static_cast<float> (progPan + z.getInt ("pan", 0)) / 50.0f));
                    }
                    patch->keygroups.push_back (std::move (entry));
                    return true;
                };

                if (out.model == "s1000")
                {
                    const size_t maxZones = std::min<size_t> (4, zones->arr.size());
                    for (size_t zi = 0; zi < maxZones; ++zi)
                    {
                        const Json& z = zones->arr[zi];
                        const int vLo = z.getInt ("velocity_low", 0);
                        const int vHi = z.getInt ("velocity_high", 127);
                        if (! emitZone (z, vLo, vHi))
                            return false;
                    }
                }
                else
                {
                    // S950 hardware invariant: up to 2 mutually exclusive velocity zones split by threshold (0..128)
                    const int threshold = std::max (0, std::min (128, k.getInt ("velocity_switch_threshold", 128)));
                    if (zones->arr.size() == 1)
                    {
                        const Json& z0 = zones->arr[0];
                        const int vLo = z0.getInt ("velocity_low", 0);
                        const int vHi = z0.getInt ("velocity_high", 127);
                        if (! emitZone (z0, vLo, vHi))
                            return false;
                    }
                    else
                    {
                        if (threshold > 0)
                        {
                            if (! emitZone (zones->arr[0], 0, std::min (127, threshold - 1)))
                                return false;
                        }
                        if (threshold < 128)
                        {
                            if (! emitZone (zones->arr[1], threshold, 127))
                                return false;
                        }
                    }
                }
            }
        }
        else
        {
            // ---- Backward-compatible IR v1 loader ----
            out.sampleRate = prog.getNumber ("sample_rate", 44100.0);
            if (prog.has ("gain"))        { out.hasGain = true; out.gain = prog.getNumber ("gain", 0.7); }
            if (prog.has ("bend_range"))  { out.hasBendRange = true; out.bendRange = prog.getNumber ("bend_range", 2.0); }
            if (prog.has ("voice_limit")) { out.hasVoiceLimit = true; out.voiceLimit = prog.getInt ("voice_limit", s950::Engine::Polyphony); }

            out.dacMode          = (prog.getString ("dac_mode", "linear") == "zoh") ? 1 : 0;
            out.dacOversample    = prog.getInt ("dac_oversample", 2);
            out.filterSaturation = static_cast<float> (prog.getNumber ("filter_saturation", 0.0));
            out.outputDrive      = static_cast<float> (prog.getNumber ("output_drive", 0.0));

            detail::parseTrimsObj (prog.get ("trims"), out.trims);

            patch->name                = prog.getString ("name", "HEADLESS");
            patch->positionalCrossfade = prog.getBool ("positional_crossfade", false);

            const Json* kgs = prog.get ("keygroups");
            if (kgs == nullptr || ! kgs->isArray())
            {
                error = "Program JSON must contain a 'keygroups' array";
                return false;
            }

            // The older format names the machine too: give it the same filter and voices as the newer one.
            if (out.model == "s1000")
            {
                patch->filterTopology   = s950::FilterTopology::Digital18dB;
                patch->defaultPolyphony = 16;
            }

            InputStageConfig defaultInputStage;
            detail::parseInputStageObj (prog.get ("input_stage"), defaultInputStage);
            TimeStretchConfig defaultStretch;
            detail::parseTimeStretchObj (prog.get ("timestretch"), defaultStretch);

            int kgIdx = 0;
            for (const Json& k : kgs->arr)
            {
                if (! k.isObject())
                {
                    error = "Each keygroup must be a JSON object";
                    return false;
                }

                const std::string sampleRef = k.getString ("sample", "");
                if (sampleRef.empty())
                {
                    error = "Keygroup " + std::to_string (kgIdx) + " missing 'sample'";
                    return false;
                }

                const float* srcPtr = nullptr;
                int srcLen = 0, srcRate = 44100;
                if (! resolveSample (sampleRef, srcPtr, srcLen, srcRate))
                    return false;

                const int startFrame = std::max (0, std::min (srcLen, k.getInt ("start_frame", 0)));
                const int endFrame   = k.has ("end_frame")
                                         ? std::max (startFrame, std::min (srcLen, k.getInt ("end_frame", srcLen)))
                                         : srcLen;

                InputStageConfig kgInput = defaultInputStage;
                detail::parseInputStageObj (k.get ("input_stage"), kgInput);
                TimeStretchConfig kgStretch = defaultStretch;
                detail::parseTimeStretchObj (k.get ("timestretch"), kgStretch);

                auto sound = std::make_shared<s950::Sound>();
                sound->name      = k.getString ("name", sampleRef);
                sound->rootPitch = k.getNumber ("root_pitch", 60.0);

                int effectiveRate = srcRate;
                if (kgInput.enabled)
                {
                    processInputStage (srcPtr + startFrame, endFrame - startFrame, srcRate,
                                       kgInput, sound->audio, effectiveRate);
                }
                else
                {
                    sound->audio.assign (srcPtr + startFrame, srcPtr + endFrame);
                }

                double stretchScale = 1.0;
                if (kgStretch.enabled && std::abs (kgStretch.ratio - 1.0) >= 1e-4)
                {
                    std::vector<float> stretched;
                    processTimeStretch (sound->audio, effectiveRate, kgStretch, stretched);
                    stretchScale = static_cast<double> (stretched.size())
                                 / static_cast<double> (std::max<size_t> (1, sound->audio.size()));
                    sound->audio = std::move (stretched);
                }

                const bool isReverse = k.getBool ("reverse", false)
                                    || (k.getString ("time_direction", "normal") == "reverse");
                if (isReverse && ! sound->audio.empty())
                    std::reverse (sound->audio.begin(), sound->audio.end());

                sound->sourceRate = k.getInt ("source_rate", effectiveRate);

                const int sliceLen = static_cast<int> (sound->audio.size());
                const double loopScale = (kgInput.enabled && srcRate > 0
                                           ? static_cast<double> (effectiveRate) / static_cast<double> (srcRate)
                                           : 1.0) * stretchScale;
                sound->loops        = k.getBool ("loops", false);
                sound->alternates   = k.getBool ("alternates", false);
                sound->loopFrom     = std::max (0, std::min (sliceLen, static_cast<int> (std::llround (k.getInt ("loop_from", 0) * loopScale))));
                sound->loopTo       = k.has ("loop_to")
                                        ? std::max (sound->loopFrom, std::min (sliceLen, static_cast<int> (std::llround (k.getInt ("loop_to", endFrame - startFrame) * loopScale))))
                                        : sliceLen;
                sound->loopSmoothed = std::max (0, k.getInt ("loop_smoothed", 0));
                sound->playFrom     = std::max (0, std::min (sliceLen, k.getInt ("play_from", 0)));
                sound->playTo       = std::max (0, std::min (sliceLen, k.getInt ("play_to", 0)));

                s950::KeygroupPatch kg;
                kg.keygroupIndex      = kgIdx++;
                kg.lowKey             = k.getInt ("low_key", 0);
                kg.highKey            = k.getInt ("high_key", 127);
                kg.velocityFrom       = k.getInt ("velocity_from", 0);
                kg.velocityTo         = k.getInt ("velocity_to", 127);
                kg.sound              = sound;

                kg.vcaAttack          = k.getInt ("vca_attack", 0);
                kg.vcaDecay           = k.getInt ("vca_decay", 0);
                kg.vcaSustain         = k.getInt ("vca_sustain", 99);
                kg.vcaRelease         = k.getInt ("vca_release", 0);
                kg.vcfAttack          = k.getInt ("vcf_attack", 0);
                kg.vcfDecay           = k.getInt ("vcf_decay", 0);
                kg.vcfSustain         = k.getInt ("vcf_sustain", 99);
                kg.vcfRelease         = k.getInt ("vcf_release", 0);
                kg.vcfWritten         = k.getBool ("vcf_written", true);
                kg.vcfAmount          = k.getInt ("vcf_amount", 0);

                kg.velToFilter        = k.getInt ("vel_to_filter", 0);
                kg.keyToFilter        = k.getInt ("key_to_filter", 0);
                kg.velToLoudness      = k.getInt ("vel_to_loudness", 0);
                kg.velToAttack        = k.getInt ("vel_to_attack", 0);
                kg.velToRelease       = k.getInt ("vel_to_release", 0);
                kg.velocityReleaseOn  = k.getBool ("velocity_release_on", false);

                kg.warpVelocity       = k.getInt ("warp_velocity", 0);
                kg.warpDepth          = k.getInt ("warp_depth", 0);
                kg.warpTime           = k.getInt ("warp_time", 0);

                kg.outputPort         = k.getInt ("output_port", 0);
                kg.lfoDelay           = k.getInt ("lfo_delay", 0);
                kg.lfoRate            = k.getInt ("lfo_rate", 0);
                kg.lfoDepth           = k.getInt ("lfo_depth", 0);
                kg.lfoModwheelDepth   = k.getInt ("lfo_modwheel_depth", 0);
                kg.lfoAftertouchDepth = k.getInt ("lfo_aftertouch_depth", 0);
                kg.lfoDesync          = k.getBool ("lfo_desync", true);

                kg.zoneFilter         = k.getInt ("zone_filter", 99);
                kg.zoneLoudness       = k.getInt ("zone_loudness", 0);
                kg.zoneTranspose      = k.getNumber ("zone_transpose", 0.0);

                kg.constantPitch      = k.getBool ("constant_pitch", false);
                kg.oneShot            = k.getBool ("one_shot", false);
                kg.endFade            = k.getBool ("end_fade", prog.getBool ("end_fade", false));
                kg.chokeGroup         = k.getInt ("choke_group", 0);

                patch->keygroups.push_back (std::move (kg));

                LoadedProgram::SampleMeta meta;
                meta.id           = "S" + std::to_string (kgIdx);
                meta.name         = sound->name;
                meta.sourceUri    = sampleRef;
                meta.startFrame   = startFrame;
                meta.endFrame     = endFrame;
                meta.sourceRate   = sound->sourceRate;
                meta.nominalPitch = sound->rootPitch;
                meta.reverse      = isReverse;
                meta.loops        = sound->loops;
                meta.alternates   = sound->alternates;
                out.samples.push_back (std::move (meta));
            }
        }

        out.patch = patch;
        return true;
    }

    inline void applyLoadedProgramToEngine (const LoadedProgram& loaded, s950::Engine& engine)
    {
        if (loaded.hasGain)
            engine.gain.store (static_cast<float> (loaded.gain));
        if (loaded.hasBendRange)
            engine.bendRange.store (loaded.bendRange);

        engine.dacMode.store (loaded.dacMode);
        engine.dacOversample.store (loaded.dacOversample);
        engine.filterSaturation.store (loaded.filterSaturation);
        engine.outputDrive.store (loaded.outputDrive);

        if (loaded.hasVoiceLimit)
            engine.setVoiceLimit (loaded.voiceLimit, 0);
        if (loaded.hasGlide)
        {
            engine.glideSeconds.store (loaded.glideSeconds);
            engine.glide (loaded.glideEnabled, 0);
        }
        if (loaded.hasWide)
        {
            engine.wideCents.store (loaded.wideCents);
            engine.wideSpread.store (loaded.wideSpread);
            engine.wideOffset.store (loaded.wideOffset);
            engine.wide (loaded.wideEnabled, 0);
        }

        const auto& t = loaded.trims;
        auto set = [] (const LoadedProgram::TrimValue& tv, std::atomic<float>& dst)
        {
            if (tv.present) dst.store (tv.value);
        };
        set (t.cutoff,        engine.trims.cutoff);
        set (t.amount,        engine.trims.amount);
        set (t.resonance,     engine.trims.resonance);
        set (t.vcaAttack,     engine.trims.vcaAttack);
        set (t.vcaDecay,      engine.trims.vcaDecay);
        set (t.vcaSustain,    engine.trims.vcaSustain);
        set (t.vcaRelease,    engine.trims.vcaRelease);
        set (t.vcfAttack,     engine.trims.vcfAttack);
        set (t.vcfDecay,      engine.trims.vcfDecay);
        set (t.vcfSustain,    engine.trims.vcfSustain);
        set (t.vcfRelease,    engine.trims.vcfRelease);
        set (t.lfoRate,       engine.trims.lfoRate);
        set (t.lfoDepth,      engine.trims.lfoDepth);
        set (t.lfoDelay,      engine.trims.lfoDelay);
        set (t.lfoShape,      engine.trims.lfoShape);
        set (t.lfoToFilter,   engine.trims.lfoToFilter);
        set (t.lfoSync,       engine.trims.lfoSync);
        set (t.lfoSyncDiv,    engine.trims.lfoSyncDiv);
        set (t.velToFilter,   engine.trims.velToFilter);
        set (t.velToLoudness, engine.trims.velToLoudness);

        if (loaded.patch != nullptr)
            engine.setPatch (loaded.patch);
    }

    /**
     * Serialize an active patch + hardware/trims state into clean Akai S-Series IR v2 JSON
     * (used by DISK 02 SAVE JSON in the plugin UI).
     */
    inline std::string serializeProgramV2 (const s950::Patch& patch,
                                           const std::vector<LoadedProgram::SampleMeta>& sampleMetas,
                                           double sampleRate,
                                           double outputGain,
                                           int dacMode,
                                           int dacOversample,
                                           float filterSat,
                                           float outputDrive,
                                           double bendRange,
                                           double masterTuneCents,
                                           const s950::Trims& trims,
                                           const std::string& model = "s950")
    {
        // The model decides the panel and the filter the program is played through, so a
        // program saved from the S1000 has to say so or it comes back as an S950.
        const bool s1000 = (model == "s1000");
        std::ostringstream os;
        os << std::fixed << std::setprecision (3);
        os << "{\n";
        os << "  \"schema_version\": \"2.0.0\",\n";
        os << "  \"model\": \"" << (s1000 ? "s1000" : "s950") << "\",\n";
        os << "  \"hardware\": {\n";
        os << "    \"sample_rate_hz\": " << static_cast<int> (std::llround (sampleRate)) << ",\n";
        os << "    \"output_gain\": " << outputGain << ",\n";
        os << "    \"filter_topology\": \"" << (s1000 ? "digital_18db_lowpass" : "mf6_analog_36db_lowpass") << "\",\n";
        os << "    \"dac_mode\": \"" << (dacMode == 1 ? "zoh" : "linear") << "\",\n";
        os << "    \"dac_oversample\": " << dacOversample << ",\n";
        os << "    \"filter_saturation\": " << filterSat << ",\n";
        os << "    \"output_drive\": " << outputDrive << "\n";
        os << "  },\n";
        os << "  \"midi\": {\n";
        os << "    \"basic_channel\": 1,\n";
        os << "    \"omni\": true,\n";
        os << "    \"pitch_bend_range_semitones\": " << bendRange << "\n";
        os << "  },\n";
        os << "  \"global\": {\n";
        os << "    \"master_tune_cents\": " << masterTuneCents << "\n";
        os << "  },\n";

        os << "  \"samples\": [\n";
        for (size_t i = 0; i < sampleMetas.size(); ++i)
        {
            const auto& m = sampleMetas[i];
            os << "    {\n";
            os << "      \"id\": \"" << detail::jsonEscape (m.id) << "\",\n";
            os << "      \"name\": \"" << detail::jsonEscape (m.name) << "\",\n";
            os << "      \"source\": { \"type\": \"file\", \"uri\": \"" << detail::jsonEscape (m.sourceUri) << "\" },\n";
            os << "      \"nominal_pitch\": " << m.nominalPitch << ",\n";
            os << "      \"replay_mode\": \"" << (m.alternates ? "alternating" : (m.loops ? "loop" : "one_shot")) << "\",\n";
            os << "      \"time_direction\": \"" << (m.reverse ? "reverse" : "normal") << "\",\n";
            if (m.writeRate)
                os << "      \"source_rate\": " << m.sourceRate << ",\n";
            if (m.loopTo > m.loopFrom && m.loopFrom >= 0)
                os << "      \"loop\": { \"from_frame\": " << m.loopFrom << ", \"to_frame\": " << m.loopTo
                   << ", \"crossfade_frames\": " << m.loopSmoothed << " },\n";
            if (m.playFrom > 0 || m.playTo > 0)
                os << "      \"play_from\": " << m.playFrom << ",\n      \"play_to\": " << m.playTo << ",\n";
            os << "      \"start_frame\": " << m.startFrame << ",\n";
            os << "      \"end_frame\": " << m.endFrame << "\n";
            os << "    }" << (i + 1 < sampleMetas.size() ? "," : "") << "\n";
        }
        os << "  ],\n";

        os << "  \"program\": {\n";
        os << "    \"name\": \"" << detail::jsonEscape (patch.name) << "\",\n";
        os << "    \"positional_crossfade\": " << (patch.positionalCrossfade ? "true" : "false") << ",\n";
        os << "    \"keygroups\": [\n";
        for (size_t i = 0; i < patch.keygroups.size(); ++i)
        {
            const auto& kg = patch.keygroups[i];
            std::string sid = (i < sampleMetas.size()) ? sampleMetas[i].id : (kg.sound ? kg.sound->name : "SAMPLE_1");
            os << "      {\n";
            os << "        \"index\": " << (i + 1) << ",\n";
            os << "        \"low_key\": " << kg.lowKey << ",\n";
            os << "        \"high_key\": " << kg.highKey << ",\n";
            os << "        \"velocity_switch_threshold\": 128,\n";
            os << "        \"zones\": [\n";
            os << "          { \"role\": \"soft\", \"sample_id\": \"" << detail::jsonEscape (sid)
               << "\", \"loudness\": " << kg.zoneLoudness
               << ", \"filter\": " << kg.zoneFilter
               << ", \"transpose_semitones\": " << kg.zoneTranspose << " }\n";
            os << "        ],\n";
            os << "        \"vca_env\": { \"attack\": " << kg.vcaAttack << ", \"decay\": " << kg.vcaDecay
               << ", \"sustain\": " << kg.vcaSustain << ", \"release\": " << kg.vcaRelease << " },\n";
            os << "        \"vcf_env\": { \"attack\": " << kg.vcfAttack << ", \"decay\": " << kg.vcfDecay
               << ", \"sustain\": " << kg.vcfSustain << ", \"release\": " << kg.vcfRelease
               << ", \"amount\": " << kg.vcfAmount << " },\n";
            os << "        \"velocity_sens\": { \"loudness\": " << kg.velToLoudness
               << ", \"filter\": " << kg.velToFilter
               << ", \"attack\": " << kg.velToAttack
               << ", \"release_on\": " << (kg.velocityReleaseOn ? "true" : "false")
               << ", \"release\": " << kg.velToRelease << " },\n";
            os << "        \"warp\": { \"velocity\": " << kg.warpVelocity
               << ", \"time\": " << kg.warpTime
               << ", \"attack_offset\": " << kg.warpDepth << " },\n";
            os << "        \"lfo\": { \"depth\": " << kg.lfoDepth << ", \"rate\": " << kg.lfoRate
               << ", \"delay\": " << kg.lfoDelay << ", \"desync\": " << (kg.lfoDesync ? "true" : "false")
               << ", \"aftertouch_depth\": " << kg.lfoAftertouchDepth
               << ", \"modwheel_depth\": " << kg.lfoModwheelDepth << " },\n";
            os << "        \"key_to_filter\": " << kg.keyToFilter << ",\n";
            os << "        \"constant_pitch\": " << (kg.constantPitch ? "true" : "false") << ",\n";
            os << "        \"one_shot\": " << (kg.oneShot ? "true" : "false") << ",\n";
            os << "        \"end_fade\": " << (kg.endFade ? "true" : "false") << ",\n";
            os << "        \"output_port\": " << kg.outputPort << ",\n";
            os << "        \"extensions\": { \"choke_group\": " << kg.chokeGroup << " }\n";
            os << "      }" << (i + 1 < patch.keygroups.size() ? "," : "") << "\n";
        }
        os << "    ]\n";
        os << "  },\n";

        os << "  \"global_trims\": {\n";
        os << "    \"cutoff\": " << trims.cutoff << ",\n";
        os << "    \"amount\": " << trims.amount << ",\n";
        os << "    \"resonance\": " << trims.resonance << ",\n";
        os << "    \"vca_attack\": " << trims.vcaAttack << ",\n";
        os << "    \"vca_decay\": " << trims.vcaDecay << ",\n";
        os << "    \"vca_sustain\": " << trims.vcaSustain << ",\n";
        os << "    \"vca_release\": " << trims.vcaRelease << ",\n";
        os << "    \"vcf_attack\": " << trims.vcfAttack << ",\n";
        os << "    \"vcf_decay\": " << trims.vcfDecay << ",\n";
        os << "    \"vcf_sustain\": " << trims.vcfSustain << ",\n";
        os << "    \"vcf_release\": " << trims.vcfRelease << ",\n";
        os << "    \"lfo_rate\": " << trims.lfoRate << ",\n";
        os << "    \"lfo_depth\": " << trims.lfoDepth << ",\n";
        os << "    \"lfo_delay\": " << trims.lfoDelay << ",\n";
        os << "    \"lfo_to_filter\": " << trims.lfoToFilter << ",\n";
        os << "    \"vel_to_filter\": " << trims.velToFilter << ",\n";
        os << "    \"vel_to_loudness\": " << trims.velToLoudness << "\n";
        os << "  }\n";
        os << "}\n";
        return os.str();
    }
}
