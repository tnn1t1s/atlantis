#include "MesaClient.h"

#include <cmath>

namespace mesa
{
    MesaClient::MesaClient()
    {
        formatManager.registerBasicFormats(); // WAV & AIFF built straight into JUCE
        startTimer (75);
    }

    MesaClient::~MesaClient()
    {
        stopTimer();
        if (midiIn != nullptr)
        {
            midiIn->stop();
            midiIn.reset();
        }
        midiOut.reset();
        if (scsiSocket != nullptr)
        {
            scsiSocket->close();
            scsiSocket.reset();
        }
    }

    void MesaClient::addListener (Listener* l)    { listeners.add (l); }
    void MesaClient::removeListener (Listener* l) { listeners.remove (l); }

    void MesaClient::notifyListeners()
    {
        listeners.call ([] (Listener& l) { l.mesaStateChanged(); });
    }

    void MesaClient::setTransportMode (TransportMode mode)
    {
        if (transportMode == mode) return;
        transportMode = mode;
        snapshot.connected = false;
        if (mode == TransportMode::Scsi)
            autoConnect (connectedPort);
        else
            autoConnect (0);
        notifyListeners();
    }

    juce::String MesaClient::getConnectionSummary() const
    {
        if (! snapshot.connected)
            return transportMode == TransportMode::Scsi ? "SCSI: Offline (Click Sampler -> Find Sampler...)"
                                                        : "MIDI: Offline (Click Sampler -> Find Sampler...)";
        const juce::String mdl = (snapshot.model == "s1000") ? "Atlantis S10000" : "Atlantis S9500";
        if (transportMode == TransportMode::Scsi)
            return "SCSI ID " + juce::String (snapshot.scsiId) + " | " + mdl + " (" + snapshot.wrapper + ")";
        return "MIDI SysEx Ch " + juce::String (exclusiveChannel + 1) + " | " + mdl;
    }

    bool MesaClient::connectScsiPort (int port, int scsiId)
    {
        if (port <= 0) return false;
        auto sock = std::make_unique<juce::StreamingSocket>();
        if (! sock->connect ("127.0.0.1", port, 250))
            return false;

        scsiSocket    = std::move (sock);
        connectedPort = port;
        transportMode = TransportMode::Scsi;
        snapshot.scsiId = scsiId;
        const bool ok = pollScsiSnapshot();
        notifyListeners();
        return ok;
    }

    bool MesaClient::connectMidiPorts (const juce::String& midiOutId, const juce::String& midiInId)
    {
        if (midiIn != nullptr)
        {
            midiIn->stop();
            midiIn.reset();
        }
        midiOut.reset();

        if (midiOutId.isNotEmpty())
            midiOut = juce::MidiOutput::openDevice (midiOutId);
        if (midiInId.isNotEmpty())
        {
            midiIn = juce::MidiInput::openDevice (midiInId, this);
            if (midiIn != nullptr)
                midiIn->start();
        }

        if (midiOut == nullptr)
        {
            snapshot.connected = false;
            return false;
        }

        transportMode = TransportMode::Midi;
        const bool ok = pollMidiSnapshot();
        notifyListeners();
        return ok;
    }

    bool MesaClient::autoConnect (int preferredPort)
    {
        if (transportMode == TransportMode::Scsi)
        {
            if (preferredPort > 0 && connectScsiPort (preferredPort, 6))
                return true;

            const auto found = scsi::discoverSamplers();
            if (! found.empty())
                return connectScsiPort (found.front().port, found.front().scsiId);
            snapshot.connected = false;
            return false;
        }

        // Auto-discover "Atlantis MIDI In" / "Atlantis MIDI Out"
        juce::String outId, inId;
        for (const auto& d : juce::MidiOutput::getAvailableDevices())
            if (d.name.containsIgnoreCase ("Atlantis MIDI In") || d.name.containsIgnoreCase ("Atlantis"))
            { outId = d.identifier; break; }
        for (const auto& d : juce::MidiInput::getAvailableDevices())
            if (d.name.containsIgnoreCase ("Atlantis MIDI Out") || d.name.containsIgnoreCase ("Atlantis"))
            { inId = d.identifier; break; }

        if (outId.isNotEmpty())
            return connectMidiPorts (outId, inId);

        snapshot.connected = false;
        return false;
    }

    void MesaClient::refreshFromSampler()
    {
        if (transportMode == TransportMode::Scsi)
            pollScsiSnapshot();
        else
            pollMidiSnapshot();
        notifyListeners();
    }

    void MesaClient::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& msg)
    {
        if (! msg.isSysEx()) return;
        const uint8_t* raw = msg.getRawData();
        const int sz = msg.getRawDataSize();
        if (sz <= 0) return;
        std::lock_guard<std::mutex> lock (midiReplyMutex);
        if (midiReplies.size() >= 32)
            midiReplies.erase (midiReplies.begin());
        midiReplies.emplace_back (raw, raw + sz);
    }

    bool MesaClient::sendSysExTransaction (const std::vector<uint8_t>& frame, std::vector<uint8_t>& reply, bool expectReply)
    {
        reply.clear();
        if (transportMode == TransportMode::Scsi)
        {
            if (scsiSocket == nullptr || ! scsiSocket->isConnected())
                return false;
            if (! scsi::writePacket (*scsiSocket, scsi::Opcode::SysEx, frame.data(), static_cast<uint32_t> (frame.size())))
            {
                snapshot.connected = false;
                return false;
            }
            scsi::Opcode repOp {};
            if (! scsi::readPacket (*scsiSocket, repOp, reply, 800))
            {
                snapshot.connected = false;
                return false;
            }
            return true;
        }

        if (midiOut == nullptr)
            return false;

        if (expectReply)
        {
            std::lock_guard<std::mutex> lock (midiReplyMutex);
            midiReplies.clear();
        }

        midiOut->sendMessageNow (juce::MidiMessage (frame.data(), static_cast<int> (frame.size())));
        if (! expectReply || midiIn == nullptr)
            return true;

        const double deadline = juce::Time::getMillisecondCounterHiRes() + 220.0;
        while (juce::Time::getMillisecondCounterHiRes() < deadline)
        {
            {
                std::lock_guard<std::mutex> lock (midiReplyMutex);
                if (! midiReplies.empty())
                {
                    reply = std::move (midiReplies.front());
                    midiReplies.erase (midiReplies.begin());
                    return true;
                }
            }
            juce::Thread::sleep (3);
        }
        return false;
    }

    bool MesaClient::sendScsiAction (const juce::DynamicObject::Ptr& obj)
    {
        if (transportMode != TransportMode::Scsi || scsiSocket == nullptr || ! scsiSocket->isConnected())
            return false;
        const auto txt = juce::JSON::toString (juce::var (obj.get()), true);
        const auto* utf = txt.toRawUTF8();
        if (! scsi::writePacket (*scsiSocket, scsi::Opcode::SamplerAction, utf, static_cast<uint32_t> (std::strlen (utf))))
        {
            snapshot.connected = false;
            return false;
        }
        scsi::Opcode repOp {};
        std::vector<uint8_t> rep;
        if (! scsi::readPacket (*scsiSocket, repOp, rep, 3500))
        {
            snapshot.connected = false;
            return false;
        }
        const auto parsed = juce::JSON::parse (juce::String::fromUTF8 (
            reinterpret_cast<const char*> (rep.data()), static_cast<int> (rep.size())));
        bool ok = false;
        if (auto* ro = parsed.getDynamicObject())
            ok = static_cast<bool> (ro->getProperty ("ok"));
        pollScsiSnapshot();
        notifyListeners();
        return ok;
    }

    bool MesaClient::pollScsiSnapshot()
    {
        if (scsiSocket == nullptr || ! scsiSocket->isConnected())
        {
            snapshot.connected = false;
            return false;
        }
        if (! scsi::writePacket (*scsiSocket, scsi::Opcode::GetSnapshot, nullptr, 0))
        {
            snapshot.connected = false;
            return false;
        }
        scsi::Opcode repOp {};
        std::vector<uint8_t> rep;
        if (! scsi::readPacket (*scsiSocket, repOp, rep, 800) || repOp != scsi::Opcode::GetSnapshot)
        {
            snapshot.connected = false;
            return false;
        }

        const auto parsed = juce::JSON::parse (juce::String::fromUTF8 (
            reinterpret_cast<const char*> (rep.data()), static_cast<int> (rep.size())));
        auto* root = parsed.getDynamicObject();
        if (root == nullptr) return false;

        SamplerSnapshot next = snapshot;
        next.connected       = true;
        next.scsiId          = static_cast<int> (root->getProperty ("scsiId"));
        next.model           = root->getProperty ("model").toString();
        next.wrapper         = root->getProperty ("wrapper").toString();
        next.editRevision    = static_cast<int> (root->getProperty ("editRevision"));
        next.diskGeneration  = static_cast<int> (root->getProperty ("diskGeneration"));
        next.activeVoices    = static_cast<int> (root->getProperty ("activeVoices"));
        next.activeProgram   = static_cast<int> (root->getProperty ("activeProgram"));
        next.midiChannel     = static_cast<int> (root->getProperty ("midiChannel"));
        next.midiOmni        = static_cast<bool> (root->getProperty ("midiOmni"));
        next.masterTune      = static_cast<int> (root->getProperty ("masterTune"));
        next.masterTranspose = static_cast<int> (root->getProperty ("masterTranspose"));
        next.bendRange       = static_cast<int> (root->getProperty ("bendRange"));
        next.totalRamKb      = static_cast<int> (root->getProperty ("totalRamKb"));
        next.freeRamKb       = static_cast<int> (root->getProperty ("freeRamKb"));
        next.recordState     = static_cast<int> (root->getProperty ("recordState"));
        next.recordProgress  = static_cast<double> (root->getProperty ("recordProgress"));

        next.programs.clear();
        if (auto* arr = root->getProperty ("programs").getArray())
        {
            for (const auto& item : *arr)
            {
                if (auto* po = item.getDynamicObject())
                {
                    ProgramSummary ps;
                    ps.name      = po->getProperty ("name").toString();
                    ps.progNum   = static_cast<int> (po->getProperty ("progNum"));
                    ps.polyphony = static_cast<int> (po->getProperty ("polyphony"));
                    ps.posXfade  = static_cast<bool> (po->getProperty ("posXfade"));
                    ps.keygroups = static_cast<int> (po->getProperty ("keygroups"));
                    next.programs.push_back (std::move (ps));
                }
            }
        }

        next.keygroups.clear();
        if (auto* arr = root->getProperty ("keygroups").getArray())
        {
            for (const auto& item : *arr)
            {
                if (auto* ko = item.getDynamicObject())
                {
                    KeygroupState kg;
                    kg.lowKey      = static_cast<int> (ko->getProperty ("lowKey"));
                    kg.highKey     = static_cast<int> (ko->getProperty ("highKey"));
                    kg.velLo       = static_cast<int> (ko->getProperty ("velLo"));
                    kg.velHi       = static_cast<int> (ko->getProperty ("velHi"));
                    kg.sample      = ko->getProperty ("sample").toString();
                    kg.semi        = static_cast<int> (ko->getProperty ("semi"));
                    kg.cent        = static_cast<int> (ko->getProperty ("cent"));
                    kg.tuneFrac256 = static_cast<int> (ko->getProperty ("tuneFrac256"));
                    kg.filter      = static_cast<int> (ko->getProperty ("filter"));
                    kg.keyToFilter = static_cast<int> (ko->getProperty ("keyToFilter"));
                    kg.velToFilter = static_cast<int> (ko->getProperty ("velToFilter"));
                    kg.vcfAmount   = static_cast<int> (ko->getProperty ("vcfAmount"));
                    kg.env2ToPitch = static_cast<int> (ko->getProperty ("env2ToPitch"));
                    kg.vcaA        = static_cast<int> (ko->getProperty ("vcaA"));
                    kg.vcaD        = static_cast<int> (ko->getProperty ("vcaD"));
                    kg.vcaS        = static_cast<int> (ko->getProperty ("vcaS"));
                    kg.vcaR        = static_cast<int> (ko->getProperty ("vcaR"));
                    kg.velToA      = static_cast<int> (ko->getProperty ("velToA"));
                    kg.velToR      = static_cast<int> (ko->getProperty ("velToR"));
                    kg.velRelOn    = static_cast<bool> (ko->getProperty ("velRelOn"));
                    kg.vcfA        = static_cast<int> (ko->getProperty ("vcfA"));
                    kg.vcfD        = static_cast<int> (ko->getProperty ("vcfD"));
                    kg.vcfS        = static_cast<int> (ko->getProperty ("vcfS"));
                    kg.vcfR        = static_cast<int> (ko->getProperty ("vcfR"));
                    kg.lfo1Rate    = static_cast<int> (ko->getProperty ("lfo1Rate"));
                    kg.lfo1Depth   = static_cast<int> (ko->getProperty ("lfo1Depth"));
                    kg.lfo1Delay   = static_cast<int> (ko->getProperty ("lfo1Delay"));
                    kg.lfo1Mw      = static_cast<int> (ko->getProperty ("lfo1Mw"));
                    kg.lfo1Press   = static_cast<int> (ko->getProperty ("lfo1Press"));
                    kg.lfo1Desync  = static_cast<bool> (ko->getProperty ("lfo1Desync"));
                    kg.lfo2Rate    = static_cast<int> (ko->getProperty ("lfo2Rate"));
                    kg.lfo2Depth   = static_cast<int> (ko->getProperty ("lfo2Depth"));
                    kg.lfo2Delay   = static_cast<int> (ko->getProperty ("lfo2Delay"));
                    kg.loudness    = static_cast<int> (ko->getProperty ("loudness"));
                    kg.velToLoud   = static_cast<int> (ko->getProperty ("velToLoud"));
                    kg.pan         = static_cast<int> (ko->getProperty ("pan"));
                    kg.oneShot     = static_cast<bool> (ko->getProperty ("oneShot"));
                    kg.constPitch  = static_cast<bool> (ko->getProperty ("constPitch"));
                    kg.outputPort  = static_cast<int> (ko->getProperty ("outputPort"));
                    kg.velXfade    = static_cast<bool> (ko->getProperty ("velXfade"));
                    kg.chokeGroup  = static_cast<int> (ko->getProperty ("chokeGroup"));
                    kg.sounding    = static_cast<bool> (ko->getProperty ("sounding"));
                    kg.lastNote    = static_cast<int> (ko->getProperty ("lastNote"));
                    next.keygroups.push_back (std::move (kg));
                }
            }
        }

        next.samples.clear();
        if (auto* arr = root->getProperty ("samples").getArray())
        {
            for (const auto& item : *arr)
            {
                if (auto* so = item.getDynamicObject())
                {
                    SampleSummary ss;
                    ss.name       = so->getProperty ("name").toString();
                    ss.frames     = static_cast<int> (so->getProperty ("frames"));
                    ss.channels   = static_cast<int> (so->getProperty ("channels"));
                    ss.rate       = static_cast<int> (so->getProperty ("rate"));
                    ss.rootPitch  = static_cast<double> (so->getProperty ("rootPitch"));
                    ss.playFrom   = static_cast<int> (so->getProperty ("playFrom"));
                    ss.playTo     = static_cast<int> (so->getProperty ("playTo"));
                    ss.loops      = static_cast<bool> (so->getProperty ("loops"));
                    ss.alternates = static_cast<bool> (so->getProperty ("alternates"));
                    ss.loopFrom   = static_cast<int> (so->getProperty ("loopFrom"));
                    ss.loopTo     = static_cast<int> (so->getProperty ("loopTo"));
                    ss.used       = static_cast<bool> (so->getProperty ("used"));
                    next.samples.push_back (std::move (ss));
                }
            }
        }

        if (auto* dobj = root->getProperty ("disk").getDynamicObject())
        {
            DiskBrowserState db;
            db.mounted    = static_cast<bool> (dobj->getProperty ("mounted"));
            db.path       = dobj->getProperty ("path").toString();
            db.kind       = dobj->getProperty ("kind").toString();
            db.activePart = static_cast<int> (dobj->getProperty ("activePart"));
            db.activeVol  = static_cast<int> (dobj->getProperty ("activeVol"));
            if (auto* parts = dobj->getProperty ("partitions").getArray())
            {
                for (const auto& pi : *parts)
                {
                    if (auto* po = pi.getDynamicObject())
                    {
                        DiskPartitionEntry pe;
                        pe.letter = po->getProperty ("letter").toString();
                        pe.blocks = static_cast<int> (po->getProperty ("blocks"));
                        if (auto* vols = po->getProperty ("volumes").getArray())
                        {
                            for (const auto& vi : *vols)
                            {
                                if (auto* vo = vi.getDynamicObject())
                                {
                                    DiskVolumeEntry ve;
                                    ve.name = vo->getProperty ("name").toString();
                                    if (auto* fls = vo->getProperty ("files").getArray())
                                    {
                                        for (const auto& fi : *fls)
                                        {
                                            if (auto* fo = fi.getDynamicObject())
                                                ve.files.push_back ({ fo->getProperty ("name").toString(),
                                                                      fo->getProperty ("type").toString(),
                                                                      static_cast<int> (fo->getProperty ("bytes")) });
                                        }
                                    }
                                    pe.volumes.push_back (std::move (ve));
                                }
                            }
                        }
                        db.partitions.push_back (std::move (pe));
                    }
                }
            }
            next.disk = std::move (db);
        }

        // Clamp selected keygroups if keygroup count shrank
        if (! next.keygroups.empty())
        {
            std::set<int> validSel;
            for (int k : selectedKeygroups)
                if (k >= 0 && k < static_cast<int> (next.keygroups.size()))
                    validSel.insert (k);
            if (validSel.empty())
                validSel.insert (0);
            selectedKeygroups = std::move (validSel);
        }

        const bool changed = (! snapshot.connected)
                          || (next.editRevision != snapshot.editRevision)
                          || (next.diskGeneration != snapshot.diskGeneration)
                          || (next.activeVoices != snapshot.activeVoices)
                          || (next.recordState != snapshot.recordState);
        snapshot = std::move (next);
        return changed;
    }

    bool MesaClient::pollMidiSnapshot()
    {
        std::vector<uint8_t> rep;
        // 1. RSTAT
        if (! sendSysExTransaction (akai::sysex::buildFrame (exclusiveChannel, akai::sysex::RSTAT, akai::sysex::ModelS1000), rep, true))
        {
            snapshot.connected = (midiOut != nullptr);
            return false;
        }
        snapshot.connected = true;
        snapshot.model     = "s1000";
        snapshot.wrapper   = "MIDI";

        if (rep.size() >= 20)
        {
            std::vector<uint8_t> statBytes;
            if (akai::sysex::decodeNibbles (rep.data() + 5, rep.size() - 6, statBytes) && statBytes.size() >= 6)
            {
                snapshot.totalRamKb = static_cast<int> (akai::sysex::rdLe16 (statBytes.data() + 2)) * 4;
                snapshot.freeRamKb  = static_cast<int> (akai::sysex::rdLe16 (statBytes.data() + 4)) * 4;
            }
        }

        // 2. RPLIST
        snapshot.programs.clear();
        if (sendSysExTransaction (akai::sysex::buildFrame (exclusiveChannel, akai::sysex::RPLIST, akai::sysex::ModelS1000), rep, true)
            && rep.size() >= 10)
        {
            std::vector<uint8_t> listBytes;
            if (akai::sysex::decodeNibbles (rep.data() + 5, rep.size() - 6, listBytes) && listBytes.size() >= 2)
            {
                const int cnt = akai::sysex::rdLe16 (listBytes.data());
                for (int i = 0; i < cnt && 2 + (i + 1) * 12 <= static_cast<int> (listBytes.size()); ++i)
                {
                    ProgramSummary ps;
                    ps.name    = juce::String (s1000::Disk::decodeAkaii (listBytes.data() + 2 + i * 12, 12));
                    ps.progNum = i + 1;
                    snapshot.programs.push_back (std::move (ps));
                }
            }
        }

        // 3. RSLIST + RSDATA
        snapshot.samples.clear();
        if (sendSysExTransaction (akai::sysex::buildFrame (exclusiveChannel, akai::sysex::RSLIST, akai::sysex::ModelS1000), rep, true)
            && rep.size() >= 10)
        {
            std::vector<uint8_t> listBytes;
            if (akai::sysex::decodeNibbles (rep.data() + 5, rep.size() - 6, listBytes) && listBytes.size() >= 2)
            {
                const int cnt = akai::sysex::rdLe16 (listBytes.data());
                for (int i = 0; i < cnt && 2 + (i + 1) * 12 <= static_cast<int> (listBytes.size()); ++i)
                {
                    SampleSummary ss;
                    ss.name = juce::String (s1000::Disk::decodeAkaii (listBytes.data() + 2 + i * 12, 12));
                    if (sendSysExTransaction (akai::sysex::buildFrame (exclusiveChannel, akai::sysex::RSDATA, akai::sysex::ModelS1000,
                        { static_cast<uint8_t> (i & 0x7F), static_cast<uint8_t> ((i >> 7) & 0x7F) }), rep, true) && rep.size() >= 310)
                    {
                        std::vector<uint8_t> sh;
                        if (akai::sysex::decodeNibbles (rep.data() + 9, 300, sh) && sh.size() == 150)
                        {
                            ss.rootPitch  = static_cast<double> (sh[2]) - static_cast<double> (static_cast<int8_t> (sh[20])) * 0.01;
                            ss.channels   = (sh[15] & 1u) != 0u ? 2 : 1;
                            ss.loops      = (sh[19] <= 1);
                            ss.alternates = (sh[19] == 1);
                            ss.frames     = static_cast<int> (akai::sysex::rdLe32 (sh.data() + 26));
                            ss.playFrom   = static_cast<int> (akai::sysex::rdLe32 (sh.data() + 30));
                            ss.playTo     = static_cast<int> (akai::sysex::rdLe32 (sh.data() + 34));
                            ss.loopTo     = static_cast<int> (akai::sysex::rdLe32 (sh.data() + 38));
                            ss.loopFrom   = std::max (0, ss.loopTo - static_cast<int> (akai::sysex::rdLe32 (sh.data() + 44)));
                            ss.rate       = static_cast<int> (akai::sysex::rdLe16 (sh.data() + 138));
                        }
                    }
                    snapshot.samples.push_back (std::move (ss));
                }
            }
        }

        // 4. RPDATA + RKDATA for active program
        const int pIdx = juce::jlimit (0, std::max (0, static_cast<int> (snapshot.programs.size()) - 1), snapshot.activeProgram);
        int kgCount = 1;
        if (sendSysExTransaction (akai::sysex::buildFrame (exclusiveChannel, akai::sysex::RPDATA, akai::sysex::ModelS1000,
            { static_cast<uint8_t> (pIdx & 0x7F), static_cast<uint8_t> ((pIdx >> 7) & 0x7F) }), rep, true) && rep.size() >= 310)
        {
            std::vector<uint8_t> ph;
            if (akai::sysex::decodeNibbles (rep.data() + 9, 300, ph) && ph.size() == 150)
            {
                kgCount = std::max (1, static_cast<int> (ph[42]));
                snapshot.bendRange    = ph[39];
                snapshot.softPedalVol = ph[62];
                if (pIdx < static_cast<int> (snapshot.programs.size()))
                {
                    snapshot.programs[static_cast<size_t> (pIdx)].polyphony = ph[18] + 1;
                    snapshot.programs[static_cast<size_t> (pIdx)].posXfade  = (ph[56] != 0);
                    snapshot.programs[static_cast<size_t> (pIdx)].keygroups = kgCount;
                }
            }
        }

        snapshot.keygroups.clear();
        for (int k = 0; k < kgCount; ++k)
        {
            if (sendSysExTransaction (akai::sysex::buildFrame (exclusiveChannel, akai::sysex::RKDATA, akai::sysex::ModelS1000,
                { static_cast<uint8_t> (pIdx & 0x7F), static_cast<uint8_t> ((pIdx >> 7) & 0x7F), static_cast<uint8_t> (k & 0x7F) }), rep, true)
                && rep.size() >= 311)
            {
                std::vector<uint8_t> kh;
                if (akai::sysex::decodeNibbles (rep.data() + 10, 300, kh) && kh.size() == 150)
                {
                    KeygroupState kg;
                    kg.lowKey      = kh[3];
                    kg.highKey     = kh[4];
                    kg.tuneFrac256 = kh[5];
                    kg.semi        = static_cast<int8_t> (kh[6]);
                    kg.cent        = static_cast<int> (std::lround ((static_cast<double> (kh[5]) / 256.0) * 100.0));
                    kg.filter      = kh[7];
                    kg.keyToFilter = static_cast<int8_t> (kh[8]);
                    kg.velToFilter = static_cast<int8_t> (kh[9]);
                    kg.vcfAmount   = static_cast<int8_t> (kh[11]);
                    kg.vcaA = kh[12]; kg.vcaD = kh[13]; kg.vcaS = kh[14]; kg.vcaR = kh[15];
                    kg.velToA      = static_cast<int8_t> (kh[16]);
                    kg.velToR      = static_cast<int8_t> (kh[17]);
                    kg.velRelOn    = (kh[18] != 0);
                    kg.vcfA = kh[20]; kg.vcfD = kh[21]; kg.vcfS = kh[22]; kg.vcfR = kh[23];
                    kg.env2ToPitch = static_cast<int8_t> (kh[29]);
                    kg.velXfade    = (kh[30] != 0);
                    kg.sample      = juce::String (s1000::Disk::decodeAkaii (kh.data() + 34, 12));
                    kg.velLo       = kh[46];
                    kg.velHi       = kh[47];
                    kg.loudness    = static_cast<int8_t> (kh[51]);
                    kg.pan         = static_cast<int8_t> (kh[53]);
                    kg.oneShot     = (kh[54] == 3);
                    kg.constPitch  = (kh[132] != 0);
                    kg.outputPort  = kh[136];
                    kg.chokeGroup  = (kh[146] == 0xFF || kh[146] >= 32) ? 0 : (kh[146] + 1);
                    snapshot.keygroups.push_back (std::move (kg));
                }
            }
        }
        ++snapshot.editRevision;
        return true;
    }

    void MesaClient::timerCallback()
    {
        if (transportMode == TransportMode::Scsi)
        {
            if (! snapshot.connected)
            {
                if (autoConnect (connectedPort))
                    notifyListeners();
                return;
            }
            if (pollScsiSnapshot())
                notifyListeners();
        }
    }

    // ---- Keygroup Selection & Batch Targeting ----

    void MesaClient::setEditAllKeygroups (bool all)
    {
        editAllKeygroups = all;
        notifyListeners();
    }

    int MesaClient::getPrimaryKeygroup() const
    {
        if (selectedKeygroups.empty()) return 0;
        const int maxK = std::max (0, static_cast<int> (snapshot.keygroups.size()) - 1);
        return juce::jlimit (0, maxK, *selectedKeygroups.begin());
    }

    void MesaClient::selectKeygroup (int index, bool addToSelection)
    {
        const int maxK = std::max (0, static_cast<int> (snapshot.keygroups.size()) - 1);
        const int clamped = juce::jlimit (0, maxK, index);
        editAllKeygroups = false;
        if (addToSelection)
        {
            if (selectedKeygroups.count (clamped) > 0 && selectedKeygroups.size() > 1)
                selectedKeygroups.erase (clamped);
            else
                selectedKeygroups.insert (clamped);
        }
        else
        {
            selectedKeygroups.clear();
            selectedKeygroups.insert (clamped);
        }
        notifyListeners();
    }

    std::vector<int> MesaClient::getTargetKeygroups() const
    {
        std::vector<int> out;
        const int total = static_cast<int> (snapshot.keygroups.size());
        if (total <= 0)
        {
            out.push_back (0);
            return out;
        }
        if (editAllKeygroups)
        {
            for (int i = 0; i < total; ++i)
                out.push_back (i);
            return out;
        }
        for (int k : selectedKeygroups)
            if (k >= 0 && k < total)
                out.push_back (k);
        if (out.empty())
            out.push_back (0);
        return out;
    }

    // ---- Real Akai 48h SysEx Parameter Writes ----

    void MesaClient::writeProgramParam (uint16_t byteOffset, const std::vector<uint8_t>& rawBytes)
    {
        std::vector<uint8_t> rep;
        const auto frame = akai::sysex::buildS1000PdataOffsetWrite (
            exclusiveChannel, static_cast<uint16_t> (snapshot.activeProgram), byteOffset, rawBytes);
        sendSysExTransaction (frame, rep, false);
        if (transportMode == TransportMode::Scsi)
            pollScsiSnapshot();
        notifyListeners();
    }

    void MesaClient::writeKeygroupParam (uint16_t byteOffset, const std::vector<uint8_t>& rawBytes, int specificKg)
    {
        std::vector<uint8_t> rep;
        if (specificKg >= 0)
        {
            const auto frame = akai::sysex::buildS1000KdataOffsetWrite (
                exclusiveChannel, static_cast<uint16_t> (snapshot.activeProgram),
                static_cast<uint8_t> (specificKg), byteOffset, rawBytes);
            sendSysExTransaction (frame, rep, false);
        }
        else
        {
            for (int kg : getTargetKeygroups())
            {
                const auto frame = akai::sysex::buildS1000KdataOffsetWrite (
                    exclusiveChannel, static_cast<uint16_t> (snapshot.activeProgram),
                    static_cast<uint8_t> (kg), byteOffset, rawBytes);
                sendSysExTransaction (frame, rep, false);
            }
        }
        if (transportMode == TransportMode::Scsi)
            pollScsiSnapshot();
        notifyListeners();
    }

    void MesaClient::writeSampleParam (int sampleIdx, uint16_t byteOffset, const std::vector<uint8_t>& rawBytes)
    {
        if (sampleIdx < 0) return;
        std::vector<uint8_t> rep;
        const auto frame = akai::sysex::buildS1000SdataOffsetWrite (
            exclusiveChannel, static_cast<uint16_t> (sampleIdx), byteOffset, rawBytes);
        sendSysExTransaction (frame, rep, false);
        if (transportMode == TransportMode::Scsi)
            pollScsiSnapshot();
        notifyListeners();
    }

    void MesaClient::setSampleLoop (int sampleIdx, int from, int to, bool loops, bool alternates)
    {
        if (sampleIdx < 0 || to <= from) return;
        if (transportMode == TransportMode::Scsi)
        {
            juce::DynamicObject::Ptr obj = new juce::DynamicObject();
            obj->setProperty ("action",     "set_loop");
            obj->setProperty ("sample",     sampleIdx);
            obj->setProperty ("from",       from);
            obj->setProperty ("to",         to);
            obj->setProperty ("loops",      loops);
            obj->setProperty ("alternates", alternates);
            sendScsiAction (obj);
            return;
        }
        // S1000 sample header: playback type at 19, loop end at 38, loop length at 44.
        auto le32 = [] (int v) { return std::vector<uint8_t> { static_cast<uint8_t> (v & 0xFF), static_cast<uint8_t> ((v >> 8) & 0xFF),
                                                               static_cast<uint8_t> ((v >> 16) & 0xFF), static_cast<uint8_t> ((v >> 24) & 0xFF) }; };
        writeSampleParam (sampleIdx, 38, le32 (to));
        writeSampleParam (sampleIdx, 44, le32 (to - from));
        writeSampleParam (sampleIdx, 19, { static_cast<uint8_t> (! loops ? 2 : (alternates ? 1 : 0)) });
    }

    void MesaClient::writeMasterParam (uint16_t byteOffset, const std::vector<uint8_t>& rawBytes)
    {
        std::vector<uint8_t> rep;
        const auto frame = akai::sysex::buildS1000MdataOffsetWrite (exclusiveChannel, byteOffset, rawBytes);
        sendSysExTransaction (frame, rep, false);
        if (transportMode == TransportMode::Scsi)
            pollScsiSnapshot();
        notifyListeners();
    }

    // ---- Librarian & Structure Operations ----

    void MesaClient::selectProgram (int index)
    {
        if (index < 0) return;
        if (transportMode == TransportMode::Scsi)
        {
            juce::DynamicObject::Ptr obj = new juce::DynamicObject();
            obj->setProperty ("action", "select_program");
            obj->setProperty ("index",  index);
            sendScsiAction (obj);
        }
        else if (midiOut != nullptr)
        {
            snapshot.activeProgram = index;
            midiOut->sendMessageNow (juce::MidiMessage::programChange (juce::jlimit (1, 16, snapshot.midiChannel), index));
            pollMidiSnapshot();
            notifyListeners();
        }
    }

    void MesaClient::createNewProgram (const juce::String& name)
    {
        if (transportMode == TransportMode::Scsi)
        {
            juce::DynamicObject::Ptr obj = new juce::DynamicObject();
            obj->setProperty ("action", "new_program");
            obj->setProperty ("name",   name);
            sendScsiAction (obj);
        }
        else
        {
            s950::Patch fresh;
            fresh.name = name.trim().toUpperCase().substring (0, 12).toStdString();
            std::array<uint8_t, 150> hdr {};
            akai::sysex::encodeS1000ProgramHeader (fresh, static_cast<int> (snapshot.programs.size()), 1, true, 2, 20, 0, hdr);
            std::vector<uint8_t> rep;
            sendSysExTransaction (akai::sysex::buildS1000PdataOffsetWrite (
                exclusiveChannel, static_cast<uint16_t> (snapshot.programs.size()), 0,
                std::vector<uint8_t> (hdr.begin(), hdr.end())), rep, false);
            pollMidiSnapshot();
            notifyListeners();
        }
    }

    void MesaClient::duplicateCurrentProgram (const juce::String& name)
    {
        if (transportMode == TransportMode::Scsi)
        {
            juce::DynamicObject::Ptr obj = new juce::DynamicObject();
            obj->setProperty ("action", "duplicate_program");
            obj->setProperty ("index",  snapshot.activeProgram);
            obj->setProperty ("name",   name);
            sendScsiAction (obj);
        }
    }

    void MesaClient::renameProgram (int index, const juce::String& newName)
    {
        if (transportMode == TransportMode::Scsi)
        {
            juce::DynamicObject::Ptr obj = new juce::DynamicObject();
            obj->setProperty ("action", "rename_program");
            obj->setProperty ("index",  index);
            obj->setProperty ("name",   newName);
            sendScsiAction (obj);
        }
        else
        {
            uint8_t ak[12];
            s1000::Disk::encodeAkaii (newName.toStdString(), ak, 12);
            std::vector<uint8_t> rep;
            sendSysExTransaction (akai::sysex::buildS1000PdataOffsetWrite (
                exclusiveChannel, static_cast<uint16_t> (index), 3, std::vector<uint8_t> (ak, ak + 12)), rep, false);
            pollMidiSnapshot();
            notifyListeners();
        }
    }

    void MesaClient::deleteProgram (int index)
    {
        std::vector<uint8_t> rep;
        sendSysExTransaction (akai::sysex::buildFrame (exclusiveChannel, akai::sysex::DELP, akai::sysex::ModelS1000,
            { static_cast<uint8_t> (index & 0x7F), static_cast<uint8_t> ((index >> 7) & 0x7F) }), rep, false);
        refreshFromSampler();
    }

    void MesaClient::addKeygroup()
    {
        const int nextKg = static_cast<int> (snapshot.keygroups.size());
        if (nextKg >= 99) return;
        std::vector<uint8_t> rep;
        // Writing KDATA at kgIdx == current count appends a new keygroup in AkaiSysEx.h
        const auto frame = akai::sysex::buildS1000KdataOffsetWrite (
            exclusiveChannel, static_cast<uint16_t> (snapshot.activeProgram),
            static_cast<uint8_t> (nextKg), 3, { 24, 127 });
        sendSysExTransaction (frame, rep, false);
        refreshFromSampler();
        selectKeygroup (nextKg, false);
    }

    void MesaClient::duplicateKeygroup (int index)
    {
        if (transportMode == TransportMode::Scsi)
        {
            juce::DynamicObject::Ptr obj = new juce::DynamicObject();
            obj->setProperty ("action", "duplicate_keygroup");
            obj->setProperty ("index",  index);
            sendScsiAction (obj);
        }
        else
        {
            addKeygroup();
        }
    }

    void MesaClient::deleteKeygroup (int index)
    {
        if (snapshot.keygroups.size() <= 1) return;
        std::vector<uint8_t> rep;
        const int p = snapshot.activeProgram;
        sendSysExTransaction (akai::sysex::buildFrame (exclusiveChannel, akai::sysex::DELK, akai::sysex::ModelS1000,
            { static_cast<uint8_t> (p & 0x7F), static_cast<uint8_t> ((p >> 7) & 0x7F), static_cast<uint8_t> (index & 0x7F) }), rep, false);
        refreshFromSampler();
    }

    void MesaClient::assignKeygroupSample (int kgIdx, const juce::String& sampleName)
    {
        uint8_t ak[12];
        s1000::Disk::encodeAkaii (sampleName.toStdString(), ak, 12);
        writeKeygroupParam (34, std::vector<uint8_t> (ak, ak + 12), kgIdx);
    }

    void MesaClient::deleteSample (int sampleIdx)
    {
        if (sampleIdx < 0) return;
        std::vector<uint8_t> rep;
        sendSysExTransaction (akai::sysex::buildFrame (exclusiveChannel, akai::sysex::DELS, akai::sysex::ModelS1000,
            { static_cast<uint8_t> (sampleIdx & 0x7F), static_cast<uint8_t> ((sampleIdx >> 7) & 0x7F) }), rep, false);
        refreshFromSampler();
    }

    // ---- Audio Sample Transfer & File Import/Export ----

    bool MesaClient::fetchSampleAudio (int sampleIdx, SampleAudioBuffer& outBuf)
    {
        if (sampleIdx < 0 || sampleIdx >= static_cast<int> (snapshot.samples.size()))
            return false;

        if (transportMode == TransportMode::Scsi && scsiSocket != nullptr && scsiSocket->isConnected())
        {
            uint8_t req[2];
            akai::sysex::wrLe16 (req, static_cast<uint16_t> (sampleIdx));
            if (! scsi::writePacket (*scsiSocket, scsi::Opcode::GetSamplePcm, req, 2))
                return false;
            scsi::Opcode repOp {};
            std::vector<uint8_t> rep;
            if (! scsi::readPacket (*scsiSocket, repOp, rep, 4000) || rep.size() < 56)
                return false;

            const uint32_t frames   = akai::sysex::rdLe32 (rep.data() + 0);
            const uint16_t channels = akai::sysex::rdLe16 (rep.data() + 4);
            const uint32_t rate     = akai::sysex::rdLe32 (rep.data() + 8);
            double rootP = 60.0;
            std::memcpy (&rootP, rep.data() + 12, 8);
            const uint32_t pFrom    = akai::sysex::rdLe32 (rep.data() + 20);
            const uint32_t pTo      = akai::sysex::rdLe32 (rep.data() + 24);
            const uint32_t lFrom    = akai::sysex::rdLe32 (rep.data() + 28);
            const uint32_t lTo      = akai::sysex::rdLe32 (rep.data() + 32);
            const uint8_t  flags    = rep[36];
            char rawName[17] {};
            std::memcpy (rawName, rep.data() + 40, 16);

            if (rep.size() < 56u + static_cast<size_t> (frames) * channels * 2u)
                return false;

            outBuf.sampleIdx  = sampleIdx;
            outBuf.name       = juce::String::fromUTF8 (rawName).trim();
            outBuf.rate       = static_cast<int> (rate);
            outBuf.rootPitch  = rootP;
            outBuf.playFrom   = static_cast<int> (pFrom);
            outBuf.playTo     = static_cast<int> (pTo);
            outBuf.loopFrom   = static_cast<int> (lFrom);
            outBuf.loopTo     = static_cast<int> (lTo);
            outBuf.loops      = (flags & 1u) != 0u;
            outBuf.alternates = (flags & 2u) != 0u;

            outBuf.left.resize (frames);
            for (uint32_t i = 0; i < frames; ++i)
                outBuf.left[i] = static_cast<float> (static_cast<int16_t> (akai::sysex::rdLe16 (rep.data() + 56u + i * 2u))) / 32768.0f;
            outBuf.right.clear();
            if (channels == 2)
            {
                const size_t rOff = 56u + static_cast<size_t> (frames) * 2u;
                outBuf.right.resize (frames);
                for (uint32_t i = 0; i < frames; ++i)
                    outBuf.right[i] = static_cast<float> (static_cast<int16_t> (akai::sysex::rdLe16 (rep.data() + rOff + i * 2u))) / 32768.0f;
            }
            return true;
        }

        // Pure MIDI fallback via Akai RSMP (0Ch) -> ASMP (0Dh) chunks
        const auto& meta = snapshot.samples[static_cast<size_t> (sampleIdx)];
        outBuf.sampleIdx  = sampleIdx;
        outBuf.name       = meta.name;
        outBuf.rate       = meta.rate;
        outBuf.rootPitch  = meta.rootPitch;
        outBuf.playFrom   = meta.playFrom;
        outBuf.playTo     = meta.playTo;
        outBuf.loops      = meta.loops;
        outBuf.alternates = meta.alternates;
        outBuf.loopFrom   = meta.loopFrom;
        outBuf.loopTo     = meta.loopTo;
        outBuf.left.assign (static_cast<size_t> (std::max (0, meta.frames)), 0.0f);
        outBuf.right.clear();

        uint32_t pos = 0;
        const uint32_t total = static_cast<uint32_t> (outBuf.left.size());
        while (pos < total)
        {
            const uint32_t chunk = std::min<uint32_t> (192u, total - pos);
            std::vector<uint8_t> pl = {
                static_cast<uint8_t> (sampleIdx & 0x7F), static_cast<uint8_t> ((sampleIdx >> 7) & 0x7F),
                static_cast<uint8_t> (pos & 0x7F), static_cast<uint8_t> ((pos >> 7) & 0x7F),
                static_cast<uint8_t> ((pos >> 14) & 0x7F), static_cast<uint8_t> ((pos >> 21) & 0x7F),
                static_cast<uint8_t> (chunk & 0x7F), static_cast<uint8_t> ((chunk >> 7) & 0x7F),
                static_cast<uint8_t> ((chunk >> 14) & 0x7F), static_cast<uint8_t> ((chunk >> 21) & 0x7F)
            };
            std::vector<uint8_t> rep;
            if (! sendSysExTransaction (akai::sysex::buildFrame (exclusiveChannel, akai::sysex::RSMP, akai::sysex::ModelS1000, pl), rep, true)
                || rep.size() <= 12)
                break;
            std::vector<uint8_t> pcm;
            if (! akai::sysex::decodeNibbles (rep.data() + 11, rep.size() - 12, pcm))
                break;
            const size_t words = pcm.size() / 2u;
            for (size_t i = 0; i < words && (pos + i) < total; ++i)
                outBuf.left[pos + i] = static_cast<float> (static_cast<int16_t> (akai::sysex::rdLe16 (pcm.data() + i * 2u))) / 32768.0f;
            pos += chunk;
        }
        return ! outBuf.left.empty();
    }

    bool MesaClient::uploadSampleAudio (const SampleAudioBuffer& buf, int replaceSampleIdx)
    {
        if (buf.left.empty()) return false;

        if (transportMode == TransportMode::Scsi && scsiSocket != nullptr && scsiSocket->isConnected())
        {
            const uint32_t frames   = static_cast<uint32_t> (buf.left.size());
            const bool     stereo   = buf.isStereo();
            const uint16_t channels = stereo ? 2u : 1u;
            const uint16_t idxField = (replaceSampleIdx >= 0) ? static_cast<uint16_t> (replaceSampleIdx) : 0xFFFFu;
            const uint32_t rate     = static_cast<uint32_t> (std::max (4000, buf.rate));
            const double   rootP    = buf.rootPitch;
            const uint32_t pFrom    = static_cast<uint32_t> (std::max (0, buf.playFrom));
            const uint32_t pTo      = static_cast<uint32_t> (std::max (0, buf.playTo > 0 ? buf.playTo : static_cast<int> (frames)));
            const uint32_t lFrom    = static_cast<uint32_t> (std::max (0, buf.loopFrom));
            const uint32_t lTo      = static_cast<uint32_t> (std::max (0, buf.loopTo > 0 ? buf.loopTo : static_cast<int> (frames)));
            const uint8_t  flags    = static_cast<uint8_t> ((buf.loops ? 1u : 0u) | (buf.alternates ? 2u : 0u));

            std::vector<uint8_t> pkt (56u + static_cast<size_t> (frames) * channels * 2u, 0);
            akai::sysex::wrLe32 (pkt.data() + 0,  frames);
            akai::sysex::wrLe16 (pkt.data() + 4,  channels);
            akai::sysex::wrLe16 (pkt.data() + 6,  idxField);
            akai::sysex::wrLe32 (pkt.data() + 8,  rate);
            std::memcpy (pkt.data() + 12, &rootP, 8);
            akai::sysex::wrLe32 (pkt.data() + 20, pFrom);
            akai::sysex::wrLe32 (pkt.data() + 24, pTo);
            akai::sysex::wrLe32 (pkt.data() + 28, lFrom);
            akai::sysex::wrLe32 (pkt.data() + 32, lTo);
            pkt[36] = flags;
            const auto cleanName = buf.name.trim().toUpperCase().substring (0, 12).toStdString();
            std::memcpy (pkt.data() + 40, cleanName.data(), std::min<size_t> (15, cleanName.size()));

            auto encodeCh = [&] (const std::vector<float>& ch, size_t byteOff)
            {
                for (uint32_t i = 0; i < frames; ++i)
                {
                    const float v = std::max (-1.0f, std::min (1.0f, ch[i]));
                    const int16_t w = static_cast<int16_t> (std::lround (v * 32767.0f));
                    akai::sysex::wrLe16 (pkt.data() + byteOff + i * 2u, static_cast<uint16_t> (w));
                }
            };
            encodeCh (buf.left, 56u);
            if (stereo)
                encodeCh (buf.right, 56u + static_cast<size_t> (frames) * 2u);

            if (! scsi::writePacket (*scsiSocket, scsi::Opcode::PutSamplePcm, pkt.data(), static_cast<uint32_t> (pkt.size())))
                return false;
            scsi::Opcode repOp {};
            std::vector<uint8_t> rep;
            if (! scsi::readPacket (*scsiSocket, repOp, rep, 4000))
                return false;
            pollScsiSnapshot();
            notifyListeners();
            return ! rep.empty() && rep[0] == 0;
        }
        return false;
    }

    bool MesaClient::importAudioFileToBuffer (const juce::File& file, SampleAudioBuffer& outBuf, juce::String& error)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
        if (reader == nullptr)
        {
            error = "Unsupported audio format: " + file.getFileName();
            return false;
        }
        const int frames = static_cast<int> (std::min<juce::int64> (48000LL * 120LL, reader->lengthInSamples));
        if (frames <= 0)
        {
            error = "Audio file is empty";
            return false;
        }

        juce::AudioBuffer<float> tmp (static_cast<int> (std::min<unsigned int> (2u, reader->numChannels)), frames);
        reader->read (&tmp, 0, frames, 0, true, true);

        outBuf = {};
        outBuf.name      = file.getFileNameWithoutExtension().toUpperCase().substring (0, 12);
        outBuf.rate      = static_cast<int> (std::lround (reader->sampleRate));
        outBuf.rootPitch = 60.0;
        outBuf.playFrom  = 0;
        outBuf.playTo    = frames;
        outBuf.loopFrom  = 0;
        outBuf.loopTo    = frames;
        outBuf.loops     = false;
        outBuf.left.assign (tmp.getReadPointer (0), tmp.getReadPointer (0) + frames);
        if (tmp.getNumChannels() >= 2)
            outBuf.right.assign (tmp.getReadPointer (1), tmp.getReadPointer (1) + frames);
        return true;
    }

    bool MesaClient::exportBufferToAudioFile (const SampleAudioBuffer& buf, const juce::File& file, juce::String& error)
    {
        if (buf.left.empty())
        {
            error = "Sample buffer is empty";
            return false;
        }
        const bool aiff = file.hasFileExtension (".aif;.aiff");
        std::unique_ptr<juce::AudioFormat> fmt = aiff
            ? std::unique_ptr<juce::AudioFormat> (std::make_unique<juce::AiffAudioFormat>())
            : std::unique_ptr<juce::AudioFormat> (std::make_unique<juce::WavAudioFormat>());

        file.deleteFile();
        std::unique_ptr<juce::FileOutputStream> outStream (file.createOutputStream());
        if (outStream == nullptr)
        {
            error = "Could not open output file for writing";
            return false;
        }

        const unsigned int chans = buf.isStereo() ? 2u : 1u;
        std::unique_ptr<juce::AudioFormatWriter> writer (
            fmt->createWriterFor (outStream.get(), static_cast<double> (buf.rate), chans, 16, {}, 0));
        if (writer == nullptr)
        {
            error = "Could not create 16-bit audio writer";
            return false;
        }
        outStream.release(); // owned by writer

        const int n = buf.numFrames();
        juce::AudioBuffer<float> ab (static_cast<int> (chans), n);
        ab.copyFrom (0, 0, buf.left.data(), n);
        if (chans == 2u)
            ab.copyFrom (1, 0, buf.right.data(), n);
        return writer->writeFromAudioSampleBuffer (ab, 0, n);
    }

    // ---- Disk & Recording ----

    bool MesaClient::mountDiskFile (const juce::File& file, juce::String& error)
    {
        if (transportMode == TransportMode::Scsi && snapshot.connected)
        {
            juce::DynamicObject::Ptr obj = new juce::DynamicObject();
            obj->setProperty ("action", "load_disk_image");
            obj->setProperty ("path",   file.getFullPathName());
            if (sendScsiAction (obj))
                return true;
        }

        // Offline local disk preview via S1000::Disk or S950::Disk
        s1000::Disk s1k;
        std::string why;
        if (s1k.loadFile (file.getFullPathName().toStdString(), why))
        {
            DiskBrowserState db;
            db.mounted = true;
            db.path    = file.getFullPathName();
            db.kind    = (s1k.getMediaKind() == s1000::Disk::MediaKind::HardDiskOrIso) ? "SCSI" : "FLOPPY";
            for (const auto& part : s1k.getPartitions())
            {
                DiskPartitionEntry pe;
                pe.letter = juce::String::charToString (part.letter);
                pe.blocks = part.blockCount;
                for (const auto& vol : part.volumes)
                {
                    DiskVolumeEntry ve;
                    ve.name = juce::String (vol.name);
                    for (const auto& f : vol.files)
                        ve.files.push_back ({ juce::String (f.name), juce::String::charToString (f.type), f.length });
                    pe.volumes.push_back (std::move (ve));
                }
                db.partitions.push_back (std::move (pe));
            }
            snapshot.disk = std::move (db);
            notifyListeners();
            return true;
        }

        error = juce::String (why);
        return false;
    }

    bool MesaClient::loadDiskItemToMemory (int partIdx, int volIdx, const juce::String& name, const juce::String& type)
    {
        juce::DynamicObject::Ptr obj = new juce::DynamicObject();
        obj->setProperty ("action", "load_disk_item");
        obj->setProperty ("part",   partIdx);
        obj->setProperty ("vol",    volIdx);
        obj->setProperty ("name",   name);
        obj->setProperty ("type",   type);
        return sendScsiAction (obj);
    }

    bool MesaClient::saveActiveProgramJson (const juce::File& file)
    {
        juce::DynamicObject::Ptr obj = new juce::DynamicObject();
        obj->setProperty ("action", "save_program_json");
        obj->setProperty ("path",   file.getFullPathName());
        return sendScsiAction (obj);
    }

    bool MesaClient::armSamplerRecording (int rate, bool stereo, double seconds, bool resample)
    {
        juce::DynamicObject::Ptr obj = new juce::DynamicObject();
        obj->setProperty ("action",   "arm_record");
        obj->setProperty ("rate",     rate);
        obj->setProperty ("stereo",   stereo);
        obj->setProperty ("seconds",  seconds);
        obj->setProperty ("resample", resample);
        return sendScsiAction (obj);
    }

    void MesaClient::stopSamplerRecording()
    {
        juce::DynamicObject::Ptr obj = new juce::DynamicObject();
        obj->setProperty ("action", "stop_record");
        sendScsiAction (obj);
    }

    // ---- Live MIDI Notes & CCs ----

    void MesaClient::sendNoteOn (int channel1To16, int note, int velocity)
    {
        const auto msg = juce::MidiMessage::noteOn (juce::jlimit (1, 16, channel1To16),
                                                    juce::jlimit (0, 127, note),
                                                    static_cast<juce::uint8> (juce::jlimit (1, 127, velocity)));
        if (transportMode == TransportMode::Scsi && scsiSocket != nullptr && scsiSocket->isConnected())
        {
            scsi::writePacket (*scsiSocket, scsi::Opcode::ShortMidi, msg.getRawData(), static_cast<uint32_t> (msg.getRawDataSize()));
            std::vector<uint8_t> rep; scsi::Opcode op {};
            scsi::readPacket (*scsiSocket, op, rep, 100);
        }
        else if (midiOut != nullptr)
        {
            midiOut->sendMessageNow (msg);
        }
    }

    void MesaClient::sendNoteOff (int channel1To16, int note)
    {
        const auto msg = juce::MidiMessage::noteOff (juce::jlimit (1, 16, channel1To16), juce::jlimit (0, 127, note));
        if (transportMode == TransportMode::Scsi && scsiSocket != nullptr && scsiSocket->isConnected())
        {
            scsi::writePacket (*scsiSocket, scsi::Opcode::ShortMidi, msg.getRawData(), static_cast<uint32_t> (msg.getRawDataSize()));
            std::vector<uint8_t> rep; scsi::Opcode op {};
            scsi::readPacket (*scsiSocket, op, rep, 100);
        }
        else if (midiOut != nullptr)
        {
            midiOut->sendMessageNow (msg);
        }
    }

    void MesaClient::sendControlChange (int channel1To16, int cc, int value)
    {
        const auto msg = juce::MidiMessage::controllerEvent (juce::jlimit (1, 16, channel1To16),
                                                             juce::jlimit (0, 127, cc),
                                                             juce::jlimit (0, 127, value));
        if (transportMode == TransportMode::Scsi && scsiSocket != nullptr && scsiSocket->isConnected())
        {
            scsi::writePacket (*scsiSocket, scsi::Opcode::ShortMidi, msg.getRawData(), static_cast<uint32_t> (msg.getRawDataSize()));
            std::vector<uint8_t> rep; scsi::Opcode op {};
            scsi::readPacket (*scsiSocket, op, rep, 100);
        }
        else if (midiOut != nullptr)
        {
            midiOut->sendMessageNow (msg);
        }
    }

    void MesaClient::sendAllNotesOff (int channel1To16)
    {
        sendControlChange (channel1To16, 123, 0);
    }
}
