#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>

namespace s950
{
    /*
     * The sampler's recorder: arm, wait for the start condition, capture, finish.
     *
     * It captures what arrives at the host's rate, as floats. Turning that into a sample at
     * the machine's rate and word length is done afterwards on the message thread, where it
     * may allocate; nothing here allocates outside arm().
     *
     * Threads. arm(), cancel(), requestStop() and the readers of a finished take are the
     * message thread's; process() is the audio thread's. The state is the hand-off:
     *   Idle -> Armed           message thread, after the buffers are sized
     *   Armed -> Recording      audio thread, when the start condition is met
     *   Armed -> Idle           message thread (cancel), by compare-exchange, so it cannot
     *                           cross the audio thread's own Armed -> Recording
     *   Recording -> Finished   audio thread, when the buffer is full or a stop was asked for
     *   Recording -> Idle       audio thread, when a cancel was asked for
     *   Finished -> Idle        message thread, once it has taken the audio (release())
     * The audio thread touches the buffers only in Recording, and only the message thread
     * frees or resizes them, only in Idle or Finished.
     */
    class Recorder
    {
    public:
        enum State { Idle = 0, Armed = 1, Recording = 2, Finished = 3 };

        /// What starts the capture once armed. The S950 offers any key, footswitch or audio
        /// level (manual p. 17); the S1000 input level, MIDI note or footswitch (REC1).
        /// There is no footswitch here; AtOnce stands in for pressing it at arm time.
        enum Start { OnLevel = 0, OnNote = 1, AtOnce = 2 };

        /*
         * Size the buffers and arm. `frames` is the longest take, at the rate process() will
         * be called at; `threshold` is linear, 0..1, and is only read for OnLevel.
         * Returns false, and changes nothing, unless the recorder is Idle.
         */
        bool arm (int frames, bool stereo, Start start, float threshold)
        {
            if (state.load (std::memory_order_acquire) != Idle || frames <= 0)
                return false;

            left.assign (static_cast<size_t> (frames), 0.0f);
            right.assign (stereo ? static_cast<size_t> (frames) : 0u, 0.0f);
            capacityFrames = frames;
            isStereoTake   = stereo;
            startOn        = start;
            thresholdLin   = std::max (0.0f, threshold);
            position.store (0, std::memory_order_relaxed);
            stopWanted.store (false, std::memory_order_relaxed);
            cancelWanted.store (false, std::memory_order_relaxed);
            state.store (Armed, std::memory_order_release);
            return true;
        }

        /// Drop an armed or running capture. Armed goes Idle at once; Recording goes Idle at
        /// the audio thread's next block.
        void cancel()
        {
            int expected = Armed;
            if (state.compare_exchange_strong (expected, Idle, std::memory_order_acq_rel))
                return;
            if (expected == Recording)
                cancelWanted.store (true, std::memory_order_release);
        }

        /// End a running capture early, keeping what was captured. An armed one that never
        /// started is cancelled instead: there is nothing to keep.
        void requestStop()
        {
            int expected = Armed;
            if (state.compare_exchange_strong (expected, Idle, std::memory_order_acq_rel))
                return;
            if (expected == Recording)
                stopWanted.store (true, std::memory_order_release);
        }

        State getState() const       { return static_cast<State> (state.load (std::memory_order_acquire)); }
        int   framesCaptured() const { return position.load (std::memory_order_acquire); }
        int   capacity() const       { return capacityFrames; }
        bool  stereo() const         { return isStereoTake; }

        /// The finished take. Valid only while getState() is Finished.
        const std::vector<float>& takeLeft() const  { return left; }
        const std::vector<float>& takeRight() const { return right; }

        /// Back to Idle after a finished take has been read, and give the memory back.
        void release()
        {
            int expected = Finished;
            if (! state.compare_exchange_strong (expected, Idle, std::memory_order_acq_rel))
                return;
            std::vector<float>().swap (left);
            std::vector<float>().swap (right);
            capacityFrames = 0;
            position.store (0, std::memory_order_relaxed);
        }

        /*
         * Audio thread. `in` holds `numChannels` input channels of `count` frames; with none,
         * nothing is captured. `noteOnAt` is the frame of the first note-on in this block, or
         * -1; it is what OnNote waits for.
         */
        void process (const float* const* in, int numChannels, int count, int noteOnAt)
        {
            int st = state.load (std::memory_order_acquire);
            if (st != Armed && st != Recording)
                return;

            if (st == Recording && cancelWanted.load (std::memory_order_acquire))
            {
                state.store (Idle, std::memory_order_release);
                return;
            }

            if (numChannels <= 0 || in == nullptr || count <= 0)
                return;

            int from = 0;

            if (st == Armed)
            {
                from = -1;
                if (startOn == AtOnce)
                    from = 0;
                else if (startOn == OnNote)
                    from = noteOnAt >= 0 && noteOnAt < count ? noteOnAt : -1;
                else
                    for (int i = 0; i < count && from < 0; ++i)
                        for (int ch = 0; ch < numChannels; ++ch)
                            if (std::abs (in[ch][i]) >= thresholdLin) { from = i; break; }

                if (from < 0)
                    return;

                int expected = Armed;
                if (! state.compare_exchange_strong (expected, Recording, std::memory_order_acq_rel))
                    return;   // cancelled in the meantime
            }

            int       pos = position.load (std::memory_order_relaxed);
            const int n   = std::min (count - from, capacityFrames - pos);
            const float* l = in[0];
            const float* r = numChannels > 1 ? in[1] : in[0];

            for (int i = 0; i < n; ++i)
            {
                const float a = l[from + i], b = r[from + i];
                if (isStereoTake)
                {
                    left [static_cast<size_t> (pos + i)] = a;
                    right[static_cast<size_t> (pos + i)] = b;
                }
                else
                {
                    // A mono take from a stereo input is the average of the two sides, so a
                    // source panned to one side is quieter rather than missing.
                    left[static_cast<size_t> (pos + i)] = numChannels > 1 ? 0.5f * (a + b) : a;
                }
            }

            pos += std::max (0, n);
            position.store (pos, std::memory_order_release);

            if (pos >= capacityFrames || stopWanted.load (std::memory_order_acquire))
                state.store (Finished, std::memory_order_release);
        }

    private:
        std::atomic<int>  state        { Idle };
        std::atomic<int>  position     { 0 };
        std::atomic<bool> stopWanted   { false };
        std::atomic<bool> cancelWanted { false };

        std::vector<float> left, right;
        int   capacityFrames = 0;
        bool  isStereoTake   = false;
        Start startOn        = OnLevel;
        float thresholdLin   = 0.1f;
    };
}
