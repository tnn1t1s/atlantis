#include "WavIO.h"

#include "../Plugin/Source/S1000/Disk.h"
#include "../Plugin/Source/S950/Engine.h"

#include <fstream>
#include <iostream>
#include <string>
#include <vector>

int main (int argc, char** argv)
{
    if (argc < 2)
    {
        std::cerr << "Usage: " << argv[0] << " <s1000.iso|disk.img|disk.hfe> [--export-ir <out.json>] [--render <out.wav>]\n";
        return 1;
    }

    const std::string path = argv[1];
    std::string exportIr;
    std::string renderWav;

    for (int i = 2; i < argc; ++i)
    {
        const std::string a = argv[i];
        if (a == "--export-ir" && i + 1 < argc) exportIr  = argv[++i];
        else if (a == "--render" && i + 1 < argc) renderWav = argv[++i];
    }

    s1000::Disk disk;
    std::string err;
    if (! disk.loadFile (path, err))
    {
        std::cerr << "Error loading S1000 image: " << err << "\n";
        return 2;
    }

    const char* kindStr = disk.getMediaKind() == s1000::Disk::MediaKind::HardDiskOrIso ? "HD/ISO (8KB)"
                        : (disk.getMediaKind() == s1000::Disk::MediaKind::FloppyHD ? "Floppy HD (1KB)" : "Floppy DD (1KB)");

    std::cout << "S1000 Image: " << disk.getName() << " [" << kindStr << "] partitions=" << disk.getPartitions().size() << "\n";

    int firstPart = -1, firstVol = -1;
    const s1000::Disk::FileEntry* firstProg = nullptr;

    for (const auto& part : disk.getPartitions())
    {
        std::cout << "\nPartition " << part.letter << " (" << part.blockCount << " blocks, " << part.volumes.size() << " volumes):\n";
        for (size_t vi = 0; vi < part.volumes.size(); ++vi)
        {
            const auto& vol = part.volumes[vi];
            std::cout << "  Volume [" << vol.index << "] \"" << vol.name << "\" (type=" << vol.type << ", files=" << vol.files.size() << ")\n";
            for (const auto& f : vol.files)
            {
                std::cout << "    [" << f.slot << "] " << f.type << (f.isS3000 ? "(S3K)" : "     ")
                          << " " << f.name << "  len=" << f.length << "  blk=" << f.startBlock
                          << "  chain=" << (f.chainOk ? "OK" : "BROKEN");
                if (f.type == 's' && f.sampleHeader.valid)
                    std::cout << "  sr=" << f.sampleHeader.sampleRate << "Hz  frames=" << f.sampleHeader.sampleCount
                              << "  loops=" << f.sampleHeader.activeLoops;
                std::cout << "\n";

                if (f.type == 'p' && firstProg == nullptr)
                {
                    firstPart = part.index;
                    firstVol  = static_cast<int> (vi);
                    firstProg = &f;
                }
            }
        }
    }

    if (firstProg != nullptr)
    {
        s1000::Disk::ProgramHeader hdr;
        std::vector<s1000::Disk::Keygroup> kgs;
        if (disk.parseProgram (firstPart, *firstProg, hdr, kgs))
        {
            std::cout << "\nFirst Program: " << hdr.name << " (poly=" << hdr.polyphony
                      << ", kgs=" << kgs.size() << ", kxfade=" << (hdr.keygroupCrossfade ? "ON" : "OFF") << ")\n";
            for (const auto& kg : kgs)
            {
                std::cout << "  KG" << (kg.index + 1) << " keys=" << kg.lowKey << "-" << kg.highKey
                          << " filt=" << kg.filterCutoff << " vxfade=" << (kg.velocityCrossfade ? "ON" : "OFF") << " zones=[";
                bool firstZ = true;
                for (const auto& z : kg.zones)
                {
                    if (! z.inUse()) continue;
                    std::cout << (firstZ ? "" : ", ") << z.name << "(" << z.lowVel << "-" << z.highVel << ")";
                    firstZ = false;
                }
                std::cout << "]\n";
            }
        }

        if (! exportIr.empty())
        {
            const std::string json = disk.exportProgramToIrV2 (firstPart, firstVol, *firstProg);
            std::ofstream out (exportIr);
            out << json;
            std::cout << "\nExported S1000 IR v2.1 JSON to " << exportIr << "\n";
        }

        if (! renderWav.empty())
        {
            auto patch = disk.buildPatch (firstPart, firstVol, *firstProg);
            if (patch != nullptr)
            {
                constexpr int sr = 44100;
                constexpr int nFrames = sr * 2;
                s950::Engine eng (sr);
                eng.setPatch (patch);
                const int trig = ! patch->keygroups.empty()
                                   ? (patch->keygroups[0].lowKey + patch->keygroups[0].highKey) / 2
                                   : 60;
                eng.noteOn (trig, 110, 0);
                eng.noteOff (trig, sr);
                std::vector<float> l (nFrames, 0.0f), r (nFrames, 0.0f);
                eng.render (l.data(), r.data(), nFrames);
                if (! s950::headless::writeWav (renderWav, l.data(), r.data(), nFrames, sr, false, err))
                {
                    std::cerr << "Error writing render WAV: " << err << "\n";
                    return 3;
                }
                std::cout << "Rendered S1000 audition WAV (note " << trig << ") to " << renderWav << "\n";
            }
        }
    }

    return 0;
}
