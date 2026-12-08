// Checks for s950::Recorder (Plugin/Source/S950/Recorder.h).
// Build and run from the repo root:
//   c++ -std=c++17 -O1 -I Plugin/Source/S950 Headless/test_recorder.cpp -o /tmp/test_recorder && /tmp/test_recorder

#include "Recorder.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (! (cond)) { std::printf ("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)

namespace
{
    // One block of `count` frames on two channels: silence, then `level` from frame `onset`.
    struct Block
    {
        std::vector<float> l, r;
        const float* ptrs[2];
        Block (int count, int onset, float levelL, float levelR) : l (count, 0.0f), r (count, 0.0f)
        {
            for (int i = onset; i < count; ++i) { l[i] = levelL; r[i] = levelR; }
            ptrs[0] = l.data(); ptrs[1] = r.data();
        }
    };
}

int main()
{
    using s950::Recorder;

    // Level trigger starts at the first frame over the threshold, and captures from there.
    {
        Recorder rec;
        CHECK (rec.arm (100, false, Recorder::OnLevel, 0.5f));
        Block quiet (32, 32, 0.0f, 0.0f);
        rec.process (quiet.ptrs, 2, 32, -1);
        CHECK (rec.getState() == Recorder::Armed);
        Block loud (32, 10, 0.8f, 0.4f);
        rec.process (loud.ptrs, 2, 32, -1);
        CHECK (rec.getState() == Recorder::Recording);
        CHECK (rec.framesCaptured() == 22);
        CHECK (std::abs (rec.takeLeft()[0] - 0.6f) < 1e-6f);   // mono = average of the sides
    }

    // Fills to capacity and finishes on its own; the overflow is not written.
    {
        Recorder rec;
        CHECK (rec.arm (50, true, Recorder::AtOnce, 0.0f));
        Block b (32, 0, 0.25f, -0.25f);
        rec.process (b.ptrs, 2, 32, -1);
        rec.process (b.ptrs, 2, 32, -1);
        CHECK (rec.getState() == Recorder::Finished);
        CHECK (rec.framesCaptured() == 50);
        CHECK (rec.takeLeft().size() == 50 && rec.takeRight().size() == 50);
        CHECK (rec.takeRight()[49] == -0.25f);
        rec.release();
        CHECK (rec.getState() == Recorder::Idle);
        CHECK (rec.takeLeft().empty());
    }

    // Note trigger starts at the note's frame.
    {
        Recorder rec;
        rec.arm (100, false, Recorder::OnNote, 0.0f);
        Block b (32, 0, 0.3f, 0.3f);
        rec.process (b.ptrs, 2, 32, -1);
        CHECK (rec.getState() == Recorder::Armed);
        rec.process (b.ptrs, 2, 32, 20);
        CHECK (rec.getState() == Recorder::Recording);
        CHECK (rec.framesCaptured() == 12);
    }

    // Stop keeps what was captured; it lands at the next block.
    {
        Recorder rec;
        rec.arm (1000, false, Recorder::AtOnce, 0.0f);
        Block b (32, 0, 0.1f, 0.1f);
        rec.process (b.ptrs, 1, 32, -1);
        rec.requestStop();
        CHECK (rec.getState() == Recorder::Recording);
        rec.process (b.ptrs, 1, 32, -1);
        CHECK (rec.getState() == Recorder::Finished);
        CHECK (rec.framesCaptured() == 64);
    }

    // Cancel: armed goes idle at once; recording goes idle at the next block.
    {
        Recorder rec;
        rec.arm (100, false, Recorder::OnLevel, 0.5f);
        rec.cancel();
        CHECK (rec.getState() == Recorder::Idle);
        rec.arm (100, false, Recorder::AtOnce, 0.0f);
        Block b (16, 0, 0.1f, 0.1f);
        rec.process (b.ptrs, 1, 16, -1);
        rec.cancel();
        rec.process (b.ptrs, 1, 16, -1);
        CHECK (rec.getState() == Recorder::Idle);
    }

    // No input channels: armed stays armed and captures nothing; arming twice is refused.
    {
        Recorder rec;
        rec.arm (100, false, Recorder::AtOnce, 0.0f);
        rec.process (nullptr, 0, 32, -1);
        CHECK (rec.getState() == Recorder::Armed);
        CHECK (! rec.arm (100, false, Recorder::AtOnce, 0.0f));
    }

    std::printf (failures == 0 ? "recorder: all checks passed\n" : "recorder: %d failures\n", failures);
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
