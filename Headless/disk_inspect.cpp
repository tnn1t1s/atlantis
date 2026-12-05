#include "ProgramLoader.h"
#include "WavIO.h"

#include "../Plugin/Source/S950/Disk.h"
#include "../Plugin/Source/S950/Engine.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace
{
    void printUsage (const char* argv0)
    {
        std::cerr << "Usage: " << argv0 << " <disk.img|disk.hfe> [--export-ir <out.json>] [--render <out.wav>]\n";
    }
}

int main (int argc, char** argv)
{
    if (argc < 2)
    {
        printUsage (argv[0]);
        return 1;
    }

    const std::string diskPath = argv[1];
    std::string exportIrPath;
    std::string renderWavPath;
    std::string renderMidiPath;

    for (int i = 2; i < argc; ++i)
    {
        const std::string arg = argv[i];
        if (arg == "--export-ir" && i + 1 < argc)
            exportIrPath = argv[++i];
        else if (arg == "--render" && i + 1 < argc)
            renderWavPath = argv[++i];
        else if (arg == "--render-midi" && i + 1 < argc)
            renderMidiPath = argv[++i];
    }

    s950::Disk disk;
    std::string error;
    if (! disk.loadFile (diskPath, error))
    {
        std::cerr << "Error loading disk: " << error << "\n";
        return 2;
    }

    std::cout << "Disk: " << disk.getName()
              << " (" << disk.getImage().size() << " bytes"
              << (disk.wasHfe() ? ", HFE" : ", IMG") << ")\n";
    if (disk.wasHfe())
        std::cout << "  HFE recovery: badCRC=" << disk.getBadCrcSectors()
                  << " missing=" << disk.getMissingSectors() << "\n";

    std::cout << "\nDirectory (" << disk.getEntries().size() << " entries):\n";
    const s950::Disk::Entry* firstProg = nullptr;

    for (const auto& e : disk.getEntries())
    {
        std::cout << "  [" << e.slot << "] " << e.type << "  " << e.name
                  << "  len=" << e.length
                  << "  blk=" << e.startBlock
                  << "  chain=" << (e.chainOk ? "OK" : "BROKEN");
        if (e.type == 'S')
        {
            std::cout << "  sr=" << e.sampleRate << "Hz"
                      << "  frames=" << e.sampleCount
                      << "  loop=" << e.loopMode
                      << "  compr=" << (e.compressed ? "ON" : "OFF");
        }
        else if (e.type == 'P')
        {
            std::cout << "  keygroups=" << s950::Disk::keygroupCount (e);
            if (firstProg == nullptr) firstProg = &e;
        }
        std::cout << "\n";
    }

    if (firstProg != nullptr)
    {
        const auto kgs = disk.keygroups (*firstProg);
        std::cout << "\nFirst Program: " << firstProg->name << " (" << kgs.size() << " keygroups)\n";
        for (const auto& kg : kgs)
        {
            std::cout << "  KG" << (kg.index + 1)
                      << "  keys=" << kg.lowKey << "-" << kg.highKey
                      << "  velSw=" << kg.velocitySwitch
                      << "  z1=" << (kg.zone1.inUse() ? kg.zone1.name : "-")
                      << "(flt=" << kg.zone1.filter << ",ld=" << kg.zone1.loudness << ")"
                      << "  z2=" << (kg.zone2.inUse() ? kg.zone2.name : "-")
                      << "\n";
        }

        auto patch = disk.buildPatch (*firstProg);
        if (patch != nullptr && ! exportIrPath.empty())
        {
            std::vector<s950::headless::LoadedProgram::SampleMeta> metas;
            for (size_t i = 0; i < patch->keygroups.size(); ++i)
            {
                const auto& kp = patch->keygroups[i];
                s950::headless::LoadedProgram::SampleMeta m;
                m.id           = "SAMPLE_" + std::to_string (i + 1);
                m.name         = kp.sound ? kp.sound->name : m.id;
                m.sourceUri    = m.name + ".wav";
                m.nominalPitch = kp.sound ? kp.sound->rootPitch : 60.0;
                m.sourceRate   = kp.sound ? kp.sound->sourceRate : 40000;
                m.endFrame     = kp.sound ? static_cast<int> (kp.sound->audio.size()) : 0;
                m.loops        = kp.sound && kp.sound->loops;
                m.alternates   = kp.sound && kp.sound->alternates;
                metas.push_back (std::move (m));
            }
            const std::string json = s950::headless::serializeProgramV2 (
                *patch, metas, 44100.0, 0.8, 1, 2, 0.0f, 0.0f, 2.0, 0.0, s950::Trims {});
            std::ofstream out (exportIrPath);
            out << json;
            std::cout << "\nExported IR v2 JSON to " << exportIrPath << "\n";
        }

        if (patch != nullptr && ! renderWavPath.empty())
        {
            constexpr int sr = 44100;
            s950::Engine eng (sr);
            eng.setPatch (patch);

            struct Ev
            {
                int sample = 0;
                int type   = 0; // 0=note_on, 1=note_off, 2=modwheel, 3=trim
                int note   = 36;
                int vel    = 110;
                std::string param;
                float value = 0.0f;
            };
            std::vector<Ev> evs;
            int nFrames = sr * 2;

            if (! renderMidiPath.empty())
            {
                std::ifstream mf (renderMidiPath);
                std::string mtxt ((std::istreambuf_iterator<char> (mf)), std::istreambuf_iterator<char>());
                s950::headless::Json mj;
                std::string jerr;
                if (s950::headless::parseJson (mtxt, mj, jerr) && mj.isArray())
                {
                    int maxOff = 0;
                    for (const auto& item : mj.arr)
                    {
                        const int off = std::max (0, static_cast<int> (std::llround (item.getNumber ("time", 0.0) * sr)));
                        const std::string t = item.getString ("type", "note_on");
                        Ev ev;
                        ev.sample = off;
                        if (t == "note_on")
                        {
                            ev.type = 0;
                            ev.note = item.getInt ("note", 36);
                            ev.vel  = item.getInt ("velocity", 110);
                        }
                        else if (t == "note_off")
                        {
                            ev.type = 1;
                            ev.note = item.getInt ("note", 36);
                        }
                        else if (t == "modwheel")
                        {
                            ev.type = 2;
                            ev.vel  = item.getInt ("value", 0);
                        }
                        else if (t == "trim")
                        {
                            ev.type  = 3;
                            ev.param = item.getString ("param", "");
                            ev.value = static_cast<float> (item.getNumber ("value", 0.0));
                        }
                        evs.push_back (std::move (ev));
                        if (off > maxOff) maxOff = off;
                    }
                    std::stable_sort (evs.begin(), evs.end(), [] (const Ev& a, const Ev& b) { return a.sample < b.sample; });
                    nFrames = maxOff + sr * 2;
                }
            }
            else
            {
                const int trigNote = ! patch->keygroups.empty()
                                       ? (patch->keygroups[0].lowKey + patch->keygroups[0].highKey) / 2
                                       : 60;
                evs.push_back ({ 0, 0, trigNote, 110, {}, 0.0f });
                evs.push_back ({ sr, 1, trigNote, 0, {}, 0.0f });
            }

            std::vector<float> l (static_cast<size_t> (nFrames), 0.0f), r (static_cast<size_t> (nFrames), 0.0f);
            constexpr int Block = 64;
            size_t ei = 0;
            for (int pos = 0; pos < nFrames; pos += Block)
            {
                const int n = std::min (Block, nFrames - pos);
                while (ei < evs.size() && evs[ei].sample < pos + n)
                {
                    const auto& ev = evs[ei];
                    const int at = std::max (0, ev.sample - pos);
                    if (ev.type == 0)      eng.noteOn (ev.note, ev.vel, at);
                    else if (ev.type == 1) eng.noteOff (ev.note, at);
                    else if (ev.type == 2) eng.modwheel (ev.vel, at);
                    else if (ev.type == 3)
                    {
                        if      (ev.param == "cutoff")           eng.trims.cutoff.store (ev.value);
                        else if (ev.param == "resonance")        eng.trims.resonance.store (ev.value);
                        else if (ev.param == "lfoRate")          eng.trims.lfoRate.store (ev.value);
                        else if (ev.param == "lfoDepth")         eng.trims.lfoDepth.store (ev.value);
                        else if (ev.param == "lfoToFilter")      eng.trims.lfoToFilter.store (ev.value);
                        else if (ev.param == "lfoShape")         eng.trims.lfoShape.store (ev.value);
                        else if (ev.param == "lfoDelay")         eng.trims.lfoDelay.store (ev.value);
                        else if (ev.param == "amount")           eng.trims.amount.store (ev.value);
                        else if (ev.param == "filterSaturation") eng.filterSaturation.store (ev.value);
                        else if (ev.param == "outputDrive")      eng.outputDrive.store (ev.value);
                    }
                    ++ei;
                }
                eng.render (l.data() + pos, r.data() + pos, n);
            }

            if (! s950::headless::writeWav (renderWavPath, l.data(), r.data(), nFrames, sr, false, error))
            {
                std::cerr << "Error writing render WAV: " << error << "\n";
                return 3;
            }
            std::cout << "Rendered WAV (" << nFrames << " frames, " << evs.size() << " MIDI events) to " << renderWavPath << "\n";
        }
    }

    return 0;
}
