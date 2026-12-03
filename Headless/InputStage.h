#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace s950::headless
{
    /*
     * Akai S950 Input Stage Emulation (Issue #2)
     *
     * Models the hardware sampling front-end before audio is stored into 12-bit RAM:
     *   1. Analog input preamp drive & soft/asymmetric clipping (2x oversampled to keep
     *      hot drive harmonics clean before the ADC).
     *   2. Variable-bandwidth pre-ADC anti-aliasing low-pass filter (4th-order Butterworth
     *      tracking the chosen S950 sampling rate, 7.5 kHz .. 48 kHz; bypassable for grit).
     *   3. Resampling to the chosen S950 sampling rate (4-point cubic Hermite).
     *   4. True linear 12-bit signed ADC quantization ([-2048, 2047] / 2048), with
     *      optional deterministic analog noise floor.
     */
    struct InputStageConfig
    {
        bool   enabled          = false;
        double targetSampleRate = 22050.0; // S950 hardware span: 7500 .. 48000 Hz
        double inputGainDb      = 0.0;     // preamp drive in dB (-24 .. +36)
        double clipKnee         = 0.25;    // 0.0 = hard clip, >0 = smooth analog saturation knee
        double asymmetry        = 0.0;     // subtle even-harmonic bias (0.0 .. 0.25)
        bool   antiAliasFilter  = true;    // steep pre-ADC LPF tracking targetSampleRate
        int    bitDepth         = 12;      // 12-bit linear S950 ADC (0 = bypass quantization)
        double noiseFloorDb     = -140.0;  // <= -120 dB disables noise floor
    };

    namespace detail
    {
        struct BiquadLP
        {
            double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
            double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;

            void setCutoff (double fc, double fs, double q)
            {
                const double pi = 3.14159265358979323846;
                const double f  = std::max (20.0, std::min (fc, fs * 0.49));
                const double w  = 2.0 * pi * f / fs;
                const double cw = std::cos (w);
                const double sw = std::sin (w);
                const double al = sw / (2.0 * q);
                const double a0 = 1.0 + al;

                b0 = (1.0 - cw) * 0.5 / a0;
                b1 = (1.0 - cw) / a0;
                b2 = b0;
                a1 = -2.0 * cw / a0;
                a2 = (1.0 - al) / a0;
            }

            void reset() { x1 = x2 = y1 = y2 = 0.0; }

            double process (double x)
            {
                const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
                x2 = x1; x1 = x;
                y2 = y1; y1 = y;
                return y;
            }
        };

        /// 4th-order Butterworth lowpass (two cascaded 2nd-order sections).
        struct Butterworth4
        {
            BiquadLP s0, s1;

            void setCutoff (double fc, double fs)
            {
                s0.setCutoff (fc, fs, 0.541196100146197);
                s1.setCutoff (fc, fs, 1.3065629648763766);
                s0.reset();
                s1.reset();
            }

            double process (double x) { return s1.process (s0.process (x)); }
        };

        /// Smooth analog preamp saturator: linear in the core, soft-clips smoothly into +/-1.0.
        inline double softClip (double x, double knee, double asym)
        {
            const double k = std::max (0.0, std::min (1.0, knee));
            const double a = std::max (-0.25, std::min (0.25, asym));

            if (k <= 1e-6)
                return std::max (-1.0, std::min (1.0, x));

            // Optional subtle asymmetric bias (removed at DC) for analog preamp even harmonics.
            const double biased = x + a * x * x;
            const double thresh = 1.0 - k;
            const double ax     = std::abs (biased);
            if (ax <= thresh)
                return biased;

            const double over = (ax - thresh) / k;
            const double y    = thresh + k * std::tanh (over);
            return biased >= 0.0 ? y : -y;
        }

        /// Deterministic zero-mean noise in [-1, +1] via lowbias32 hash (bit-exact across runs).
        inline double deterministicNoise (uint32_t idx)
        {
            uint32_t h = idx * 0x9E3779B9u + 0xA5A5A5A5u;
            h ^= h >> 16; h *= 0x7FEB352Du;
            h ^= h >> 15; h *= 0x846CA68Bu;
            h ^= h >> 16;
            return static_cast<double> (h) / 2147483647.5 - 1.0;
        }

        /// Signed linear N-bit ADC quantization (12-bit -> [-2048, 2047] / 2048.0).
        inline float quantizeLinear (double x, int bits)
        {
            if (bits <= 0)
                return static_cast<float> (std::max (-1.0, std::min (1.0, x)));

            const int    b     = std::max (2, std::min (24, bits));
            const double scale = static_cast<double> (1 << (b - 1));
            const double minQ  = -scale;
            const double maxQ  = scale - 1.0;
            const double q     = std::floor (x * scale + 0.5);
            const double c     = std::max (minQ, std::min (maxQ, q));
            return static_cast<float> (c / scale);
        }

        /// 4-point cubic Hermite interpolation for clean resampling after anti-aliasing.
        inline double sampleHermite (const std::vector<float>& buf, double pos)
        {
            const int n  = static_cast<int> (buf.size());
            const int i1 = std::max (0, std::min (n - 1, static_cast<int> (pos)));
            const int i0 = std::max (0, i1 - 1);
            const int i2 = std::min (n - 1, i1 + 1);
            const int i3 = std::min (n - 1, i1 + 2);

            const double t  = pos - i1;
            const double y0 = buf[static_cast<size_t> (i0)];
            const double y1 = buf[static_cast<size_t> (i1)];
            const double y2 = buf[static_cast<size_t> (i2)];
            const double y3 = buf[static_cast<size_t> (i3)];

            const double c0 = y1;
            const double c1 = 0.5 * (y2 - y0);
            const double c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3;
            const double c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
            return ((c3 * t + c2) * t + c1) * t + c0;
        }
    }

    /// Processes a mono slice through the S950 input stage, returning the resampled 12-bit
    /// buffer in `dst` and its effective S950 sampling rate in `dstRate`.
    inline void processInputStage (const float* src,
                                   int srcLen,
                                   int srcRate,
                                   const InputStageConfig& cfg,
                                   std::vector<float>& dst,
                                   int& dstRate)
    {
        if (! cfg.enabled || src == nullptr || srcLen <= 0)
        {
            dst.assign (src, src + std::max (0, srcLen));
            dstRate = srcRate;
            return;
        }

        const double targetRate = std::max (7500.0, std::min (48000.0, cfg.targetSampleRate));
        const double gain       = std::pow (10.0, std::max (-24.0, std::min (36.0, cfg.inputGainDb)) / 20.0);
        const bool   needsDrive = std::abs (cfg.inputGainDb) > 1e-6 || cfg.asymmetry != 0.0;

        // Stage 1: Analog preamp drive & soft clipping (2x oversampled when driving).
        std::vector<float> work (static_cast<size_t> (srcLen));
        if (needsDrive)
        {
            detail::Butterworth4 osFilter;
            osFilter.setCutoff (srcRate * 0.45, srcRate * 2.0);

            double prev = static_cast<double> (src[0]) * gain;
            for (int i = 0; i < srcLen; ++i)
            {
                const double curr = static_cast<double> (src[i]) * gain;
                const double mid  = 0.5 * (prev + curr);
                const double y0   = osFilter.process (detail::softClip (mid,  cfg.clipKnee, cfg.asymmetry));
                const double y1   = osFilter.process (detail::softClip (curr, cfg.clipKnee, cfg.asymmetry));
                (void) y0;
                work[static_cast<size_t> (i)] = static_cast<float> (y1);
                prev = curr;
            }
        }
        else
        {
            for (int i = 0; i < srcLen; ++i)
                work[static_cast<size_t> (i)] = static_cast<float> (detail::softClip (src[i], cfg.clipKnee, cfg.asymmetry));
        }

        // Stage 2: Variable-bandwidth pre-ADC anti-aliasing filter tracking targetRate.
        if (cfg.antiAliasFilter && targetRate < static_cast<double> (srcRate) * 0.999)
        {
            detail::Butterworth4 aa;
            aa.setCutoff (targetRate * 0.45, static_cast<double> (srcRate));
            for (int i = 0; i < srcLen; ++i)
                work[static_cast<size_t> (i)] = static_cast<float> (aa.process (work[static_cast<size_t> (i)]));
        }

        // Stage 3 & 4: Resample to targetRate + linear 12-bit ADC quantization.
        const double ratio    = static_cast<double> (srcRate) / targetRate;
        const int    outLen   = std::max (1, static_cast<int> (std::llround (static_cast<double> (srcLen) / ratio)));
        const double noiseAmp = cfg.noiseFloorDb > -120.0 ? std::pow (10.0, cfg.noiseFloorDb / 20.0) : 0.0;

        dst.resize (static_cast<size_t> (outLen));
        dstRate = static_cast<int> (std::lround (targetRate));

        const bool sameRate = std::abs (targetRate - static_cast<double> (srcRate)) < 1.0;
        for (int i = 0; i < outLen; ++i)
        {
            double s = sameRate ? static_cast<double> (work[static_cast<size_t> (std::min (i, srcLen - 1))])
                                : detail::sampleHermite (work, static_cast<double> (i) * ratio);
            if (noiseAmp > 0.0)
                s += noiseAmp * detail::deterministicNoise (static_cast<uint32_t> (i));

            dst[static_cast<size_t> (i)] = detail::quantizeLinear (s, cfg.bitDepth);
        }
    }
}
