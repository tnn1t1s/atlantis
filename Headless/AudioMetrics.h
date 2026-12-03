#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace s950::headless
{
    struct AudioScore
    {
        double totalLoss = 0.0;
        double stftSc    = 0.0; // Multi-resolution spectral convergence
        double stftLogL1 = 0.0; // Multi-resolution log-magnitude L1
        double onsetL1   = 0.0; // Short-time transient/onset envelope L1
        double rmsL1     = 0.0; // Frame-level RMS dynamics L1
        double lowBand   = 0.0; // Log-mag L1 < 250 Hz (sub/kick weight)
        double midBand   = 0.0; // Log-mag L1 250..4000 Hz (snare/body/crunch)
        double highBand  = 0.0; // Log-mag L1 > 4000 Hz (hats/ZOH imaging/air)
    };

    namespace detail
    {
        /// In-place radix-2 Cooley-Tukey FFT (N must be a power of two).
        inline void fftRadix2 (std::vector<double>& re, std::vector<double>& im)
        {
            const int n = static_cast<int> (re.size());
            for (int i = 1, j = 0; i < n; ++i)
            {
                int bit = n >> 1;
                for (; j & bit; bit >>= 1) j ^= bit;
                j ^= bit;
                if (i < j)
                {
                    std::swap (re[static_cast<size_t> (i)], re[static_cast<size_t> (j)]);
                    std::swap (im[static_cast<size_t> (i)], im[static_cast<size_t> (j)]);
                }
            }

            const double pi = 3.14159265358979323846;
            for (int len = 2; len <= n; len <<= 1)
            {
                const double ang = -2.0 * pi / len;
                const double wLenRe = std::cos (ang);
                const double wLenIm = std::sin (ang);

                for (int i = 0; i < n; i += len)
                {
                    double wRe = 1.0, wIm = 0.0;
                    const int half = len >> 1;
                    for (int j = 0; j < half; ++j)
                    {
                        const size_t u = static_cast<size_t> (i + j);
                        const size_t v = static_cast<size_t> (i + j + half);
                        const double tRe = re[v] * wRe - im[v] * wIm;
                        const double tIm = re[v] * wIm + im[v] * wRe;
                        re[v] = re[u] - tRe;
                        im[v] = im[u] - tIm;
                        re[u] += tRe;
                        im[u] += tIm;
                        const double nextRe = wRe * wLenRe - wIm * wLenIm;
                        wIm = wRe * wLenIm + wIm * wLenRe;
                        wRe = nextRe;
                    }
                }
            }
        }
    }

    /// Computes a composite multi-resolution STFT + onset + RMS + per-band diagnostic loss
    /// between a candidate mono buffer and a target mono buffer of length `numFrames`.
    inline AudioScore scoreAudioBuffers (const float* cand,
                                         const float* target,
                                         int numFrames,
                                         double sampleRate)
    {
        AudioScore s;
        if (cand == nullptr || target == nullptr || numFrames <= 0)
            return s;

        constexpr int fftSizes[3] = { 256, 1024, 2048 };
        constexpr double eps = 1e-5;
        const double pi = 3.14159265358979323846;

        double totalSc = 0.0, totalLog = 0.0;
        double lowSum = 0.0, midSum = 0.0, highSum = 0.0;
        int lowCnt = 0, midCnt = 0, highCnt = 0;

        for (int fIdx = 0; fIdx < 3; ++fIdx)
        {
            const int N   = fftSizes[fIdx];
            const int hop = N / 4;
            if (numFrames < N) continue;

            std::vector<double> win (static_cast<size_t> (N));
            for (int i = 0; i < N; ++i)
                win[static_cast<size_t> (i)] = 0.5 * (1.0 - std::cos (2.0 * pi * i / (N - 1)));

            std::vector<double> cRe (static_cast<size_t> (N)), cIm (static_cast<size_t> (N));
            std::vector<double> tRe (static_cast<size_t> (N)), tIm (static_cast<size_t> (N));

            double diffSq = 0.0, targSq = 0.0, logSum = 0.0;
            int binsCounted = 0;
            const int half = N / 2 + 1;

            for (int pos = 0; pos + N <= numFrames; pos += hop)
            {
                for (int i = 0; i < N; ++i)
                {
                    const double w = win[static_cast<size_t> (i)];
                    cRe[static_cast<size_t> (i)] = cand[pos + i] * w;
                    cIm[static_cast<size_t> (i)] = 0.0;
                    tRe[static_cast<size_t> (i)] = target[pos + i] * w;
                    tIm[static_cast<size_t> (i)] = 0.0;
                }

                detail::fftRadix2 (cRe, cIm);
                detail::fftRadix2 (tRe, tIm);

                for (int b = 0; b < half; ++b)
                {
                    const size_t idx = static_cast<size_t> (b);
                    const double cm = std::sqrt (cRe[idx] * cRe[idx] + cIm[idx] * cIm[idx]);
                    const double tm = std::sqrt (tRe[idx] * tRe[idx] + tIm[idx] * tIm[idx]);
                    const double d  = cm - tm;
                    diffSq += d * d;
                    targSq += tm * tm;

                    const double ld = std::abs (std::log (cm + eps) - std::log (tm + eps));
                    logSum += ld;
                    ++binsCounted;

                    if (fIdx == 1) // 1024-pt FFT for per-band agent diagnostics
                    {
                        const double hz = static_cast<double> (b) * sampleRate / static_cast<double> (N);
                        if (hz < 250.0)       { lowSum  += ld; ++lowCnt; }
                        else if (hz < 4000.0) { midSum  += ld; ++midCnt; }
                        else                  { highSum += ld; ++highCnt; }
                    }
                }
            }

            totalSc  += std::sqrt (diffSq) / (std::sqrt (targSq) + 1e-8);
            totalLog += logSum / std::max (1, binsCounted);
        }

        s.stftSc    = totalSc / 3.0;
        s.stftLogL1 = totalLog / 3.0;
        s.lowBand   = lowCnt  > 0 ? lowSum  / lowCnt  : 0.0;
        s.midBand   = midCnt  > 0 ? midSum  / midCnt  : 0.0;
        s.highBand  = highCnt > 0 ? highSum / highCnt : 0.0;

        // Short-time RMS and positive-diff onset envelope (5 ms frames -> crisp transient alignment)
        const int envWin = std::max (64, static_cast<int> (std::lround (sampleRate * 0.005)));
        double rmsDiffSum = 0.0, onsetDiffSum = 0.0;
        double prevCRms = 0.0, prevTRms = 0.0;
        int envFrames = 0;

        for (int pos = 0; pos + envWin <= numFrames; pos += envWin)
        {
            double cSq = 0.0, tSq = 0.0;
            for (int i = 0; i < envWin; ++i)
            {
                cSq += static_cast<double> (cand[pos + i]) * cand[pos + i];
                tSq += static_cast<double> (target[pos + i]) * target[pos + i];
            }
            const double cRms = std::sqrt (cSq / envWin);
            const double tRms = std::sqrt (tSq / envWin);
            rmsDiffSum += std::abs (cRms - tRms);

            const double cOnset = std::max (0.0, cRms - prevCRms);
            const double tOnset = std::max (0.0, tRms - prevTRms);
            onsetDiffSum += std::abs (cOnset - tOnset);

            prevCRms = cRms;
            prevTRms = tRms;
            ++envFrames;
        }

        s.rmsL1     = rmsDiffSum   / std::max (1, envFrames);
        s.onsetL1   = onsetDiffSum / std::max (1, envFrames);
        s.totalLoss = s.stftSc + 0.5 * s.stftLogL1 + 2.0 * s.onsetL1 + 1.0 * s.rmsL1;
        return s;
    }
}
