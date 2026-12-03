#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace s950::headless
{
    /*
     * Akai S950 / S1000 Jungle Time-Stretch (Issue #5)
     *
     * Based on the Akai S1000 v4.4 ROM algorithm documented and open-sourced under MIT
     * in keebz/Z950 (src/DeepStretch.cpp), adapted for deterministic offline sample
     * stretching in both expansion (ratio > 1.0) and compression (ratio < 1.0):
     *
     *   - Expansion (s > 1): inserts one cycle of length L (jumping the read pointer back
     *     by L) every D = L * s / (s - 1) output samples, linearly crossfading old and new
     *     read heads over X = min((width + 1) * L, D) samples.
     *   - Compression (s < 1): skips one cycle of length L (jumping the read pointer forward
     *     by L) every D = L * s / (1 - s) output samples, linearly crossfading over X.
     *   - Mode CYCLIC: uses a fixed cycle length L (classic metallic robotic jungle stretch).
     *   - Mode INTELL: searches optimal pitch-period lag L in [40..2000] (scaled to sampleRate)
     *     via Akai's two-pass sum-of-absolute-differences (coarse step-8, then step-2 refinement).
     */
    struct TimeStretchConfig
    {
        bool   enabled      = false;
        bool   intelligent  = false; // false = CYCLIC (fixed cycle), true = INTELL (SAD lag search)
        double ratio        = 1.0;   // output duration / input duration (0.25 .. 4.0)
        int    cycleSamples = 1000;  // CYCLIC fixed cycle length L in samples (40 .. 4000)
        int    width        = 1;     // crossfade width in cycles (0 .. 100, X = min((width+1)*L, D))
        int    qual         = 40;    // INTELL comparison points (0 .. 100 -> 2*(qual+1) points)
        bool   cleanLag     = false; // INTELL CLEAN style: enforce >= 5 ms lag floor on drums
    };

    namespace detail
    {
        inline float readClamped (const float* buf, int len, int idx)
        {
            if (idx < 0) return buf[0];
            if (idx >= len) return buf[len - 1];
            return buf[idx];
        }

        /// Akai S1000 v4.4 ROM two-pass SAD lag search around `pos`.
        inline int searchAkaiLag (const float* buf,
                                  int len,
                                  int pos,
                                  int sampleRate,
                                  double stretchRatio,
                                  int width,
                                  int qual,
                                  bool cleanLag)
        {
            const double srScale = static_cast<double> (sampleRate) / 44100.0;
            const int lMin = std::max (16, static_cast<int> (std::lround (40.0 * srScale)));
            const int lMax = std::min (len / 2, std::max (lMin + 16, static_cast<int> (std::lround (2000.0 * srScale))));
            if (lMax <= lMin) return lMin;

            const int numPts = std::max (8, 2 * (std::max (0, std::min (100, qual)) + 1));
            const double dOverL = std::abs (stretchRatio - 1.0) > 1e-4
                                    ? stretchRatio / std::abs (stretchRatio - 1.0)
                                    : 4.0;
            const double winMult = std::min (dOverL, static_cast<double> (std::max (0, width) + 1));

            auto evalLag = [&] (int lag) -> double
            {
                const int win = std::max (lag, std::min (2048, static_cast<int> (std::lround (lag * winMult))));
                const double step = static_cast<double> (win) / static_cast<double> (numPts);
                double sad = 0.0;
                for (int p = 0; p < numPts; ++p)
                {
                    const int i0 = pos - static_cast<int> (p * step);
                    const int i1 = i0 - lag;
                    sad += std::abs (readClamped (buf, len, i0) - readClamped (buf, len, i1));
                }
                return sad;
            };

            auto runSearch = [&] (int lo, int hi) -> int
            {
                int bestCoarse = lo;
                double bestVal = 1e30;

                for (int lag = lo + 4; lag <= hi; lag += 8)
                {
                    const double v = evalLag (lag);
                    if (v < bestVal)
                    {
                        bestVal    = v;
                        bestCoarse = lag;
                    }
                }

                // Step-2 refinement across the 4 lags below and around the best coarse candidate
                int bestLag = bestCoarse;
                const int rLo = std::max (lo, bestCoarse - 6);
                const int rHi = std::min (hi, bestCoarse + 4);
                for (int lag = rLo; lag <= rHi; lag += 2)
                {
                    const double v = evalLag (lag);
                    if (v < bestVal)
                    {
                        bestVal = v;
                        bestLag = lag;
                    }
                }
                return bestLag;
            };

            int best = runSearch (lMin, lMax);
            if (cleanLag)
            {
                const int floorLag = static_cast<int> (std::lround (0.005 * sampleRate));
                if (best < floorLag && floorLag < lMax)
                    best = runSearch (floorLag, lMax);
            }
            return best;
        }
    }

    /// Stretches a mono sample buffer using Akai S950/S1000 CYCLIC or INTELL time-stretching.
    inline void processTimeStretch (const std::vector<float>& src,
                                    int sampleRate,
                                    const TimeStretchConfig& cfg,
                                    std::vector<float>& dst)
    {
        const int inLen = static_cast<int> (src.size());
        if (! cfg.enabled || inLen < 32 || std::abs (cfg.ratio - 1.0) < 1e-4)
        {
            dst = src;
            return;
        }

        const double s      = std::max (0.25, std::min (4.0, cfg.ratio));
        const int    outLen = std::max (1, static_cast<int> (std::llround (static_cast<double> (inLen) * s)));
        const bool   expand = s > 1.0;

        dst.assign (static_cast<size_t> (outLen), 0.0f);

        const int fixedL = std::max (32, std::min (inLen / 2, cfg.cycleSamples));
        const int width  = std::max (0, std::min (100, cfg.width));

        // Dual read-head linear crossfade engine following the Akai ROM splice geometry.
        double headA = 0.0; // active primary read head
        double headB = 0.0; // fading-out previous read head
        int    xfPos = 0;
        int    xfLen = 0;

        int    curL  = fixedL;
        double nextSplice = expand
                              ? (static_cast<double> (curL) * s / (s - 1.0))
                              : (static_cast<double> (curL) * s / (1.0 - s));

        for (int o = 0; o < outLen; ++o)
        {
            if (static_cast<double> (o) >= nextSplice)
            {
                // Pick cycle length L (fixed in CYCLIC, SAD lag-searched in INTELL)
                if (cfg.intelligent)
                {
                    curL = detail::searchAkaiLag (src.data(), inLen,
                                                  static_cast<int> (headA),
                                                  sampleRate, s, width, cfg.qual, cfg.cleanLag);
                }
                else
                {
                    curL = fixedL;
                }

                const double D = expand
                                   ? (static_cast<double> (curL) * s / (s - 1.0))
                                   : (static_cast<double> (curL) * s / (1.0 - s));

                // Crossfade length X = min((width + 1) * L, D), clamped >= 16 samples for de-clicking
                xfLen = std::max (16, static_cast<int> (std::lround (
                                        std::min (static_cast<double> (width + 1) * curL, D))));
                xfPos = 0;

                headB = headA;
                headA = expand ? (headA - curL) : (headA + curL);
                if (headA < 0.0) headA = 0.0;
                if (headA >= inLen - 1) headA = static_cast<double> (inLen - 1);

                nextSplice += D;
            }

            const float a = detail::readClamped (src.data(), inLen, static_cast<int> (headA));
            float sample = a;

            if (xfPos < xfLen)
            {
                const float b = detail::readClamped (src.data(), inLen, static_cast<int> (headB));
                const float t = static_cast<float> (xfPos) / static_cast<float> (xfLen);
                sample = b * (1.0f - t) + a * t;
                ++xfPos;
                headB += 1.0;
            }

            dst[static_cast<size_t> (o)] = sample;
            headA += 1.0;
        }
    }
}
