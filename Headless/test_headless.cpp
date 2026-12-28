#include "S950Headless.h"
#include "InputStage.h"
#include "TimeStretch.h"
#include "WavIO.h"
#include "ProgramLoader.h"
#include "MiniJson.h"
#include "../Plugin/Source/S950/Disk.h"
#include "../Plugin/Source/S1000/Disk.h"
#include "../Plugin/Source/S950/Engine.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

namespace
{
    int failures = 0;

    void check (bool cond, const char* msg)
    {
        if (! cond)
        {
            std::cerr << "FAIL: " << msg << "\n";
            ++failures;
        }
        else
        {
            std::cout << "PASS: " << msg << "\n";
        }
    }

    std::vector<float> makeSine (int frames, double freqHz, double sr, float amp = 0.8f)
    {
        std::vector<float> v (static_cast<size_t> (frames));
        for (int i = 0; i < frames; ++i)
            v[static_cast<size_t> (i)] = amp * static_cast<float> (std::sin (2.0 * 3.14159265358979323846 * freqHz * i / sr));
        return v;
    }

    double rmsRange (const std::vector<float>& buf, int start, int end)
    {
        double sum = 0.0;
        const int n = std::max (1, end - start);
        for (int i = start; i < end; ++i)
            sum += static_cast<double> (buf[static_cast<size_t> (i)]) * buf[static_cast<size_t> (i)];
        return std::sqrt (sum / n);
    }
}

int main()
{
    constexpr int sr = 44100;

    // 1. Test WAV round-trip (16-bit PCM & 32-bit float) + WAV slicing via JSON
    {
        // First half: 220 Hz sine (kick-like); second half: 1760 Hz sine (hat-like)
        std::vector<float> breakBuf (sr, 0.0f);
        auto low  = makeSine (sr / 2, 220.0, sr, 0.8f);
        auto high = makeSine (sr / 2, 1760.0, sr, 0.6f);
        std::copy (low.begin(), low.end(), breakBuf.begin());
        std::copy (high.begin(), high.end(), breakBuf.begin() + sr / 2);

        const std::string wavPath = "/tmp/s950_headless_test_break.wav";
        std::string err;
        check (s950::headless::writeWav (wavPath, breakBuf.data(), nullptr, sr, sr, false, err),
               "Write 16-bit test WAV");

        const std::string progJson = R"({
            "name": "SLICE_TEST",
            "gain": 1.0,
            "keygroups": [
                { "sample": "/tmp/s950_headless_test_break.wav", "low_key": 36, "high_key": 36, "root_pitch": 36, "start_frame": 0, "end_frame": 22050, "one_shot": true, "constant_pitch": true, "choke_group": 1, "zone_filter": 99 },
                { "sample": "/tmp/s950_headless_test_break.wav", "low_key": 38, "high_key": 38, "root_pitch": 38, "start_frame": 22050, "end_frame": 44100, "one_shot": true, "constant_pitch": true, "choke_group": 1, "zone_filter": 99 }
            ],
            "midi": [
                { "type": "note_on", "note": 36, "velocity": 127, "sample": 100 },
                { "type": "note_on", "note": 38, "velocity": 127, "sample": 5000 }
            ]
        })";

        std::vector<float> l1 (10000, 0.0f), r1 (10000, 0.0f);
        std::vector<float> l2 (10000, 0.0f), r2 (10000, 0.0f);
        char errBuf[256] {};

        const int rc1 = s950_render_json (progJson.c_str(), nullptr, l1.data(), r1.data(), 10000, sr, errBuf, 256);
        const int rc2 = s950_render_json (progJson.c_str(), nullptr, l2.data(), r2.data(), 10000, sr, errBuf, 256);
        check (rc1 == 0 && rc2 == 0, "s950_render_json succeeds");

        // Bit-exact determinism
        check (std::memcmp (l1.data(), l2.data(), l1.size() * sizeof (float)) == 0,
               "Bit-exact determinism across repeated renders");

        // Sample-accurate MIDI onset: silence before sample 100, audio right after
        check (rmsRange (l1, 0, 100) == 0.0, "Sample-accurate silence before note_on at sample 100");
        check (rmsRange (l1, 120, 4900) > 0.3, "Slice 1 sounds after sample 100");

        // Verify choke group: replace slice 2 with silence and verify slice 1 is cut at sample 5000
        std::vector<float> silence (sr / 2, 0.0f);
        const float* bufs[2]   = { low.data(), silence.data() };
        const int    lens[2]   = { static_cast<int> (low.size()), static_cast<int> (silence.size()) };
        const int    rates[2]  = { sr, sr };
        const char*  names[2]  = { "kick", "mute" };

        const std::string chokeJson = R"({
            "name": "CHOKE_TEST",
            "gain": 1.0,
            "keygroups": [
                { "sample": "kick", "low_key": 36, "high_key": 36, "root_pitch": 36, "one_shot": true, "constant_pitch": true, "choke_group": 1, "zone_filter": 99 },
                { "sample": "mute", "low_key": 38, "high_key": 38, "root_pitch": 38, "one_shot": true, "constant_pitch": true, "choke_group": 1, "zone_filter": 99 }
            ],
            "midi": [
                { "type": "note_on", "note": 36, "velocity": 127, "sample": 0 },
                { "type": "note_on", "note": 38, "velocity": 127, "sample": 4000 }
            ]
        })";

        std::vector<float> cl (8000, 0.0f);
        const int rc3 = s950_render_memory (chokeJson.c_str(), nullptr, bufs, lens, rates, names, 2,
                                            cl.data(), nullptr, 8000, sr, errBuf, 256);
        check (rc3 == 0, "s950_render_memory zero-disk-I/O succeeds");
        check (rmsRange (cl, 100, 3900) > 0.3, "Choked voice plays before choke event");
        check (rmsRange (cl, 4000, 8000) == 0.0, "Choke group cuts active voice immediately at sample 4000");

        std::remove (wavPath.c_str());
    }

    // 2. Speed benchmark: 4-second break (176,400 samples) with 32 sliced 16th-note hits
    {
        const int breakFrames = sr * 4;
        auto src = makeSine (sr * 2, 180.0, sr, 0.7f);
        const float* bufs[1]  = { src.data() };
        const int    lens[1]  = { static_cast<int> (src.size()) };
        const int    rates[1] = { sr };
        const char*  names[1] = { "amen" };

        std::string midi = "[";
        for (int i = 0; i < 32; ++i)
        {
            if (i > 0) midi += ",";
            midi += "{\"type\":\"note_on\",\"note\":" + std::to_string (36 + (i % 8))
                  + ",\"velocity\":110,\"sample\":" + std::to_string (i * (breakFrames / 32)) + "}";
        }
        midi += "]";

        std::string prog = "{\"name\":\"BENCH\",\"gain\":0.7,\"keygroups\":[";
        for (int k = 0; k < 8; ++k)
        {
            if (k > 0) prog += ",";
            prog += "{\"sample\":\"amen\",\"low_key\":" + std::to_string (36 + k)
                  + ",\"high_key\":" + std::to_string (36 + k)
                  + ",\"root_pitch\":" + std::to_string (36 + k)
                  + ",\"start_frame\":" + std::to_string (k * 8000)
                  + ",\"end_frame\":" + std::to_string ((k + 1) * 8000)
                  + ",\"one_shot\":true,\"constant_pitch\":true,\"choke_group\":1,\"zone_filter\":65}";
        }
        prog += "]}";

        std::vector<float> outL (static_cast<size_t> (breakFrames), 0.0f);
        std::vector<float> outR (static_cast<size_t> (breakFrames), 0.0f);
        char errBuf[256] {};

        // Warm-up
        s950_render_memory (prog.c_str(), midi.c_str(), bufs, lens, rates, names, 1,
                            outL.data(), outR.data(), breakFrames, sr, errBuf, 256);

        constexpr int Runs = 20;
        const auto t0 = std::chrono::steady_clock::now();
        for (int r = 0; r < Runs; ++r)
            s950_render_memory (prog.c_str(), midi.c_str(), bufs, lens, rates, names, 1,
                                outL.data(), outR.data(), breakFrames, sr, errBuf, 256);
        const auto t1 = std::chrono::steady_clock::now();

        const double avgMs = std::chrono::duration<double, std::milli> (t1 - t0).count() / Runs;
        std::cout << "BENCH: 4.0s stereo 32-hit break rendered in " << avgMs << " ms/render ("
                  << (4000.0 / avgMs) << "x realtime)\n";
        check (avgMs < 5.0, "4-second break renders in under 5 ms");
    }

    // 3. Issue #2 tests: 12-bit ADC quantization, SNR, variable-bandwidth LPF, and hot drive
    {
        // 3a. 12-bit linear quantization & SNR (~72-74 dB for full-scale sine without clipping)
        const auto sine1k = makeSine (sr / 2, 1000.0, sr, 0.7f);
        s950::headless::InputStageConfig cfg12;
        cfg12.enabled          = true;
        cfg12.targetSampleRate = sr;
        cfg12.inputGainDb      = 0.0;
        cfg12.clipKnee         = 0.0; // strictly linear core for SNR measurement
        cfg12.bitDepth         = 12;

        std::vector<float> q12;
        int outRate = 0;
        s950::headless::processInputStage (sine1k.data(), static_cast<int> (sine1k.size()), sr, cfg12, q12, outRate);

        bool allOnGrid = true;
        double sigPow = 0.0, errPow = 0.0;
        for (size_t i = 0; i < q12.size(); ++i)
        {
            const double scaled = static_cast<double> (q12[i]) * 2048.0;
            if (std::abs (scaled - std::round (scaled)) > 1e-4)
                allOnGrid = false;
            const double s = sine1k[i];
            const double e = q12[i] - s;
            sigPow += s * s;
            errPow += e * e;
        }
        const double snrDb = 10.0 * std::log10 (sigPow / std::max (1e-20, errPow));
        std::cout << "INFO: 12-bit ADC measured SNR = " << snrDb << " dB\n";
        check (allOnGrid, "12-bit ADC outputs land exactly on [-2048, 2047]/2048 grid");
        check (snrDb > 69.0 && snrDb < 76.0, "12-bit ADC SNR matches theoretical ~71-74 dB");

        // 3b. Variable-bandwidth anti-aliasing LPF at 10 kHz vs 20 kHz vs 44.1 kHz
        const auto sine8k = makeSine (sr / 4, 8000.0, sr, 0.7f);
        auto rmsAtRate = [&] (double targetSr)
        {
            s950::headless::InputStageConfig c;
            c.enabled          = true;
            c.targetSampleRate = targetSr;
            c.antiAliasFilter  = true;
            c.bitDepth         = 12;
            std::vector<float> out;
            int r = 0;
            s950::headless::processInputStage (sine8k.data(), static_cast<int> (sine8k.size()), sr, c, out, r);
            return rmsRange (out, static_cast<int> (out.size() / 4), static_cast<int> (out.size()));
        };

        const double rms10k = rmsAtRate (10000.0);
        const double rms20k = rmsAtRate (20000.0);
        const double rms44k = rmsAtRate (44100.0);
        std::cout << "INFO: 8 kHz tone RMS -> 10kHz=" << rms10k << ", 20kHz=" << rms20k << ", 44.1kHz=" << rms44k << "\n";
        check (rms10k < 0.08 && rms20k > 0.35 && rms44k > 0.45,
               "Pre-ADC anti-aliasing filter rolls off 8 kHz at 10 kHz rate while preserving at 20/44.1 kHz");

        // 3c. Hot analog drive (+18 dB) saturates cleanly within [-1, +1] and is deterministic via JSON
        const auto drum = makeSine (sr / 4, 150.0, sr, 0.8f);
        const float* bufs[1]  = { drum.data() };
        const int    lens[1]  = { static_cast<int> (drum.size()) };
        const int    rates[1] = { sr };
        const char*  names[1] = { "kick" };

        const std::string hotJson = R"({
            "name": "HOT_ADC",
            "gain": 1.0,
            "input_stage": {
                "enabled": true,
                "sample_rate": 16000,
                "input_gain_db": 18.0,
                "clip_knee": 0.35,
                "asymmetry": 0.08,
                "anti_alias": true,
                "bit_depth": 12
            },
            "keygroups": [
                { "sample": "kick", "low_key": 36, "high_key": 36, "root_pitch": 36, "one_shot": true, "constant_pitch": true, "zone_filter": 99 }
            ],
            "midi": [
                { "type": "note_on", "note": 36, "velocity": 127, "sample": 0 }
            ]
        })";

        std::vector<float> h1 (4000, 0.0f), h2 (4000, 0.0f);
        char errBuf[256] {};
        check (s950_render_memory (hotJson.c_str(), nullptr, bufs, lens, rates, names, 1, h1.data(), nullptr, 4000, sr, errBuf, 256) == 0,
               "Hot input_stage JSON render succeeds");
        s950_render_memory (hotJson.c_str(), nullptr, bufs, lens, rates, names, 1, h2.data(), nullptr, 4000, sr, errBuf, 256);
        check (std::memcmp (h1.data(), h2.data(), h1.size() * sizeof (float)) == 0,
               "Hot input_stage render is bit-exact deterministic");

        float maxAbs = 0.0f;
        for (float v : h1) maxAbs = std::max (maxAbs, std::abs (v));
        check (maxAbs > 0.7f && maxAbs <= 1.0f, "Hot +18 dB drive saturates cleanly within [-1, +1]");
    }

    // 4. Issue #3 tests: Variable-clock ZOH DAC imaging vs Linear interpolation
    {
        // A 22050 Hz sample holding an 8000 Hz sine, played back -24 semitones (1/4 rate = 5512.5 Hz).
        // Fundamental moves to 2000 Hz; first DAC image sits at 5512.5 - 2000 = 3512.5 Hz (well below TopHz 16311 Hz).
        // Hardware ZOH (sinc) produces ~7.4 dB stronger upper imaging at 3512.5 Hz than linear interpolation (sinc^2).
        constexpr int srcSr = 22050;
        const auto tone8k = makeSine (srcSr, 8000.0, srcSr, 0.8f);
        const float* bufs[1]  = { tone8k.data() };
        const int    lens[1]  = { static_cast<int> (tone8k.size()) };
        const int    rates[1] = { srcSr };
        const char*  names[1] = { "tone" };

        auto makeDacJson = [] (const std::string& mode, int os)
        {
            return std::string ("{\"name\":\"DAC\",\"gain\":1.0,\"dac_mode\":\"") + mode
                 + "\",\"dac_oversample\":" + std::to_string (os)
                 + ",\"keygroups\":[{\"sample\":\"tone\",\"low_key\":0,\"high_key\":127,\"root_pitch\":60,\"zone_filter\":99}]"
                 + ",\"midi\":[{\"type\":\"note_on\",\"note\":36,\"velocity\":127,\"sample\":0}]}";
        };

        auto dftMag = [] (const std::vector<float>& x, int start, int count, double freqHz, double fs)
        {
            double re = 0.0, im = 0.0;
            const double w = 2.0 * 3.14159265358979323846 * freqHz / fs;
            for (int i = 0; i < count; ++i)
            {
                const double s = x[static_cast<size_t> (start + i)];
                re += s * std::cos (w * i);
                im -= s * std::sin (w * i);
            }
            return 2.0 * std::sqrt (re * re + im * im) / count;
        };

        const int N = 16384;
        std::vector<float> linOut (N, 0.0f), zohOut (N, 0.0f);
        char errBuf[256] {};
        check (s950_render_memory (makeDacJson ("linear", 1).c_str(), nullptr, bufs, lens, rates, names, 1, linOut.data(), nullptr, N, sr, errBuf, 256) == 0,
               "DAC linear render succeeds");
        check (s950_render_memory (makeDacJson ("zoh", 2).c_str(), nullptr, bufs, lens, rates, names, 1, zohOut.data(), nullptr, N, sr, errBuf, 256) == 0,
               "DAC ZOH (2x oversampled) render succeeds");

        const double linImg = dftMag (linOut, 2048, 8192, 3512.5, sr);
        const double zohImg = dftMag (zohOut, 2048, 8192, 3512.5, sr);
        const double diffDb = 20.0 * std::log10 (std::max (1e-12, zohImg) / std::max (1e-12, linImg));
        std::cout << "INFO: -24st DAC image at 3512.5 Hz -> linear=" << linImg << ", zoh=" << zohImg
                  << " (ZOH +" << diffDb << " dB stronger)\n";
        check (diffDb > 5.0 && diffDb < 10.0, "ZOH produces authentic sinc imaging (+5 to +10 dB over linear sinc^2)");
    }

    // 5. Issue #4 tests: MF6CN-50 filter saturation & analog output stage
    {
        const auto sine400 = makeSine (sr / 2, 400.0, sr, 0.9f);
        const float* bufs[1]  = { sine400.data() };
        const int    lens[1]  = { static_cast<int> (sine400.size()) };
        const int    rates[1] = { sr };
        const char*  names[1] = { "s400" };

        auto dftMag = [] (const std::vector<float>& x, int start, int count, double freqHz, double fs)
        {
            double re = 0.0, im = 0.0;
            const double w = 2.0 * 3.14159265358979323846 * freqHz / fs;
            for (int i = 0; i < count; ++i)
            {
                const double s = x[static_cast<size_t> (start + i)];
                re += s * std::cos (w * i);
                im -= s * std::sin (w * i);
            }
            return 2.0 * std::sqrt (re * re + im * im) / count;
        };

        auto makeSatJson = [] (double fsat, double odrv, int cutoff, int vcfAmt)
        {
            return std::string ("{\"name\":\"SAT\",\"gain\":1.0,\"filter_saturation\":") + std::to_string (fsat)
                 + ",\"output_drive\":" + std::to_string (odrv)
                 + ",\"keygroups\":[{\"sample\":\"s400\",\"low_key\":0,\"high_key\":127,\"root_pitch\":60"
                 + ",\"zone_filter\":" + std::to_string (cutoff)
                 + ",\"vcf_attack\":20,\"vcf_decay\":40,\"vcf_sustain\":0,\"vcf_amount\":" + std::to_string (vcfAmt)
                 + "}]"
                 + ",\"midi\":[{\"type\":\"note_on\",\"note\":60,\"velocity\":127,\"sample\":0}]}";
        };

        const int N = 12000;
        std::vector<float> cleanOut (N, 0.0f), zeroSatOut (N, 0.0f), satOut (N, 0.0f), sweepOut (N, 0.0f);
        char errBuf[256] {};

        const std::string baseJson = "{\"name\":\"SAT\",\"gain\":1.0,\"keygroups\":[{\"sample\":\"s400\",\"low_key\":0,\"high_key\":127,\"root_pitch\":60,\"zone_filter\":99,\"vcf_attack\":20,\"vcf_decay\":40,\"vcf_sustain\":0,\"vcf_amount\":0}],\"midi\":[{\"type\":\"note_on\",\"note\":60,\"velocity\":127,\"sample\":0}]}";
        s950_render_memory (baseJson.c_str(), nullptr, bufs, lens, rates, names, 1, cleanOut.data(), nullptr, N, sr, errBuf, 256);
        s950_render_memory (makeSatJson (0.0, 0.0, 99, 0).c_str(), nullptr, bufs, lens, rates, names, 1, zeroSatOut.data(), nullptr, N, sr, errBuf, 256);
        check (std::memcmp (cleanOut.data(), zeroSatOut.data(), N * sizeof (float)) == 0,
               "Zero filter_saturation and output_drive is bit-exact with linear upstream");

        s950_render_memory (makeSatJson (0.7, 0.5, 99, 0).c_str(), nullptr, bufs, lens, rates, names, 1, satOut.data(), nullptr, N, sr, errBuf, 256);
        const double cleanH3 = dftMag (cleanOut, 2000, 8192, 1200.0, sr);
        const double satH3   = dftMag (satOut,   2000, 8192, 1200.0, sr);
        std::cout << "INFO: 400 Hz 3rd harmonic (1200 Hz) -> clean=" << cleanH3 << ", saturated=" << satH3 << "\n";
        check (satH3 > cleanH3 * 10.0 && satH3 > 0.01, "Filter + output saturation produces smooth 3rd harmonic warmth");

        // Stability under fast full-range cutoff sweep (311 Hz -> 16311 Hz)
        s950_render_memory (makeSatJson (1.0, 1.0, 10, 50).c_str(), nullptr, bufs, lens, rates, names, 1, sweepOut.data(), nullptr, N, sr, errBuf, 256);
        bool finiteAndBounded = true;
        for (float v : sweepOut)
            if (! std::isfinite (v) || std::abs (v) > 1.0001f) finiteAndBounded = false;
        check (finiteAndBounded, "Filter saturation remains unconditionally stable across full cutoff sweep");
    }

    // 6. Issue #5 tests: Akai S950/S1000 CYCLIC & INTELL jungle timestretch
    {
        const auto tone440 = makeSine (sr, 440.0, sr, 0.8f); // 1.0 s = 44100 samples

        auto testStretch = [&] (double ratio, bool intell, const char* label)
        {
            s950::headless::TimeStretchConfig ts;
            ts.enabled      = true;
            ts.intelligent  = intell;
            ts.ratio        = ratio;
            ts.cycleSamples = 1000;
            ts.width        = 1;
            ts.qual         = 30;

            std::vector<float> out;
            const auto t0 = std::chrono::steady_clock::now();
            s950::headless::processTimeStretch (tone440, sr, ts, out);
            const auto t1 = std::chrono::steady_clock::now();
            const double ms = std::chrono::duration<double, std::milli> (t1 - t0).count();

            const int expected = static_cast<int> (std::llround (sr * ratio));
            const bool lenOk = std::abs (static_cast<int> (out.size()) - expected) <= 1;

            // Verify fundamental pitch is preserved at 440 Hz (not shifted by ratio)
            double re = 0.0, im = 0.0;
            const int win = 8192;
            const int st  = std::max (0, static_cast<int> (out.size()) / 2 - win / 2);
            const double w440 = 2.0 * 3.14159265358979323846 * 440.0 / sr;
            for (int i = 0; i < win && st + i < static_cast<int> (out.size()); ++i)
            {
                re += out[static_cast<size_t> (st + i)] * std::cos (w440 * i);
                im -= out[static_cast<size_t> (st + i)] * std::sin (w440 * i);
            }
            const double mag440 = 2.0 * std::sqrt (re * re + im * im) / win;
            std::cout << "INFO: " << label << " (" << ratio << "x) -> len=" << out.size()
                      << ", mag440=" << mag440 << ", time=" << ms << " ms\n";
            check (lenOk && mag440 > 0.35, label);
        };

        testStretch (0.75, false, "CYCLIC 0.75x compression preserves duration and pitch");
        testStretch (1.25, false, "CYCLIC 1.25x expansion preserves duration and pitch");
        testStretch (1.50, false, "CYCLIC 1.50x expansion preserves duration and pitch");
        testStretch (1.50, true,  "INTELL 1.50x Akai ROM lag search preserves duration and pitch");

        // End-to-end JSON timestretch determinism
        const float* bufs[1]  = { tone440.data() };
        const int    lens[1]  = { static_cast<int> (tone440.size()) };
        const int    rates[1] = { sr };
        const char*  names[1] = { "brk" };
        const std::string tsJson = R"({
            "name": "JUNGLE_STRETCH",
            "gain": 0.9,
            "dac_mode": "zoh",
            "timestretch": { "enabled": true, "mode": "cyclic", "ratio": 1.35, "cycle_samples": 1200, "width": 1 },
            "keygroups": [
                { "sample": "brk", "low_key": 36, "high_key": 36, "root_pitch": 36, "one_shot": true, "constant_pitch": true, "zone_filter": 85 }
            ],
            "midi": [
                { "type": "note_on", "note": 36, "velocity": 127, "sample": 0 }
            ]
        })";

        std::vector<float> t1 (16000, 0.0f), t2 (16000, 0.0f);
        char errBuf[256] {};
        check (s950_render_memory (tsJson.c_str(), nullptr, bufs, lens, rates, names, 1, t1.data(), nullptr, 16000, sr, errBuf, 256) == 0,
               "JSON timestretch + ZOH render succeeds");
        s950_render_memory (tsJson.c_str(), nullptr, bufs, lens, rates, names, 1, t2.data(), nullptr, 16000, sr, errBuf, 256);
        check (std::memcmp (t1.data(), t2.data(), t1.size() * sizeof (float)) == 0,
               "JSON timestretch render is bit-exact deterministic");
    }

    // 7. Test Akai S-Series IR v2: shared samples[] pool, Soft/Loud velocity switch, reverse playback
    {
        auto softTone = makeSine (8000, 220.0, sr, 0.35f);
        auto loudTone = makeSine (8000, 880.0, sr, 0.85f);
        // Ramp sample to verify reverse playback puts energy at the start instead of the end
        std::vector<float> ramp (8000, 0.0f);
        for (int i = 0; i < 8000; ++i)
            ramp[static_cast<size_t> (i)] = (i < 4000) ? 0.0f : 0.8f * static_cast<float> (std::sin (2.0 * 3.14159265358979323846 * 440.0 * i / sr));

        const float* bufs[3]  = { softTone.data(), loudTone.data(), ramp.data() };
        const int    lens[3]  = { 8000, 8000, 8000 };
        const int    rates[3] = { sr, sr, sr };
        const char*  names[3] = { "soft_mem", "loud_mem", "ramp_mem" };

        const std::string v2Json = R"({
            "schema_version": "2.0.0",
            "model": "s950",
            "hardware": {
                "sample_rate_hz": 44100,
                "output_gain": 1.0,
                "dac_mode": "zoh",
                "dac_oversample": 2,
                "filter_saturation": 0.1,
                "output_drive": 0.05
            },
            "midi": { "basic_channel": 1, "omni": true, "pitch_bend_range_semitones": 7 },
            "global": { "master_tune_cents": 0.0 },
            "samples": [
                { "id": "S_SOFT", "name": "SOFT", "source": { "type": "memory", "uri": "soft_mem" }, "nominal_pitch": 36, "replay_mode": "one_shot", "time_direction": "normal" },
                { "id": "S_LOUD", "name": "LOUD", "source": { "type": "memory", "uri": "loud_mem" }, "nominal_pitch": 36, "replay_mode": "one_shot", "time_direction": "normal" },
                { "id": "S_REV",  "name": "REV",  "source": { "type": "memory", "uri": "ramp_mem" }, "nominal_pitch": 38, "replay_mode": "one_shot", "time_direction": "reverse" }
            ],
            "program": {
                "name": "IRV2_TEST",
                "positional_crossfade": false,
                "keygroups": [
                    {
                        "index": 1,
                        "low_key": 36,
                        "high_key": 36,
                        "velocity_switch_threshold": 90,
                        "zones": [
                            { "role": "soft", "sample_id": "S_SOFT", "loudness": 0, "filter": 99 },
                            { "role": "loud", "sample_id": "S_LOUD", "loudness": 0, "filter": 99 }
                        ],
                        "constant_pitch": true,
                        "one_shot": true
                    },
                    {
                        "index": 2,
                        "low_key": 38,
                        "high_key": 38,
                        "velocity_switch_threshold": 128,
                        "zones": [
                            { "role": "soft", "sample_id": "S_REV", "loudness": 0, "filter": 99 }
                        ],
                        "constant_pitch": true,
                        "one_shot": true
                    }
                ]
            },
            "global_trims": { "cutoff": 0, "resonance": 0 }
        })";

        const std::string midiSoft = R"([{ "type": "note_on", "note": 36, "velocity": 50, "sample": 0 }])";
        const std::string midiLoud = R"([{ "type": "note_on", "note": 36, "velocity": 110, "sample": 0 }])";
        const std::string midiRev  = R"([{ "type": "note_on", "note": 38, "velocity": 100, "sample": 0 }])";

        std::vector<float> outSoft (8000, 0.0f), outLoud (8000, 0.0f), outRev (8000, 0.0f);
        char errBuf[256] {};

        check (s950_render_memory (v2Json.c_str(), midiSoft.c_str(), bufs, lens, rates, names, 3, outSoft.data(), nullptr, 8000, sr, errBuf, 256) == 0,
               "IR v2 Soft velocity zone renders cleanly");
        check (s950_render_memory (v2Json.c_str(), midiLoud.c_str(), bufs, lens, rates, names, 3, outLoud.data(), nullptr, 8000, sr, errBuf, 256) == 0,
               "IR v2 Loud velocity zone renders cleanly");
        const double rmsSoft = rmsRange (outSoft, 200, 4000);
        const double rmsLoud = rmsRange (outLoud, 200, 4000);
        std::cout << "INFO: IR v2 vel switch -> soft=" << rmsSoft << ", loud=" << rmsLoud << "\n";
        check (rmsSoft > 0.1 && rmsLoud > rmsSoft * 1.5,
               "IR v2 velocity_switch_threshold switches Soft vs Loud zones cleanly");

        check (s950_render_memory (v2Json.c_str(), midiRev.c_str(), bufs, lens, rates, names, 3, outRev.data(), nullptr, 8000, sr, errBuf, 256) == 0,
               "IR v2 reverse sample renders cleanly");
        check (rmsRange (outRev, 200, 3000) > 0.3 && rmsRange (outRev, 5000, 7500) < 0.05,
               "IR v2 time_direction=reverse plays audio backwards");
    }

    // 8. Test S900 OS 4.0 Compressed Sample Format decoding in Disk.cpp
    {
        // Build a minimal valid 800K S900 DD floppy image containing 1 compressed sample (osver = 1)
        std::vector<unsigned char> img (819200, 0);

        // Directory slot 0 at offset 0x000 (24 bytes): name="COMPRTEST ", type='S', len=60+16, startBlock=4, osver=1
        const char* name = "COMPRTEST ";
        for (int i = 0; i < 10; ++i) img[static_cast<size_t> (i)] = static_cast<unsigned char> (name[i]);
        img[16] = 'S';
        const int fileLen = 60 + 16;
        img[17] = static_cast<unsigned char> (fileLen & 0xFF);
        img[18] = static_cast<unsigned char> ((fileLen >> 8) & 0xFF);
        img[19] = static_cast<unsigned char> ((fileLen >> 16) & 0xFF);
        img[20] = 4; // startBlock = 4
        img[21] = 0;
        img[22] = 1; // osver = 1 -> S900 compressed sample flag!
        img[23] = 0;

        // FAT entry for block 4 at 0x600 + 4*2 = 0x8000 (end of chain)
        img[0x600 + 8] = 0x00;
        img[0x600 + 9] = 0x80;

        // Sample header at block 4 (offset 4096): sampleCount=14, sampleRate=40000, tuning=960 (C3)
        const size_t blk = 4u * 1024u;
        for (int i = 0; i < 10; ++i) img[blk + static_cast<size_t> (i)] = static_cast<unsigned char> (name[i]);
        img[blk + 0x10] = 14; // sampleCount = 14
        img[blk + 0x14] = static_cast<unsigned char> (40000 & 0xFF);
        img[blk + 0x15] = static_cast<unsigned char> ((40000 >> 8) & 0xFF);
        img[blk + 0x16] = static_cast<unsigned char> (960 & 0xFF);
        img[blk + 0x17] = static_cast<unsigned char> ((960 >> 8) & 0xFF);
        img[blk + 0x1A] = 'O';

        // Encode 14 compressed samples into big-endian bitstream at blk + 60:
        // Group 1: code = 12 (n = 16 - 12 = 4 bits per magnitude)
        //   10 sign bits: all 0 (+)
        //   10 magnitudes (4-bit each): [1, 1, 1, 1, 1, 0, 0, 0, 0, 0]
        //   curInc becomes: 1, 2, 3, 4, 5, 5, 5, 5, 5, 5
        //   curVal becomes: 1, 3, 6, 10, 15, 20, 25, 30, 35, 40
        // Group 2: code = 4? No, code = 3 (run of 3 samples with curInc=5 -> 45, 50, 55) + code = 1 (1 sample -> 60)
        size_t bitPos = 0;
        auto putBits = [&] (int val, int numBits)
        {
            for (int i = 0; i < numBits; ++i, ++bitPos)
            {
                if (((val >> (numBits - 1 - i)) & 1) != 0)
                    img[blk + 60u + (bitPos >> 3)] |= static_cast<unsigned char> (1u << (7u - (bitPos & 7u)));
            }
        };

        putBits (12, 4);        // opcode 12 -> n = 4 bits
        putBits (0, 10);        // 10 positive sign bits
        const int mags[10] = { 1, 1, 1, 1, 1, 0, 0, 0, 0, 0 };
        for (int i = 0; i < 10; ++i) putBits (mags[i], 4);
        putBits (3, 4);         // opcode 3 -> 3 linear-ramp samples (45, 50, 55)
        putBits (1, 4);         // opcode 1 -> 1 linear-ramp sample (60)

        s950::Disk d;
        std::string derr;
        check (d.loadBytes ("COMPR_TEST.IMG", std::move (img), derr), "Load synthetic 800K S900 compressed disk");
        const auto* e = d.find ("COMPRTEST", 'S');
        check (e != nullptr && e->compressed, "Directory osver!=0 detected as S900 compressed sample");

        const auto words = e != nullptr ? d.sampleWords12 (*e) : std::vector<short> {};
        const short expected[14] = { 1, 3, 6, 10, 15, 20, 25, 30, 35, 40, 45, 50, 55, 60 };
        bool exactMatch = (words.size() == 14);
        for (size_t i = 0; i < 14 && exactMatch; ++i)
            if (words[i] != expected[i]) exactMatch = false;
        check (exactMatch, "S900 compressed sample 2nd-order delta-PCM decodes bit-exact 12-bit words");
    }

    // 9. Test Akai S1000 AKAII encoding, HD/CD-ROM ISO 8KB filesystem, 150B headers, buildPatch & IR v2.1 export
    {
        // 9a. AKAII 12-byte encode/decode round-trip
        unsigned char ak[12] {};
        s1000::Disk::encodeAkaii ("PIANO C3  -L", ak, 12);
        check (s1000::Disk::decodeAkaii (ak, 12) == "PIANO C3  -L", "S1000 AKAII 12-byte encode/decode round-trip");

        // 9b. Build a valid synthetic S1000 8KB-block HD/ISO image (8 blocks = 64 KB)
        constexpr size_t B = 8192u;
        std::vector<unsigned char> iso (8u * B, 0);
        auto put16 = [&] (size_t at, uint16_t v) { iso[at] = v & 0xFF; iso[at + 1] = (v >> 8) & 0xFF; };
        auto put24 = [&] (size_t at, uint32_t v) { iso[at] = v & 0xFF; iso[at + 1] = (v >> 8) & 0xFF; iso[at + 2] = (v >> 16) & 0xFF; };
        auto put32 = [&] (size_t at, uint32_t v) {
            for (size_t i = 0; i < 4; ++i) iso[at + i] = static_cast<unsigned char> ((v >> (8 * i)) & 0xFF);
        };

        // Partition A: 8 blocks, declared at 0x0000 and Partition Table at 0x4500 (numParts=1, size=8)
        put16 (0x0000, 8);
        put16 (0x4500, 1);
        put16 (0x4502, 8);

        // Volume 0 at 0x00CA: name="FACTORY VOL", type=1 (S1000), startBlock=3
        s1000::Disk::encodeAkaii ("FACTORY VOL", iso.data() + 0x00CA, 12);
        put16 (0x00CA + 12, 1);
        put16 (0x00CA + 14, 3);

        // Partition FAT at 0x070A: blocks 0..2 reserved (0x4000), block 3 vol-dir EOF (0xC000),
        // block 4 sample EOF (0x8000), block 5 program EOF (0x8000)
        put16 (0x070A + 0 * 2, 0x4000);
        put16 (0x070A + 1 * 2, 0x4000);
        put16 (0x070A + 2 * 2, 0x4000);
        put16 (0x070A + 3 * 2, 0xC000);
        put16 (0x070A + 4 * 2, 0x8000);
        put16 (0x070A + 5 * 2, 0x8000);

        // Volume Directory at block 3 (2 entries: sample 's' at block 4, program 'p' at block 5)
        const size_t volAt = 3u * B;
        s1000::Disk::encodeAkaii ("SINE440", iso.data() + volAt, 12);
        iso[volAt + 16] = 's';
        put24 (volAt + 17, 150 + 2000 * 2); // 150B header + 2000 16-bit frames
        put16 (volAt + 20, 4);

        s1000::Disk::encodeAkaii ("GRAND PIANO", iso.data() + volAt + 24, 12);
        iso[volAt + 24 + 16] = 'p';
        put24 (volAt + 24 + 17, 300); // 150B program header + 150B keygroup
        put16 (volAt + 24 + 20, 5);

        // Block 4: 150-byte S1000 Sample Header (SHIDENT=3) + 2000 16-bit LE 440 Hz sine frames
        const size_t sAt = 4u * B;
        iso[sAt + 0]  = 3;    // SHIDENT
        iso[sAt + 1]  = 1;    // SBANDW = 20 kHz
        iso[sAt + 2]  = 60;   // SPITCH = C3
        s1000::Disk::encodeAkaii ("SINE440", iso.data() + sAt + 3, 12);
        iso[sAt + 15] = 0x80; // SSRVLD
        iso[sAt + 16] = 1;    // SLOOPS = 1
        iso[sAt + 19] = 0;    // SPTYPE = loop in release
        put32 (sAt + 26, 2000); // SLNGTH
        put32 (sAt + 30, 0);    // SSTART
        put32 (sAt + 34, 2000); // SMPEND
        put32 (sAt + 38, 1900); // LOOP[0].loopAt
        put32 (sAt + 44, 500);  // LOOP[0].length
        put16 (sAt + 48, 9999); // LOOP[0].dwellMs = HOLD
        put16 (sAt + 138, 44100); // SSRATE

        for (int i = 0; i < 2000; ++i)
        {
            const int16_t v = static_cast<int16_t> (22000.0 * std::sin (2.0 * 3.14159265358979323846 * 440.0 * i / 44100.0));
            put16 (sAt + 150u + static_cast<size_t> (i) * 2u, static_cast<uint16_t> (v));
        }

        // Block 5: 150-byte S1000 Program Header (PRIDENT=1) + 150-byte Keygroup (KIDENT=2)
        const size_t pAt = 5u * B;
        iso[pAt + 0]  = 1;    // PRIDENT
        s1000::Disk::encodeAkaii ("GRAND PIANO", iso.data() + pAt + 3, 12);
        iso[pAt + 17] = 15;   // POLYPH -> 16 voices
        iso[pAt + 19] = 21;   // PLAYLO
        iso[pAt + 20] = 127;  // PLAYHI
        iso[pAt + 23] = 99;   // STEREO
        iso[pAt + 25] = 99;   // PRLOUD
        iso[pAt + 41] = 1;    // KXFADE = ON
        iso[pAt + 42] = 1;    // GROUPS = 1

        const size_t kAt = pAt + 150u;
        iso[kAt + 0]  = 2;    // KIDENT
        iso[kAt + 3]  = 36;   // LONOTE
        iso[kAt + 4]  = 84;   // HINOTE
        iso[kAt + 7]  = 99;   // FILFRQ
        iso[kAt + 14] = 99;   // SUSTN1
        iso[kAt + 142] = 1;   // VXFADE = ON

        // Zone 1 (0..63) & Zone 2 (64..127)
        s1000::Disk::encodeAkaii ("SINE440", iso.data() + kAt + 34, 12);
        iso[kAt + 34 + 12] = 0;   iso[kAt + 34 + 13] = 63;
        s1000::Disk::encodeAkaii ("SINE440", iso.data() + kAt + 58, 12);
        iso[kAt + 58 + 12] = 64;  iso[kAt + 58 + 13] = 127;

        s1000::Disk s1k;
        std::string s1err;
        check (s1000::Disk::looksLikeS1000 (iso), "looksLikeS1000 detects 8KB HD/ISO partition image");
        check (s1k.loadBytes ("TEST_S1000.ISO", std::move (iso), s1err), "s1000::Disk loads synthetic S1000 HD/ISO image");
        check (s1k.getPartitions().size() == 1 && s1k.getPartitions()[0].volumes.size() == 1
               && s1k.getPartitions()[0].volumes[0].name == "FACTORY VOL",
               "S1000 Partition A -> Volume FACTORY VOL parsed cleanly");

        const auto& files = s1k.getPartitions()[0].volumes[0].files;
        check (files.size() == 2 && files[0].type == 's' && files[1].type == 'p',
               "S1000 volume file directory parsed sample and program entries");

        s1000::Disk::ProgramHeader ph;
        std::vector<s1000::Disk::Keygroup> kgs;
        check (s1k.parseProgram (0, files[1], ph, kgs) && ph.polyphony == 16 && kgs.size() == 1 && kgs[0].velocityCrossfade,
               "S1000 150B Program & Keygroup headers (poly=16, VXFADE=ON, 2 zones) parsed cleanly");

        auto patch = s1k.buildPatch (0, 0, files[1]);
        check (patch != nullptr && patch->keygroups.size() == 2, "S1000 buildPatch compiles 2 velocity-zone KeygroupPatch entries");

        s950::Engine eng (44100.0);
        eng.setPatch (patch);
        eng.noteOn (60, 100, 0);
        std::vector<float> s1l (4000, 0.0f), s1r (4000, 0.0f);
        eng.render (s1l.data(), s1r.data(), 4000);
        check (rmsRange (s1l, 200, 3500) > 0.15, "S1000 ISO program renders audible 16-bit PCM through Engine");

        const std::string ir21 = s1k.exportProgramToIrV2 (0, 0, files[1]);
        check (ir21.find ("\"schema_version\": \"2.1.0\"") != std::string::npos
               && ir21.find ("\"model\": \"s1000\"") != std::string::npos
               && ir21.find ("\"digital_18db_lowpass\"") != std::string::npos,
               "S1000 exportProgramToIrV2 emits valid IR v2.1 JSON");
    }

    // 10. Test Akai S1000 Phase 2 DSP: Filter18dB vs 36dB slope, Stereo audioR + Pan, 16-voice polyphony, VXFADE
    {
        // 10a. Verify Filter18dB (3-pole 18 dB/oct) rolls off ~18 dB gentler than Butterworth (6-pole 36 dB/oct) at 2x cutoff
        s950::Filter18dB  f18;
        s950::Butterworth f36;
        f18.reset(); f18.setCutoff (1000.0, 44100.0);
        f36.reset(); f36.setCutoff (1000.0, 44100.0, 0.0, 0.0);

        auto tone2k = makeSine (4000, 2000.0, 44100.0, 0.8f); // 1 octave above 1000 Hz cutoff
        std::vector<float> o18 (4000), o36 (4000);
        for (size_t i = 0; i < 4000; ++i)
        {
            o18[i] = static_cast<float> (f18.process (tone2k[i]));
            o36[i] = static_cast<float> (f36.process (tone2k[i]));
        }
        const double r18 = rmsRange (o18, 1000, 3800);
        const double r36 = rmsRange (o36, 1000, 3800);
        const double dbDiff = 20.0 * std::log10 (std::max (1e-9, r18) / std::max (1e-9, r36));
        std::cout << "INFO: 1 oct above 1kHz cutoff -> 18dB=" << r18 << ", 36dB=" << r36 << " (diff=" << dbDiff << " dB)\n";
        check (dbDiff > 14.0 && dbDiff < 22.0, "S1000 Filter18dB rolls off ~18 dB/oct gentler than S950 36 dB/oct");

        // 10b. Stereo audioR + Pan + 16-voice polyphony + VXFADE via IR v2.1 JSON
        auto leftTone  = makeSine (8000, 330.0, sr, 0.8f);
        auto rightTone = makeSine (8000, 990.0, sr, 0.8f);
        std::vector<float> zeroBuf (8000, 0.0f);

        const float* bufs[3]  = { leftTone.data(), rightTone.data(), zeroBuf.data() };
        const int    lens[3]  = { 8000, 8000, 8000 };
        const int    rates[3] = { sr, sr, sr };
        const char*  names[3] = { "st_L", "st_R", "silent" };

        const std::string s1000Json = R"({
            "schema_version": "2.1.0",
            "model": "s1000",
            "hardware": { "sample_rate_hz": 44100, "output_gain": 1.0, "polyphony": 16, "filter_topology": "digital_18db_lowpass" },
            "samples": [
                { "id": "ST", "name": "STEREO", "source": { "type": "memory", "uri": "st_L", "uri_right": "st_R" }, "nominal_pitch": 60, "replay_mode": "one_shot" },
                { "id": "Z0", "name": "SILENT", "source": { "type": "memory", "uri": "silent" }, "nominal_pitch": 60, "replay_mode": "one_shot" }
            ],
            "program": {
                "name": "S1000_DSP_TEST",
                "polyphony": 16,
                "pan": 0,
                "keygroups": [
                    {
                        "index": 1, "low_key": 36, "high_key": 84,
                        "velocity_crossfade": true,
                        "zones": [
                            { "sample_id": "Z0", "velocity_low": 0,  "velocity_high": 80,  "filter": 99, "pan": 0 },
                            { "sample_id": "ST", "velocity_low": 40, "velocity_high": 127, "filter": 99, "pan": 0 }
                        ],
                        "one_shot": true
                    }
                ]
            }
        })";

        // Verify VXFADE: vel=60 is midpoint of [40,80] overlap (50% of ST) vs vel=100 (100% of ST)
        const std::string mMid  = R"([{ "type": "note_on", "note": 60, "velocity": 60,  "sample": 0 }])";
        const std::string mFull = R"([{ "type": "note_on", "note": 60, "velocity": 100, "sample": 0 }])";
        std::vector<float> lMid (4000), rMid (4000), lFull (4000), rFull (4000);
        char eb[256] {};
        check (s950_render_memory (s1000Json.c_str(), mMid.c_str(),  bufs, lens, rates, names, 3, lMid.data(),  rMid.data(),  4000, sr, eb, 256) == 0,
               "S1000 IR v2.1 stereo VXFADE midpoint render succeeds");
        check (s950_render_memory (s1000Json.c_str(), mFull.c_str(), bufs, lens, rates, names, 3, lFull.data(), rFull.data(), 4000, sr, eb, 256) == 0,
               "S1000 IR v2.1 stereo VXFADE full render succeeds");

        const double rmsMid  = rmsRange (lMid,  200, 3500);
        const double rmsFull = rmsRange (lFull, 200, 3500);
        const double ratio   = rmsMid / std::max (1e-9, rmsFull);
        std::cout << "INFO: S1000 VXFADE midpoint ratio=" << ratio << " (expected ~0.50)\n";
        check (ratio > 0.35 && ratio < 0.65, "S1000 VXFADE crossfades overlapping velocity zone cleanly");

        // Verify L and R stereo channels are distinct (330 Hz on L vs 990 Hz on R)
        double diffSq = 0.0;
        for (int i = 200; i < 3500; ++i)
        {
            const double d = lFull[static_cast<size_t> (i)] - rFull[static_cast<size_t> (i)];
            diffSq += d * d;
        }
        check (std::sqrt (diffSq / 3300.0) > 0.2, "S1000 stereo audioR preserves distinct Left and Right channels");

        // 10c. Verify 16-voice polyphony (12 simultaneous notes stay active without stealing!)
        auto p16 = std::make_shared<s950::Patch>();
        p16->name = "POLY16";
        p16->filterTopology = s950::FilterTopology::Digital18dB;
        p16->defaultPolyphony = 16;
        auto s16 = std::make_shared<s950::Sound>();
        s16->name = "T"; s16->audio = leftTone; s16->sourceRate = sr; s16->rootPitch = 60.0;
        s950::KeygroupPatch kg16;
        kg16.keygroupIndex = 0; kg16.lowKey = 0; kg16.highKey = 127; kg16.sound = s16; kg16.zoneFilter = 99;
        p16->keygroups.push_back (kg16);

        s950::Engine e16 (sr);
        e16.setPatch (p16);
        for (int n = 48; n < 60; ++n) e16.noteOn (n, 100, 0); // 12 simultaneous notes
        std::vector<float> tmpL (512), tmpR (512);
        e16.render (tmpL.data(), tmpR.data(), 512);
        check (e16.getActiveVoices() == 12, "S1000 16-voice engine sustains 12 simultaneous voices without stealing");
    }

    // 11. Trim start and end points: a note begins at the start point and stops at the end
    //     point, and the audio outside them is still there when the points are taken away.
    {
        const int sr = 44100;
        std::vector<float> body (12000, 0.0f);
        for (int i = 4000; i < 8000; ++i) body[static_cast<size_t> (i)] = 0.8f * std::sin (2.0 * 3.14159265358979 * 440.0 * i / sr);
        for (int i = 8000; i < 12000; ++i) body[static_cast<size_t> (i)] = 0.8f * std::sin (2.0 * 3.14159265358979 * 880.0 * i / sr);

        auto renderWith = [&] (int from, int to)
        {
            auto snd = std::make_shared<s950::Sound>();
            snd->name = "TRIM"; snd->audio = body; snd->sourceRate = sr; snd->rootPitch = 60.0;
            snd->playFrom = from; snd->playTo = to;
            s950::KeygroupPatch kg;
            kg.keygroupIndex = 0; kg.lowKey = 0; kg.highKey = 127; kg.sound = snd; kg.zoneFilter = 99;
            auto pt = std::make_shared<s950::Patch>();
            pt->name = "TRIM"; pt->keygroups.push_back (kg);
            s950::Engine e (sr);
            e.setPatch (pt);
            e.noteOn (60, 127, 0);
            std::vector<float> l (14000), r (14000);
            for (int at = 0; at < 14000; at += 500) e.render (l.data() + at, r.data() + at, 500);
            return l;
        };
        auto rms = [] (const std::vector<float>& x, int a, int b)
        {
            double acc = 0.0;
            for (int i = a; i < b; ++i) acc += static_cast<double> (x[static_cast<size_t> (i)]) * x[static_cast<size_t> (i)];
            return std::sqrt (acc / (b - a));
        };

        const auto whole = renderWith (0, 0);
        const auto part  = renderWith (4000, 8000);
        check (rms (whole, 500, 3500) < 0.001 && rms (whole, 9000, 11500) > 0.05,
               "With no trim points the whole sample plays (silent lead-in, then to its end)");
        check (rms (part, 500, 3500) > 0.05, "A note begins at the trim start point");
        check (rms (part, 4600, 11500) < 0.001, "A note stops at the trim end point");
    }

    // 12. A saved program loads back as it was: the sample as it stands, its loop, its trim
    //     points, its recorded pitch and its replay mode.
    {
        const int sr = 32000;
        auto snd = std::make_shared<s950::Sound>();
        snd->name = "SAVED"; snd->sourceRate = sr; snd->rootPitch = 35.0;
        snd->audio.resize (9000);
        for (size_t i = 0; i < snd->audio.size(); ++i) snd->audio[i] = 0.5f * std::sin (0.01 * static_cast<double> (i)) * (1.0 - i / 9000.0);
        snd->loops = true; snd->alternates = true; snd->loopFrom = 3000; snd->loopTo = 7000; snd->loopSmoothed = 64;
        snd->playFrom = 500; snd->playTo = 8000;

        s950::KeygroupPatch kg;
        kg.keygroupIndex = 0; kg.lowKey = 24; kg.highKey = 48; kg.sound = snd; kg.zoneFilter = 77; kg.vcaRelease = 15;
        s950::Patch pt; pt.name = "SAVE TEST"; pt.keygroups.push_back (kg);

        const std::string wav = "/tmp/s950_headless_test_saved.wav";
        std::string err;
        check (s950::headless::writeWav (wav, snd->audio.data(), nullptr, 9000, sr, true, err), "Saved sample written");

        s950::headless::LoadedProgram::SampleMeta m;
        m.id = "SAMPLE_1"; m.name = snd->name; m.sourceUri = wav; m.nominalPitch = snd->rootPitch;
        m.sourceRate = sr; m.writeRate = true; m.endFrame = 9000;
        m.loops = true; m.alternates = true; m.loopFrom = 3000; m.loopTo = 7000; m.loopSmoothed = 64;
        m.playFrom = 500; m.playTo = 8000;
        const std::string text = s950::headless::serializeProgramV2 (pt, { m }, 44100.0, 0.7, 0, 1, 0.0f, 0.0f, 2.0, 0.0, s950::Trims {});

        s950::headless::Json root;
        s950::headless::LoadedProgram back;
        const bool parsed = s950::headless::parseJson (text, root, err)
                         && s950::headless::loadProgramFromJson (root, {}, back, err);
        check (parsed && back.patch != nullptr && back.patch->keygroups.size() == 1, "Saved program parses and loads");
        if (parsed && back.patch != nullptr && ! back.patch->keygroups.empty() && back.patch->keygroups[0].sound != nullptr)
        {
            const auto& k = back.patch->keygroups[0];
            const auto& b = *k.sound;
            check (b.audio == snd->audio && b.sourceRate == sr, "Saved sample audio and rate come back exactly");
            check (b.loops && b.alternates && b.loopFrom == 3000 && b.loopTo == 7000 && b.loopSmoothed == 64, "Saved loop comes back");
            check (b.playFrom == 500 && b.playTo == 8000, "Saved trim points come back");
            check (b.rootPitch == 35.0 && k.lowKey == 24 && k.highKey == 48 && k.zoneFilter == 77 && k.vcaRelease == 15,
                   "Saved pitch, key span, filter and release come back");
        }
        else
            check (false, err.c_str());

        // The same program naming its sample relative to the program's own folder.
        m.sourceUri = "s950_headless_test_saved.wav";
        const std::string relText = s950::headless::serializeProgramV2 (pt, { m }, 44100.0, 0.7, 0, 1, 0.0f, 0.0f, 2.0, 0.0, s950::Trims {});
        s950::headless::Json relRoot;
        s950::headless::LoadedProgram relBack;
        check (s950::headless::parseJson (relText, relRoot, err)
                   && s950::headless::loadProgramFromJson (relRoot, {}, relBack, err, "/tmp"),
               "Relative sample path loads against the program folder");
        check (! s950::headless::loadProgramFromJson (relRoot, {}, relBack, err),
               "Relative sample path without a program folder is not found");
    }

    // Issue #28: the S2800's end-of-sample fade, behind "end_fade"
    {
        // A steady tone 0.4 s long. Level is read over 4 ms windows; the first is well
        // before the fade, the second sits 30 ms before the end, where the machine measured
        // 34 dB down (61 ms before the end it starts, 1.08 dB per ms).
        const auto tone = makeSine (static_cast<int> (0.4 * sr), 1000.0, sr, 0.5f);
        const float* bufs[1]  = { tone.data() };
        const int    lens[1]  = { static_cast<int> (tone.size()) };
        const int    rates[1] = { sr };
        const char*  names[1] = { "tone" };

        auto render = [&] (const std::string& flag, int note)
        {
            const std::string json = std::string ("{\"name\":\"FADE\",\"model\":\"s1000\",\"gain\":1.0,") + flag
                + "\"keygroups\":[{\"sample\":\"tone\",\"low_key\":36,\"high_key\":84,\"root_pitch\":60,\"one_shot\":true,\"zone_filter\":99}],"
                + "\"midi\":[{\"type\":\"note_on\",\"note\":" + std::to_string (note) + ",\"velocity\":127,\"sample\":0}]}";
            std::vector<float> out (sr, 0.0f);
            char errBuf[256] {};
            s950_render_memory (json.c_str(), nullptr, bufs, lens, rates, names, 1, out.data(), nullptr, sr, sr, errBuf, 256);
            return out;
        };
        auto rmsDb = [&] (const std::vector<float>& x, double atSeconds)
        {
            const int from = static_cast<int> (atSeconds * sr), len = sr / 250;
            double sum = 0.0;
            for (int i = from; i < from + len; ++i) sum += static_cast<double> (x[i]) * x[i];
            return 10.0 * std::log10 (sum / len + 1e-20);
        };

        const auto off  = render ("", 60);
        const auto off2 = render ("\"end_fade\":false,", 60);
        const auto on   = render ("\"end_fade\":true,", 60);
        const auto low  = render ("\"end_fade\":true,", 48);   // an octave down: 0.8 s long

        check (std::memcmp (off.data(), off2.data(), off.size() * sizeof (float)) == 0,
               "end_fade is off unless a programme asks for it");
        check (std::abs (rmsDb (off, 0.37) - rmsDb (off, 0.20)) < 0.5,
               "Without end_fade a sample holds its level to the end");
        check (std::abs (rmsDb (on, 0.20) - rmsDb (off, 0.20)) < 0.1,
               "end_fade leaves the body of the sample alone");

        const double drop = rmsDb (on, 0.20) - rmsDb (on, 0.37 - 0.002);
        check (drop > 31.0 && drop < 37.0, "end_fade: 34 dB down 30 ms before the sample's end");

        const double dropLow = rmsDb (low, 0.40) - rmsDb (low, 0.77 - 0.002);
        check (std::abs (rmsDb (low, 0.70) - rmsDb (low, 0.40)) < 0.5 && dropLow > 31.0 && dropLow < 37.0,
               "end_fade is a time, not a count of frames: the same 30 ms an octave down");
    }


    // The older program format honours "model" too.
    {
        const std::vector<float> audio (64, 0.0f);
        const std::unordered_map<std::string, s950::headless::MemorySampleView> mem { { "a", { audio.data(), 64, 44100 } } };
        auto load = [&] (const std::string& model)
        {
            s950::headless::Json root;
            s950::headless::LoadedProgram out;
            std::string err;
            const std::string text = "{\"model\":\"" + model + "\",\"keygroups\":[{\"sample\":\"a\"}]}";
            const bool ok = s950::headless::parseJson (text, root, err) && s950::headless::loadProgramFromJson (root, mem, out, err);
            return ok ? out.patch : nullptr;
        };
        const auto s1000 = load ("s1000"), s950p = load ("s950");
        check (s1000 != nullptr && s1000->filterTopology == s950::FilterTopology::Digital18dB && s1000->defaultPolyphony == 16,
               "Older format with model s1000 gets the 18 dB filter and 16 voices");
        check (s950p != nullptr && s950p->filterTopology == s950::FilterTopology::Analog36dB,
               "Older format with model s950 keeps the 36 dB filter");
    }

    if (failures > 0)
    {
        std::cerr << failures << " test(s) failed.\n";
        return 1;
    }

    std::cout << "ALL HEADLESS TESTS PASSED\n";
    return 0;
}
