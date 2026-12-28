#pragma once

#include "../S950/Patch.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace s1000
{
    /**
     * Akai S1000 / S1100 / S3000 Media & File Parser
     *
     * Supports:
     *  - S1000 DD (800 KB) & HD (1600 KB) floppy images (.img / .akai / .hfe), 1024-byte blocks
     *  - S1000 SCSI Hard Disk & CD-ROM ISO images (.iso / .hda / .img / .bin), 8192-byte blocks
     *    with multi-partition (A..I), multi-volume (up to 100/partition), 16-bit FAT chaining
     *  - 12-byte AKAII character encoding
     *  - 150-byte Sample Header (SHIDENT=3, 16-bit signed LE PCM, up to 8 loops)
     *  - 150-byte Program Header (PRIDENT=1, LFO1/LFO2, 12-note temperament)
     *  - 150-byte Keygroup Record (KIDENT=2, ENV1 ADSR, ENV2 4-rate/4-level, 4 velocity zones + VXFADE)
     *
     * References: akaiutil (Klaus Michael Indlekofer), Paul Kellett's Akai S1000 File Format Spec,
     * and docs/ir/s1000-prior-art-and-architecture.md.
     */
    class Disk
    {
    public:
        enum class MediaKind { Unknown, FloppyDD, FloppyHD, HardDiskOrIso };

        static constexpr int FloppyBlockSize = 1024;
        static constexpr int HdBlockSize     = 8192;
        static constexpr int HeaderSize      = 150;

        static constexpr int FloppyDirOffset = 0x0000;
        static constexpr int FloppyDirMax    = 64;
        static constexpr int FloppyFatOffset = 0x0600;

        static constexpr int HdVolDirOffset  = 0x00CA;
        static constexpr int HdVolDirMax     = 100;
        static constexpr int HdFatOffset     = 0x070A;
        static constexpr int HdPartTblOffset = 0x4500;
        static constexpr int HdMaxPartitions = 18;
        static constexpr int HdVolFilesMax   = 126;

        static constexpr int FileEntrySize   = 24;

        /// Decode 12-byte AKAII character array into trimmed ASCII string.
        static std::string decodeAkaii (const unsigned char* src, std::size_t len = 12);

        /// Encode ASCII string into 12-byte space-padded AKAII array.
        static void encodeAkaii (const std::string& ascii, unsigned char* dst, std::size_t len = 12);

        struct Loop
        {
            uint32_t loopAt     = 0;
            uint16_t lengthFrac = 0;
            uint32_t length     = 0;
            uint16_t dwellMs    = 0; // 0 = off, 1..9998 ms, 9999 = hold
        };

        struct SampleHeader
        {
            bool        valid       = false;
            int         bandwidth   = 1;     // 0 = 10 kHz (22.05k), 1 = 20 kHz (44.1k)
            int         rootPitch   = 60;    // SPITCH (21..127)
            std::string name;
            int         activeLoops = 0;
            int         firstLoop   = 0;
            int         playType    = 0;     // 0=LoopInRel, 1=LoopUntilRel, 2=NoLoop, 3=PlayToEnd
            int         tuneCents   = 0;     // -50..+50
            int         tuneSemis   = 0;     // -50..+50
            uint32_t    sampleCount = 0;     // SLNGTH
            uint32_t    startFrame  = 0;     // SSTART
            uint32_t    endFrame    = 0;     // SMPEND
            int         sampleRate  = 44100; // SSRATE or fallback from SBANDW
            int         holdLoopTune = 0;
            std::array<Loop, 8> loops;
        };

        struct Zone
        {
            std::string name;
            int         lowVel        = 0;
            int         highVel       = 127;
            int         tuneCents     = 0;
            int         tuneSemis     = 0;
            int         loudness      = 0;
            int         filterOffset  = 0;
            int         panOffset     = 0;
            int         playMode      = 0; // 0=AsSample, 1=LoopInRel, 2=LoopUntilRel, 3=NoLoop, 4=PlayToEnd
            bool        constantPitch = false;
            int         outputOffset  = 0;

            bool inUse() const { return ! name.empty(); }
            double pitchOffsetSemis() const { return static_cast<double> (tuneSemis) + static_cast<double> (tuneCents) * 0.01; }
        };

        struct Keygroup
        {
            int  index        = 0;
            int  lowKey       = 21;
            int  highKey      = 127;
            int  tuneCents    = 0;
            int  tuneSemis    = 0;
            int  filterCutoff = 99;
            int  keyToFilter  = 0;
            int  velToFilter  = 0;
            int  pressToFilter = 0;
            int  env2ToFilter = 0;

            // ENV1 (Amplitude ADSR)
            int  env1Attack = 0, env1Decay = 0, env1Sustain = 99, env1Release = 0;
            int  velToEnv1Attack = 0, velToEnv1Release = 0, offVelToEnv1Release = 0, keyToEnv1DR = 0;

            // ENV2 (Filter/Pitch 4-Rate / 4-Level)
            std::array<int, 4> env2Rates  { 0, 50, 50, 45 };
            std::array<int, 4> env2Levels { 99, 70, 40, 0 };
            int  velToEnv2Rate1 = 0, velToEnv2Rate4 = 0, offVelToEnv2Rate4 = 0, keyToEnv2DR = 0;
            int  velToEnv2Level = 0, env2ToPitch = 0;

            int  beatDetune       = 0;
            bool attackHold       = false;
            int  velToSampleStart = 0;
            bool velocityCrossfade = false;

            std::array<Zone, 4> zones;
        };

        struct ProgramHeader
        {
            bool        valid        = false;
            std::string name;
            int         midiProgram  = 0;
            int         midiChannel  = 0xFF; // 0xFF = OMNI
            int         polyphony    = 16;   // 1..16
            int         priority     = 1;    // 0=Low, 1=Norm, 2=High, 3=Hold
            int         playLow      = 21;
            int         playHigh     = 127;
            int         octaveShift  = 0;
            int         output       = 0xFF;
            int         stereoLevel  = 99;
            int         pan          = 0;
            int         loudness     = 99;
            int         velToLoud    = 0;
            int         keyToLoud    = 0;
            int         pressToLoud  = 0;

            // LFO2 (Pan)
            int         panLfoRate   = 0;
            int         panLfoDepth  = 0;
            int         panLfoDelay  = 0;
            int         keyToPan     = 0;

            // LFO1 (Pitch)
            int         lfo1Rate     = 50;
            int         lfo1Depth    = 0;
            int         lfo1Delay    = 0;
            int         mwToLfo1     = 0;
            int         pressToLfo1  = 0;
            int         velToLfo1    = 0;
            bool        lfo1Desync   = true;

            int         bendRange    = 2;
            int         pressToPitch = 0;
            bool        keygroupCrossfade = false;
            int         keygroupCount = 0;
            std::array<int, 12> temperamentCents {};
        };

        struct FileEntry
        {
            int          slot        = 0;
            std::string  name;
            char         type        = 0;    // lowercase 'p' program, 's' sample, 'd', 'q', 't', 'x', 'c'
            bool         isS3000     = false;
            int          length      = 0;    // bytes including 150-byte header
            int          startBlock  = 0;
            int          osver       = 0;
            int          chainBlocks = 0;
            bool         chainOk     = false;
            SampleHeader sampleHeader;
        };

        struct Volume
        {
            int                    index      = 0;
            std::string            name;
            int                    type       = 1; // 1 = S1000, 3 = S3000
            int                    startBlock = 0;
            std::vector<FileEntry> files;
        };

        struct Partition
        {
            int                 index       = 0; // 0 = 'A', 1 = 'B', ...
            char                letter      = 'A';
            std::size_t         byteOffset  = 0;
            int                 blockCount  = 0;
            std::vector<Volume> volumes;
        };

        /// Load an S1000 floppy (.img/.akai/.hfe) or SCSI HD / CD-ROM ISO (.iso/.hda/.img/.bin).
        bool loadFile (const std::string& path, std::string& error);
        bool loadBytes (std::string name, std::vector<unsigned char> bytes, std::string& error);
        const std::vector<unsigned char>& getImage() const { return image; }

        const std::string&            getName() const       { return source; }
        MediaKind                     getMediaKind() const  { return mediaKind; }
        int                           getBlockSize() const  { return mediaKind == MediaKind::HardDiskOrIso ? HdBlockSize : FloppyBlockSize; }
        const std::vector<Partition>& getPartitions() const { return partitions; }

        bool wasHfe() const { return fromHfe; }
        int  getBadCrcSectors() const  { return badCrcSectors; }
        int  getMissingSectors() const { return missingSectors; }

        /// Read raw file bytes (following FAT chain within the given partition).
        std::vector<unsigned char> readFile (int partitionIndex, const FileEntry& entry) const;

        /// Decode 16-bit signed LE PCM sample words from a sample file.
        std::vector<int16_t> sampleWords16 (int partitionIndex, const FileEntry& entry) const;

        /// Parse a Program file's 150-byte header and all contiguous 150-byte Keygroup records.
        bool parseProgram (int partitionIndex, const FileEntry& entry,
                           ProgramHeader& outHeader,
                           std::vector<Keygroup>& outKeygroups) const;

        /// Build a playable Atlantis PatchPtr from an S1000 program in (partitionIndex, volumeIndex).
        s950::PatchPtr buildPatch (int partitionIndex, int volumeIndex, const FileEntry& programEntry) const;

        /// Export an S1000 program to canonical Akai S-Series IR v2.1 JSON.
        std::string exportProgramToIrV2 (int partitionIndex, int volumeIndex, const FileEntry& programEntry) const;

        /// Check whether raw bytes look like an S1000 floppy or HD/ISO image.
        static bool looksLikeS1000 (const std::vector<unsigned char>& bytes);

    private:
        unsigned int u16 (std::size_t at) const;
        unsigned int u24 (std::size_t at) const;
        unsigned int u32 (std::size_t at) const;

        int fatEntry (const Partition& part, int block) const;
        std::vector<int> blockChain (const Partition& part, int startBlock, bool isVolDir = false) const;

        bool parseFloppy (std::string& error);
        bool parseHardDiskOrIso (std::string& error);
        void parseFileDirectory (const Partition& part, const unsigned char* dirBytes,
                                 std::size_t dirLen, int maxEntries,
                                 std::vector<FileEntry>& outFiles) const;
        void parseSampleHeader (const Partition& part, FileEntry& entry) const;

        const FileEntry* findFile (const Volume& vol, const std::string& name, char type) const;

        std::string                source;
        std::vector<unsigned char> image;
        MediaKind                  mediaKind      = MediaKind::Unknown;
        bool                       fromHfe        = false;
        int                        badCrcSectors  = 0;
        int                        missingSectors = 0;
        std::vector<Partition>     partitions;
    };
}
