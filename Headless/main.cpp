#include "S950Headless.h"
#include "WavIO.h"

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace
{
    bool readTextFile (const std::string& path, std::string& out, std::string& error)
    {
        std::ifstream f (path);
        if (! f)
        {
            error = "Cannot open file: " + path;
            return false;
        }
        std::ostringstream ss;
        ss << f.rdbuf();
        out = ss.str();
        return true;
    }

    void printUsage()
    {
        std::cerr << "Usage: s950_render --program <prog.json> --out <out.wav> "
                     "[--midi <midi.json>] [--sr <44100>] [--frames <N>] [--mono] [--pcm16]\n";
    }
}

int main (int argc, char** argv)
{
    std::string progPath, midiPath, outPath;
    s950::headless::RenderOptions opts;
    opts.sampleRate = 0.0; // allow JSON override, fallback 44100
    opts.numFrames  = 0;
    opts.stereo     = true;
    bool float32    = true;

    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];
        if (arg == "--program" && i + 1 < argc)     progPath = argv[++i];
        else if (arg == "--midi" && i + 1 < argc)   midiPath = argv[++i];
        else if (arg == "--out" && i + 1 < argc)    outPath  = argv[++i];
        else if (arg == "--sr" && i + 1 < argc)     opts.sampleRate = std::stod (argv[++i]);
        else if (arg == "--frames" && i + 1 < argc) opts.numFrames  = std::stoi (argv[++i]);
        else if (arg == "--mono")                   opts.stereo = false;
        else if (arg == "--pcm16")                  float32 = false;
        else { printUsage(); return 1; }
    }

    if (progPath.empty() || outPath.empty())
    {
        printUsage();
        return 1;
    }

    std::string progJson, midiJson, error;
    if (! readTextFile (progPath, progJson, error))
    {
        std::cerr << "Error: " << error << "\n";
        return 1;
    }

    if (! midiPath.empty() && ! readTextFile (midiPath, midiJson, error))
    {
        std::cerr << "Error: " << error << "\n";
        return 1;
    }

    const auto slash = progPath.find_last_of ("/\\");
    opts.programDir = slash == std::string::npos ? std::string (".") : progPath.substr (0, slash);

    std::unordered_map<std::string, s950::headless::MemorySample> emptyMem;
    std::vector<float> left, right;
    if (! s950::headless::renderOffline (progJson, midiJson, emptyMem, opts, left, right, error))
    {
        std::cerr << "Render failed: " << error << "\n";
        return 1;
    }

    const int sr = static_cast<int> (opts.sampleRate > 0.0 ? opts.sampleRate : 44100.0);
    if (! s950::headless::writeWav (outPath, left.data(),
                                    opts.stereo ? right.data() : nullptr,
                                    static_cast<int> (left.size()), sr, float32, error))
    {
        std::cerr << "WAV write failed: " << error << "\n";
        return 1;
    }

    return 0;
}
