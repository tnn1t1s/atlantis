#pragma once

#include <string>
#include <unordered_map>
#include <vector>

namespace s950::headless
{
    struct MemorySample
    {
        std::vector<float> audio;
        int                sampleRate = 44100;
    };

    enum class MidiKind
    {
        NoteOn,
        NoteOff,
        ModWheel,
        Aftertouch,
        PitchBend,
        AllNotesOff
    };

    struct MidiEvent
    {
        MidiKind kind         = MidiKind::NoteOn;
        int      sampleOffset = 0;
        int      a            = 0; // note or value
        int      b            = 0; // velocity
    };

    struct RenderOptions
    {
        double sampleRate = 44100.0;
        int    numFrames  = 0; // if 0, inferred from JSON "duration_seconds" or last MIDI event + tail
        bool   stereo     = true;
        std::string programDir; // folder of the program file, for its relative sample paths
    };

    /// Pure-function offline render: builds an S950 Patch from `programJson` (resolving WAV
    /// paths or entries in `memorySamples`), plays `midiJson` (or `programJson`'s embedded
    /// "midi" array if `midiJson` is empty), and fills `outLeft` (and `outRight` if stereo).
    bool renderOffline (const std::string& programJson,
                        const std::string& midiJson,
                        const std::unordered_map<std::string, MemorySample>& memorySamples,
                        const RenderOptions& options,
                        std::vector<float>& outLeft,
                        std::vector<float>& outRight,
                        std::string& error);
}

extern "C"
{
    /// Render from JSON program (loading WAV paths referenced in the program) into caller-owned
    /// float32 buffers of length `num_frames`. Pass `out_right == nullptr` for mono output.
    /// Returns 0 on success, non-zero on failure (writes diagnostic into `err_buf` if non-null).
    int s950_render_json (const char* program_json,
                          const char* midi_json,
                          float* out_left,
                          float* out_right,
                          int num_frames,
                          double sample_rate,
                          char* err_buf,
                          int err_buf_len);

    /// Zero-disk-I/O render: caller passes in-memory mono float32 sample buffers by name, which
    /// keygroups reference via `"sample": "<name>"`. Ideal for tight Python hill-climbing loops.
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
                            int err_buf_len);

    /// Score breakdown returned by s950_score_buffers for agentic hill-climbing.
    struct s950_audio_score
    {
        double total_loss;
        double stft_sc;
        double stft_log_l1;
        double onset_l1;
        double rms_l1;
        double low_band;
        double mid_band;
        double high_band;
    };

    /// Computes multi-resolution STFT + onset + RMS + per-band diagnostic loss in C++.
    int s950_score_buffers (const float* cand,
                            const float* target,
                            int num_frames,
                            double sample_rate,
                            struct s950_audio_score* out_score);
}
