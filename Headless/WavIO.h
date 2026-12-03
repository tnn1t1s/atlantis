#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace s950::headless
{
    struct WavData
    {
        int                sampleRate  = 44100;
        int                numChannels = 1;
        std::vector<float> samples; // interleaved if stereo; mono if downmixed
    };

    inline uint16_t readU16LE (const uint8_t* p)
    {
        return static_cast<uint16_t> (p[0] | (p[1] << 8));
    }

    inline uint32_t readU32LE (const uint8_t* p)
    {
        return static_cast<uint32_t> (p[0])
             | (static_cast<uint32_t> (p[1]) << 8)
             | (static_cast<uint32_t> (p[2]) << 16)
             | (static_cast<uint32_t> (p[3]) << 24);
    }

    inline void writeU16LE (std::ofstream& out, uint16_t v)
    {
        uint8_t b[2] = { static_cast<uint8_t> (v & 0xFF), static_cast<uint8_t> ((v >> 8) & 0xFF) };
        out.write (reinterpret_cast<const char*> (b), 2);
    }

    inline void writeU32LE (std::ofstream& out, uint32_t v)
    {
        uint8_t b[4] = {
            static_cast<uint8_t> (v & 0xFF),
            static_cast<uint8_t> ((v >> 8) & 0xFF),
            static_cast<uint8_t> ((v >> 16) & 0xFF),
            static_cast<uint8_t> ((v >> 24) & 0xFF)
        };
        out.write (reinterpret_cast<const char*> (b), 4);
    }

    /// Reads 16-bit PCM, 24-bit PCM, or 32-bit IEEE float WAV files.
    /// When `toMono` is true, multi-channel inputs are averaged to mono (S950 samples are mono).
    inline bool readWav (const std::string& path, WavData& out, bool toMono, std::string& error)
    {
        std::ifstream f (path, std::ios::binary | std::ios::ate);
        if (! f)
        {
            error = "Cannot open WAV file: " + path;
            return false;
        }

        const std::streamsize size = f.tellg();
        if (size < 44)
        {
            error = "WAV file too small: " + path;
            return false;
        }

        std::vector<uint8_t> raw (static_cast<size_t> (size));
        f.seekg (0);
        if (! f.read (reinterpret_cast<char*> (raw.data()), size))
        {
            error = "Failed reading WAV file: " + path;
            return false;
        }

        if (std::memcmp (raw.data(), "RIFF", 4) != 0 || std::memcmp (raw.data() + 8, "WAVE", 4) != 0)
        {
            error = "Not a RIFF/WAVE file: " + path;
            return false;
        }

        uint16_t audioFormat = 0;
        uint16_t channels    = 0;
        uint32_t sampleRate  = 0;
        uint16_t bitsPerSamp = 0;
        const uint8_t* dataPtr = nullptr;
        uint32_t dataBytes     = 0;

        size_t pos = 12;
        while (pos + 8 <= raw.size())
        {
            const uint8_t* hdr = raw.data() + pos;
            const uint32_t chunkSize = readU32LE (hdr + 4);
            pos += 8;
            if (pos + chunkSize > raw.size())
                break;

            if (std::memcmp (hdr, "fmt ", 4) == 0 && chunkSize >= 16)
            {
                audioFormat = readU16LE (raw.data() + pos);
                channels    = readU16LE (raw.data() + pos + 2);
                sampleRate  = readU32LE (raw.data() + pos + 4);
                bitsPerSamp = readU16LE (raw.data() + pos + 14);
                if (audioFormat == 0xFFFE && chunkSize >= 40)
                    audioFormat = readU16LE (raw.data() + pos + 24);
            }
            else if (std::memcmp (hdr, "data", 4) == 0)
            {
                dataPtr   = raw.data() + pos;
                dataBytes = chunkSize;
            }

            pos += chunkSize + (chunkSize & 1u);
        }

        if (dataPtr == nullptr || channels == 0 || sampleRate == 0)
        {
            error = "Missing fmt or data chunk in WAV: " + path;
            return false;
        }

        const int bytesPerSamp = bitsPerSamp / 8;
        if (bytesPerSamp <= 0)
        {
            error = "Unsupported bit depth in WAV: " + path;
            return false;
        }

        const size_t frameStride = static_cast<size_t> (channels) * static_cast<size_t> (bytesPerSamp);
        const size_t numFrames   = dataBytes / frameStride;

        out.sampleRate  = static_cast<int> (sampleRate);
        out.numChannels = toMono ? 1 : static_cast<int> (channels);
        out.samples.resize (numFrames * static_cast<size_t> (out.numChannels));

        for (size_t i = 0; i < numFrames; ++i)
        {
            float monoSum = 0.0f;
            for (int c = 0; c < static_cast<int> (channels); ++c)
            {
                const uint8_t* sp = dataPtr + i * frameStride + static_cast<size_t> (c) * static_cast<size_t> (bytesPerSamp);
                float v = 0.0f;

                if (audioFormat == 1 && bitsPerSamp == 16)
                {
                    const int16_t s = static_cast<int16_t> (readU16LE (sp));
                    v = static_cast<float> (s) / 32768.0f;
                }
                else if (audioFormat == 1 && bitsPerSamp == 24)
                {
                    int32_t s = static_cast<int32_t> (sp[0])
                              | (static_cast<int32_t> (sp[1]) << 8)
                              | (static_cast<int32_t> (sp[2]) << 16);
                    if (s & 0x800000) s |= ~0xFFFFFF;
                    v = static_cast<float> (s) / 8388608.0f;
                }
                else if (audioFormat == 3 && bitsPerSamp == 32)
                {
                    std::memcpy (&v, sp, 4);
                }
                else
                {
                    error = "Unsupported WAV format (supported: 16/24-bit PCM, 32-bit float): " + path;
                    return false;
                }

                if (toMono)
                    monoSum += v;
                else
                    out.samples[i * channels + static_cast<size_t> (c)] = v;
            }

            if (toMono)
                out.samples[i] = monoSum / static_cast<float> (channels);
        }

        return true;
    }

    /// Writes a stereo or mono 32-bit IEEE float WAV file (or 16-bit PCM when `float32 == false`).
    inline bool writeWav (const std::string& path,
                          const float* left,
                          const float* right,
                          int numFrames,
                          int sampleRate,
                          bool float32,
                          std::string& error)
    {
        std::ofstream out (path, std::ios::binary);
        if (! out)
        {
            error = "Cannot open output WAV for writing: " + path;
            return false;
        }

        const uint16_t channels    = right != nullptr ? 2 : 1;
        const uint16_t formatTag   = float32 ? 3 : 1;
        const uint16_t bitsPerSamp = float32 ? 32 : 16;
        const uint16_t blockAlign  = static_cast<uint16_t> (channels * (bitsPerSamp / 8));
        const uint32_t byteRate    = static_cast<uint32_t> (sampleRate) * blockAlign;
        const uint32_t dataBytes   = static_cast<uint32_t> (numFrames) * blockAlign;

        out.write ("RIFF", 4);
        writeU32LE (out, 36 + dataBytes);
        out.write ("WAVE", 4);

        out.write ("fmt ", 4);
        writeU32LE (out, 16);
        writeU16LE (out, formatTag);
        writeU16LE (out, channels);
        writeU32LE (out, static_cast<uint32_t> (sampleRate));
        writeU32LE (out, byteRate);
        writeU16LE (out, blockAlign);
        writeU16LE (out, bitsPerSamp);

        out.write ("data", 4);
        writeU32LE (out, dataBytes);

        for (int i = 0; i < numFrames; ++i)
        {
            const float l = left[i];
            const float r = right != nullptr ? right[i] : l;
            if (float32)
            {
                out.write (reinterpret_cast<const char*> (&l), 4);
                if (channels == 2)
                    out.write (reinterpret_cast<const char*> (&r), 4);
            }
            else
            {
                auto toI16 = [] (float x) -> int16_t
                {
                    const float c = std::max (-1.0f, std::min (1.0f, x));
                    return static_cast<int16_t> (std::lround (c * 32767.0f));
                };
                const int16_t il = toI16 (l);
                writeU16LE (out, static_cast<uint16_t> (il));
                if (channels == 2)
                {
                    const int16_t ir = toI16 (r);
                    writeU16LE (out, static_cast<uint16_t> (ir));
                }
            }
        }

        if (! out)
        {
            error = "Write failed for WAV: " + path;
            return false;
        }
        return true;
    }
}
