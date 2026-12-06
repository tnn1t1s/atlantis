#include "Disk.h"
#include "../S950/Hfe.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <set>
#include <sstream>

namespace s1000
{
    namespace
    {
        unsigned int rd16 (const unsigned char* b, std::size_t at)
        {
            return static_cast<unsigned int> (b[at])
                 | (static_cast<unsigned int> (b[at + 1]) << 8);
        }

        unsigned int rd32 (const unsigned char* b, std::size_t at)
        {
            return static_cast<unsigned int> (b[at])
                 | (static_cast<unsigned int> (b[at + 1]) << 8)
                 | (static_cast<unsigned int> (b[at + 2]) << 16)
                 | (static_cast<unsigned int> (b[at + 3]) << 24);
        }

        int8_t rdI8 (const unsigned char* b, std::size_t at)
        {
            return static_cast<int8_t> (b[at]);
        }

        int16_t rdI16 (const unsigned char* b, std::size_t at)
        {
            return static_cast<int16_t> (rd16 (b, at));
        }

        std::string jsonEscape (const std::string& s)
        {
            std::string out;
            out.reserve (s.size() + 8);
            for (char c : s)
            {
                switch (c)
                {
                    case '"':  out += "\\\""; break;
                    case '\\': out += "\\\\"; break;
                    case '\n': out += "\\n";  break;
                    case '\r': out += "\\r";  break;
                    case '\t': out += "\\t";  break;
                    default:   out += c;      break;
                }
            }
            return out;
        }

        std::string upperTrim (std::string s)
        {
            while (! s.empty() && s.back() == ' ') s.pop_back();
            std::size_t i = 0;
            while (i < s.size() && s[i] == ' ') ++i;
            s = s.substr (i);
            for (char& c : s) c = static_cast<char> (std::toupper (static_cast<unsigned char> (c)));
            return s;
        }

        bool isValidS1000FileType (unsigned char rawType, char& outType, bool& outS3000)
        {
            outS3000 = (rawType & 0x80u) != 0;
            const char t = static_cast<char> (rawType & 0x7Fu);
            switch (t)
            {
                case 'p': case 's': case 'd': case 'q': case 't': case 'x': case 'c':
                    outType = t;
                    return true;
                default:
                    return false;
            }
        }
    }

    // ------------------------------------------------------------------ AKAII

    std::string Disk::decodeAkaii (const unsigned char* src, std::size_t len)
    {
        std::string out;
        out.reserve (len);
        for (std::size_t i = 0; i < len; ++i)
        {
            const unsigned char b = src[i];
            char c = ' ';
            if (b <= 0x09)                    c = static_cast<char> ('0' + b);
            else if (b == 0x0A)               c = ' ';
            else if (b >= 0x0B && b <= 0x24)  c = static_cast<char> ('A' + (b - 0x0B));
            else if (b == 0x25)               c = '#';
            else if (b == 0x26)               c = '+';
            else if (b == 0x27)               c = '-';
            else if (b == 0x28)               c = '.';
            out.push_back (c);
        }
        while (! out.empty() && out.back() == ' ')
            out.pop_back();
        return out;
    }

    void Disk::encodeAkaii (const std::string& ascii, unsigned char* dst, std::size_t len)
    {
        for (std::size_t i = 0; i < len; ++i)
        {
            unsigned char code = 0x0A; // space
            if (i < ascii.size())
            {
                const char ch = static_cast<char> (std::toupper (static_cast<unsigned char> (ascii[i])));
                if (ch >= '0' && ch <= '9')      code = static_cast<unsigned char> (ch - '0');
                else if (ch >= 'A' && ch <= 'Z') code = static_cast<unsigned char> (0x0B + (ch - 'A'));
                else if (ch == '#')              code = 0x25;
                else if (ch == '+')              code = 0x26;
                else if (ch == '-')              code = 0x27;
                else if (ch == '.')              code = 0x28;
            }
            dst[i] = code;
        }
    }

    // ------------------------------------------------------------------ loading

    bool Disk::looksLikeS1000 (const std::vector<unsigned char>& bytes)
    {
        if (bytes.size() == 819200 || bytes.size() == 1638400)
        {
            // S1000 floppy uses lowercase file types ('p','s','d','q','t','x','c') at byte 16
            for (int i = 0; i < FloppyDirMax; ++i)
            {
                const std::size_t o = static_cast<std::size_t> (FloppyDirOffset) + static_cast<std::size_t> (i) * FileEntrySize;
                if (o + FileEntrySize > bytes.size()) break;
                char t = 0;
                bool s3 = false;
                if (isValidS1000FileType (bytes[o + 16], t, s3))
                    return true;
            }
            return false;
        }

        // SCSI HD / CD-ROM ISO: check Partition A size at 0x0000 and Partition Table at 0x4500
        if (bytes.size() >= static_cast<std::size_t> (HdPartTblOffset + 20))
        {
            const unsigned int p0Size = rd16 (bytes.data(), 0x0000);
            const unsigned int fat0   = rd16 (bytes.data(), HdFatOffset);
            if (p0Size > 0 && p0Size <= 7680 && (fat0 == 0x4000 || fat0 == 0x0000))
            {
                // Verify at least one valid volume entry (type 1 or 3)
                for (int v = 0; v < HdVolDirMax; ++v)
                {
                    const std::size_t vo = static_cast<std::size_t> (HdVolDirOffset) + static_cast<std::size_t> (v) * 16u;
                    const unsigned int vt = rd16 (bytes.data(), vo + 12);
                    if (vt == 1 || vt == 3)
                        return true;
                }
            }
        }
        return false;
    }

    bool Disk::loadFile (const std::string& path, std::string& error)
    {
        std::ifstream in (path, std::ios::binary);
        if (! in)
        {
            error = "could not open " + path;
            return false;
        }
        std::vector<unsigned char> bytes ((std::istreambuf_iterator<char> (in)),
                                          std::istreambuf_iterator<char>());
        return loadBytes (path, std::move (bytes), error);
    }

    bool Disk::loadBytes (std::string name, std::vector<unsigned char> bytes, std::string& error)
    {
        source.clear();
        image.clear();
        partitions.clear();
        mediaKind      = MediaKind::Unknown;
        fromHfe        = false;
        badCrcSectors  = 0;
        missingSectors = 0;

        if (s950::hfe::looksLikeHfe (bytes))
        {
            auto recovered = s950::hfe::extract (bytes, badCrcSectors, missingSectors);
            if (recovered.empty())
            {
                error = "HFE image could not be decoded";
                return false;
            }
            fromHfe = true;
            bytes   = std::move (recovered);
        }

        source = std::move (name);
        image  = std::move (bytes);

        if (image.size() == 819200 || image.size() == 1638400)
        {
            mediaKind = (image.size() == 819200) ? MediaKind::FloppyDD : MediaKind::FloppyHD;
            return parseFloppy (error);
        }

        if (image.size() >= static_cast<std::size_t> (HdPartTblOffset + 20))
        {
            mediaKind = MediaKind::HardDiskOrIso;
            return parseHardDiskOrIso (error);
        }

        error = "unrecognized S1000 image size (" + std::to_string (image.size()) + " bytes)";
        return false;
    }

    unsigned int Disk::u16 (std::size_t at) const
    {
        if (at + 1 >= image.size()) return 0;
        return rd16 (image.data(), at);
    }

    unsigned int Disk::u24 (std::size_t at) const
    {
        if (at + 2 >= image.size()) return 0;
        return static_cast<unsigned int> (image[at])
             | (static_cast<unsigned int> (image[at + 1]) << 8)
             | (static_cast<unsigned int> (image[at + 2]) << 16);
    }

    unsigned int Disk::u32 (std::size_t at) const
    {
        if (at + 3 >= image.size()) return 0;
        return rd32 (image.data(), at);
    }

    int Disk::fatEntry (const Partition& part, int block) const
    {
        if (block < 0 || block >= part.blockCount)
            return 0x8000;

        const std::size_t fatBase = (mediaKind == MediaKind::HardDiskOrIso)
                                      ? (part.byteOffset + static_cast<std::size_t> (HdFatOffset))
                                      : static_cast<std::size_t> (FloppyFatOffset);
        return static_cast<int> (u16 (fatBase + static_cast<std::size_t> (block) * 2u));
    }

    std::vector<int> Disk::blockChain (const Partition& part, int startBlock, bool isVolDir) const
    {
        std::vector<int> blocks;
        std::set<int>    seen;

        int b = startBlock;
        while (b >= 0 && b < part.blockCount && seen.insert (b).second)
        {
            blocks.push_back (b);
            const int next = fatEntry (part, b);

            if (next == 0x8000 || next == 0x4000 || next == 0x0000 || next == 0xFFFF || next == 0x2000)
                break;
            if (isVolDir && next == 0xC000)
                break;
            if (next == 0xC000)
                break;

            b = next;
        }
        return blocks;
    }

    bool Disk::parseFloppy (std::string& error)
    {
        Partition part;
        part.index      = 0;
        part.letter     = 'A';
        part.byteOffset = 0;
        part.blockCount = static_cast<int> (image.size() / FloppyBlockSize);

        Volume vol;
        vol.index      = 0;
        vol.name       = "FLOPPY";
        vol.type       = 1;
        vol.startBlock = 0;

        parseFileDirectory (part, image.data() + FloppyDirOffset,
                            static_cast<std::size_t> (FloppyDirMax) * FileEntrySize,
                            FloppyDirMax, vol.files);

        if (vol.files.empty())
        {
            error = "no S1000 files found in floppy directory";
            return false;
        }

        part.volumes.push_back (std::move (vol));
        partitions.push_back (std::move (part));
        return true;
    }

    bool Disk::parseHardDiskOrIso (std::string& error)
    {
        // Real Akai S1000 HD/CD-ROM partition table at 0x4500:
        //   0x4500: uint16 numParts (1..18)
        //   0x4502: uint16 partSizes[0..numParts-1] (each in 8 KB blocks, <= 7680)
        // Fallback: if 0x4500 looks directly like a partition size (>= 64), read legacy table.
        std::vector<int> partSizes;
        const int firstWord = static_cast<int> (u16 (static_cast<std::size_t> (HdPartTblOffset)));
        if (firstWord >= 1 && firstWord <= HdMaxPartitions)
        {
            for (int p = 0; p < firstWord; ++p)
            {
                const int sz = static_cast<int> (u16 (static_cast<std::size_t> (HdPartTblOffset) + 2u + static_cast<std::size_t> (p) * 2u));
                if (sz == 0 || sz == 0x0FFF || sz > 7680)
                    break;
                partSizes.push_back (sz);
            }
        }
        else if (firstWord >= 64 && firstWord <= 7680)
        {
            for (int p = 0; p < HdMaxPartitions; ++p)
            {
                const int sz = static_cast<int> (u16 (static_cast<std::size_t> (HdPartTblOffset) + static_cast<std::size_t> (p) * 2u));
                if (sz == 0 || sz == 0x0FFF || sz > 7680)
                    break;
                partSizes.push_back (sz);
            }
        }

        if (partSizes.empty())
        {
            const int sz0 = static_cast<int> (u16 (0x0000));
            if (sz0 > 0 && sz0 <= 7680)
                partSizes.push_back (sz0);
        }

        if (partSizes.empty())
        {
            error = "no valid S1000 partitions found in HD/ISO image";
            return false;
        }

        std::size_t offset = 0;
        for (size_t pi = 0; pi < partSizes.size(); ++pi)
        {
            if (offset + static_cast<std::size_t> (HdFatOffset) >= image.size())
                break;

            Partition part;
            part.index      = static_cast<int> (pi);
            part.letter     = static_cast<char> ('A' + pi);
            part.byteOffset = offset;
            const int maxBlocksInFile = static_cast<int> ((image.size() - offset) / HdBlockSize);
            part.blockCount = std::min (partSizes[pi], maxBlocksInFile);

            for (int vi = 0; vi < HdVolDirMax; ++vi)
            {
                const std::size_t vo = part.byteOffset + static_cast<std::size_t> (HdVolDirOffset) + static_cast<std::size_t> (vi) * 16u;
                if (vo + 16u > image.size()) break;

                const int vtype = static_cast<int> (u16 (vo + 12));
                if (vtype != 1 && vtype != 3)
                    continue;

                const int vstart = static_cast<int> (u16 (vo + 14));
                if (vstart <= 0 || vstart >= part.blockCount)
                    continue;

                Volume vol;
                vol.index      = vi;
                vol.name       = decodeAkaii (image.data() + vo, 12);
                vol.type       = vtype;
                vol.startBlock = vstart;

                // Read volume directory blocks via FAT chain (0xC000 terminates S1000 vol dir)
                const auto dirBlocks = blockChain (part, vstart, true);
                std::vector<unsigned char> dirBuf;
                dirBuf.reserve (dirBlocks.size() * HdBlockSize);
                for (int b : dirBlocks)
                {
                    const std::size_t bAt = part.byteOffset + static_cast<std::size_t> (b) * HdBlockSize;
                    if (bAt + HdBlockSize > image.size()) break;
                    dirBuf.insert (dirBuf.end(), image.begin() + static_cast<std::ptrdiff_t> (bAt),
                                   image.begin() + static_cast<std::ptrdiff_t> (bAt + HdBlockSize));
                }

                const int maxF = (vtype == 3) ? 510 : HdVolFilesMax;
                parseFileDirectory (part, dirBuf.data(), dirBuf.size(), maxF, vol.files);
                part.volumes.push_back (std::move (vol));
            }

            partitions.push_back (std::move (part));
            offset += static_cast<std::size_t> (partSizes[pi]) * HdBlockSize;
        }

        if (partitions.empty())
        {
            error = "failed to parse any S1000 partitions";
            return false;
        }
        return true;
    }

    void Disk::parseFileDirectory (const Partition& part, const unsigned char* dirBytes,
                                   std::size_t dirLen, int maxEntries,
                                   std::vector<FileEntry>& outFiles) const
    {
        const int bs = getBlockSize();
        for (int i = 0; i < maxEntries; ++i)
        {
            const std::size_t o = static_cast<std::size_t> (i) * FileEntrySize;
            if (o + FileEntrySize > dirLen) break;

            char ftype = 0;
            bool isS3  = false;
            if (! isValidS1000FileType (dirBytes[o + 16], ftype, isS3))
                continue;

            const int len   = static_cast<int> (dirBytes[o + 17])
                            | (static_cast<int> (dirBytes[o + 18]) << 8)
                            | (static_cast<int> (dirBytes[o + 19]) << 16);
            const int start = static_cast<int> (rd16 (dirBytes, o + 20));
            const int osver = static_cast<int> (rd16 (dirBytes, o + 22));

            if (start < 0 || start >= part.blockCount || len <= 0)
                continue;

            FileEntry fe;
            fe.slot        = i;
            fe.name        = decodeAkaii (dirBytes + o, 12);
            fe.type        = ftype;
            fe.isS3000     = isS3;
            fe.length      = len;
            fe.startBlock  = start;
            fe.osver       = osver;
            fe.chainBlocks = static_cast<int> (blockChain (part, start, false).size());
            const int need = (len + bs - 1) / bs;
            fe.chainOk     = fe.chainBlocks >= need;

            if (ftype == 's')
                parseSampleHeader (part, fe);

            outFiles.push_back (std::move (fe));
        }
    }

    void Disk::parseSampleHeader (const Partition& part, FileEntry& entry) const
    {
        const int bs = getBlockSize();
        const std::size_t at = part.byteOffset + static_cast<std::size_t> (entry.startBlock) * static_cast<std::size_t> (bs);
        if (at + HeaderSize > image.size())
            return;

        const unsigned char* h = image.data() + at;
        if (h[0] != 3) // SHIDENT must be 3
            return;

        SampleHeader sh;
        sh.valid        = true;
        sh.bandwidth    = h[1];
        sh.rootPitch    = h[2];
        sh.name         = decodeAkaii (h + 3, 12);
        const bool srOk = (h[15] == 0x80);
        sh.activeLoops  = std::min<int> (8, h[16]);
        sh.firstLoop    = std::min<int> (7, h[17]);
        sh.playType     = h[19];
        sh.tuneCents    = rdI8 (h, 20);
        sh.tuneSemis    = rdI8 (h, 21);
        sh.sampleCount  = rd32 (h, 26);
        sh.startFrame   = rd32 (h, 30);
        sh.endFrame     = rd32 (h, 34);

        for (int i = 0; i < 8; ++i)
        {
            const std::size_t lo = 38u + static_cast<std::size_t> (i) * 12u;
            sh.loops[static_cast<size_t> (i)].loopAt     = rd32 (h, lo + 0);
            sh.loops[static_cast<size_t> (i)].lengthFrac = static_cast<uint16_t> (rd16 (h, lo + 4));
            sh.loops[static_cast<size_t> (i)].length     = rd32 (h, lo + 6);
            sh.loops[static_cast<size_t> (i)].dwellMs    = static_cast<uint16_t> (rd16 (h, lo + 10));
        }

        const int srRaw = static_cast<int> (rd16 (h, 138));
        sh.sampleRate   = (srOk && srRaw >= 4000) ? srRaw : (sh.bandwidth == 0 ? 22050 : 44100);
        sh.holdLoopTune = rdI8 (h, 140);

        entry.sampleHeader = std::move (sh);
    }

    // ------------------------------------------------------------------ reading

    std::vector<unsigned char> Disk::readFile (int partitionIndex, const FileEntry& entry) const
    {
        if (partitionIndex < 0 || partitionIndex >= static_cast<int> (partitions.size()))
            return {};

        const auto& part = partitions[static_cast<size_t> (partitionIndex)];
        const int bs = getBlockSize();
        const auto blocks = blockChain (part, entry.startBlock, false);

        std::vector<unsigned char> buf;
        buf.reserve (blocks.size() * static_cast<std::size_t> (bs));

        for (int b : blocks)
        {
            const std::size_t at = part.byteOffset + static_cast<std::size_t> (b) * static_cast<std::size_t> (bs);
            if (at + static_cast<std::size_t> (bs) > image.size()) break;
            buf.insert (buf.end(), image.begin() + static_cast<std::ptrdiff_t> (at),
                        image.begin() + static_cast<std::ptrdiff_t> (at + static_cast<std::size_t> (bs)));
        }

        if (entry.length > 0 && static_cast<int> (buf.size()) > entry.length)
            buf.resize (static_cast<std::size_t> (entry.length));

        return buf;
    }

    std::vector<int16_t> Disk::sampleWords16 (int partitionIndex, const FileEntry& entry) const
    {
        if (entry.type != 's') return {};
        const auto raw = readFile (partitionIndex, entry);
        if (static_cast<int> (raw.size()) <= HeaderSize) return {};

        const std::size_t avail = (raw.size() - static_cast<std::size_t> (HeaderSize)) / 2u;
        const std::size_t count = entry.sampleHeader.sampleCount > 0
                                    ? std::min<std::size_t> (avail, entry.sampleHeader.sampleCount)
                                    : avail;

        std::vector<int16_t> pcm (count);
        for (std::size_t i = 0; i < count; ++i)
            pcm[i] = rdI16 (raw.data(), static_cast<std::size_t> (HeaderSize) + i * 2u);
        return pcm;
    }

    bool Disk::parseProgram (int partitionIndex, const FileEntry& entry,
                             ProgramHeader& outHeader,
                             std::vector<Keygroup>& outKeygroups) const
    {
        outHeader = ProgramHeader {};
        outKeygroups.clear();
        if (entry.type != 'p') return false;

        const auto raw = readFile (partitionIndex, entry);
        if (static_cast<int> (raw.size()) < HeaderSize) return false;
        if (raw[0] != 1) return false; // PRIDENT must be 1

        outHeader.valid             = true;
        outHeader.name              = decodeAkaii (raw.data() + 3, 12);
        outHeader.midiProgram       = raw[15];
        outHeader.midiChannel       = raw[16];
        outHeader.polyphony         = std::max (1, std::min (16, static_cast<int> (raw[17]) + 1));
        outHeader.priority          = raw[18];
        outHeader.playLow           = raw[19];
        outHeader.playHigh          = raw[20];
        outHeader.octaveShift       = rdI8 (raw.data(), 21);
        outHeader.output            = raw[22];
        outHeader.stereoLevel       = raw[23];
        outHeader.pan               = rdI8 (raw.data(), 24);
        outHeader.loudness          = raw[25];
        outHeader.velToLoud         = rdI8 (raw.data(), 26);
        outHeader.keyToLoud         = rdI8 (raw.data(), 27);
        outHeader.pressToLoud       = rdI8 (raw.data(), 28);
        outHeader.panLfoRate        = raw[29];
        outHeader.panLfoDepth       = raw[30];
        outHeader.panLfoDelay       = raw[31];
        outHeader.keyToPan          = rdI8 (raw.data(), 32);
        outHeader.lfo1Rate          = raw[33];
        outHeader.lfo1Depth         = raw[34];
        outHeader.lfo1Delay         = raw[35];
        outHeader.mwToLfo1          = raw[36];
        outHeader.pressToLfo1       = raw[37];
        outHeader.velToLfo1         = raw[38];
        outHeader.bendRange         = raw[39];
        outHeader.pressToPitch      = rdI8 (raw.data(), 40);
        outHeader.keygroupCrossfade = (raw[41] != 0);
        outHeader.keygroupCount     = raw[42];
        for (int t = 0; t < 12; ++t)
            outHeader.temperamentCents[static_cast<size_t> (t)] = rdI8 (raw.data(), 44u + static_cast<size_t> (t));
        outHeader.lfo1Desync        = (raw[59] != 0);

        const int maxKgs = static_cast<int> ((raw.size() - static_cast<std::size_t> (HeaderSize)) / HeaderSize);
        const int numKgs = std::min (outHeader.keygroupCount > 0 ? outHeader.keygroupCount : maxKgs, maxKgs);

        for (int k = 0; k < numKgs; ++k)
        {
            const unsigned char* kr = raw.data() + static_cast<std::size_t> (HeaderSize) + static_cast<std::size_t> (k) * HeaderSize;
            if (kr[0] != 2) continue; // KIDENT must be 2

            Keygroup kg;
            kg.index               = k;
            kg.lowKey              = kr[3];
            kg.highKey             = kr[4];
            kg.tuneCents           = rdI8 (kr, 5);
            kg.tuneSemis           = rdI8 (kr, 6);
            kg.filterCutoff        = kr[7];
            kg.keyToFilter         = rdI8 (kr, 8);
            kg.velToFilter         = rdI8 (kr, 9);
            kg.pressToFilter       = rdI8 (kr, 10);
            kg.env2ToFilter        = rdI8 (kr, 11);

            kg.env1Attack          = kr[12];
            kg.env1Decay           = kr[13];
            kg.env1Sustain         = kr[14];
            kg.env1Release         = kr[15];
            kg.velToEnv1Attack     = rdI8 (kr, 16);
            kg.velToEnv1Release    = rdI8 (kr, 17);
            kg.offVelToEnv1Release = rdI8 (kr, 18);
            kg.keyToEnv1DR         = rdI8 (kr, 19);

            for (int r = 0; r < 4; ++r)
            {
                kg.env2Rates[static_cast<size_t> (r)]  = kr[20 + r];
                kg.env2Levels[static_cast<size_t> (r)] = kr[24 + r];
            }
            kg.velToEnv2Rate1      = rdI8 (kr, 28);
            kg.velToEnv2Rate4      = rdI8 (kr, 29);
            kg.offVelToEnv2Rate4   = rdI8 (kr, 30);
            kg.keyToEnv2DR         = rdI8 (kr, 31);
            kg.velToEnv2Level      = rdI8 (kr, 32);
            kg.env2ToPitch         = rdI8 (kr, 33);

            kg.beatDetune          = rdI8 (kr, 130);
            kg.attackHold          = (kr[131] != 0);
            kg.velToSampleStart    = rdI16 (kr, 140);
            kg.velocityCrossfade   = (kr[142] != 0);

            for (int z = 0; z < 4; ++z)
            {
                const unsigned char* zr = kr + 34 + z * 24;
                auto& zone = kg.zones[static_cast<size_t> (z)];
                zone.name          = decodeAkaii (zr, 12);
                zone.lowVel        = zr[12];
                zone.highVel       = zr[13];
                zone.tuneCents     = rdI8 (zr, 14);
                zone.tuneSemis     = rdI8 (zr, 15);
                zone.loudness      = rdI8 (zr, 16);
                zone.filterOffset  = rdI8 (zr, 17);
                zone.panOffset     = rdI8 (zr, 18);
                zone.playMode      = zr[19];
                zone.constantPitch = (kr[132 + z] != 0);
                zone.outputOffset  = kr[136 + z];
            }

            outKeygroups.push_back (std::move (kg));
        }

        return true;
    }

    const Disk::FileEntry* Disk::findFile (const Volume& vol, const std::string& name, char type) const
    {
        const std::string want = upperTrim (name);
        for (const auto& f : vol.files)
            if (f.type == type && upperTrim (f.name) == want)
                return &f;
        return nullptr;
    }

    s950::PatchPtr Disk::buildPatch (int partitionIndex, int volumeIndex, const FileEntry& programEntry) const
    {
        if (partitionIndex < 0 || partitionIndex >= static_cast<int> (partitions.size()))
            return nullptr;
        const auto& part = partitions[static_cast<size_t> (partitionIndex)];
        if (volumeIndex < 0 || volumeIndex >= static_cast<int> (part.volumes.size()))
            return nullptr;
        const auto& vol = part.volumes[static_cast<size_t> (volumeIndex)];

        ProgramHeader hdr;
        std::vector<Keygroup> kgs;
        if (! parseProgram (partitionIndex, programEntry, hdr, kgs))
            return nullptr;

        auto patch = std::make_shared<s950::Patch>();
        patch->name                = hdr.name.empty() ? programEntry.name : hdr.name;
        patch->positionalCrossfade = hdr.keygroupCrossfade;
        patch->filterTopology      = s950::FilterTopology::Digital18dB;
        patch->defaultPolyphony    = hdr.polyphony;

        std::vector<std::pair<std::string, s950::SoundPtr>> cache;
        auto loadSound = [&] (const std::string& sname) -> s950::SoundPtr
        {
            const std::string key = upperTrim (sname);
            for (const auto& kv : cache)
                if (kv.first == key) return kv.second;

            const FileEntry* se = findFile (vol, sname, 's');
            if (se == nullptr) return nullptr;

            const auto words = sampleWords16 (partitionIndex, *se);
            if (words.empty()) return nullptr;

            auto s = std::make_shared<s950::Sound>();
            s->name       = se->name;
            s->sourceRate = se->sampleHeader.valid ? se->sampleHeader.sampleRate : 44100;
            s->rootPitch  = se->sampleHeader.valid
                              ? (static_cast<double> (se->sampleHeader.rootPitch)
                                 - static_cast<double> (se->sampleHeader.tuneSemis)
                                 - static_cast<double> (se->sampleHeader.tuneCents) * 0.01)
                              : 60.0;

            const std::size_t startF = se->sampleHeader.valid
                                         ? std::min<std::size_t> (se->sampleHeader.startFrame, words.size())
                                         : 0u;
            const std::size_t endF   = (se->sampleHeader.valid && se->sampleHeader.endFrame > startF && se->sampleHeader.endFrame <= words.size())
                                         ? static_cast<std::size_t> (se->sampleHeader.endFrame)
                                         : words.size();

            s->audio.resize (endF - startF);
            for (std::size_t i = startF; i < endF; ++i)
                s->audio[i - startF] = static_cast<float> (words[i]) / 32768.0f;

            // Auto-pair S1000 stereo samples ("NAME-L" + sibling "NAME-R" in the same volume)
            if (key.size() >= 2 && key.substr (key.size() - 2) == "-L")
            {
                const std::string rightName = key.substr (0, key.size() - 2) + "-R";
                if (const FileEntry* rEntry = findFile (vol, rightName, 's'))
                {
                    const auto rWords = sampleWords16 (partitionIndex, *rEntry);
                    if (rWords.size() >= endF)
                    {
                        s->audioR.resize (endF - startF);
                        for (std::size_t i = startF; i < endF; ++i)
                            s->audioR[i - startF] = static_cast<float> (rWords[i]) / 32768.0f;
                    }
                }
            }

            // Map first active S1000 loop if playType allows looping
            if (se->sampleHeader.valid && se->sampleHeader.activeLoops > 0 && se->sampleHeader.playType <= 1)
            {
                const auto& lp = se->sampleHeader.loops[static_cast<size_t> (se->sampleHeader.firstLoop)];
                if (lp.length > 0 && lp.loopAt > startF)
                {
                    const int to   = std::min<int> (static_cast<int> (s->audio.size()), static_cast<int> (lp.loopAt - startF));
                    const int from = std::max (0, to - static_cast<int> (lp.length));
                    if (to > from)
                    {
                        s->loops    = true;
                        s->loopFrom = from;
                        s->loopTo   = to;
                    }
                }
            }

            cache.emplace_back (key, s);
            return s;
        };

        for (const auto& kg : kgs)
        {
            for (int z = 0; z < 4; ++z)
            {
                const auto& zone = kg.zones[static_cast<size_t> (z)];
                if (! zone.inUse()) continue;
                auto snd = loadSound (zone.name);
                if (snd == nullptr) continue;

                s950::KeygroupPatch kp;
                kp.keygroupIndex = kg.index;
                kp.lowKey        = std::max (hdr.playLow, kg.lowKey);
                kp.highKey       = std::min (hdr.playHigh, kg.highKey);
                kp.velocityFrom  = zone.lowVel;
                kp.velocityTo    = zone.highVel;
                kp.sound         = snd;

                kp.vcaAttack     = kg.env1Attack;
                kp.vcaDecay      = kg.env1Decay;
                kp.vcaSustain    = kg.env1Sustain;
                kp.vcaRelease    = kg.env1Release;
                kp.vcfAttack     = kg.env2Rates[0];
                kp.vcfDecay      = kg.env2Rates[1];
                kp.vcfSustain    = kg.env2Levels[2];
                kp.vcfRelease    = kg.env2Rates[3];
                kp.vcfAmount     = kg.env2ToFilter;
                kp.vcfWritten    = true;

                kp.velToFilter   = kg.velToFilter;
                kp.keyToFilter   = kg.keyToFilter;
                kp.velToLoudness = hdr.velToLoud;
                kp.velToAttack   = kg.velToEnv1Attack;
                kp.velToRelease  = kg.velToEnv1Release;

                kp.lfoRate       = hdr.lfo1Rate;
                kp.lfoDepth      = hdr.lfo1Depth;
                kp.lfoDelay      = hdr.lfo1Delay;
                kp.lfoModwheelDepth   = hdr.mwToLfo1;
                kp.lfoAftertouchDepth = hdr.pressToLfo1;
                kp.lfoDesync     = hdr.lfo1Desync;

                kp.zoneFilter    = std::max (0, std::min (99, kg.filterCutoff + zone.filterOffset));
                kp.zoneLoudness  = zone.loudness;
                kp.zoneTranspose = static_cast<double> (hdr.octaveShift + kg.tuneSemis)
                                 + static_cast<double> (kg.tuneCents) * 0.01
                                 + zone.pitchOffsetSemis();
                kp.constantPitch     = zone.constantPitch;
                kp.oneShot           = (zone.playMode == 4);
                kp.usePan            = true;
                kp.pan               = std::max (-1.0f, std::min (1.0f, static_cast<float> (hdr.pan + zone.panOffset) / 50.0f));
                kp.panLfoRate        = hdr.panLfoRate;
                kp.panLfoDepth       = hdr.panLfoDepth;
                kp.panLfoDelay       = hdr.panLfoDelay;
                kp.velocityCrossfade = kg.velocityCrossfade;
                kp.env2ToPitch       = kg.env2ToPitch;

                patch->keygroups.push_back (std::move (kp));
            }
        }

        return patch;
    }

    std::string Disk::exportProgramToIrV2 (int partitionIndex, int volumeIndex, const FileEntry& programEntry) const
    {
        if (partitionIndex < 0 || partitionIndex >= static_cast<int> (partitions.size()))
            return {};
        const auto& part = partitions[static_cast<size_t> (partitionIndex)];
        if (volumeIndex < 0 || volumeIndex >= static_cast<int> (part.volumes.size()))
            return {};
        const auto& vol = part.volumes[static_cast<size_t> (volumeIndex)];

        ProgramHeader hdr;
        std::vector<Keygroup> kgs;
        if (! parseProgram (partitionIndex, programEntry, hdr, kgs))
            return {};

        // Collect unique referenced samples
        std::vector<const FileEntry*> refSamples;
        std::set<std::string> seenNames;
        for (const auto& kg : kgs)
        {
            for (const auto& z : kg.zones)
            {
                if (! z.inUse()) continue;
                const std::string key = upperTrim (z.name);
                if (seenNames.insert (key).second)
                {
                    if (const auto* fe = findFile (vol, z.name, 's'))
                        refSamples.push_back (fe);
                }
            }
        }

        std::ostringstream os;
        os << std::fixed << std::setprecision (2);
        os << "{\n";
        os << "  \"schema_version\": \"2.1.0\",\n";
        os << "  \"model\": \"s1000\",\n";
        os << "  \"hardware\": {\n";
        os << "    \"sample_rate_hz\": 44100,\n";
        os << "    \"bit_depth\": 16,\n";
        os << "    \"polyphony\": " << hdr.polyphony << ",\n";
        os << "    \"filter_topology\": \"digital_18db_lowpass\"\n";
        os << "  },\n";

        os << "  \"samples\": [\n";
        for (size_t i = 0; i < refSamples.size(); ++i)
        {
            const auto* se = refSamples[i];
            const auto& sh = se->sampleHeader;
            os << "    {\n";
            os << "      \"id\": \"" << jsonEscape (upperTrim (se->name)) << "\",\n";
            os << "      \"name\": \"" << jsonEscape (se->name) << "\",\n";
            os << "      \"channels\": \"mono\",\n";
            os << "      \"source\": { \"type\": \"s1000_disk\", \"uri\": \"" << jsonEscape (se->name) << ".wav\" },\n";
            os << "      \"nominal_pitch\": " << sh.rootPitch << ",\n";
            os << "      \"source_rate\": " << sh.sampleRate << ",\n";
            os << "      \"start_frame\": " << sh.startFrame << ",\n";
            os << "      \"end_frame\": " << sh.endFrame << ",\n";
            os << "      \"loops\": [";
            for (int l = 0; l < sh.activeLoops; ++l)
            {
                const auto& lp = sh.loops[static_cast<size_t> (l)];
                os << (l > 0 ? ", " : "")
                   << "{ \"end_frame\": " << lp.loopAt
                   << ", \"length_frames\": " << lp.length
                   << ", \"dwell_ms\": " << lp.dwellMs << " }";
            }
            os << "]\n";
            os << "    }" << (i + 1 < refSamples.size() ? "," : "") << "\n";
        }
        os << "  ],\n";

        os << "  \"program\": {\n";
        os << "    \"name\": \"" << jsonEscape (hdr.name) << "\",\n";
        os << "    \"polyphony\": " << hdr.polyphony << ",\n";
        os << "    \"pan\": " << hdr.pan << ",\n";
        os << "    \"loudness\": " << hdr.loudness << ",\n";
        os << "    \"positional_crossfade\": " << (hdr.keygroupCrossfade ? "true" : "false") << ",\n";
        os << "    \"lfo1\": { \"rate\": " << hdr.lfo1Rate << ", \"depth\": " << hdr.lfo1Depth
           << ", \"delay\": " << hdr.lfo1Delay << ", \"desync\": " << (hdr.lfo1Desync ? "true" : "false") << " },\n";
        os << "    \"lfo2_pan\": { \"rate\": " << hdr.panLfoRate << ", \"depth\": " << hdr.panLfoDepth
           << ", \"delay\": " << hdr.panLfoDelay << ", \"key_to_pan\": " << hdr.keyToPan << " },\n";
        os << "    \"keygroups\": [\n";
        for (size_t i = 0; i < kgs.size(); ++i)
        {
            const auto& kg = kgs[i];
            os << "      {\n";
            os << "        \"index\": " << (i + 1) << ",\n";
            os << "        \"low_key\": " << kg.lowKey << ",\n";
            os << "        \"high_key\": " << kg.highKey << ",\n";
            os << "        \"velocity_crossfade\": " << (kg.velocityCrossfade ? "true" : "false") << ",\n";
            os << "        \"env1\": { \"attack\": " << kg.env1Attack << ", \"decay\": " << kg.env1Decay
               << ", \"sustain\": " << kg.env1Sustain << ", \"release\": " << kg.env1Release << " },\n";
            os << "        \"env2\": { \"rates\": [" << kg.env2Rates[0] << ", " << kg.env2Rates[1] << ", "
               << kg.env2Rates[2] << ", " << kg.env2Rates[3] << "], \"levels\": [" << kg.env2Levels[0] << ", "
               << kg.env2Levels[1] << ", " << kg.env2Levels[2] << ", " << kg.env2Levels[3]
               << "], \"to_filter\": " << kg.env2ToFilter << ", \"to_pitch\": " << kg.env2ToPitch << " },\n";
            os << "        \"zones\": [\n";
            bool firstZ = true;
            for (const auto& z : kg.zones)
            {
                if (! z.inUse()) continue;
                if (! firstZ) os << ",\n";
                firstZ = false;
                os << "          { \"sample_id\": \"" << jsonEscape (upperTrim (z.name))
                   << "\", \"velocity_low\": " << z.lowVel
                   << ", \"velocity_high\": " << z.highVel
                   << ", \"loudness\": " << z.loudness
                   << ", \"filter\": " << (kg.filterCutoff + z.filterOffset)
                   << ", \"pan\": " << z.panOffset
                   << ", \"transpose_semitones\": " << z.pitchOffsetSemis() << " }";
            }
            os << "\n        ]\n";
            os << "      }" << (i + 1 < kgs.size() ? "," : "") << "\n";
        }
        os << "    ]\n";
        os << "  }\n";
        os << "}\n";
        return os.str();
    }
}
