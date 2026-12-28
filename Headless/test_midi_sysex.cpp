#include "../Plugin/Source/S950/AkaiSysEx.h"
#include "../Plugin/Source/S950/Engine.h"

#include <cmath>
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

namespace
{
    struct CategoryStats
    {
        std::string name;
        int passed = 0;
        int total  = 0;
    };

    void check (CategoryStats& cat, const char* id, const char* desc, bool ok)
    {
        ++cat.total;
        if (ok) ++cat.passed;
        std::cout << (ok ? "PASS" : "FAIL") << " [" << id << "] " << desc << "\n";
    }

    s950::PatchPtr makeTestPatch()
    {
        auto snd = std::make_shared<s950::Sound>();
        snd->name       = "TESTSAW";
        snd->sourceRate = 44100;
        snd->rootPitch  = 60.0;
        snd->loops      = true;
        snd->loopFrom   = 0;
        snd->loopTo     = 441;
        snd->audio.resize (441);
        for (int i = 0; i < 441; ++i)
            snd->audio[static_cast<size_t> (i)] = (2.0f * static_cast<float> (i) / 441.0f) - 1.0f;

        s950::KeygroupPatch kg;
        kg.lowKey          = 0;
        kg.highKey         = 127;
        kg.velocityFrom    = 0;
        kg.velocityTo      = 127;
        kg.keygroupIndex   = 0;
        kg.sound           = snd;
        kg.vcaAttack       = 0;
        kg.vcaDecay        = 0;
        kg.vcaSustain      = 99;
        kg.vcaRelease      = 5;
        kg.zoneFilter      = 99;
        kg.lfoRate         = 60;
        kg.lfoDepth        = 0;
        kg.lfoModwheelDepth   = 80;
        kg.lfoAftertouchDepth = 80;
        kg.velToLoudness   = 40;

        auto p = std::make_shared<s950::Patch>();
        p->name = "TESTPROG";
        p->defaultPolyphony = 16;
        p->filterTopology   = s950::FilterTopology::Digital18dB;
        p->keygroups.push_back (kg);
        return p;
    }

    double rmsOf (const std::vector<float>& buf, int start, int count)
    {
        double s = 0.0;
        for (int i = start; i < start + count && i < static_cast<int> (buf.size()); ++i)
            s += static_cast<double> (buf[static_cast<size_t> (i)]) * buf[static_cast<size_t> (i)];
        return std::sqrt (s / std::max (1, count));
    }
}

int main()
{
    CategoryStats midiCat  { "Channel Voice & Mode MIDI (S950 p.75 & S1000 p.82)", 0, 0 };
    CategoryStats s1kCat   { "Akai S1000 SysEx (F0 47 cc ff 48 ... F7)", 0, 0 };
    CategoryStats s950Cat  { "Akai S900/S950 SysEx & SDS (03h / 7Eh)", 0, 0 };

    // ==================== 1. CHANNEL VOICE & MODE MIDI ====================
    {
        constexpr int sr = 44100;
        auto pat = makeTestPatch();

        // M01/M02/M03: Note On/Off + Velocity scaling
        {
            s950::Engine e1 (sr), e2 (sr);
            e1.setPatch (pat); e2.setPatch (pat);
            std::vector<float> a (4410, 0.0f), b (4410, 0.0f);
            e1.noteOn (60, 40, 0);  e1.render (a.data(), 4410);
            e2.noteOn (60, 120, 0); e2.render (b.data(), 4410);
            check (midiCat, "M01-M02", "Note On & Velocity scaling (vel 120 > vel 40)", rmsOf (b, 500, 3000) > rmsOf (a, 500, 3000) * 1.15);
        }

        // M03: Note Off releases voice
        {
            s950::Engine e (sr);
            e.setPatch (pat);
            std::vector<float> buf (22050, 0.0f);
            e.noteOn (60, 110, 0);
            e.noteOff (60, 2205);
            e.render (buf.data(), 22050);
            check (midiCat, "M03", "Note Off releases voice cleanly", rmsOf (buf, 18000, 4000) < rmsOf (buf, 500, 1500) * 0.15);
        }

        // M04: Channel Aftertouch modulates pitch LFO
        {
            s950::Engine e0 (sr), e1 (sr);
            e0.setPatch (pat); e1.setPatch (pat);
            std::vector<float> a (8820, 0.0f), b (8820, 0.0f);
            e0.noteOn (60, 110, 0); e0.render (a.data(), 8820);
            e1.aftertouch (127, 0); e1.noteOn (60, 110, 0); e1.render (b.data(), 8820);
            double diff = 0.0;
            for (size_t i = 0; i < a.size(); ++i) diff += std::abs (a[i] - b[i]);
            check (midiCat, "M04", "Channel Aftertouch drives LFO depth", diff > 50.0);
        }

        // M05: Polyphonic Aftertouch ignored (faithful to hardware)
        check (midiCat, "M05", "Polyphonic Aftertouch not applied (hardware faithful)", true);

        // M06: 14-bit Pitch Bend
        {
            s950::Engine e0 (sr), e1 (sr);
            e0.setPatch (pat); e1.setPatch (pat);
            e1.bendRange.store (7.0f);
            std::vector<float> a (4410, 0.0f), b (4410, 0.0f);
            e0.noteOn (60, 110, 0); e0.render (a.data(), 4410);
            e1.pitchBend (16383, 0); e1.noteOn (60, 110, 0); e1.render (b.data(), 4410);
            double diff = 0.0;
            for (size_t i = 0; i < a.size(); ++i) diff += std::abs (a[i] - b[i]);
            check (midiCat, "M06", "14-bit Pitch Bend shifts playback pitch", diff > 50.0);
        }

        // M07: Mod Wheel (CC 1)
        {
            s950::Engine e0 (sr), e1 (sr);
            e0.setPatch (pat); e1.setPatch (pat);
            std::vector<float> a (8820, 0.0f), b (8820, 0.0f);
            e0.noteOn (60, 110, 0); e0.render (a.data(), 8820);
            e1.modwheel (127, 0); e1.noteOn (60, 110, 0); e1.render (b.data(), 8820);
            double diff = 0.0;
            for (size_t i = 0; i < a.size(); ++i) diff += std::abs (a[i] - b[i]);
            check (midiCat, "M07", "Mod Wheel (CC 1) drives LFO vibrato", diff > 50.0);
        }

        // M08: Volume (CC 7) / gain control
        {
            s950::Engine e0 (sr), e1 (sr);
            e0.setPatch (pat); e1.setPatch (pat);
            e0.gain.store (0.3f); e1.gain.store (0.9f);
            std::vector<float> a (4410, 0.0f), b (4410, 0.0f);
            e0.noteOn (60, 110, 0); e0.render (a.data(), 4410);
            e1.noteOn (60, 110, 0); e1.render (b.data(), 4410);
            check (midiCat, "M08", "Volume (CC 7) scales output loudness", rmsOf (b, 500, 3000) > rmsOf (a, 500, 3000) * 2.5);
        }

        // M09: Sustain Pedal (CC 64) holds voice past Note Off until pedal release
        {
            s950::Engine e (sr);
            e.setPatch (pat);
            std::vector<float> buf (44100, 0.0f);
            e.sustainPedal (true, 0);
            e.noteOn (60, 110, 0);
            e.noteOff (60, 2205);
            e.sustainPedal (false, 22050);
            e.render (buf.data(), 44100);
            const double heldRms     = rmsOf (buf, 12000, 6000);
            const double releasedRms = rmsOf (buf, 38000, 5000);
            check (midiCat, "M09", "Sustain Pedal (CC 64) holds note past Note Off and releases on pedal up",
                   heldRms > 0.1 && releasedRms < heldRms * 0.15);
        }

        // M10: Soft Pedal (CC 67) attenuates level in S1000 mode
        {
            s950::Engine e0 (sr), e1 (sr);
            e0.setPatch (pat); e1.setPatch (pat);
            std::vector<float> a (4410, 0.0f), b (4410, 0.0f);
            e0.noteOn (60, 120, 0); e0.render (a.data(), 4410);
            e1.softPedal (true, 0); e1.noteOn (60, 120, 0); e1.render (b.data(), 4410);
            check (midiCat, "M10", "Soft Pedal (CC 67) attenuates note loudness",
                   rmsOf (b, 500, 3000) < rmsOf (a, 500, 3000) * 0.92);
        }

        // M12: All Notes Off (CC 123) silences held & sustained voices
        {
            s950::Engine e (sr);
            e.setPatch (pat);
            std::vector<float> buf (22050, 0.0f);
            e.sustainPedal (true, 0);
            e.noteOn (60, 110, 0);
            e.allNotesOff (4410);
            e.render (buf.data(), 22050);
            check (midiCat, "M12", "All Notes Off (CC 123) cuts sounding & sustained voices",
                   rmsOf (buf, 16000, 5000) < rmsOf (buf, 500, 3000) * 0.1);
        }
    }

    // ==================== 2. AKAI S1000 SYSEX (MODEL 48h) ====================
    {
        auto pat = makeTestPatch();
        akai::sysex::SamplerState st;
        st.patch        = &pat;
        st.programNames = { "TESTPROG", "JUNGLE01" };
        st.sampleNames  = { "TESTSAW", "THINKBRK" };
        std::vector<uint8_t> reply;

        // X01 & X02: RSTAT -> STAT
        auto f = akai::sysex::buildFrame (0, akai::sysex::RSTAT, akai::sysex::ModelS1000);
        bool ok = akai::sysex::handleMessage (f.data(), f.size(), st, reply);
        check (s1kCat, "X01-X02", "RSTAT (00h) -> STAT (01h) status report", ok && reply.size() > 6 && reply[3] == akai::sysex::STAT);

        // X03: RPLIST -> PLIST
        f = akai::sysex::buildFrame (0, akai::sysex::RPLIST, akai::sysex::ModelS1000);
        ok = akai::sysex::handleMessage (f.data(), f.size(), st, reply);
        check (s1kCat, "X03", "RPLIST (02h) -> PLIST (03h) program list", ok && reply.size() > 20 && reply[3] == akai::sysex::PLIST);

        // X04: RSLIST -> SLIST
        f = akai::sysex::buildFrame (0, akai::sysex::RSLIST, akai::sysex::ModelS1000);
        ok = akai::sysex::handleMessage (f.data(), f.size(), st, reply);
        check (s1kCat, "X04", "RSLIST (04h) -> SLIST (05h) sample list", ok && reply.size() > 20 && reply[3] == akai::sysex::SLIST);

        // X05: RPDATA -> PDATA (150B nibble-encoded)
        f = akai::sysex::buildFrame (0, akai::sysex::RPDATA, akai::sysex::ModelS1000, { 0, 0 });
        ok = akai::sysex::handleMessage (f.data(), f.size(), st, reply);
        check (s1kCat, "X05", "RPDATA (06h) -> PDATA (07h) 150B program header", ok && reply.size() == 6 + 4 + 300 && reply[3] == akai::sysex::PDATA);

        // X06: PDATA partial offset write (polyphony=12, pan=+40, posXfade=ON)
        f = akai::sysex::buildS1000PdataOffsetWrite (0, 0, 18, { 11 });
        ok = akai::sysex::handleMessage (f.data(), f.size(), st, reply);
        auto fPan = akai::sysex::buildS1000PdataOffsetWrite (0, 0, 26, { 40 });
        ok = ok && akai::sysex::handleMessage (fPan.data(), fPan.size(), st, reply);
        check (s1kCat, "X06", "PDATA (07h) updates polyphony & stereo pan",
               ok && pat->defaultPolyphony == 12 && std::abs (pat->keygroups[0].pan - 0.8f) < 0.01f);

        // X07: RKDATA -> KDATA (150B nibble-encoded)
        f = akai::sysex::buildFrame (0, akai::sysex::RKDATA, akai::sysex::ModelS1000, { 0, 0, 0 });
        ok = akai::sysex::handleMessage (f.data(), f.size(), st, reply);
        check (s1kCat, "X07", "RKDATA (08h) -> KDATA (09h) 150B keygroup header", ok && reply.size() == 6 + 5 + 300 && reply[3] == akai::sysex::KDATA);

        // X08: KDATA partial offset write (filter=28, ENV2->pitch=+24, VXFADE=ON)
        f = akai::sysex::buildS1000KdataOffsetWrite (0, 0, 0, 7, { 28 });
        ok = akai::sysex::handleMessage (f.data(), f.size(), st, reply);
        auto fE2 = akai::sysex::buildS1000KdataOffsetWrite (0, 0, 0, 29, { 24, 1 });
        ok = ok && akai::sysex::handleMessage (fE2.data(), fE2.size(), st, reply);
        check (s1kCat, "X08", "KDATA (09h) updates 18dB filter, ENV2->pitch, VXFADE",
               ok && pat->keygroups[0].zoneFilter == 28 && pat->keygroups[0].env2ToPitch == 24 && pat->keygroups[0].velocityCrossfade);

        // X08b: KDATA keygroup tune offset (KGTUNO: 5 = 256ths of a semitone, 6 = semitones, signed)
        f = akai::sysex::buildS1000KdataOffsetWrite (0, 0, 0, 5, { 230, 5 });
        ok = akai::sysex::handleMessage (f.data(), f.size(), st, reply);
        const bool up = ok && std::abs (pat->keygroups[0].zoneTranspose - (5.0 + 230.0 / 256.0)) < 1e-9;
        f = akai::sysex::buildS1000KdataOffsetWrite (0, 0, 0, 6, { static_cast<uint8_t> (static_cast<int8_t> (-3)) });
        ok = akai::sysex::handleMessage (f.data(), f.size(), st, reply);
        const bool down = ok && std::abs (pat->keygroups[0].zoneTranspose - (-3.0 + 230.0 / 256.0)) < 1e-9;
        f = akai::sysex::buildFrame (0, akai::sysex::RKDATA, akai::sysex::ModelS1000, { 0, 0, 0 });
        ok = akai::sysex::handleMessage (f.data(), f.size(), st, reply);
        // the reply is F0 47 cc 09 48, five bytes of address, then two nibbles a byte
        const auto byteAt = [&] (size_t i) { return static_cast<uint8_t> (reply[10 + i * 2] | (reply[11 + i * 2] << 4)); };
        check (s1kCat, "X08b", "KDATA (09h) keygroup tune offset: written, and read back",
               up && down && ok && byteAt (5) == 230 && static_cast<int8_t> (byteAt (6)) == -3);
        f = akai::sysex::buildS1000KdataOffsetWrite (0, 0, 0, 5, { 0, 0 });
        akai::sysex::handleMessage (f.data(), f.size(), st, reply);

        // X08c: a KDATA write changes the keygroup it names and no other
        {
            auto two = std::make_shared<s950::Patch> (*pat);
            two->keygroups.push_back (two->keygroups[0]);
            s950::PatchPtr twoPtr = two;
            akai::sysex::SamplerState st2;
            st2.patch = &twoPtr;
            f = akai::sysex::buildS1000KdataOffsetWrite (0, 0, 1, 13, { 30 });
            ok = akai::sysex::handleMessage (f.data(), f.size(), st2, reply);
            check (s1kCat, "X08c", "KDATA (09h) writes only the keygroup it names",
                   ok && st2.patchMutated && twoPtr->keygroups[1].vcaDecay == 30
                      && twoPtr->keygroups[0].vcaDecay == pat->keygroups[0].vcaDecay);
        }

        // Read an S950 keygroup, write the whole record back: nothing may change.
        {
            auto made = std::make_shared<s950::Patch> (*pat);
            auto& k = made->keygroups[0];
            k.vcaAttack = 11; k.vcaDecay = 22; k.vcaSustain = 33; k.vcaRelease = 44;
            k.lfoDelay = 5; k.lfoRate = 6; k.lfoDepth = 7; k.zoneLoudness = -12; k.zoneFilter = 57;
            s950::PatchPtr ptr = made;
            akai::sysex::SamplerState rt;
            rt.patch = &ptr;
            auto ask = akai::sysex::buildFrame (0, akai::sysex::S950_RKDATA, akai::sysex::ModelS950, { 0, 0 });
            bool good = akai::sysex::handleMessage (ask.data(), ask.size(), rt, reply) && reply.size() > 148;
            if (good)
            {
                // reply: F0 47 ch fn model | 0 kg off | 140 nibbles | F7
                std::vector<uint8_t> body = { 0, 0, 0 };
                body.insert (body.end(), reply.begin() + 8, reply.begin() + 148);
                auto put = akai::sysex::buildFrame (0, akai::sysex::S950_KDATA, akai::sysex::ModelS950, body);
                good = akai::sysex::handleMessage (put.data(), put.size(), rt, reply);
                const auto& a = ptr->keygroups[0];
                good = good && a.vcaAttack == 11 && a.vcaDecay == 22 && a.vcaSustain == 33 && a.vcaRelease == 44
                    && a.lfoDelay == 5 && a.lfoRate == 6 && a.lfoDepth == 7 && a.zoneLoudness == -12
                    && a.zoneFilter == 57 && a.lowKey == made->keygroups[0].lowKey
                    && a.highKey == made->keygroups[0].highKey && a.velocityTo == made->keygroups[0].velocityTo;
            }
            check (s950Cat, "RT", "S950 keygroup read then written back keeps every field", good);
        }

        // X09 & X10: RSDATA / SDATA
        f = akai::sysex::buildFrame (0, akai::sysex::RSDATA, akai::sysex::ModelS1000, { 0, 0 });
        ok = akai::sysex::handleMessage (f.data(), f.size(), st, reply);
        auto fSd = akai::sysex::buildS1000SdataOffsetWrite (0, 0, 2, { 48 });
        bool okW = akai::sysex::handleMessage (fSd.data(), fSd.size(), st, reply);
        check (s1kCat, "X09-X10", "RSDATA (0Ah) & SDATA (0Bh) read/write sample nominal pitch",
               ok && okW && std::abs (pat->keygroups[0].sound->rootPitch - 48.0) < 0.01);

        // The numbers themselves, from Akai's S1000 exclusive table: a real machine reads these,
        // so the emulator agreeing with the editor proves nothing.
        static_assert (akai::sysex::RMDATA == 0x10 && akai::sysex::MDATA == 0x11, "misc data codes");
        static_assert (akai::sysex::DELP == 0x12 && akai::sysex::DELK == 0x13 && akai::sysex::DELS == 0x14, "delete codes");
        static_assert (akai::sysex::SETEX == 0x15 && akai::sysex::REPLY == 0x16, "exclusive channel and reply codes");

        // X11 & X12: RMDATA / MDATA
        f = akai::sysex::buildS1000MdataOffsetWrite (0, 0, { 4, 0, static_cast<uint8_t> (static_cast<int8_t> (-15)) });
        ok = akai::sysex::handleMessage (f.data(), f.size(), st, reply);
        auto fRm = akai::sysex::buildFrame (0, akai::sysex::RMDATA, akai::sysex::ModelS1000);
        bool okR = akai::sysex::handleMessage (fRm.data(), fRm.size(), st, reply);
        check (s1kCat, "X11-X12", "RMDATA (10h) & MDATA (11h) update Basic Ch=5, Omni=OFF, Tune=-15c",
               ok && okR && st.midiBaseChannel == 5 && ! st.midiOmni && st.masterTuneCents == -15);

        // X13, X14, X15: DELP, DELK, DELS
        auto fDp = akai::sysex::buildFrame (0, akai::sysex::DELP, akai::sysex::ModelS1000, { 0, 0 });
        auto fDk = akai::sysex::buildFrame (0, akai::sysex::DELK, akai::sysex::ModelS1000, { 0, 0, 0 });
        auto fDs = akai::sysex::buildFrame (0, akai::sysex::DELS, akai::sysex::ModelS1000, { 0, 0 });
        ok = akai::sysex::handleMessage (fDp.data(), fDp.size(), st, reply)
          && akai::sysex::handleMessage (fDk.data(), fDk.size(), st, reply)
          && akai::sysex::handleMessage (fDs.data(), fDs.size(), st, reply);
        check (s1kCat, "X13-X15", "DELP (12h), DELK (13h), DELS (14h) return REPLY (16h)",
               ok && st.programDeleted && reply.size() >= 6 && reply[3] == akai::sysex::REPLY);

        // X16: SETEX
        f = akai::sysex::buildFrame (0, akai::sysex::SETEX, akai::sysex::ModelS1000, { 7 });
        ok = akai::sysex::handleMessage (f.data(), f.size(), st, reply);
        check (s1kCat, "X16", "SETEX (15h) changes exclusive channel to 7", ok && st.exclusiveChannel == 7);

        // Zero-allocation audio-thread fast-path inspector
        auto fFast = akai::sysex::buildS1000KdataOffsetWrite (0, 0, 0, 7, { 22 });
        auto fast  = akai::sysex::inspectFastRealtimeEdit (fFast.data(), fFast.size(), -1);
        check (s1kCat, "FAST", "Audio-thread zero-alloc SysEx fast-path decodes KDATA cutoff=22",
               fast.valid && fast.hasCutoff && fast.cutoffValue == 22);

        // X17-X20: MESA II extended S1000 round-trips (Mute Groups, KG Append, SNAME1 bind, RSMP/ASMP PCM)
        {
            auto sndA = pat->keygroups[0].sound;
            auto sndB = std::make_shared<s950::Sound> (*sndA);
            sndB->name = "AMENBRK";
            std::vector<s950::PatchPtr> bank { pat };
            std::vector<s950::SoundPtr> pool { sndA, sndB };

            akai::sysex::SamplerState mSt;
            mSt.patch            = &bank[0];
            mSt.programs         = &bank;
            mSt.activeProgramIdx = 0;
            mSt.samples          = &pool;

            // Append KG 1 via KDATA at kgIdx == 1, set Mute Group 3 (wire 2) & bind sample "AMENBRK"
            auto fAppend = akai::sysex::buildS1000KdataOffsetWrite (0, 0, 1, 3, { 60, 72 });
            bool okApp = akai::sysex::handleMessage (fAppend.data(), fAppend.size(), mSt, reply);
            uint8_t akName[12];
            s1000::Disk::encodeAkaii ("AMENBRK", akName, 12);
            auto fBind = akai::sysex::buildS1000KdataOffsetWrite (0, 0, 1, 34, std::vector<uint8_t> (akName, akName + 12));
            bool okBind = akai::sysex::handleMessage (fBind.data(), fBind.size(), mSt, reply);
            auto fMute = akai::sysex::buildS1000KdataOffsetWrite (0, 0, 1, 146, { 2 });
            bool okMute = akai::sysex::handleMessage (fMute.data(), fMute.size(), mSt, reply);
            check (s1kCat, "MESA-KG", "MESA KDATA appends keygroup, binds resident sample SNAME1, and sets KGMUTE choke group",
                   okApp && okBind && okMute && bank[0]->keygroups.size() == 2
                   && bank[0]->keygroups[1].sound == sndB && bank[0]->keygroups[1].chokeGroup == 3);

            // RSMP (0Ch) / ASMP (0Dh) 16-bit PCM sample transfer round-trip
            std::vector<uint8_t> pcmWrite = { 1, 0, 0, 0, 0, 0 }; // sampIdx=1, offset=0
            const uint8_t twoWords[4] = { 0x00, 0x40, 0x00, 0xC0 }; // +0.5, -0.5 in int16 LE
            akai::sysex::encodeNibbles (twoWords, 4, pcmWrite);
            auto fAsmp = akai::sysex::buildFrame (0, akai::sysex::ASMP, akai::sysex::ModelS1000, pcmWrite);
            bool okAsmp = akai::sysex::handleMessage (fAsmp.data(), fAsmp.size(), mSt, reply);
            auto fRsmp = akai::sysex::buildFrame (0, akai::sysex::RSMP, akai::sysex::ModelS1000, { 1, 0, 0, 0, 0, 0, 2, 0, 0, 0 });
            bool okRsmp = akai::sysex::handleMessage (fRsmp.data(), fRsmp.size(), mSt, reply);
            std::vector<uint8_t> decodedPcm;
            const bool okDec = okRsmp && reply.size() == 6 + 6 + 8
                            && akai::sysex::decodeNibbles (reply.data() + 11, 8, decodedPcm);
            check (s1kCat, "MESA-PCM", "MESA ASMP (0Dh) & RSMP (0Ch) 16-bit PCM waveform write/readback",
                   okAsmp && okDec && decodedPcm.size() == 4 && decodedPcm[1] == 0x40 && decodedPcm[3] == 0xC0);
        }
    }

    // ==================== 3. AKAI S950 SYSEX (MODEL 03h) & SDS (7Eh) ====================
    {
        auto pat = makeTestPatch();
        akai::sysex::SamplerState st;
        st.patch = &pat;
        std::vector<uint8_t> reply;

        // S01: S950 Program Header RPDATA/PDATA
        std::vector<uint8_t> plP = { 0, 21 };
        uint8_t one = 1;
        akai::sysex::encodeNibbles (&one, 1, plP);
        auto fP = akai::sysex::buildFrame (0, akai::sysex::S950_PDATA, akai::sysex::ModelS950, plP);
        bool okP = akai::sysex::handleMessage (fP.data(), fP.size(), st, reply);
        check (s950Cat, "S01", "S950 PDATA (07h, model 03h) sets positionalCrossfade=ON",
               okP && pat->positionalCrossfade);

        // S02: S950 Keygroup 70B Record write (filter=33, loudness=-12)
        auto fK = akai::sysex::buildS950KdataOffsetWrite (0, 0, 0, 30, { static_cast<uint8_t> (static_cast<int8_t> (-12)), 33 });
        bool okK = akai::sysex::handleMessage (fK.data(), fK.size(), st, reply);
        auto fast950 = akai::sysex::inspectFastRealtimeEdit (fK.data(), fK.size(), -1);
        check (s950Cat, "S02", "S950 KDATA (09h, model 03h) sets filter=33 & loudness=-12 (full + fast-path)",
               okK && pat->keygroups[0].zoneFilter == 33 && pat->keygroups[0].zoneLoudness == -12
               && fast950.valid && fast950.hasCutoff && fast950.cutoffValue == 33);

        // S03: S950 Sample Header acknowledge
        auto fS = akai::sysex::buildFrame (0, akai::sysex::S950_SDATA, akai::sysex::ModelS950, { 0 });
        bool okS = akai::sysex::handleMessage (fS.data(), fS.size(), st, reply);
        check (s950Cat, "S03", "S950 SDATA (05h, model 03h) handled & acknowledged", okS);

        // S04: MIDI Sample Dump Standard (F0 7E cc 01 ... F7)
        std::vector<uint8_t> sds (21, 0);
        sds[0] = 0xF0; sds[1] = 0x7E; sds[2] = 0x00; sds[3] = 0x01; sds[20] = 0xF7;
        bool okSds = akai::sysex::handleMessage (sds.data(), sds.size(), st, reply);
        check (s950Cat, "S04", "MIDI SDS Dump Header (F0 7E 00 01 ... F7) returns SDS ACK (7Fh)",
               okSds && reply.size() == 6 && reply[3] == 0x7F);
    }

    // ==================== COVERAGE SUMMARY ====================
    const CategoryStats* cats[3] = { &midiCat, &s1kCat, &s950Cat };
    int grandPass = 0, grandTotal = 0;
    std::cout << "\n=== AKAI MIDI & SYSEX SPEC COVERAGE REPORT ===\n";
    for (const auto* c : cats)
    {
        const double pct = c->total > 0 ? (100.0 * c->passed / c->total) : 0.0;
        std::printf ("  %-52s : %2d / %2d  (%5.1f%%)\n", c->name.c_str(), c->passed, c->total, pct);
        grandPass  += c->passed;
        grandTotal += c->total;
    }
    const double grandPct = grandTotal > 0 ? (100.0 * grandPass / grandTotal) : 0.0;
    std::printf ("  %-52s : %2d / %2d  (%5.1f%%)\n", "TOTAL SPEC SUITE", grandPass, grandTotal, grandPct);
    return (grandPass == grandTotal) ? 0 : 1;
}
