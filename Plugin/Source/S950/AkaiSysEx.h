#pragma once

#include "Patch.h"
#include "../S1000/Disk.h"

#include <algorithm>
#include <array>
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
        RMDATA = 0x0E,
        MDATA  = 0x0F,
        DELP   = 0x10,
        DELK   = 0x11,
        DELS   = 0x12,
        SETEX  = 0x13,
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

    /// Build an S1000 MDATA (0Fh) partial offset write SysEx message.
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

    /// Mutable sampler state view that AkaiSysEx operates on (works in both Processor and headless tests).
    struct SamplerState
    {
        s950::PatchPtr*           patch           = nullptr;
        std::vector<std::string>  programNames;
        std::vector<std::string>  sampleNames;
        int                       exclusiveChannel = 0;
        int                       midiBaseChannel  = 1;
        bool                      midiOmni         = true;
        int                       masterTuneCents  = 0;
        int                       masterTranspose  = 0;
        int                       softPedalVol     = 20;
        int                       bendRange        = 2;
        bool                      patchMutated     = false;
        bool                      programDeleted   = false;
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
            // Valid SDS Sample Dump Header (sample#, bits, period, length, loop start/end, loop type)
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

        // ---- Akai S1000 SysEx (Model 48h) ----
        if (model == ModelS1000)
        {
            if (fn != SETEX && exCh != static_cast<uint8_t> (st.exclusiveChannel) && exCh != 0x7F)
                return false;

            switch (fn)
            {
                case RSTAT:
                {
                    // STAT (01h): OS v2.00 (2, 0), maxBlocks (8192), freeBlocks (4096), exCh
                    std::vector<uint8_t> info = { 0x02, 0x00, 0x00, 0x20, 0x00, 0x10, static_cast<uint8_t> (st.exclusiveChannel) };
                    std::vector<uint8_t> nib;
                    encodeNibbles (info.data(), info.size(), nib);
                    reply = buildFrame (exCh, STAT, ModelS1000, nib);
                    return true;
                }
                case RPLIST:
                {
                    std::vector<uint8_t> rawList;
                    const uint16_t cnt = static_cast<uint16_t> (st.programNames.size());
                    rawList.push_back (static_cast<uint8_t> (cnt & 0xFF));
                    rawList.push_back (static_cast<uint8_t> ((cnt >> 8) & 0xFF));
                    for (const auto& nm : st.programNames)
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
                    std::vector<uint8_t> rawList;
                    const uint16_t cnt = static_cast<uint16_t> (st.sampleNames.size());
                    rawList.push_back (static_cast<uint8_t> (cnt & 0xFF));
                    rawList.push_back (static_cast<uint8_t> ((cnt >> 8) & 0xFF));
                    for (const auto& nm : st.sampleNames)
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
                    std::vector<uint8_t> hdr (150, 0);
                    hdr[0] = 1; // PRIDENT
                    if (st.patch != nullptr && *st.patch != nullptr)
                    {
                        const auto& pat = **st.patch;
                        s1000::Disk::encodeAkaii (pat.name, hdr.data() + 3, 12);
                        hdr[18] = static_cast<uint8_t> (std::max (0, pat.defaultPolyphony - 1));
                        hdr[42] = static_cast<uint8_t> (pat.keygroups.size());
                        hdr[56] = pat.positionalCrossfade ? 1 : 0;
                    }
                    std::vector<uint8_t> pl = { n > 4 ? p[4] : uint8_t (0), n > 5 ? p[5] : uint8_t (0), 0, 0 };
                    encodeNibbles (hdr.data(), hdr.size(), pl);
                    reply = buildFrame (exCh, PDATA, ModelS1000, pl);
                    return true;
                }
                case PDATA:
                {
                    if (n < 10) return false;
                    const int off = static_cast<int> (p[6]) | (static_cast<int> (p[7]) << 7);
                    std::vector<uint8_t> decoded;
                    if (! decodeNibbles (p + 8, n - 8, decoded)) return false;
                    if (st.patch != nullptr && *st.patch != nullptr)
                    {
                        auto copy = std::make_shared<s950::Patch> (**st.patch);
                        for (size_t i = 0; i < decoded.size(); ++i)
                        {
                            const int f = off + static_cast<int> (i);
                            const uint8_t b = decoded[i];
                            if (f == 18) copy->defaultPolyphony = std::max (1, std::min (16, static_cast<int> (b) + 1));
                            else if (f == 26)
                            {
                                const float pan = static_cast<float> (std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b))))) / 50.0f;
                                for (auto& kg : copy->keygroups) { kg.usePan = true; kg.pan = pan; }
                            }
                            else if (f == 27)
                            {
                                const int ld = std::max (-50, std::min (50, static_cast<int> (b) - 50));
                                for (auto& kg : copy->keygroups) kg.zoneLoudness = ld;
                            }
                            else if (f == 29) { for (auto& kg : copy->keygroups) kg.lfoRate  = std::min (99, static_cast<int> (b)); }
                            else if (f == 30) { for (auto& kg : copy->keygroups) kg.lfoDepth = std::min (99, static_cast<int> (b)); }
                            else if (f == 31) { for (auto& kg : copy->keygroups) kg.lfoDelay = std::min (99, static_cast<int> (b)); }
                            else if (f == 51) { st.bendRange = std::min (12, static_cast<int> (b)); }
                            else if (f == 56) { copy->positionalCrossfade = (b != 0); }
                            else if (f == 73) { for (auto& kg : copy->keygroups) kg.panLfoRate  = std::min (99, static_cast<int> (b)); }
                            else if (f == 74) { for (auto& kg : copy->keygroups) kg.panLfoDepth = std::min (99, static_cast<int> (b)); }
                            else if (f == 75) { for (auto& kg : copy->keygroups) kg.panLfoDelay = std::min (99, static_cast<int> (b)); }
                        }
                        *st.patch = copy;
                        st.patchMutated = true;
                    }
                    makeReply (0x00);
                    return true;
                }
                case RKDATA:
                {
                    const int kgIdx = n > 6 ? static_cast<int> (p[6]) : 0;
                    std::vector<uint8_t> hdr (150, 0);
                    hdr[0] = 2; // KIDENT
                    if (st.patch != nullptr && *st.patch != nullptr && ! (*st.patch)->keygroups.empty())
                    {
                        const int clamped = std::max (0, std::min (static_cast<int> ((*st.patch)->keygroups.size()) - 1, kgIdx));
                        const auto& kg = (*st.patch)->keygroups[static_cast<size_t> (clamped)];
                        hdr[3]  = static_cast<uint8_t> (kg.lowKey);
                        hdr[4]  = static_cast<uint8_t> (kg.highKey);
                        {
                            // KGTUNO: the fraction of a semitone in 256ths, then whole semitones, signed
                            const double whole = std::floor (kg.zoneTranspose);
                            hdr[5] = static_cast<uint8_t> (std::min (255L, std::lround ((kg.zoneTranspose - whole) * 256.0)));
                            hdr[6] = static_cast<uint8_t> (static_cast<int8_t> (std::max (-50.0, std::min (50.0, whole))));
                        }
                        hdr[7]  = static_cast<uint8_t> (kg.zoneFilter);
                        hdr[8]  = static_cast<uint8_t> (static_cast<int8_t> (kg.keyToFilter));
                        hdr[9]  = static_cast<uint8_t> (static_cast<int8_t> (kg.velToFilter));
                        hdr[12] = static_cast<uint8_t> (kg.vcaAttack);
                        hdr[13] = static_cast<uint8_t> (kg.vcaDecay);
                        hdr[14] = static_cast<uint8_t> (kg.vcaSustain);
                        hdr[15] = static_cast<uint8_t> (kg.vcaRelease);
                        hdr[20] = static_cast<uint8_t> (kg.vcfAttack);
                        hdr[21] = static_cast<uint8_t> (kg.vcfDecay);
                        hdr[22] = static_cast<uint8_t> (kg.vcfSustain);
                        hdr[23] = static_cast<uint8_t> (kg.vcfRelease);
                        hdr[29] = static_cast<uint8_t> (static_cast<int8_t> (kg.env2ToPitch));
                        hdr[30] = kg.velocityCrossfade ? 1 : 0;
                    }
                    std::vector<uint8_t> pl = { n > 4 ? p[4] : uint8_t (0), n > 5 ? p[5] : uint8_t (0), static_cast<uint8_t> (kgIdx), 0, 0 };
                    encodeNibbles (hdr.data(), hdr.size(), pl);
                    reply = buildFrame (exCh, KDATA, ModelS1000, pl);
                    return true;
                }
                case KDATA:
                {
                    if (n < 11) return false;
                    const int kgIdx = static_cast<int> (p[6]);
                    const int off   = static_cast<int> (p[7]) | (static_cast<int> (p[8]) << 7);
                    std::vector<uint8_t> decoded;
                    if (! decodeNibbles (p + 9, n - 9, decoded)) return false;
                    if (st.patch != nullptr && *st.patch != nullptr && ! (*st.patch)->keygroups.empty())
                    {
                        auto copy = std::make_shared<s950::Patch> (**st.patch);
                        const int clamped = std::max (0, std::min (static_cast<int> (copy->keygroups.size()) - 1, kgIdx));
                        auto& kg = copy->keygroups[static_cast<size_t> (clamped)];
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
                            else if (f == 12) kg.vcaAttack         = std::min (99, static_cast<int> (b));
                            else if (f == 13) kg.vcaDecay          = std::min (99, static_cast<int> (b));
                            else if (f == 14) kg.vcaSustain        = std::min (99, static_cast<int> (b));
                            else if (f == 15) kg.vcaRelease        = std::min (99, static_cast<int> (b));
                            else if (f == 20) { kg.vcfAttack  = std::min (99, static_cast<int> (b)); kg.vcfWritten = true; }
                            else if (f == 21) { kg.vcfDecay   = std::min (99, static_cast<int> (b)); kg.vcfWritten = true; }
                            else if (f == 22) { kg.vcfSustain = std::min (99, static_cast<int> (b)); kg.vcfWritten = true; }
                            else if (f == 23) { kg.vcfRelease = std::min (99, static_cast<int> (b)); kg.vcfWritten = true; }
                            else if (f == 28) { kg.vcfAmount  = std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b)))); kg.vcfWritten = true; }
                            else if (f == 29) kg.env2ToPitch       = std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b))));
                            else if (f == 30) kg.velocityCrossfade = (b != 0);
                            else if (f == 51) kg.zoneLoudness      = std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b))));
                            else if (f == 53) { kg.usePan = true; kg.pan = static_cast<float> (std::max (-50, std::min (50, static_cast<int> (static_cast<int8_t> (b))))) / 50.0f; }
                        }
                        *st.patch = copy;
                        st.patchMutated = true;
                    }
                    makeReply (0x00);
                    return true;
                }
                case RSDATA:
                {
                    std::vector<uint8_t> hdr (150, 0);
                    hdr[0] = 3; // SHIDENT
                    if (st.patch != nullptr && *st.patch != nullptr && ! (*st.patch)->keygroups.empty()
                        && (*st.patch)->keygroups[0].sound != nullptr)
                    {
                        const auto& s = *(*st.patch)->keygroups[0].sound;
                        hdr[2]  = static_cast<uint8_t> (std::lround (s.rootPitch));
                        s1000::Disk::encodeAkaii (s.name, hdr.data() + 3, 12);
                        hdr[19] = s.loops ? 0 : 2;
                    }
                    std::vector<uint8_t> pl = { n > 4 ? p[4] : uint8_t (0), n > 5 ? p[5] : uint8_t (0), 0, 0 };
                    encodeNibbles (hdr.data(), hdr.size(), pl);
                    reply = buildFrame (exCh, SDATA, ModelS1000, pl);
                    return true;
                }
                case SDATA:
                {
                    if (n < 10) return false;
                    const int off = static_cast<int> (p[6]) | (static_cast<int> (p[7]) << 7);
                    std::vector<uint8_t> decoded;
                    if (! decodeNibbles (p + 8, n - 8, decoded)) return false;
                    if (st.patch != nullptr && *st.patch != nullptr && ! (*st.patch)->keygroups.empty()
                        && (*st.patch)->keygroups[0].sound != nullptr)
                    {
                        auto copy = std::make_shared<s950::Patch> (**st.patch);
                        auto nextSnd = std::make_shared<s950::Sound> (*copy->keygroups[0].sound);
                        for (size_t i = 0; i < decoded.size(); ++i)
                        {
                            const int f = off + static_cast<int> (i);
                            if (f == 2)  nextSnd->rootPitch = static_cast<double> (std::min (127, static_cast<int> (decoded[i])));
                            if (f == 19) nextSnd->loops     = (decoded[i] <= 1);
                        }
                        copy->keygroups[0].sound = nextSnd;
                        *st.patch = copy;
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
                        else if (f == 3) st.masterTranspose = std::max (-9,  std::min (9,  static_cast<int> (static_cast<int8_t> (b))));
                        else if (f == 4) st.softPedalVol    = std::min (99, static_cast<int> (b));
                    }
                    makeReply (0x00);
                    return true;
                }
                case DELP:
                    st.programDeleted = true;
                    makeReply (0x00);
                    return true;
                case DELK:
                    if (st.patch != nullptr && *st.patch != nullptr && (*st.patch)->keygroups.size() > 1 && n > 6)
                    {
                        auto copy = std::make_shared<s950::Patch> (**st.patch);
                        const int idx = std::max (0, std::min (static_cast<int> (copy->keygroups.size()) - 1, static_cast<int> (p[6])));
                        copy->keygroups.erase (copy->keygroups.begin() + idx);
                        *st.patch = copy;
                        st.patchMutated = true;
                    }
                    makeReply (0x00);
                    return true;
                case DELS:
                    if (! st.sampleNames.empty()) st.sampleNames.pop_back();
                    makeReply (0x00);
                    return true;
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
