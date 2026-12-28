#pragma once

#include <juce_core/juce_core.h>

#if ! defined (_WIN32)
 #include <unistd.h>
#endif

#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace mesa::scsi
{
    static constexpr uint32_t PacketMagic = 0x4153454Du; // 'MESA' little-endian

    enum class Opcode : uint8_t
    {
        Ping            = 0x01,
        SysEx           = 0x02, // raw Akai F0 47 ... F7 frame -> raw Akai SysEx reply
        ShortMidi       = 0x03, // 1..3 byte MIDI Channel Voice message -> ACK
        GetSnapshot     = 0x04, // full state snapshot (programs, keygroups, samples, disk view)
        GetSamplePcm    = 0x05, // [uint16 sampleIdx] -> stereo/mono 16-bit PCM + metadata
        PutSamplePcm    = 0x06, // upload/create/update 16-bit PCM sample in sampler memory
        SamplerAction   = 0x07  // JSON librarian command (select/new/dup/rename program, load disk, etc.)
    };

    struct BeaconInfo
    {
        int          scsiId      = 6;
        int          port        = 0;
        int          pid         = 0;
        juce::String model       = "s1000";
        juce::String wrapper     = "Standalone";
        juce::String programName = "TEST PROGRAM";
        juce::File   beaconFile;
    };

    inline juce::File getBeaconDir()
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                       .getChildFile ("Application Support")
                       .getChildFile ("Atlantis")
                       .getChildFile ("scsi");
        if (! dir.exists())
            dir.createDirectory();
        return dir;
    }

    inline bool writePacket (juce::StreamingSocket& sock, Opcode op, const void* payload, uint32_t len)
    {
        if (! sock.isConnected()) return false;
        uint8_t hdr[12] {};
        std::memcpy (hdr + 0, &PacketMagic, 4);
        hdr[4] = static_cast<uint8_t> (op);
        std::memcpy (hdr + 8, &len, 4);

        auto writeAll = [&] (const uint8_t* p, uint32_t rem) -> bool
        {
            while (rem > 0)
            {
                if (sock.waitUntilReady (false, 1500) != 1)
                    return false;
                const int w = sock.write (p, static_cast<int> (rem));
                if (w <= 0) return false;
                p   += w;
                rem -= static_cast<uint32_t> (w);
            }
            return true;
        };

        if (! writeAll (hdr, 12)) return false;
        if (len > 0 && payload != nullptr)
            return writeAll (static_cast<const uint8_t*> (payload), len);
        return true;
    }

    inline bool readPacket (juce::StreamingSocket& sock, Opcode& outOp, std::vector<uint8_t>& outPayload, int timeoutMs = 1500)
    {
        outPayload.clear();
        if (! sock.isConnected()) return false;

        auto readAll = [&] (uint8_t* p, uint32_t rem, int firstWaitMs) -> bool
        {
            bool first = true;
            while (rem > 0)
            {
                const int rdy = sock.waitUntilReady (true, first ? firstWaitMs : 1500);
                first = false;
                if (rdy != 1) return false;
                const int r = sock.read (p, static_cast<int> (rem), false);
                if (r <= 0) return false;
                p   += r;
                rem -= static_cast<uint32_t> (r);
            }
            return true;
        };

        uint8_t hdr[12] {};
        if (! readAll (hdr, 12, timeoutMs))
            return false;

        uint32_t magic = 0, len = 0;
        std::memcpy (&magic, hdr + 0, 4);
        std::memcpy (&len,   hdr + 8, 4);
        if (magic != PacketMagic || len > 128u * 1024u * 1024u)
            return false;

        outOp = static_cast<Opcode> (hdr[4]);
        if (len > 0)
        {
            outPayload.resize (len);
            if (! readAll (outPayload.data(), len, 1500))
                return false;
        }
        return true;
    }

    /// Scan active Atlantis Virtual SCSI beacons and prune dead ones.
    inline std::vector<BeaconInfo> discoverSamplers()
    {
        std::vector<BeaconInfo> found;
        const auto dir = getBeaconDir();
        for (const auto& entry : juce::RangedDirectoryIterator (dir, false, "*.json"))
        {
            const auto f = entry.getFile();
            const auto parsed = juce::JSON::parse (f);
            auto* obj = parsed.getDynamicObject();
            if (obj == nullptr) continue;

            const int port = static_cast<int> (obj->getProperty ("port"));
            if (port <= 0) continue;

            juce::StreamingSocket probe;
            if (! probe.connect ("127.0.0.1", port, 120))
            {
                // Stale beacon from a crashed host: clean up if older than 5 seconds
                if (juce::Time::getCurrentTime() - f.getLastModificationTime() > juce::RelativeTime::seconds (5.0))
                    f.deleteFile();
                continue;
            }

            if (! writePacket (probe, Opcode::Ping, nullptr, 0))
                continue;

            Opcode replyOp {};
            std::vector<uint8_t> replyBytes;
            if (! readPacket (probe, replyOp, replyBytes, 250) || replyOp != Opcode::Ping)
                continue;

            BeaconInfo info;
            info.port       = port;
            info.beaconFile = f;
            info.scsiId     = static_cast<int> (obj->getProperty ("scsiId"));
            info.pid        = static_cast<int> (obj->getProperty ("pid"));

            const auto live = juce::JSON::parse (juce::String::fromUTF8 (
                reinterpret_cast<const char*> (replyBytes.data()), static_cast<int> (replyBytes.size())));
            if (auto* lobj = live.getDynamicObject())
            {
                info.scsiId      = static_cast<int> (lobj->getProperty ("scsiId"));
                info.model       = lobj->getProperty ("model").toString();
                info.wrapper     = lobj->getProperty ("wrapper").toString();
                info.programName = lobj->getProperty ("programName").toString();
            }
            found.push_back (std::move (info));
        }

        // Fallback direct localhost probe (49200..49209) so containerised AUv2 hosts
        // (e.g. Logic Pro AUHostingService) are discovered even if their beacon directory differs.
        if (found.empty())
        {
            for (int port = 49200; port <= 49209; ++port)
            {
                juce::StreamingSocket probe;
                if (! probe.connect ("127.0.0.1", port, 30))
                    continue;
                if (! writePacket (probe, Opcode::Ping, nullptr, 0))
                    continue;
                Opcode replyOp {};
                std::vector<uint8_t> replyBytes;
                if (! readPacket (probe, replyOp, replyBytes, 150) || replyOp != Opcode::Ping)
                    continue;

                BeaconInfo info;
                info.port   = port;
                info.scsiId = 6 - ((port - 49200) % 7);
                const auto live = juce::JSON::parse (juce::String::fromUTF8 (
                    reinterpret_cast<const char*> (replyBytes.data()), static_cast<int> (replyBytes.size())));
                if (auto* lobj = live.getDynamicObject())
                {
                    info.scsiId      = static_cast<int> (lobj->getProperty ("scsiId"));
                    info.model       = lobj->getProperty ("model").toString();
                    info.wrapper     = lobj->getProperty ("wrapper").toString();
                    info.programName = lobj->getProperty ("programName").toString();
                }
                found.push_back (std::move (info));
            }
        }

        std::sort (found.begin(), found.end(), [] (const BeaconInfo& a, const BeaconInfo& b)
        {
            if (a.scsiId != b.scsiId) return a.scsiId < b.scsiId;
            return a.port < b.port;
        });
        return found;
    }

    /**
     * Non-blocking single-threaded Virtual SCSI server polled directly on the JUCE Message Thread
     * inside VirtualS950Processor::timerCallback().
     *
     * Spawns zero threads, takes zero locks, and never touches the real-time audio thread.
     */
    class Server
    {
    public:
        using Handler = std::function<void (Opcode op, const uint8_t* data, size_t len, std::vector<uint8_t>& reply)>;

        Server() = default;
        ~Server() { stop(); }

        bool isRunning() const { return listening && listener != nullptr; }
        int  getPort() const   { return boundPort; }
        int  getScsiId() const { return scsiId; }

        bool start (const juce::String& wrapperName, const void* instanceTag)
        {
            if (listening) return true;

            listener = std::make_unique<juce::StreamingSocket>();
            // Bind ephemeral port on localhost (49200..49450 deterministic probe)
            int chosenPort = 0;
            for (int p = 49200; p <= 49450; ++p)
            {
                if (listener->createListener (p, "127.0.0.1"))
                {
                    chosenPort = p;
                    break;
                }
            }
            if (chosenPort == 0)
            {
                listener.reset();
                return false;
            }

            boundPort = chosenPort;
            scsiId    = 6 - ((chosenPort - 49200) % 7); // Akai default SCSI ID is 6, then 5, 4, ...
            listening = true;

#if defined (_WIN32)
            const int pid = boundPort;
#else
            const int pid = static_cast<int> (::getpid());
#endif
            const auto tag = juce::String::toHexString (reinterpret_cast<uintptr_t> (instanceTag));
            beaconFile = getBeaconDir().getChildFile ("id_" + juce::String (pid) + "_" + tag + ".json");

            juce::DynamicObject::Ptr obj = new juce::DynamicObject();
            obj->setProperty ("scsiId",  scsiId);
            obj->setProperty ("port",    boundPort);
            obj->setProperty ("pid",     pid);
            obj->setProperty ("wrapper", wrapperName);
            beaconFile.replaceWithText (juce::JSON::toString (juce::var (obj.get()), true));
            return true;
        }

        void stop()
        {
            clients.clear();
            if (listener != nullptr)
            {
                listener->close();
                listener.reset();
            }
            if (beaconFile.existsAsFile())
                beaconFile.deleteFile();
            listening = false;
            boundPort = 0;
        }

        bool hasConnectedClients() const { return ! clients.empty(); }

        void poll (const Handler& handler)
        {
            if (! listening || listener == nullptr)
                return;

            // Accept any pending local MESA connections without blocking
            while (listener->waitUntilReady (true, 0) == 1)
            {
                std::unique_ptr<juce::StreamingSocket> incoming (listener->waitForNextConnection());
                if (incoming == nullptr) break;
                if (clients.size() >= 8)
                    clients.erase (clients.begin());
                clients.push_back (std::move (incoming));
            }

            // Drain up to 32 queued packets per client per tick without blocking
            for (auto it = clients.begin(); it != clients.end(); )
            {
                auto& sock = *it;
                bool alive = sock != nullptr && sock->isConnected();
                int processed = 0;
                while (alive && processed < 32)
                {
                    const int rdy = sock->waitUntilReady (true, 0);
                    if (rdy == 0) break;      // no data waiting right now
                    if (rdy < 0) { alive = false; break; }

                    Opcode op {};
                    std::vector<uint8_t> req;
                    if (! readPacket (*sock, op, req, 20))
                    {
                        alive = false;
                        break;
                    }

                    std::vector<uint8_t> rep;
                    handler (op, req.data(), req.size(), rep);
                    if (! writePacket (*sock, op, rep.data(), static_cast<uint32_t> (rep.size())))
                    {
                        alive = false;
                        break;
                    }
                    ++processed;
                }

                if (! alive)
                    it = clients.erase (it);
                else
                    ++it;
            }
        }

    private:
        std::unique_ptr<juce::StreamingSocket>              listener;
        std::vector<std::unique_ptr<juce::StreamingSocket>> clients;
        juce::File                                          beaconFile;
        int                                                 boundPort = 0;
        int                                                 scsiId    = 6;
        bool                                                listening = false;
    };
}
