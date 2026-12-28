#pragma once

#include "Patch.h"
#include "../S1000/Disk.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace akai::sysex
{
    static constexpr uint8_t ManufacturerAkai = 0x47;
    static constexpr uint8_t ModelS950        = 0x03;
    static constexpr uint8_t ModelS1000       = 0x48;
    static constexpr uint8_t UniversalNonRT   = 0x7E;

    // Official Akai S1000/S1100 SysEx Function Codes (F0 47 cc ff 48 ... F7)
    enum S1000Opcode : uint8_t
    {
        RSTAT  = 0x00,
        STAT   = 0x01,
        RPLIST = 0x02,
        PLIST  = 0x03,
        RSLIST = 0x04,
        SLIST  = 0x05,
        RPDATA = 0x06,
        PDATA  = 0x07,
        RKDATA = 0x08,
        KDATA  = 0x09,
        RSDATA = 0x0A,
        SDATA  = 0x0B,
        RSMP   = 0x0C,
        ASMP   = 0x0D,
        RMDATA = 0x10,
        MDATA  = 0x11,
        DELP   = 0x12,
        DELK   = 0x13,
        DELS   = 0x14,
        SETEX  = 0x15,
        REPLY  = 0x16
    };

    // Official Akai S900/S950 SysEx Function Codes (F0 47 cc ff 03 ... F7)
    enum S950Opcode : uint8_t
    {
        S950_RSDATA = 0x04,
        S950_SDATA  = 0x05,
        S950_RPDATA = 0x06,
        S950_PDATA  = 0x07,
        S950_RKDATA = 0x08,
        S950_KDATA  = 0x09
    };

    /// Encode raw 8-bit bytes into Akai LSB-first 4-bit nibble pairs.
    inline void encodeNibbles (const uint8_t* src, size_t len, std::vector<uint8_t>& out)
    {
        out.reserve (out.size() + len * 2);
        for (size_t i = 0; i < len; ++i)
        {
            out.push_back (static_cast<uint8_t> (src[i] & 0x0Fu));
            out.push_back (static_cast<uint8_t> ((src[i] >> 4) & 0x0Fu));
        }
    }

    /// Decode Akai LSB-first 4-bit nibble pairs into raw 8-bit bytes.
    inline bool decodeNibbles (const uint8_t* src, size_t nibLen, std::vector<uint8_t>& out)
    {
        if ((nibLen & 1u) != 0u) return false;
        out.resize (nibLen / 2);
        for (size_t i = 0; i < out.size(); ++i)
        {
            const uint8_t lo = src[i * 2];
            const uint8_t hi = src[i * 2 + 1];
            if (lo > 0x0F || hi > 0x0F) return false;
            out[i] = static_cast<uint8_t> (lo | (hi << 4));
        }
        return true;
    }

    inline void wrLe16 (uint8_t* dst, uint16_t v)
    {
        dst[0] = static_cast<uint8_t> (v & 0xFFu);
        dst[1] = static_cast<uint8_t> ((v >> 8) & 0xFFu);
    }

    inline void wrLe32 (uint8_t* dst, uint32_t v)
    {
        dst[0] = static_cast<uint8_t> (v & 0xFFu);
        dst[1] = static_cast<uint8_t> ((v >> 8) & 0xFFu);
        dst[2] = static_cast<uint8_t> ((v >> 16) & 0xFFu);
        dst[3] = static_cast<uint8_t> ((v >> 24) & 0xFFu);
    }

    inline uint16_t rdLe16 (const uint8_t* src)
    {
        return static_cast<uint16_t> (src[0])
             | static_cast<uint16_t> (static_cast<uint16_t> (src[1]) << 8);
    }

    inline uint32_t rdLe32 (const uint8_t* src)
    {
        return static_cast<uint32_t> (src[0])
             | (static_cast<uint32_t> (src[1]) << 8)
             | (static_cast<uint32_t> (src[2]) << 16)
             | (static_cast<uint32_t> (src[3]) << 24);
    }

    inline std::string trimUpper (const std::string& s)
    {
        std::string r;
        r.reserve (s.size());
        for (unsigned char c : s)
            r.push_back (static_cast<char> (std::toupper (c)));
        while (! r.empty() && r.back() == ' ')
            r.pop_back();
        return r;
    }

    /// Build a complete Akai SysEx frame: F0 47 cc ff model [payload...] F7
    inline std::vector<uint8_t> buildFrame (uint8_t exCh, uint8_t fn, uint8_t model,
                                            const std::vector<uint8_t>& payload = {})
    {
        std::vector<uint8_t> frame;
        frame.reserve (6 + payload.size());
        frame.push_back (0xF0);
        frame.push_back (ManufacturerAkai);
        frame.push_back (static_cast<uint8_t> (exCh & 0x7F));
        frame.push_back (static_cast<uint8_t> (fn & 0x7F));
        frame.push_back (static_cast<uint8_t> (model & 0x7F));
        frame.insert (frame.end(), payload.begin(), payload.end());
        frame.push_back (0xF7);
        return frame;
    }

    /// Build an S1000 KDATA (09h) partial offset write SysEx message.
    inline std::vector<uint8_t> buildS1000KdataOffsetWrite (uint8_t exCh, uint16_t progIdx, uint8_t kgIdx,
                                                            uint16_t byteOffset, const std::vector<uint8_t>& rawBytes)
    {
        std::vector<uint8_t> payload;
        payload.push_back (static_cast<uint8_t> (progIdx & 0x7F));
        payload.push_back (static_cast<uint8_t> ((progIdx >> 7) & 0x7F));
        payload.push_back (static_cast<uint8_t> (kgIdx & 0x7F));
        payload.push_back (static_cast<uint8_t> (byteOffset & 0x7F));
        payload.push_back (static_cast<uint8_t> ((byteOffset >> 7) & 0x7F));
        encodeNibbles (rawBytes.data(), rawBytes.size(), payload);
        return buildFrame (exCh, KDATA, ModelS1000, payload);
    }

    /// Build an S1000 PDATA (07h) partial offset write SysEx message.
    inline std::vector<uint8_t> buildS1000PdataOffsetWrite (uint8_t exCh, uint16_t progIdx,
                                                            uint16_t byteOffset, const std::vector<uint8_t>& rawBytes)
    {
        std::vector<uint8_t> payload;
        payload.push_back (static_cast<uint8_t> (progIdx & 0x7F));
        payload.push_back (static_cast<uint8_t> ((progIdx >> 7) & 0x7F));
        payload.push_back (static_cast<uint8_t> (byteOffset & 0x7F));
        payload.push_back (static_cast<uint8_t> ((byteOffset >> 7) & 0x7F));
        encodeNibbles (rawBytes.data(), rawBytes.size(), payload);
        return buildFrame (exCh, PDATA, ModelS1000, payload);
    }

    /// Build an S1000 SDATA (0Bh) partial offset write SysEx message.
    inline std::vector<uint8_t> buildS1000SdataOffsetWrite (uint8_t exCh, uint16_t sampIdx,
                                                            uint16_t byteOffset, const std::vector<uint8_t>& rawBytes)
    {
        std::vector<uint8_t> payload;
        payload.push_back (static_cast<uint8_t> (sampIdx & 0x7F));
        payload.push_back (static_cast<uint8_t> ((sampIdx >> 7) & 0x7F));
        payload.push_back (static_cast<uint8_t> (byteOffset & 0x7F));
        payload.push_back (static_cast<uint8_t> ((byteOffset >> 7) & 0x7F));
        encodeNibbles (rawBytes.data(), rawBytes.size(), payload);
        return buildFrame (exCh, SDATA, ModelS1000, payload);
    }

    /// Build an S1000 MDATA (11h) partial offset write SysEx message.
    inline std::vector<uint8_t> buildS1000MdataOffsetWrite (uint8_t exCh, uint16_t byteOffset,
                                                            const std::vector<uint8_t>& rawBytes)
    {
        std::vector<uint8_t> payload;
        payload.push_back (static_cast<uint8_t> (byteOffset & 0x7F));
        payload.push_back (static_cast<uint8_t> ((byteOffset >> 7) & 0x7F));
        encodeNibbles (rawBytes.data(), rawBytes.size(), payload);
        return buildFrame (exCh, MDATA, ModelS1000, payload);
    }

    /// Build an S950 KDATA (09h, model 03h) partial offset write SysEx message.
    inline std::vector<uint8_t> buildS950KdataOffsetWrite (uint8_t exCh, uint8_t progIdx, uint8_t kgIdx,
                                                           uint8_t byteOffset, const std::vector<uint8_t>& rawBytes)
    {
        std::vector<uint8_t> payload;
        payload.push_back (static_cast<uint8_t> (progIdx & 0x7F));
        payload.push_back (static_cast<uint8_t> (kgIdx & 0x7F));
        payload.push_back (static_cast<uint8_t> (byteOffset & 0x7F));
        encodeNibbles (rawBytes.data(), rawBytes.size(), payload);
        return buildFrame (exCh, S950_KDATA, ModelS950, payload);
    }

    /// Encode a 150-byte S1000 Program Header from an Atlantis Patch.
    inline void encodeS1000ProgramHeader (const s950::Patch& pat, int progIdx, int midiBaseCh, bool midiOmni,
                                          int bendRange, int softPedalVol, int masterTranspose,
                                          std::array<uint8_t, 150>& hdr)
    {
        hdr.fill (0);
        hdr[0] = 1; // PRIDENT
        s1000::Disk::encodeAkaii (pat.name, hdr.data() + 3, 12);
        hdr[15] = static_cast<uint8_t> (std::max (0, std::min (127, progIdx)));
        hdr[16] = midiOmni ? 0xFFu : static_cast<uint8_t> (std::max (0, std::min (15, midiBaseCh - 1)));
        const uint8_t polyMinus1 = static_cast<uint8_t> (std::max (0, std::min (15, pat.defaultPolyphony - 1)));
        hdr[17] = polyMinus1;
        hdr[18] = polyMinus1;
        hdr[19] = 21;
        hdr[20] = 127;
        hdr[22] = 0xFFu; // Stereo L+R
        hdr[23] = 99;    // Stereo level
        hdr[27] = 80;    // Program loudness default
        if (! pat.keygroups.empty())
        {
            const auto& kg0 = pat.keygroups[0];
            if (kg0.outputPort >= 1 && kg0.outputPort <= 8)
                hdr[22] = static_cast<uint8_t> (kg0.outputPort - 1);
            const int8_t panVal = kg0.usePan
                                    ? static_cast<int8_t> (std::max (-50L, std::min (50L, std::lround (kg0.pan * 50.0f))))
                                    : 0;
            hdr[24] = static_cast<uint8_t> (panVal);
            hdr[26] = static_cast<uint8_t> (panVal);
            hdr[25] = static_cast<uint8_t> (std::max (0, std::min (99, 50 + kg0.zoneLoudness)));
            hdr[27] = hdr[25];
            hdr[28] = static_cast<uint8_t> (static_cast<int8_t> (std::max (-50, std::min (50, kg0.velToLoudness))));
            hdr[29] = static_cast<uint8_t> (std::max (0, std::min (99, kg0.lfoRate)));
            hdr[30] = static_cast<uint8_t> (std::max (0, std::min (99, kg0.lfoDepth)));
            hdr[31] = static_cast<uint8_t> (std::max (0, std::min (99, kg0.lfoDelay)));
            hdr[33] = hdr[29];
            hdr[34] = hdr[30];
            hdr[35] = hdr[31];
            hdr[36] = static_cast<uint8_t> (std::max (0, std::min (99, kg0.lfoModwheelDepth)));
            hdr[37] = static_cast<uint8_t> (std::max (0, std::min (99, kg0.lfoAftertouchDepth)));
            hdr[59] = kg0.lfoDesync ? 1u : 0u;
            hdr[73] = static_cast<uint8_t> (std::max (0, std::min (99, kg0.panLfoRate)));
            hdr[74] = static_cast<uint8_t> (std::max (0, std::min (99, kg0.panLfoDepth)));
            hdr[75] = static_cast<uint8_t> (std::max (0, std::min (99, kg0.panLfoDelay)));
        }
        hdr[39] = static_cast<uint8_t> (std::max (0, std::min (24, bendRange)));
        hdr[41] = pat.positionalCrossfade ? 1u : 0u;
        hdr[42] = static_cast<uint8_t> (std::min<size_t> (99, pat.keygroups.size()));
        hdr[56] = pat.positionalCrossfade ? 1u : 0u;
        hdr[62] = static_cast<uint8_t> (std::max (0, std::min (99, softPedalVol)));
        hdr[76] = static_cast<uint8_t> (static_cast<int8_t> (std::max (-50, std::min (50, masterTranspose))));
    }

    /// Encode a 150-byte S1000 Keygroup Header from a KeygroupPatch.
    inline void encodeS1000KeygroupHeader (const s950::KeygroupPatch& kg, std::array<uint8_t, 150>& hdr)
    {
        hdr.fill (0);
        hdr[0] = 2; // KIDENT
        hdr[3] = static_cast<uint8_t> (std::max (0, std::min (127, kg.lowKey)));
        hdr[4] = static_cast<uint8_t> (std::max (0, std::min (127, kg.highKey)));
        {
            const double whole = std::floor (kg.zoneTranspose);
            hdr[5] = static_cast<uint8_t> (std::min (255L, std::max (0L, std::lround ((kg.zoneTranspose - whole) * 256.0))));
            hdr[6] = static_cast<uint8_t> (static_cast<int8_t> (std::max (-50.0, std::min (50.0, whole))));
        }
        hdr[7]  = static_cast<uint8_t> (std::max (0, std::min (99, kg.zoneFilter)));
        hdr[8]  = static_cast<uint8_t> (static_cast<int8_t> (std::max (-50, std::min (50, kg.keyToFilter))));
        hdr[9]  = static_cast<uint8_t> (static_cast<int8_t> (std::max (-50, std::min (50, kg.velToFilter))));
        hdr[11] = static_cast<uint8_t> (static_cast<int8_t> (std::max (-50, std::min (50, kg.vcfAmount))));
        hdr[12] = static_cast<uint8_t> (std::max (0, std::min (99, kg.vcaAttack)));
        hdr[13] = static_cast<uint8_t> (std::max (0, std::min (99, kg.vcaDecay)));
        hdr[14] = static_cast<uint8_t> (std::max (0, std::min (99, kg.vcaSustain)));
        hdr[15] = static_cast<uint8_t> (std::max (0, std::min (99, kg.vcaRelease)));
        hdr[16] = static_cast<uint8_t> (static_cast<int8_t> (std::max (-50, std::min (50, kg.velToAttack))));
        hdr[17] = static_cast<uint8_t> (static_cast<int8_t> (std::max (-50, std::min (50, kg.velToRelease))));
        hdr[18] = kg.velocityReleaseOn ? 1u : 0u;
        hdr[20] = static_cast<uint8_t> (std::max (0, std::min (99, kg.vcfAttack)));
        hdr[21] = static_cast<uint8_t> (std::max (0, std::min (99, kg.vcfDecay)));
        hdr[22] = static_cast<uint8_t> (std::max (0, std::min (99, kg.vcfSustain)));
        hdr[23] = static_cast<uint8_t> (std::max (0, std::min (99, kg.vcfRelease)));
        hdr[28] = hdr[11];
        hdr[29] = static_cast<uint8_t> (static_cast<int8_t> (std::max (-50, std::min (50, kg.env2ToPitch))));
        hdr[30] = kg.velocityCrossfade ? 1u : 0u;
        hdr[33] = hdr[29];

        // Zone 1 (bytes 34..57) + mark inactive Zones 2..4 with empty AKAII spaces and 0..0 vel
        for (int z = 0; z < 4; ++z)
            s1000::Disk::encodeAkaii ("", hdr.data() + 34 + z * 24, 12);
        if (kg.sound != nullptr)
            s1000::Disk::encodeAkaii (kg.sound->name, hdr.data() + 34, 12);
        hdr[46] = static_cast<uint8_t> (std::max (0, std::min (127, kg.velocityFrom)));
        hdr[47] = static_cast<uint8_t> (std::max (0, std::min (127, kg.velocityTo)));
        hdr[50] = static_cast<uint8_t> (static_cast<int8_t> (std::max (-50, std::min (50, kg.zoneLoudness))));
        hdr[51] = hdr[50];
        const int8_t panVal = kg.usePan
                                ? static_cast<int8_t> (std::max (-50L, std::min (50L, std::lround (kg.pan * 50.0f))))
                                : 0;
        hdr[52] = static_cast<uint8_t> (panVal);
        hdr[53] = static_cast<uint8_t> (panVal);
        hdr[54] = kg.oneShot ? 3u : 0u;

        hdr[132] = kg.constantPitch ? 1u : 0u;
        hdr[136] = static_cast<uint8_t> (std::max (0, std::min (10, kg.outputPort)));
        hdr[142] = kg.velocityCrossfade ? 1u : 0u;
        hdr[146] = (kg.chokeGroup <= 0) ? 0xFFu : static_cast<uint8_t> (std::min (31, kg.chokeGroup - 1));
    }

    /// Encode a 150-byte S1000 Sample Header from an Atlantis Sound.
    inline void encodeS1000SampleHeader (const s950::Sound& s, std::array<uint8_t, 150>& hdr)
    {
        hdr.fill (0);
        hdr[0] = 3; // SHIDENT
        hdr[1] = (s.sourceRate < 30000) ? 0u : 1u;
        const int rootInt = std::max (0, std::min (127, static_cast<int> (std::lround (std::floor (s.rootPitch + 0.5)))));
        const int cents   = std::max (-50, std::min (50, static_cast<int> (std::lround ((static_cast<double> (rootInt) - s.rootPitch) * 100.0))));
        hdr[2] = static_cast<uint8_t> (rootInt);
        s1000::Disk::encodeAkaii (s.name, hdr.data() + 3, 12);
        hdr[15] = static_cast<uint8_t> (0x80u | (! s.audioR.empty() ? 0x01u : 0x00u));
        hdr[16] = s.loops ? 1u : 0u;
        hdr[19] = ! s.loops ? 2u : (s.alternates ? 1u : 0u);
        hdr[20] = static_cast<uint8_t> (static_cast<int8_t> (cents));

        const uint32_t total  = static_cast<uint32_t> (s.audio.size());
        const uint32_t startF = static_cast<uint32_t> (std::max (0, std::min (static_cast<int> (total), s.playFrom)));
        const uint32_t endF   = static_cast<uint32_t> (std::max (0, std::min (static_cast<int> (total), s.playEnd())));
        const uint32_t lpTo   = static_cast<uint32_t> (std::max (0, std::min (static_cast<int> (total), s.loopTo > 0 ? s.loopTo : static_cast<int> (total))));
        const uint32_t lpFrom = static_cast<uint32_t> (std::max (0, std::min (static_cast<int> (lpTo), s.loopFrom)));
        wrLe32 (hdr.data() + 26, total);
        wrLe32 (hdr.data() + 30, startF);
        wrLe32 (hdr.data() + 34, endF);
        wrLe32 (hdr.data() + 38, lpTo);
        wrLe32 (hdr.data() + 44, lpTo >= lpFrom ? (lpTo - lpFrom) : 0u);
        wrLe16 (hdr.data() + 138, static_cast<uint16_t> (std::max (4000, std::min (65535, s.sourceRate))));
    }

    /// Mutable sampler state view that AkaiSysEx operates on (works in both Processor and headless tests).
    struct SamplerState
    {
        s950::PatchPtr*                  patch            = nullptr;
        std::vector<s950::PatchPtr>*     programs         = nullptr; // optional resident bank
        int                              activeProgramIdx = 0;
        std::vector<s950::SoundPtr>*     samples          = nullptr; // optional resident sample pool
        std::vector<std::string>         programNames;
        std::vector<std::string>         sampleNames;
        int                              exclusiveChannel = 0;
        int                              midiBaseChannel  = 1;
        bool                             midiOmni         = true;
        int                              masterTuneCents  = 0;
        int                              masterTranspose  = 0;
        int                              softPedalVol     = 20;
        int                              bendRange        = 2;
        bool                             patchMutated     = false;
        bool                             programDeleted   = false;
        int                              deletedProgramIdx = -1;
        int                              deletedSampleIdx  = -1;
    };

    /// Lightweight audio-thread fast-path parse result (zero heap allocations).
    struct FastRealtimeEdit
    {
        bool  valid         = false;
        bool  hasCutoff     = false;
        int   cutoffValue   = 99;    // absolute 0..99
        bool  hasResonance  = false;
        int   resonanceVal  = 0;     // S3000 FILQ 0..15 -> 0..90
        bool  hasEnv1Decay  = false;
        int   env1Decay     = 0;
        bool  hasEnv1Sust   = false;
        int   env1Sustain   = 99;
        bool  hasEnv1Rel    = false;
        int   env1Release   = 10;
        bool  hasLfoRate    = false;
        int   lfoRate       = 0;
        bool  hasLfoDepth   = false;
        int   lfoDepth      = 0;
        bool  hasLoudness   = false;
        int   loudnessDb    = 0;     // -50..+50
        bool  hasPan        = false;
        int   panMinus50_50 = 0;     // -50..+50
        bool  hasPolyphony  = false;
        int   polyphony     = 16;
        bool  hasMasterTune = false;
        int   masterTune    = 0;
        bool  hasBasicCh    = false;
        int   basicCh       = 1;
        bool  hasOmni       = false;
        bool  omni          = true;
    };

    /// Zero-allocation audio-thread inspector for real-time SysEx parameter writes (used by Pedalboard & DAWs).
    inline FastRealtimeEdit inspectFastRealtimeEdit (const uint8_t* data, size_t size, int expectedExCh = -1)
    {
        FastRealtimeEdit r;
        if (data == nullptr || size < 6) return r;
        // Strip optional F0/F7 framing (JUCE MidiMessage::getSysExData() omits F0/F7)
        const uint8_t* p = data;
        size_t n = size;
        if (p[0] == 0xF0) { ++p; --n; }
        if (n > 0 && p[n - 1] == 0xF7) { --n; }
        if (n < 4 || p[0] != ManufacturerAkai) return r;

        const uint8_t exCh  = p[1];
        const uint8_t fn    = p[2];
        const uint8_t model = p[3];
        if (expectedExCh >= 0 && exCh != static_cast<uint8_t> (expectedExCh))
            return r;

        auto rdNibByte = [&] (size_t idx, uint8_t& out) -> bool
        {
            if (idx + 1 >= n) return false;
            if (p[idx] > 0x0F || p[idx + 1] > 0x0F) return false;
            out = static_cast<uint8_t> (p[idx] | (p[idx + 1] << 4));
            return true;
        };

        if (model == ModelS1000)
        {
            if (fn == KDATA && n >= 11)
            {
                const int off = static_cast<int> (p[7]) | (static_cast<int> (p[8]) << 7);
                const size_t nibCount = (n - 9) / 2;
                for (size_t i = 0; i < nibCount; ++i)
                {
                    uint8_t b = 0;
                    if (! rdNibByte (9 + i * 2, b)) break;
                    const int field = off + static_cast<int> (i);
                    if (field == 7)  { r.valid = true; r.hasCutoff    = true; r.cutoffValue  = std::min (99, static_cast<int> (b)); }
                    if (field == 11) { r.valid = true; r.hasResonance = true; r.resonanceVal = std::min (99, static_cast<int> (b) * 6); }
                    if (field == 13) { r.valid = true; r.hasEnv1Decay = true; r.env1Decay    = std::min (99, static_cast<int> (b)); }
                    if (field == 14) { r.valid = true; r.hasEnv1Sust  = true; r.env1Sustain  = std::min (99, static_cast<int> (b)); }
                    if (field == 15) { r.valid = true; r.hasEnv1Rel   = true; r.env1Release  = std::min (99, static_cast<int> (b)); }
                    if (field == 51) { r.valid = true; r.hasLoudness  = true; r.loudnessDb   = std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b)))); }
                    if (field == 53) { r.valid = true; r.hasPan       = true; r.panMinus50_50 = std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b)))); }
                }
            }
            else if (fn == PDATA && n >= 10)
            {
                const int off = static_cast<int> (p[6]) | (static_cast<int> (p[7]) << 7);
                const size_t nibCount = (n - 8) / 2;
                for (size_t i = 0; i < nibCount; ++i)
                {
                    uint8_t b = 0;
                    if (! rdNibByte (8 + i * 2, b)) break;
                    const int field = off + static_cast<int> (i);
                    if (field == 18) { r.valid = true; r.hasPolyphony = true; r.polyphony     = std::max (1, std::min (16, static_cast<int> (b) + 1)); }
                    if (field == 26) { r.valid = true; r.hasPan       = true; r.panMinus50_50 = std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b)))); }
                    if (field == 27) { r.valid = true; r.hasLoudness  = true; r.loudnessDb    = std::max (-50, std::min (50, static_cast<int> (b) - 50)); }
                    if (field == 29) { r.valid = true; r.hasLfoRate   = true; r.lfoRate       = std::min (99, static_cast<int> (b)); }
                    if (field == 30) { r.valid = true; r.hasLfoDepth  = true; r.lfoDepth      = std::min (99, static_cast<int> (b)); }
                }
            }
            else if (fn == MDATA && n >= 8)
            {
                const int off = static_cast<int> (p[4]) | (static_cast<int> (p[5]) << 7);
                const size_t nibCount = (n - 6) / 2;
                for (size_t i = 0; i < nibCount; ++i)
                {
                    uint8_t b = 0;
                    if (! rdNibByte (6 + i * 2, b)) break;
                    const int field = off + static_cast<int> (i);
                    if (field == 0) { r.valid = true; r.hasBasicCh    = true; r.basicCh    = std::max (1, std::min (16, static_cast<int> (b) + 1)); }
                    if (field == 1) { r.valid = true; r.hasOmni       = true; r.omni       = (b != 0); }
                    if (field == 2) { r.valid = true; r.hasMasterTune = true; r.masterTune = std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b)))); }
                }
            }
        }
        else if (model == ModelS950)
        {
            if (fn == S950_KDATA && n >= 9)
            {
                const int off = static_cast<int> (p[6]);
                const size_t nibCount = (n - 7) / 2;
                for (size_t i = 0; i < nibCount; ++i)
                {
                    uint8_t b = 0;
                    if (! rdNibByte (7 + i * 2, b)) break;
                    const int field = off + static_cast<int> (i);
                    // Real S950 70-byte keygroup record offsets: 30=loudness, 31=filter
                    if (field == 30) { r.valid = true; r.hasLoudness = true; r.loudnessDb  = std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b)))); }
                    if (field == 31) { r.valid = true; r.hasCutoff   = true; r.cutoffValue = std::min (99, static_cast<int> (b)); }
                }
            }
        }
        return r;
    }

    /// Full bidirectional Akai S1000 (0x48), S950 (0x03), and SDS (0x7E) SysEx handler.
    /// Returns true if the message was recognized and handled; populates `reply` when applicable.
    inline bool handleMessage (const uint8_t* raw, size_t size, SamplerState& st, std::vector<uint8_t>& reply)
    {
        reply.clear();
        if (raw == nullptr || size < 5) return false;

        const uint8_t* p = raw;
        size_t n = size;
        if (p[0] == 0xF0) { ++p; --n; }
        if (n > 0 && p[n - 1] == 0xF7) { --n; }
        if (n < 4) return false;

        // Universal Non-Realtime MIDI Sample Dump Standard (SDS): F0 7E cc 01 ... F7
        if (p[0] == UniversalNonRT && n >= 19 && p[2] == 0x01)
        {
            reply = { 0xF0, UniversalNonRT, p[1], 0x7F, 0x00, 0xF7 }; // SDS ACK
            return true;
        }

        if (p[0] != ManufacturerAkai) return false;
        const uint8_t exCh  = p[1];
        const uint8_t fn    = p[2];
        const uint8_t model = p[3];

        auto makeReply = [&] (uint8_t code)
        {
            reply = buildFrame (static_cast<uint8_t> (st.exclusiveChannel), REPLY, model, { code });
        };

        auto resolveProgramPtr = [&] (int progIdx) -> s950::PatchPtr*
        {
            if (st.programs != nullptr && ! st.programs->empty()
                && progIdx >= 0 && progIdx < static_cast<int> (st.programs->size()))
                return &(*st.programs)[static_cast<size_t> (progIdx)];
            return st.patch;
        };

        auto syncActivePatch = [&] (int progIdx, const s950::PatchPtr& updated)
        {
            if (st.programs != nullptr && progIdx >= 0 && progIdx < static_cast<int> (st.programs->size()))
            {
                (*st.programs)[static_cast<size_t> (progIdx)] = updated;
                if (progIdx == st.activeProgramIdx && st.patch != nullptr)
                    *st.patch = updated;
            }
            else if (st.patch != nullptr)
            {
                *st.patch = updated;
            }
        };

        auto collectSamples = [&] () -> std::vector<s950::SoundPtr>
        {
            if (st.samples != nullptr && ! st.samples->empty())
                return *st.samples;
            std::vector<s950::SoundPtr> list;
            auto addFromPatch = [&] (const s950::PatchPtr& pat)
            {
                if (pat == nullptr) return;
                for (const auto& kg : pat->keygroups)
                {
                    if (kg.sound == nullptr) continue;
                    bool seen = false;
                    for (const auto& existing : list)
                        if (existing == kg.sound || trimUpper (existing->name) == trimUpper (kg.sound->name))
                        { seen = true; break; }
                    if (! seen) list.push_back (kg.sound);
                }
            };
            if (st.programs != nullptr)
                for (const auto& pr : *st.programs) addFromPatch (pr);
            if (st.patch != nullptr)
                addFromPatch (*st.patch);
            return list;
        };

        auto findSampleByName = [&] (const std::string& wantName) -> s950::SoundPtr
        {
            const std::string key = trimUpper (wantName);
            if (key.empty()) return nullptr;
            for (const auto& s : collectSamples())
                if (s != nullptr && trimUpper (s->name) == key)
                    return s;
            return nullptr;
        };

        auto replaceSampleEverywhere = [&] (const s950::SoundPtr& oldSnd, int sampIdx, const s950::SoundPtr& newSnd)
        {
            if (st.samples != nullptr)
            {
                if (sampIdx >= 0 && sampIdx < static_cast<int> (st.samples->size()))
                    (*st.samples)[static_cast<size_t> (sampIdx)] = newSnd;
                else
                    st.samples->push_back (newSnd);
            }
            auto updateInPatch = [&] (s950::PatchPtr& patPtr)
            {
                if (patPtr == nullptr) return;
                bool hit = false;
                for (const auto& kg : patPtr->keygroups)
                    if (kg.sound == oldSnd || (oldSnd != nullptr && kg.sound != nullptr && trimUpper (kg.sound->name) == trimUpper (oldSnd->name)))
                    { hit = true; break; }
                if (! hit) return;
                auto copy = std::make_shared<s950::Patch> (*patPtr);
                for (auto& kg : copy->keygroups)
                    if (kg.sound == oldSnd || (oldSnd != nullptr && kg.sound != nullptr && trimUpper (kg.sound->name) == trimUpper (oldSnd->name)))
                        kg.sound = newSnd;
                patPtr = copy;
            };
            if (st.programs != nullptr)
                for (auto& pr : *st.programs) updateInPatch (pr);
            if (st.patch != nullptr)
                updateInPatch (*st.patch);
        };

        // ---- Akai S1000 SysEx (Model 48h) ----
        if (model == ModelS1000)
        {
            if (fn != SETEX && exCh != static_cast<uint8_t> (st.exclusiveChannel) && exCh != 0x7F)
                return false;

            switch (fn)
            {
                case RSTAT:
                {
                    // STAT (01h): OS v2.00 (2, 0), maxBlocks (8192 = 32MB), freeBlocks, exCh
                    uint32_t usedBytes = 0;
                    for (const auto& s : collectSamples())
                        if (s != nullptr)
                            usedBytes += static_cast<uint32_t> ((s->audio.size() + s->audioR.size()) * 2u);
                    const uint16_t maxBlocks  = 8192; // 4 KB blocks => 32 MB S1000 max RAM
                    const uint16_t usedBlocks = static_cast<uint16_t> (std::min<uint32_t> (maxBlocks, (usedBytes + 4095u) / 4096u));
                    const uint16_t freeBlocks = static_cast<uint16_t> (maxBlocks - usedBlocks);
                    std::vector<uint8_t> info = {
                        0x02, 0x00,
                        static_cast<uint8_t> (maxBlocks & 0xFF),  static_cast<uint8_t> ((maxBlocks >> 8) & 0xFF),
                        static_cast<uint8_t> (freeBlocks & 0xFF), static_cast<uint8_t> ((freeBlocks >> 8) & 0xFF),
                        static_cast<uint8_t> (st.exclusiveChannel)
                    };
                    std::vector<uint8_t> nib;
                    encodeNibbles (info.data(), info.size(), nib);
                    reply = buildFrame (exCh, STAT, ModelS1000, nib);
                    return true;
                }
                case RPLIST:
                {
                    std::vector<std::string> names = st.programNames;
                    if (names.empty() && st.programs != nullptr)
                        for (const auto& pr : *st.programs)
                            if (pr != nullptr) names.push_back (pr->name);
                    if (names.empty() && st.patch != nullptr && *st.patch != nullptr)
                        names.push_back ((*st.patch)->name);

                    std::vector<uint8_t> rawList;
                    const uint16_t cnt = static_cast<uint16_t> (names.size());
                    rawList.push_back (static_cast<uint8_t> (cnt & 0xFF));
                    rawList.push_back (static_cast<uint8_t> ((cnt >> 8) & 0xFF));
                    for (const auto& nm : names)
                    {
                        uint8_t ak[12];
                        s1000::Disk::encodeAkaii (nm, ak, 12);
                        rawList.insert (rawList.end(), ak, ak + 12);
                    }
                    std::vector<uint8_t> nib;
                    encodeNibbles (rawList.data(), rawList.size(), nib);
                    reply = buildFrame (exCh, PLIST, ModelS1000, nib);
                    return true;
                }
                case RSLIST:
                {
                    std::vector<std::string> names = st.sampleNames;
                    if (names.empty())
                        for (const auto& s : collectSamples())
                            if (s != nullptr) names.push_back (s->name);

                    std::vector<uint8_t> rawList;
                    const uint16_t cnt = static_cast<uint16_t> (names.size());
                    rawList.push_back (static_cast<uint8_t> (cnt & 0xFF));
                    rawList.push_back (static_cast<uint8_t> ((cnt >> 8) & 0xFF));
                    for (const auto& nm : names)
                    {
                        uint8_t ak[12];
                        s1000::Disk::encodeAkaii (nm, ak, 12);
                        rawList.insert (rawList.end(), ak, ak + 12);
                    }
                    std::vector<uint8_t> nib;
                    encodeNibbles (rawList.data(), rawList.size(), nib);
                    reply = buildFrame (exCh, SLIST, ModelS1000, nib);
                    return true;
                }
                case RPDATA:
                {
                    const int progIdx = (n >= 6) ? (static_cast<int> (p[4]) | (static_cast<int> (p[5]) << 7)) : 0;
                    std::array<uint8_t, 150> hdr {};
                    hdr[0] = 1;
                    if (auto* patPtr = resolveProgramPtr (progIdx); patPtr != nullptr && *patPtr != nullptr)
                        encodeS1000ProgramHeader (**patPtr, progIdx, st.midiBaseChannel, st.midiOmni,
                                                  st.bendRange, st.softPedalVol, st.masterTranspose, hdr);
                    std::vector<uint8_t> pl = { n > 4 ? p[4] : uint8_t (0), n > 5 ? p[5] : uint8_t (0), 0, 0 };
                    encodeNibbles (hdr.data(), hdr.size(), pl);
                    reply = buildFrame (exCh, PDATA, ModelS1000, pl);
                    return true;
                }
                case PDATA:
                {
                    if (n < 10) return false;
                    const int progIdx = static_cast<int> (p[4]) | (static_cast<int> (p[5]) << 7);
                    const int off     = static_cast<int> (p[6]) | (static_cast<int> (p[7]) << 7);
                    std::vector<uint8_t> decoded;
                    if (! decodeNibbles (p + 8, n - 8, decoded)) return false;

                    // If progIdx == programs.size() and full 150B header sent, create a new program
                    if (st.programs != nullptr && progIdx == static_cast<int> (st.programs->size())
                        && off == 0 && decoded.size() >= 150)
                    {
                        auto fresh = std::make_shared<s950::Patch>();
                        fresh->name = "NEW PROGRAM";
                        fresh->defaultPolyphony = 16;
                        fresh->filterTopology = s950::FilterTopology::Digital18dB;
                        s950::KeygroupPatch kg;
                        kg.keygroupIndex = 0;
                        kg.lowKey = 24;
                        kg.highKey = 127;
                        if (auto samples = collectSamples(); ! samples.empty())
                            kg.sound = samples[0];
                        fresh->keygroups.push_back (kg);
                        st.programs->push_back (fresh);
                    }

                    if (auto* patPtr = resolveProgramPtr (progIdx); patPtr != nullptr && *patPtr != nullptr)
                    {
                        auto copy = std::make_shared<s950::Patch> (**patPtr);
                        std::array<uint8_t, 150> merged {};
                        encodeS1000ProgramHeader (*copy, progIdx, st.midiBaseChannel, st.midiOmni,
                                                  st.bendRange, st.softPedalVol, st.masterTranspose, merged);
                        for (size_t i = 0; i < decoded.size(); ++i)
                        {
                            const int f = off + static_cast<int> (i);
                            if (f >= 0 && f < 150) merged[static_cast<size_t> (f)] = decoded[i];
                        }

                        // Apply name if any byte in 3..14 was written
                        if (off <= 14 && off + static_cast<int> (decoded.size()) > 3)
                        {
                            const std::string nm = s1000::Disk::decodeAkaii (merged.data() + 3, 12);
                            if (! nm.empty()) copy->name = nm;
                        }

                        for (size_t i = 0; i < decoded.size(); ++i)
                        {
                            const int f = off + static_cast<int> (i);
                            const uint8_t b = decoded[i];
                            if (f == 16)
                            {
                                if (b == 0xFF) st.midiOmni = true;
                                else { st.midiOmni = false; st.midiBaseChannel = std::max (1, std::min (16, static_cast<int> (b) + 1)); }
                            }
                            else if (f == 17 || f == 18)
                            {
                                copy->defaultPolyphony = std::max (1, std::min (16, static_cast<int> (b) + 1));
                            }
                            else if (f == 22)
                            {
                                const int port = (b >= 8) ? 0 : (static_cast<int> (b) + 1);
                                for (auto& kg : copy->keygroups) kg.outputPort = port;
                            }
                            else if (f == 24 || f == 26)
                            {
                                const float pan = static_cast<float> (std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b))))) / 50.0f;
                                for (auto& kg : copy->keygroups) { kg.usePan = true; kg.pan = pan; }
                            }
                            else if (f == 25 || f == 27)
                            {
                                const int ld = std::max (-50, std::min (50, static_cast<int> (b) - 50));
                                for (auto& kg : copy->keygroups) kg.zoneLoudness = ld;
                            }
                            else if (f == 28)
                            {
                                const int vl = std::max (-50, std::min (99, static_cast<int> (static_cast<int8_t> (b))));
                                for (auto& kg : copy->keygroups) kg.velToLoudness = vl;
                            }
                            else if (f == 29 || f == 33) { for (auto& kg : copy->keygroups) kg.lfoRate  = std::min (99, static_cast<int> (b)); }
                            else if (f == 30 || f == 34) { for (auto& kg : copy->keygroups) kg.lfoDepth = std::min (99, static_cast<int> (b)); }
                            else if (f == 31 || f == 35) { for (auto& kg : copy->keygroups) kg.lfoDelay = std::min (99, static_cast<int> (b)); }
                            else if (f == 36) { for (auto& kg : copy->keygroups) kg.lfoModwheelDepth   = std::min (99, static_cast<int> (b)); }
                            else if (f == 37) { for (auto& kg : copy->keygroups) kg.lfoAftertouchDepth = std::min (99, static_cast<int> (b)); }
                            else if (f == 39) { st.bendRange = std::min (24, static_cast<int> (b)); }
                            else if (f == 51 && decoded.size() == 1 && off == 51) { st.bendRange = std::min (24, static_cast<int> (b)); }
                            else if (f == 41 || f == 56) { copy->positionalCrossfade = (b != 0); }
                            else if (f == 59) { for (auto& kg : copy->keygroups) kg.lfoDesync = (b != 0); }
                            else if (f == 62) { st.softPedalVol = std::min (99, static_cast<int> (b)); }
                            else if (f == 73) { for (auto& kg : copy->keygroups) kg.panLfoRate  = std::min (99, static_cast<int> (b)); }
                            else if (f == 74) { for (auto& kg : copy->keygroups) kg.panLfoDepth = std::min (99, static_cast<int> (b)); }
                            else if (f == 75) { for (auto& kg : copy->keygroups) kg.panLfoDelay = std::min (99, static_cast<int> (b)); }
                            else if (f == 76) { st.masterTranspose = std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b)))); }
                        }
                        syncActivePatch (progIdx, copy);
                        st.patchMutated = true;
                    }
                    makeReply (0x00);
                    return true;
                }
                case RKDATA:
                {
                    const int progIdx = (n >= 6) ? (static_cast<int> (p[4]) | (static_cast<int> (p[5]) << 7)) : 0;
                    const int kgIdx   = n > 6 ? static_cast<int> (p[6]) : 0;
                    std::array<uint8_t, 150> hdr {};
                    hdr[0] = 2; // KIDENT
                    if (auto* patPtr = resolveProgramPtr (progIdx); patPtr != nullptr && *patPtr != nullptr && ! (*patPtr)->keygroups.empty())
                    {
                        const int clamped = std::max (0, std::min (static_cast<int> ((*patPtr)->keygroups.size()) - 1, kgIdx));
                        encodeS1000KeygroupHeader ((*patPtr)->keygroups[static_cast<size_t> (clamped)], hdr);
                    }
                    std::vector<uint8_t> pl = { n > 4 ? p[4] : uint8_t (0), n > 5 ? p[5] : uint8_t (0), static_cast<uint8_t> (kgIdx), 0, 0 };
                    encodeNibbles (hdr.data(), hdr.size(), pl);
                    reply = buildFrame (exCh, KDATA, ModelS1000, pl);
                    return true;
                }
                case KDATA:
                {
                    if (n < 11) return false;
                    const int progIdx = static_cast<int> (p[4]) | (static_cast<int> (p[5]) << 7);
                    const int kgIdx   = static_cast<int> (p[6]);
                    const int off     = static_cast<int> (p[7]) | (static_cast<int> (p[8]) << 7);
                    std::vector<uint8_t> decoded;
                    if (! decodeNibbles (p + 9, n - 9, decoded)) return false;

                    if (auto* patPtr = resolveProgramPtr (progIdx); patPtr != nullptr && *patPtr != nullptr)
                    {
                        auto copy = std::make_shared<s950::Patch> (**patPtr);
                        if (copy->keygroups.empty())
                        {
                            s950::KeygroupPatch base;
                            base.keygroupIndex = 0;
                            copy->keygroups.push_back (base);
                        }
                        // Appending a new keygroup when kgIdx == current count (up to 99)
                        if (kgIdx == static_cast<int> (copy->keygroups.size()) && kgIdx < 99)
                        {
                            auto appended = copy->keygroups.back();
                            appended.keygroupIndex = kgIdx;
                            copy->keygroups.push_back (std::move (appended));
                        }

                        const int clamped = std::max (0, std::min (static_cast<int> (copy->keygroups.size()) - 1, kgIdx));
                        auto& kg = copy->keygroups[static_cast<size_t> (clamped)];

                        std::array<uint8_t, 150> merged {};
                        encodeS1000KeygroupHeader (kg, merged);
                        for (size_t i = 0; i < decoded.size(); ++i)
                        {
                            const int f = off + static_cast<int> (i);
                            if (f >= 0 && f < 150) merged[static_cast<size_t> (f)] = decoded[i];
                        }

                        // Resolve Zone 1 sample assignment if SNAME1 (34..45) was touched
                        if (off <= 45 && off + static_cast<int> (decoded.size()) > 34)
                        {
                            const std::string sname = s1000::Disk::decodeAkaii (merged.data() + 34, 12);
                            if (auto found = findSampleByName (sname))
                                kg.sound = found;
                        }

                        for (size_t i = 0; i < decoded.size(); ++i)
                        {
                            const int f = off + static_cast<int> (i);
                            const uint8_t b = decoded[i];
                            if      (f == 3)  kg.lowKey            = std::min (127, static_cast<int> (b));
                            else if (f == 4)  kg.highKey           = std::min (127, static_cast<int> (b));
                            else if (f == 5)  kg.zoneTranspose     = std::floor (kg.zoneTranspose) + static_cast<double> (b) / 256.0;
                            else if (f == 6)  kg.zoneTranspose     = static_cast<double> (std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b)))))
                                                                   + (kg.zoneTranspose - std::floor (kg.zoneTranspose));
                            else if (f == 7)  kg.zoneFilter        = std::min (99, static_cast<int> (b));
                            else if (f == 8)  kg.keyToFilter       = std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b))));
                            else if (f == 9)  kg.velToFilter       = std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b))));
                            else if (f == 11) { kg.vcfAmount       = std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b)))); kg.vcfWritten = true; }
                            else if (f == 12) kg.vcaAttack         = std::min (99, static_cast<int> (b));
                            else if (f == 13) kg.vcaDecay          = std::min (99, static_cast<int> (b));
                            else if (f == 14) kg.vcaSustain        = std::min (99, static_cast<int> (b));
                            else if (f == 15) kg.vcaRelease        = std::min (99, static_cast<int> (b));
                            else if (f == 16) kg.velToAttack       = std::max (-50, std::min (99, static_cast<int> (static_cast<int8_t> (b))));
                            else if (f == 17) kg.velToRelease      = std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b))));
                            else if (f == 18) kg.velocityReleaseOn = (b != 0);
                            else if (f == 20) { kg.vcfAttack  = std::min (99, static_cast<int> (b)); kg.vcfWritten = true; }
                            else if (f == 21) { kg.vcfDecay   = std::min (99, static_cast<int> (b)); kg.vcfWritten = true; }
                            else if (f == 22) { kg.vcfSustain = std::min (99, static_cast<int> (b)); kg.vcfWritten = true; }
                            else if (f == 23) { kg.vcfRelease = std::min (99, static_cast<int> (b)); kg.vcfWritten = true; }
                            else if (f == 28) { kg.vcfAmount  = std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b)))); kg.vcfWritten = true; }
                            else if (f == 29 || f == 33) kg.env2ToPitch = std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b))));
                            else if (f == 30 || f == 142) kg.velocityCrossfade = (b != 0);
                            else if (f == 46) kg.velocityFrom      = std::min (127, static_cast<int> (b));
                            else if (f == 47) kg.velocityTo        = std::min (127, static_cast<int> (b));
                            else if (f == 50 || f == 51) kg.zoneLoudness = std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b))));
                            else if (f == 52 || f == 53) { kg.usePan = true; kg.pan = static_cast<float> (std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b))))) / 50.0f; }
                            else if (f == 54) kg.oneShot           = (b == 3);
                            else if (f == 132) kg.constantPitch    = (b != 0);
                            else if (f == 136) kg.outputPort       = (b >= 11) ? 0 : static_cast<int> (b);
                            else if (f == 146) kg.chokeGroup       = (b == 0xFF || b >= 32) ? 0 : (static_cast<int> (b) + 1);
                        }
                        syncActivePatch (progIdx, copy);
                        st.patchMutated = true;
                    }
                    makeReply (0x00);
                    return true;
                }
                case RSDATA:
                {
                    const int sampIdx = (n >= 6) ? (static_cast<int> (p[4]) | (static_cast<int> (p[5]) << 7)) : 0;
                    std::array<uint8_t, 150> hdr {};
                    hdr[0] = 3; // SHIDENT
                    const auto list = collectSamples();
                    if (! list.empty())
                    {
                        const int clamped = std::max (0, std::min (static_cast<int> (list.size()) - 1, sampIdx));
                        if (list[static_cast<size_t> (clamped)] != nullptr)
                            encodeS1000SampleHeader (*list[static_cast<size_t> (clamped)], hdr);
                    }
                    std::vector<uint8_t> pl = { n > 4 ? p[4] : uint8_t (0), n > 5 ? p[5] : uint8_t (0), 0, 0 };
                    encodeNibbles (hdr.data(), hdr.size(), pl);
                    reply = buildFrame (exCh, SDATA, ModelS1000, pl);
                    return true;
                }
                case SDATA:
                {
                    if (n < 10) return false;
                    const int sampIdx = static_cast<int> (p[4]) | (static_cast<int> (p[5]) << 7);
                    const int off     = static_cast<int> (p[6]) | (static_cast<int> (p[7]) << 7);
                    std::vector<uint8_t> decoded;
                    if (! decodeNibbles (p + 8, n - 8, decoded)) return false;

                    auto list = collectSamples();
                    s950::SoundPtr oldSnd;
                    if (sampIdx >= 0 && sampIdx < static_cast<int> (list.size()))
                        oldSnd = list[static_cast<size_t> (sampIdx)];
                    else if (! list.empty() && st.samples == nullptr)
                        oldSnd = list[0];

                    auto nextSnd = oldSnd != nullptr ? std::make_shared<s950::Sound> (*oldSnd)
                                                     : std::make_shared<s950::Sound>();
                    if (oldSnd == nullptr)
                    {
                        nextSnd->name = "NEW SAMPLE";
                        nextSnd->sourceRate = 44100;
                        nextSnd->rootPitch = 60.0;
                    }

                    std::array<uint8_t, 150> merged {};
                    encodeS1000SampleHeader (*nextSnd, merged);
                    for (size_t i = 0; i < decoded.size(); ++i)
                    {
                        const int f = off + static_cast<int> (i);
                        if (f >= 0 && f < 150) merged[static_cast<size_t> (f)] = decoded[i];
                    }

                    if (off <= 14 && off + static_cast<int> (decoded.size()) > 3)
                    {
                        const std::string nm = s1000::Disk::decodeAkaii (merged.data() + 3, 12);
                        if (! nm.empty()) nextSnd->name = nm;
                    }
                    if (off <= 20 && off + static_cast<int> (decoded.size()) > 2)
                    {
                        const int rootInt = std::min (127, static_cast<int> (merged[2]));
                        const int cents   = std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (merged[20]))));
                        nextSnd->rootPitch = static_cast<double> (rootInt) - static_cast<double> (cents) * 0.01;
                    }
                    if (off <= 19 && off + static_cast<int> (decoded.size()) > 19)
                    {
                        const uint8_t pt = merged[19];
                        nextSnd->loops      = (pt <= 1);
                        nextSnd->alternates = (pt == 1);
                    }
                    const int total = static_cast<int> (nextSnd->audio.size());
                    if (off <= 33 && off + static_cast<int> (decoded.size()) > 30)
                        nextSnd->playFrom = std::max (0, std::min (total, static_cast<int> (rdLe32 (merged.data() + 30))));
                    if (off <= 37 && off + static_cast<int> (decoded.size()) > 34)
                    {
                        const int ef = std::max (0, std::min (total, static_cast<int> (rdLe32 (merged.data() + 34))));
                        nextSnd->playTo = (ef >= total) ? 0 : ef;
                    }
                    if (off <= 47 && off + static_cast<int> (decoded.size()) > 38)
                    {
                        const int lpAt  = std::max (0, std::min (total, static_cast<int> (rdLe32 (merged.data() + 38))));
                        const int lpLen = std::max (0, std::min (lpAt,  static_cast<int> (rdLe32 (merged.data() + 44))));
                        if (lpAt > 0)
                        {
                            nextSnd->loopTo   = lpAt;
                            nextSnd->loopFrom = lpAt - lpLen;
                        }
                    }
                    if (off <= 139 && off + static_cast<int> (decoded.size()) > 138)
                    {
                        const int sr = static_cast<int> (rdLe16 (merged.data() + 138));
                        if (sr >= 4000) nextSnd->sourceRate = sr;
                    }
                    if (oldSnd == nullptr && off <= 29 && off + static_cast<int> (decoded.size()) > 26)
                    {
                        const uint32_t reqLen = std::min<uint32_t> (44100u * 60u, rdLe32 (merged.data() + 26));
                        nextSnd->audio.assign (reqLen, 0.0f);
                    }

                    nextSnd->fingerprint ^= 0x9e3779b97f4a7c15ULL;
                    replaceSampleEverywhere (oldSnd, sampIdx, nextSnd);
                    st.patchMutated = true;
                    makeReply (0x00);
                    return true;
                }
                case RSMP:
                {
                    // Request Sample Data: [sampLo, sampHi, off0..3 (7-bit), cnt0..3 (7-bit)]
                    if (n < 14) return false;
                    const int sampIdx = static_cast<int> (p[4]) | (static_cast<int> (p[5]) << 7);
                    const uint32_t start = static_cast<uint32_t> (p[6])
                                         | (static_cast<uint32_t> (p[7]) << 7)
                                         | (static_cast<uint32_t> (p[8]) << 14)
                                         | (static_cast<uint32_t> (p[9]) << 21);
                    const uint32_t count = static_cast<uint32_t> (p[10])
                                         | (static_cast<uint32_t> (p[11]) << 7)
                                         | (static_cast<uint32_t> (p[12]) << 14)
                                         | (static_cast<uint32_t> (p[13]) << 21);
                    const auto list = collectSamples();
                    std::vector<uint8_t> pl = { p[4], p[5], p[6], p[7], p[8], p[9] };
                    if (sampIdx >= 0 && sampIdx < static_cast<int> (list.size()) && list[static_cast<size_t> (sampIdx)] != nullptr)
                    {
                        const auto& s = *list[static_cast<size_t> (sampIdx)];
                        const uint32_t avail = start < s.audio.size() ? static_cast<uint32_t> (s.audio.size()) - start : 0u;
                        const uint32_t take  = std::min (count, avail);
                        std::vector<uint8_t> pcmBytes (take * 2u);
                        for (uint32_t i = 0; i < take; ++i)
                        {
                            const float v = std::max (-1.0f, std::min (1.0f, s.audio[start + i]));
                            const int16_t w = static_cast<int16_t> (std::lround (v * 32767.0f));
                            pcmBytes[i * 2u]     = static_cast<uint8_t> (static_cast<uint16_t> (w) & 0xFFu);
                            pcmBytes[i * 2u + 1] = static_cast<uint8_t> ((static_cast<uint16_t> (w) >> 8) & 0xFFu);
                        }
                        encodeNibbles (pcmBytes.data(), pcmBytes.size(), pl);
                    }
                    reply = buildFrame (exCh, ASMP, ModelS1000, pl);
                    return true;
                }
                case ASMP:
                {
                    // Write Sample Data: [sampLo, sampHi, off0..3 (7-bit), nibbles of int16 LE...]
                    if (n < 10) return false;
                    const int sampIdx = static_cast<int> (p[4]) | (static_cast<int> (p[5]) << 7);
                    const uint32_t start = static_cast<uint32_t> (p[6])
                                         | (static_cast<uint32_t> (p[7]) << 7)
                                         | (static_cast<uint32_t> (p[8]) << 14)
                                         | (static_cast<uint32_t> (p[9]) << 21);
                    std::vector<uint8_t> pcmBytes;
                    if (! decodeNibbles (p + 10, n - 10, pcmBytes) || (pcmBytes.size() & 1u) != 0u)
                        return false;

                    auto list = collectSamples();
                    if (sampIdx >= 0 && sampIdx < static_cast<int> (list.size()) && list[static_cast<size_t> (sampIdx)] != nullptr)
                    {
                        auto oldSnd  = list[static_cast<size_t> (sampIdx)];
                        auto nextSnd = std::make_shared<s950::Sound> (*oldSnd);
                        const size_t words = pcmBytes.size() / 2u;
                        if (start + words > nextSnd->audio.size() && start + words <= 44100u * 60u)
                            nextSnd->audio.resize (start + words, 0.0f);
                        for (size_t i = 0; i < words && (start + i) < nextSnd->audio.size(); ++i)
                        {
                            const int16_t w = static_cast<int16_t> (rdLe16 (pcmBytes.data() + i * 2u));
                            nextSnd->audio[start + i] = static_cast<float> (w) / 32768.0f;
                        }
                        nextSnd->fingerprint ^= 0x9e3779b97f4a7c15ULL;
                        replaceSampleEverywhere (oldSnd, sampIdx, nextSnd);
                        st.patchMutated = true;
                    }
                    makeReply (0x00);
                    return true;
                }
                case RMDATA:
                {
                    std::vector<uint8_t> m (8, 0);
                    m[0] = static_cast<uint8_t> (std::max (0, st.midiBaseChannel - 1));
                    m[1] = st.midiOmni ? 1 : 0;
                    m[2] = static_cast<uint8_t> (static_cast<int8_t> (st.masterTuneCents));
                    m[3] = static_cast<uint8_t> (static_cast<int8_t> (st.masterTranspose));
                    m[4] = static_cast<uint8_t> (st.softPedalVol);
                    std::vector<uint8_t> pl = { 0, 0 };
                    encodeNibbles (m.data(), m.size(), pl);
                    reply = buildFrame (exCh, MDATA, ModelS1000, pl);
                    return true;
                }
                case MDATA:
                {
                    if (n < 8) return false;
                    const int off = static_cast<int> (p[4]) | (static_cast<int> (p[5]) << 7);
                    std::vector<uint8_t> decoded;
                    if (! decodeNibbles (p + 6, n - 6, decoded)) return false;
                    for (size_t i = 0; i < decoded.size(); ++i)
                    {
                        const int f = off + static_cast<int> (i);
                        const uint8_t b = decoded[i];
                        if      (f == 0) st.midiBaseChannel = std::max (1, std::min (16, static_cast<int> (b) + 1));
                        else if (f == 1) st.midiOmni        = (b != 0);
                        else if (f == 2) st.masterTuneCents = std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b))));
                        else if (f == 3) st.masterTranspose = std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b))));
                        else if (f == 4) st.softPedalVol    = std::min (99, static_cast<int> (b));
                    }
                    makeReply (0x00);
                    return true;
                }
                case DELP:
                    st.programDeleted = true;
                    st.deletedProgramIdx = (n >= 6) ? (static_cast<int> (p[4]) | (static_cast<int> (p[5]) << 7)) : 0;
                    makeReply (0x00);
                    return true;
                case DELK:
                {
                    const int progIdx = (n >= 6) ? (static_cast<int> (p[4]) | (static_cast<int> (p[5]) << 7)) : 0;
                    if (auto* patPtr = resolveProgramPtr (progIdx); patPtr != nullptr && *patPtr != nullptr && (*patPtr)->keygroups.size() > 1 && n > 6)
                    {
                        auto copy = std::make_shared<s950::Patch> (**patPtr);
                        const int idx = std::max (0, std::min (static_cast<int> (copy->keygroups.size()) - 1, static_cast<int> (p[6])));
                        copy->keygroups.erase (copy->keygroups.begin() + idx);
                        syncActivePatch (progIdx, copy);
                        st.patchMutated = true;
                    }
                    makeReply (0x00);
                    return true;
                }
                case DELS:
                {
                    const int sampIdx = (n >= 6) ? (static_cast<int> (p[4]) | (static_cast<int> (p[5]) << 7)) : 0;
                    st.deletedSampleIdx = sampIdx;
                    if (! st.sampleNames.empty()) st.sampleNames.pop_back();
                    if (st.samples != nullptr && sampIdx >= 0 && sampIdx < static_cast<int> (st.samples->size()))
                        st.samples->erase (st.samples->begin() + sampIdx);
                    makeReply (0x00);
                    return true;
                }
                case SETEX:
                    if (n > 4) st.exclusiveChannel = static_cast<int> (p[4] & 0x7F);
                    makeReply (0x00);
                    return true;
                default:
                    return false;
            }
        }

        // ---- Akai S900/S950 SysEx (Model 03h) ----
        if (model == ModelS950)
        {
            if (fn == S950_RPDATA)
            {
                std::vector<uint8_t> hdr (32, 0);
                if (st.patch != nullptr && *st.patch != nullptr)
                    hdr[21] = (*st.patch)->positionalCrossfade ? 1 : 0;
                std::vector<uint8_t> pl = { 0, 0 };
                encodeNibbles (hdr.data(), hdr.size(), pl);
                reply = buildFrame (exCh, S950_PDATA, ModelS950, pl);
                return true;
            }
            if (fn == S950_PDATA && n >= 8)
            {
                const int off = static_cast<int> (p[5]);
                std::vector<uint8_t> decoded;
                if (! decodeNibbles (p + 6, n - 6, decoded)) return false;
                if (st.patch != nullptr && *st.patch != nullptr)
                {
                    auto copy = std::make_shared<s950::Patch> (**st.patch);
                    for (size_t i = 0; i < decoded.size(); ++i)
                        if (off + static_cast<int> (i) == 21)
                            copy->positionalCrossfade = (decoded[i] != 0);
                    *st.patch = copy;
                    st.patchMutated = true;
                }
                makeReply (0x00);
                return true;
            }
            if (fn == S950_RKDATA)
            {
                const int kgIdx = n > 5 ? static_cast<int> (p[5]) : 0;
                std::vector<uint8_t> rec (70, 0);
                if (st.patch != nullptr && *st.patch != nullptr && ! (*st.patch)->keygroups.empty())
                {
                    const int clamped = std::max (0, std::min (static_cast<int> ((*st.patch)->keygroups.size()) - 1, kgIdx));
                    const auto& kg = (*st.patch)->keygroups[static_cast<size_t> (clamped)];
                    rec[0]  = static_cast<uint8_t> (kg.highKey);
                    rec[1]  = static_cast<uint8_t> (kg.lowKey);
                    rec[2]  = static_cast<uint8_t> (kg.velocityTo);
                    // Every field the write below takes, so that reading a keygroup and writing it
                    // back changes nothing.
                    rec[3]  = static_cast<uint8_t> (std::max (0, std::min (99, kg.vcaAttack)));
                    rec[4]  = static_cast<uint8_t> (std::max (0, std::min (99, kg.vcaDecay)));
                    rec[5]  = static_cast<uint8_t> (std::max (0, std::min (99, kg.vcaSustain)));
                    rec[6]  = static_cast<uint8_t> (std::max (0, std::min (99, kg.vcaRelease)));
                    rec[15] = static_cast<uint8_t> (std::max (0, std::min (99, kg.lfoDelay)));
                    rec[16] = static_cast<uint8_t> (std::max (0, std::min (99, kg.lfoRate)));
                    rec[17] = static_cast<uint8_t> (std::max (0, std::min (99, kg.lfoDepth)));
                    rec[30] = static_cast<uint8_t> (static_cast<int8_t> (kg.zoneLoudness));
                    rec[31] = static_cast<uint8_t> (kg.zoneFilter);
                }
                std::vector<uint8_t> pl = { 0, static_cast<uint8_t> (kgIdx), 0 };
                encodeNibbles (rec.data(), rec.size(), pl);
                reply = buildFrame (exCh, S950_KDATA, ModelS950, pl);
                return true;
            }
            if (fn == S950_KDATA && n >= 9)
            {
                const int kgIdx = static_cast<int> (p[5]);
                const int off   = static_cast<int> (p[6]);
                std::vector<uint8_t> decoded;
                if (! decodeNibbles (p + 7, n - 7, decoded)) return false;
                if (st.patch != nullptr && *st.patch != nullptr && ! (*st.patch)->keygroups.empty())
                {
                    auto copy = std::make_shared<s950::Patch> (**st.patch);
                    const int clamped = std::max (0, std::min (static_cast<int> (copy->keygroups.size()) - 1, kgIdx));
                    auto& kg = copy->keygroups[static_cast<size_t> (clamped)];
                    for (size_t i = 0; i < decoded.size(); ++i)
                    {
                        const int f = off + static_cast<int> (i);
                        const uint8_t b = decoded[i];
                        if      (f == 0)  kg.highKey      = std::min (127, static_cast<int> (b));
                        else if (f == 1)  kg.lowKey       = std::min (127, static_cast<int> (b));
                        else if (f == 2)  kg.velocityTo   = std::min (128, static_cast<int> (b));
                        else if (f == 3)  kg.vcaAttack    = std::min (99,  static_cast<int> (b));
                        else if (f == 4)  kg.vcaDecay     = std::min (99,  static_cast<int> (b));
                        else if (f == 5)  kg.vcaSustain   = std::min (99,  static_cast<int> (b));
                        else if (f == 6)  kg.vcaRelease   = std::min (99,  static_cast<int> (b));
                        else if (f == 15) kg.lfoDelay     = std::min (99,  static_cast<int> (b));
                        else if (f == 16) kg.lfoRate      = std::min (99,  static_cast<int> (b));
                        else if (f == 17) kg.lfoDepth     = std::min (99,  static_cast<int> (b));
                        else if (f == 30) kg.zoneLoudness = std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b))));
                        else if (f == 31) kg.zoneFilter   = std::min (99,  static_cast<int> (b));
                    }
                    *st.patch = copy;
                    st.patchMutated = true;
                }
                makeReply (0x00);
                return true;
            }
            if (fn == S950_RSDATA || fn == S950_SDATA)
            {
                makeReply (0x00);
                return true;
            }
        }

        return false;
    }
}
