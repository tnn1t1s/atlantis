#include "S950Headless.h"
#include "AudioMetrics.h"
#include "ProgramLoader.h"

#include "../Plugin/Source/S950/Engine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace s950::headless
{
    namespace
    {
        using SampleView = MemorySampleView;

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

        LoadedProgram loaded;
        if (! loadProgramFromJson (prog, memorySamples, loaded, error, options.programDir))
            return false;

        const double sampleRate = options.sampleRate > 0.0
                                    ? options.sampleRate
                                    : loaded.sampleRate;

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
        else if (const Json* embedded = prog.get ("midi"); embedded != nullptr && embedded->isArray())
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
        applyLoadedProgramToEngine (loaded, engine);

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
