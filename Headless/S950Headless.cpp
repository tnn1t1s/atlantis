#include "S950Headless.h"
#include "AudioMetrics.h"
#include "InputStage.h"
#include "TimeStretch.h"
#include "MiniJson.h"
#include "WavIO.h"

#include "../Plugin/Source/S950/Engine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace s950::headless
{
    namespace
    {
        struct SampleView
        {
            const float* data       = nullptr;
            int          length     = 0;
            int          sampleRate = 44100;
        };

        void copyError (const std::string& msg, char* buf, int len)
        {
            if (buf == nullptr || len <= 0) return;
            const size_t n = std::min (msg.size(), static_cast<size_t> (len - 1));
            std::memcpy (buf, msg.data(), n);
            buf[n] = '\0';
        }

        bool parseMidiArray (const Json& arr,
                             double sampleRate,
                             std::vector<MidiEvent>& events,
                             std::string& error)
        {
            if (! arr.isArray())
            {
                error = "MIDI events must be a JSON array";
                return false;
            }

            for (const Json& item : arr.arr)
            {
                if (! item.isObject())
                {
                    error = "Each MIDI event must be a JSON object";
                    return false;
                }

                MidiEvent ev;
                if (item.has ("sample"))
                    ev.sampleOffset = std::max (0, item.getInt ("sample", 0));
                else if (item.has ("time"))
                    ev.sampleOffset = std::max (0, static_cast<int> (std::llround (item.getNumber ("time", 0.0) * sampleRate)));
                else
                    ev.sampleOffset = 0;

                const std::string type = item.getString ("type", "note_on");
                if (type == "note_on")
                {
                    ev.kind = MidiKind::NoteOn;
                    ev.a    = item.getInt ("note", 60);
                    ev.b    = item.getInt ("velocity", 100);
                    events.push_back (ev);

                    // Convenience: optional duration in samples or seconds emits a matching note_off.
                    if (item.has ("duration_samples"))
                    {
                        MidiEvent off;
                        off.kind         = MidiKind::NoteOff;
                        off.sampleOffset = ev.sampleOffset + std::max (1, item.getInt ("duration_samples", 1));
                        off.a            = ev.a;
                        events.push_back (off);
                    }
                    else if (item.has ("duration"))
                    {
                        MidiEvent off;
                        off.kind         = MidiKind::NoteOff;
                        off.sampleOffset = ev.sampleOffset + std::max (1, static_cast<int> (std::llround (item.getNumber ("duration", 0.1) * sampleRate)));
                        off.a            = ev.a;
                        events.push_back (off);
                    }
                }
                else if (type == "note_off")
                {
                    ev.kind = MidiKind::NoteOff;
                    ev.a    = item.getInt ("note", 60);
                    events.push_back (ev);
                }
                else if (type == "modwheel")
                {
                    ev.kind = MidiKind::ModWheel;
                    ev.a    = item.getInt ("value", 0);
                    events.push_back (ev);
                }
                else if (type == "aftertouch")
                {
                    ev.kind = MidiKind::Aftertouch;
                    ev.a    = item.getInt ("value", 0);
                    events.push_back (ev);
                }
                else if (type == "pitch_bend")
                {
                    ev.kind = MidiKind::PitchBend;
                    ev.a    = item.getInt ("value", 8192);
                    events.push_back (ev);
                }
                else if (type == "all_notes_off")
                {
                    ev.kind = MidiKind::AllNotesOff;
                    events.push_back (ev);
                }
                else
                {
                    error = "Unknown MIDI event type: " + type;
                    return false;
                }
            }

            std::stable_sort (events.begin(), events.end(),
                              [] (const MidiEvent& x, const MidiEvent& y)
                              {
                                  return x.sampleOffset < y.sampleOffset;
                              });
            return true;
        }

        void parseInputStage (const Json* obj, InputStageConfig& cfg)
        {
            if (obj == nullptr || ! obj->isObject()) return;
            cfg.enabled          = obj->getBool   ("enabled", true);
            cfg.targetSampleRate = obj->getNumber ("sample_rate", cfg.targetSampleRate);
            cfg.inputGainDb      = obj->getNumber ("input_gain_db", cfg.inputGainDb);
            cfg.clipKnee         = obj->getNumber ("clip_knee", cfg.clipKnee);
            cfg.asymmetry        = obj->getNumber ("asymmetry", cfg.asymmetry);
            cfg.antiAliasFilter  = obj->getBool   ("anti_alias", cfg.antiAliasFilter);
            cfg.bitDepth         = obj->getInt    ("bit_depth", cfg.bitDepth);
            cfg.noiseFloorDb     = obj->getNumber ("noise_floor_db", cfg.noiseFloorDb);
        }

        void parseTimeStretch (const Json* obj, TimeStretchConfig& cfg)
        {
            if (obj == nullptr || ! obj->isObject()) return;
            cfg.enabled      = obj->getBool   ("enabled", true);
            const std::string mode = obj->getString ("mode", cfg.intelligent ? "intell" : "cyclic");
            cfg.intelligent  = (mode == "intell");
            cfg.ratio        = obj->getNumber ("ratio", cfg.ratio);
            cfg.cycleSamples = obj->getInt    ("cycle_samples", cfg.cycleSamples);
            cfg.width        = obj->getInt    ("width", cfg.width);
            cfg.qual         = obj->getInt    ("qual", cfg.qual);
            cfg.cleanLag     = obj->getBool   ("clean", cfg.cleanLag);
        }

        void applyTrimsFromJson (const Json& root, s950::Engine& engine)
        {
            const Json* tr = root.get ("trims");
            if (tr == nullptr || ! tr->isObject()) return;

            engine.trims.cutoff.store        (static_cast<float> (tr->getNumber ("cutoff", 0.0)));
            engine.trims.amount.store        (static_cast<float> (tr->getNumber ("amount", 0.0)));
            engine.trims.vcaAttack.store     (static_cast<float> (tr->getNumber ("vca_attack", 0.0)));
            engine.trims.vcaDecay.store      (static_cast<float> (tr->getNumber ("vca_decay", 0.0)));
            engine.trims.vcaSustain.store    (static_cast<float> (tr->getNumber ("vca_sustain", 0.0)));
            engine.trims.vcaRelease.store    (static_cast<float> (tr->getNumber ("vca_release", 0.0)));
            engine.trims.vcfAttack.store     (static_cast<float> (tr->getNumber ("vcf_attack", 0.0)));
            engine.trims.vcfDecay.store      (static_cast<float> (tr->getNumber ("vcf_decay", 0.0)));
            engine.trims.vcfSustain.store    (static_cast<float> (tr->getNumber ("vcf_sustain", 0.0)));
            engine.trims.vcfRelease.store    (static_cast<float> (tr->getNumber ("vcf_release", 0.0)));
            engine.trims.lfoRate.store       (static_cast<float> (tr->getNumber ("lfo_rate", 0.0)));
            engine.trims.lfoDepth.store      (static_cast<float> (tr->getNumber ("lfo_depth", 0.0)));
            engine.trims.lfoDelay.store      (static_cast<float> (tr->getNumber ("lfo_delay", 0.0)));
            engine.trims.velToFilter.store   (static_cast<float> (tr->getNumber ("vel_to_filter", 0.0)));
            engine.trims.velToLoudness.store (static_cast<float> (tr->getNumber ("vel_to_loudness", 0.0)));
            engine.trims.resonance.store     (static_cast<float> (tr->getNumber ("resonance", 0.0)));
            engine.trims.lfoShape.store      (static_cast<float> (tr->getNumber ("lfo_shape", 0.0)));
            engine.trims.lfoToFilter.store   (static_cast<float> (tr->getNumber ("lfo_to_filter", 0.0)));
        }
    }

    namespace
    {
        bool renderOfflineCore (const std::string& programJson,
                                const std::string& midiJson,
                                const std::unordered_map<std::string, SampleView>& memorySamples,
                                const RenderOptions& options,
                                float* directLeft,
                                float* directRight,
                                std::vector<float>* ownedLeft,
                                std::vector<float>* ownedRight,
                                std::string& error)
        {
        Json prog;
        if (! parseJson (programJson, prog, error) || ! prog.isObject())
        {
            if (error.empty()) error = "Program JSON root must be an object";
            return false;
        }

        const double sampleRate = options.sampleRate > 0.0
                                    ? options.sampleRate
                                    : prog.getNumber ("sample_rate", 44100.0);

        // Cache disk WAVs so multiple keygroups slicing the same break only read it once.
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
                if (! readWav (ref, wd, true, error))
                    return false;
                wit = wavCache.emplace (ref, std::move (wd)).first;
            }

            ptr = wit->second.samples.data();
            len = static_cast<int> (wit->second.samples.size());
            sr  = wit->second.sampleRate;
            return true;
        };

        auto patch = std::make_shared<s950::Patch>();
        patch->name                = prog.getString ("name", "HEADLESS");
        patch->positionalCrossfade = prog.getBool ("positional_crossfade", false);

        const Json* kgs = prog.get ("keygroups");
        if (kgs == nullptr || ! kgs->isArray())
        {
            error = "Program JSON must contain a 'keygroups' array";
            return false;
        }

        InputStageConfig defaultInputStage;
        parseInputStage (prog.get ("input_stage"), defaultInputStage);
        TimeStretchConfig defaultStretch;
        parseTimeStretch (prog.get ("timestretch"), defaultStretch);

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
            parseInputStage (k.get ("input_stage"), kgInput);
            TimeStretchConfig kgStretch = defaultStretch;
            parseTimeStretch (k.get ("timestretch"), kgStretch);

            auto sound = std::make_shared<s950::Sound>();
            sound->name       = k.getString ("name", sampleRef);
            sound->rootPitch  = k.getNumber ("root_pitch", 60.0);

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

            sound->sourceRate = k.getInt ("source_rate", effectiveRate);

            const int sliceLen = static_cast<int> (sound->audio.size());
            const double loopScale = (kgInput.enabled && srcRate > 0
                                       ? static_cast<double> (effectiveRate) / static_cast<double> (srcRate)
                                       : 1.0) * stretchScale;
            sound->loops       = k.getBool ("loops", false);
            sound->alternates  = k.getBool ("alternates", false);
            sound->loopFrom    = std::max (0, std::min (sliceLen, static_cast<int> (std::llround (k.getInt ("loop_from", 0) * loopScale))));
            sound->loopTo      = k.has ("loop_to")
                                   ? std::max (sound->loopFrom, std::min (sliceLen, static_cast<int> (std::llround (k.getInt ("loop_to", endFrame - startFrame) * loopScale))))
                                   : sliceLen;
            sound->loopSmoothed = 0; // raw hardware splice by default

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
            kg.chokeGroup         = k.getInt ("choke_group", 0);

            patch->keygroups.push_back (std::move (kg));
        }

        // Parse MIDI events (either from separate midiJson or embedded "midi" array in programJson).
        std::vector<MidiEvent> events;
        if (! midiJson.empty())
        {
            Json mj;
            if (! parseJson (midiJson, mj, error))
                return false;
            const Json* arr = mj.isArray() ? &mj : mj.get ("events");
            if (arr == nullptr)
            {
                error = "MIDI JSON must be an array or an object with 'events'";
                return false;
            }
            if (! parseMidiArray (*arr, sampleRate, events, error))
                return false;
        }
        else if (const Json* embedded = prog.get ("midi"))
        {
            if (! parseMidiArray (*embedded, sampleRate, events, error))
                return false;
        }

        int numFrames = options.numFrames;
        if (numFrames <= 0)
        {
            if (prog.has ("num_frames"))
                numFrames = prog.getInt ("num_frames", 0);
            else if (prog.has ("duration_seconds"))
                numFrames = static_cast<int> (std::llround (prog.getNumber ("duration_seconds", 1.0) * sampleRate));
            else if (! events.empty())
                numFrames = events.back().sampleOffset + static_cast<int> (sampleRate * 0.5);
            else
                numFrames = static_cast<int> (sampleRate);
        }

        if (numFrames <= 0)
        {
            error = "Output num_frames must be positive";
            return false;
        }

        s950::Engine engine (sampleRate);
        engine.gain.store (static_cast<float> (prog.getNumber ("gain", 0.7)));
        engine.bendRange.store (prog.getNumber ("bend_range", 2.0));
        const std::string dacModeStr = prog.getString ("dac_mode", "linear");
        engine.dacMode.store (dacModeStr == "zoh" ? 1 : 0);
        engine.dacOversample.store (prog.getInt ("dac_oversample", 2));
        engine.filterSaturation.store (static_cast<float> (prog.getNumber ("filter_saturation", 0.0)));
        engine.outputDrive.store (static_cast<float> (prog.getNumber ("output_drive", 0.0)));
        if (prog.has ("voice_limit"))
            engine.setVoiceLimit (prog.getInt ("voice_limit", s950::Engine::Polyphony), 0);
        applyTrimsFromJson (prog, engine);
        engine.setPatch (patch);

        float* leftPtr  = directLeft;
        float* rightPtr = options.stereo ? directRight : nullptr;

        if (leftPtr == nullptr)
        {
            ownedLeft->assign (static_cast<size_t> (numFrames), 0.0f);
            leftPtr = ownedLeft->data();
            if (options.stereo)
            {
                ownedRight->assign (static_cast<size_t> (numFrames), 0.0f);
                rightPtr = ownedRight->data();
            }
            else
            {
                ownedRight->clear();
            }
        }

        // Render in fixed blocks so the lock-free event ring (RingSize=256) never overflows,
        // while keeping every MIDI event sample-accurate.
        constexpr int BlockSize = 4096;
        size_t evIdx = 0;

        for (int pos = 0; pos < numFrames; pos += BlockSize)
        {
            const int n = std::min (BlockSize, numFrames - pos);
            const int end = pos + n;

            int posted = 0;
            while (evIdx < events.size() && events[evIdx].sampleOffset < end && posted < 200)
            {
                const MidiEvent& e = events[evIdx++];
                const int at = std::max (0, e.sampleOffset - pos);

                switch (e.kind)
                {
                    case MidiKind::NoteOn:      engine.noteOn (e.a, e.b, at); break;
                    case MidiKind::NoteOff:     engine.noteOff (e.a, at);     break;
                    case MidiKind::ModWheel:    engine.modwheel (e.a, at);    break;
                    case MidiKind::Aftertouch:  engine.aftertouch (e.a, at);  break;
                    case MidiKind::PitchBend:   engine.pitchBend (e.a, at);   break;
                    case MidiKind::AllNotesOff: engine.allNotesOff (at);      break;
                }
                ++posted;
            }

            engine.render (leftPtr + pos,
                           rightPtr != nullptr ? (rightPtr + pos) : nullptr,
                           n);
        }

        return true;
        }
    }

    bool renderOffline (const std::string& programJson,
                        const std::string& midiJson,
                        const std::unordered_map<std::string, MemorySample>& memorySamples,
                        const RenderOptions& options,
                        std::vector<float>& outLeft,
                        std::vector<float>& outRight,
                        std::string& error)
    {
        std::unordered_map<std::string, SampleView> views;
        views.reserve (memorySamples.size());
        for (const auto& kv : memorySamples)
            views[kv.first] = SampleView { kv.second.audio.data(),
                                           static_cast<int> (kv.second.audio.size()),
                                           kv.second.sampleRate };

        return renderOfflineCore (programJson, midiJson, views, options,
                                  nullptr, nullptr, &outLeft, &outRight, error);
    }
}

extern "C"
{
    int s950_render_json (const char* program_json,
                          const char* midi_json,
                          float* out_left,
                          float* out_right,
                          int num_frames,
                          double sample_rate,
                          char* err_buf,
                          int err_buf_len)
    {
        return s950_render_memory (program_json, midi_json,
                                   nullptr, nullptr, nullptr, nullptr, 0,
                                   out_left, out_right, num_frames, sample_rate,
                                   err_buf, err_buf_len);
    }

    int s950_render_memory (const char* program_json,
                            const char* midi_json,
                            const float* const* sample_buffers,
                            const int* sample_lengths,
                            const int* sample_rates,
                            const char* const* sample_names,
                            int num_samples,
                            float* out_left,
                            float* out_right,
                            int num_frames,
                            double sample_rate,
                            char* err_buf,
                            int err_buf_len)
    {
        if (program_json == nullptr || out_left == nullptr || num_frames <= 0)
        {
            s950::headless::copyError ("Invalid arguments to s950_render_memory", err_buf, err_buf_len);
            return 1;
        }

        std::unordered_map<std::string, s950::headless::SampleView> views;
        views.reserve (static_cast<size_t> (std::max (0, num_samples)));
        for (int i = 0; i < num_samples; ++i)
        {
            if (sample_names == nullptr || sample_buffers == nullptr
                || sample_lengths == nullptr || sample_names[i] == nullptr
                || sample_buffers[i] == nullptr || sample_lengths[i] <= 0)
                continue;

            views[sample_names[i]] = s950::headless::SampleView {
                sample_buffers[i],
                sample_lengths[i],
                (sample_rates != nullptr && sample_rates[i] > 0) ? sample_rates[i] : 44100
            };
        }

        s950::headless::RenderOptions opts;
        opts.sampleRate = sample_rate;
        opts.numFrames  = num_frames;
        opts.stereo     = (out_right != nullptr);

        std::string error;
        if (! s950::headless::renderOfflineCore (program_json,
                                                 midi_json != nullptr ? midi_json : "",
                                                 views, opts,
                                                 out_left, out_right, nullptr, nullptr, error))
        {
            s950::headless::copyError (error, err_buf, err_buf_len);
            return 2;
        }

        return 0;
    }

    int s950_score_buffers (const float* cand,
                            const float* target,
                            int num_frames,
                            double sample_rate,
                            struct s950_audio_score* out_score)
    {
        if (cand == nullptr || target == nullptr || out_score == nullptr || num_frames <= 0)
            return 1;

        const auto s = s950::headless::scoreAudioBuffers (cand, target, num_frames, sample_rate);
        out_score->total_loss  = s.totalLoss;
        out_score->stft_sc     = s.stftSc;
        out_score->stft_log_l1 = s.stftLogL1;
        out_score->onset_l1    = s.onsetL1;
        out_score->rms_l1      = s.rmsL1;
        out_score->low_band    = s.lowBand;
        out_score->mid_band    = s.midBand;
        out_score->high_band   = s.highBand;
        return 0;
    }
}
