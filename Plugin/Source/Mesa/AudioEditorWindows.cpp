#include "AudioEditorWindows.h"
#include "SamplerWindows.h"
#include "TimeStretch.h"

#include <cmath>
#include <complex>
#include <random>

namespace mesa::ui
{
    SampleAudioBuffer AudioEditorContent::clipboard;

    namespace
    {
        // Clean Radix-2 Cooley-Tukey FFT for MESA II's 3D Waterfall Frequency Analysis (Manual p. 44)
        void radix2Fft (std::vector<std::complex<double>>& a)
        {
            const size_t n = a.size();
            for (size_t i = 1, j = 0; i < n; ++i)
            {
                size_t bit = n >> 1;
                for (; j & bit; bit >>= 1) j ^= bit;
                j ^= bit;
                if (i < j) std::swap (a[i], a[j]);
            }
            for (size_t len = 2; len <= n; len <<= 1)
            {
                const double ang = -2.0 * juce::MathConstants<double>::pi / static_cast<double> (len);
                const std::complex<double> wlen (std::cos (ang), std::sin (ang));
                for (size_t i = 0; i < n; i += len)
                {
                    std::complex<double> w (1.0, 0.0);
                    for (size_t j = 0; j < len / 2; ++j)
                    {
                        const auto u = a[i + j];
                        const auto v = a[i + j + len / 2] * w;
                        a[i + j]           = u + v;
                        a[i + j + len / 2] = u - v;
                        w *= wlen;
                    }
                }
            }
        }

        // MESA II 3D Waterfall FFT Dialog Component (Manual p. 44 screenshot)
        class WaterfallFftView : public juce::Component
        {
        public:
            WaterfallFftView (const std::vector<float>& src, int startF, int endF, int sr)
                : sampleRate (sr)
            {
                constexpr int fftSize = 512;
                constexpr int numSlices = 18;
                const int span = juce::jmax (fftSize, endF - startF);
                slices.resize (numSlices);

                for (int s = 0; s < numSlices; ++s)
                {
                    const int offset = startF + (s * juce::jmax (1, span - fftSize)) / juce::jmax (1, numSlices - 1);
                    std::vector<std::complex<double>> buf (fftSize, { 0.0, 0.0 });
                    for (int i = 0; i < fftSize; ++i)
                    {
                        const int idx = offset + i;
                        const double sample = (idx >= 0 && idx < static_cast<int> (src.size())) ? src[static_cast<size_t> (idx)] : 0.0;
                        const double hann = 0.5 * (1.0 - std::cos (2.0 * juce::MathConstants<double>::pi * i / (fftSize - 1)));
                        buf[static_cast<size_t> (i)] = { sample * hann, 0.0 };
                    }
                    radix2Fft (buf);
                    constexpr int bins = 96; // up to ~8.2 kHz detail like MESA II screenshot
                    slices[static_cast<size_t> (s)].resize (bins);
                    for (int b = 0; b < bins; ++b)
                    {
                        const double mag = std::abs (buf[static_cast<size_t> (b + 1)]) / (fftSize * 0.25);
                        const double db  = 20.0 * std::log10 (std::max (1e-4, mag));
                        slices[static_cast<size_t> (s)][static_cast<size_t> (b)] = static_cast<float> (juce::jlimit (0.0, 1.0, (db + 66.0) / 66.0));
                    }
                }
                setSize (520, 290);
            }

            void paint (juce::Graphics& g) override
            {
                const auto b = getLocalBounds();
                drawSpeckledPanel (g, b, false);
                const auto plot = b.reduced (16, 18).withTrimmedBottom (18);
                drawRecessedBox (g, plot, juce::Colour (0xffbcbec2));

                // Draw back-to-front 3D isometric waterfall ridges (white fill + royal-blue stroke, Manual p. 44)
                const int numS = static_cast<int> (slices.size());
                const float baseW = static_cast<float> (plot.getWidth()) * 0.72f;
                const float dxSlice = (static_cast<float> (plot.getWidth()) * 0.22f) / juce::jmax (1, numS);
                const float dySlice = (static_cast<float> (plot.getHeight()) * 0.48f) / juce::jmax (1, numS);
                const float maxPeak = static_cast<float> (plot.getHeight()) * 0.44f;

                for (int s = numS - 1; s >= 0; --s)
                {
                    const auto& bins = slices[static_cast<size_t> (s)];
                    const float xOrigin = static_cast<float> (plot.getX() + 10) + s * dxSlice;
                    const float yBase   = static_cast<float> (plot.getBottom() - 12) - s * dySlice;

                    juce::Path fillPath, strokePath;
                    fillPath.startNewSubPath (xOrigin, yBase);
                    for (size_t i = 0; i < bins.size(); ++i)
                    {
                        const float x = xOrigin + (static_cast<float> (i) / static_cast<float> (bins.size() - 1)) * baseW;
                        const float y = yBase - bins[i] * maxPeak;
                        fillPath.lineTo (x, y);
                        if (i == 0) strokePath.startNewSubPath (x, y);
                        else        strokePath.lineTo (x, y);
                    }
                    fillPath.lineTo (xOrigin + baseW, yBase);
                    fillPath.closeSubPath();

                    g.setColour (juce::Colours::white);
                    g.fillPath (fillPath);
                    g.setColour (juce::Colour (0xff2b47b8));
                    g.strokePath (strokePath, juce::PathStrokeType (1.2f));
                }

                g.setColour (juce::Colours::black);
                g.setFont (uiFont (9.5f, false));
                const int maxHz = (sampleRate * 96) / 512;
                g.drawText ("100 Hz", plot.getX() + 14, plot.getBottom() + 2, 60, 14, juce::Justification::centredLeft);
                g.drawText (juce::String (maxHz / 2) + " Hz", plot.getX() + static_cast<int> (baseW * 0.48f), plot.getBottom() + 2, 80, 14, juce::Justification::centred);
                g.drawText (juce::String (maxHz) + " Hz", plot.getX() + static_cast<int> (baseW) - 40, plot.getBottom() + 2, 80, 14, juce::Justification::centredRight);
            }

        private:
            int sampleRate = 44100;
            std::vector<std::vector<float>> slices;
        };
    }

    // =========================================================================
    // AudioEditorContent (Manual pp. 41-51)
    // =========================================================================

    AudioEditorContent::AudioEditorContent (MesaClient& c) : client (c)
    {
        setWantsKeyboardFocus (true);

        addAndMakeVisible (playBtn);
        playBtn.onClick = [this] { togglePlayback(); };

        addAndMakeVisible (sendToSamplerBtn);
        sendToSamplerBtn.onClick = [this] { pushToSamplerMemory(); };

        // Generate a friendly default sine test wave until a sample is opened from Memory
        SampleAudioBuffer init;
        init.name      = "SINE";
        init.rate      = 44100;
        init.rootPitch = 60.0;
        init.left.resize (2048);
        for (int i = 0; i < 2048; ++i)
            init.left[static_cast<size_t> (i)] = 0.7f * std::sin (2.0f * juce::MathConstants<float>::pi * static_cast<float> (i) * 440.0f / 44100.0f);
        init.playFrom = 0;
        init.playTo   = 2048;
        init.loopFrom = 0;
        init.loopTo   = 2048;
        init.loops    = true;
        loadBuffer (std::move (init));

        startTimer (35);
        setSize (660, 390);
    }

    AudioEditorContent::~AudioEditorContent()
    {
        stopTimer();
        stopPlayback();
        if (audioInitialized)
        {
            audioDeviceManager.removeAudioCallback (this);
            audioDeviceManager.closeAudioDevice();
        }
    }

    void AudioEditorContent::loadBuffer (SampleAudioBuffer newBuf)
    {
        stopPlayback();
        if (newBuf.left.empty())
            newBuf.left.assign (256, 0.0f);
        const int n = newBuf.numFrames();
        if (newBuf.playTo <= newBuf.playFrom || newBuf.playTo > n)
            newBuf.playTo = n;
        if (newBuf.loopTo <= newBuf.loopFrom || newBuf.loopTo > n)
        {
            newBuf.loopFrom = 0;
            newBuf.loopTo   = n;
        }
        buffer         = std::move (newBuf);
        hasUndo        = false;
        viewStartFrame = 0;
        viewFrameCount = buffer.numFrames();
        verticalGain   = 1.0f;
        selStart       = 0;
        selEnd         = 0;
        cursorFrame    = 0;
        if (onInfoChanged != nullptr) onInfoChanged();
        repaint();
    }

    void AudioEditorContent::pushUndo()
    {
        undoBuffer = buffer;
        hasUndo    = true;
    }

    void AudioEditorContent::undo()
    {
        if (! hasUndo) return;
        std::swap (buffer, undoBuffer);
        viewStartFrame = juce::jlimit (0, juce::jmax (0, buffer.numFrames() - 1), viewStartFrame);
        viewFrameCount = juce::jlimit (16, juce::jmax (16, buffer.numFrames()), viewFrameCount);
        selStart       = juce::jlimit (0, buffer.numFrames(), selStart);
        selEnd         = juce::jlimit (selStart, buffer.numFrames(), selEnd);
        if (onInfoChanged != nullptr) onInfoChanged();
        repaint();
    }

    void AudioEditorContent::setTool (WaveTool t)
    {
        currentTool = t;
        repaint();
    }

    void AudioEditorContent::setRulerUnit (RulerUnit u)
    {
        rulerUnit = u;
        repaint();
    }

    void AudioEditorContent::setRulerVisible (bool on)
    {
        showRuler = on;
        repaint();
    }

    void AudioEditorContent::toggleLoopEnabled()
    {
        pushUndo();
        buffer.loops = ! buffer.loops;
        if (buffer.loops && buffer.loopTo <= buffer.loopFrom)
        {
            buffer.loopFrom = buffer.playFrom;
            buffer.loopTo   = buffer.playTo > buffer.playFrom ? buffer.playTo : buffer.numFrames();
        }
        if (onInfoChanged != nullptr) onInfoChanged();
        repaint();
    }

    void AudioEditorContent::zoomHorizontal (float factor)
    {
        const int total = juce::jmax (16, buffer.numFrames());
        const int center = hasSelection() ? ((selStart + selEnd) / 2) : (viewStartFrame + viewFrameCount / 2);
        viewFrameCount = juce::jlimit (16, total, static_cast<int> (std::lround (static_cast<float> (viewFrameCount) * factor)));
        viewStartFrame = juce::jlimit (0, total - viewFrameCount, center - viewFrameCount / 2);
        repaint();
    }

    void AudioEditorContent::zoomVertical (float factor)
    {
        verticalGain = juce::jlimit (0.25f, 16.0f, verticalGain * factor);
        repaint();
    }

    void AudioEditorContent::zoomToFit()
    {
        if (hasSelection())
        {
            viewStartFrame = selStart;
            viewFrameCount = juce::jmax (16, selEnd - selStart);
        }
        else
        {
            viewStartFrame = 0;
            viewFrameCount = juce::jmax (16, buffer.numFrames());
            verticalGain   = 1.0f;
        }
        repaint();
    }

    void AudioEditorContent::setSampleMetadata (const juce::String& name, int rate, int note,
                                                int startF, int endF, int lpSt, int lpEnd, int sSt, int sEnd)
    {
        const int n = buffer.numFrames();
        buffer.name      = name.trim().toUpperCase().substring (0, 12);
        buffer.rate      = juce::jlimit (4000, 96000, rate);
        buffer.rootPitch = static_cast<double> (juce::jlimit (0, 127, note));
        buffer.playFrom  = juce::jlimit (0, juce::jmax (0, n - 1), startF);
        buffer.playTo    = juce::jlimit (buffer.playFrom + 1, n, endF);
        buffer.loopFrom  = juce::jlimit (0, juce::jmax (0, n - 1), lpSt);
        buffer.loopTo    = juce::jlimit (buffer.loopFrom + 1, n, lpEnd);
        selStart         = juce::jlimit (0, n, sSt);
        selEnd           = juce::jlimit (selStart, n, sEnd);
        if (onInfoChanged != nullptr) onInfoChanged();
        repaint();
    }

    bool AudioEditorContent::pushToSamplerMemory()
    {
        return client.uploadSampleAudio (buffer, buffer.sampleIdx);
    }

    // ---- Local Mac Audio Playback (Spacebar / Play / Speaker Tool) ----

    void AudioEditorContent::startPlaybackFrom (int frame)
    {
        if (! audioInitialized)
        {
            if (audioDeviceManager.initialiseWithDefaultDevices (0, 2).isEmpty())
            {
                audioDeviceManager.addAudioCallback (this);
                audioInitialized = true;
            }
        }
        const int n = buffer.numFrames();
        if (n <= 0) return;

        const int start = juce::jlimit (0, n - 1, frame);
        const int end   = (hasSelection() && frame == selStart) ? selEnd : juce::jlimit (1, n, buffer.playTo > 0 ? buffer.playTo : n);
        playHead.store (static_cast<double> (start), std::memory_order_relaxed);
        playLimitEnd.store (end, std::memory_order_relaxed);
        playing.store (true, std::memory_order_release);
    }

    void AudioEditorContent::stopPlayback()
    {
        playing.store (false, std::memory_order_release);
        repaint();
    }

    void AudioEditorContent::togglePlayback()
    {
        if (isPlaying())
            stopPlayback();
        else
            startPlaybackFrom (hasSelection() ? selStart : buffer.playFrom);
    }

    void AudioEditorContent::audioDeviceAboutToStart (juce::AudioIODevice* device)
    {
        if (device != nullptr && device->getCurrentSampleRate() > 1000.0)
            deviceSampleRate = device->getCurrentSampleRate();
    }

    void AudioEditorContent::audioDeviceIOCallbackWithContext (const float* const*, int,
                                                               float* const* outputChannelData, int numOutputChannels,
                                                               int numSamples, const juce::AudioIODeviceCallbackContext&)
    {
        for (int ch = 0; ch < numOutputChannels; ++ch)
            if (outputChannelData[ch] != nullptr)
                std::memset (outputChannelData[ch], 0, static_cast<size_t> (numSamples) * sizeof (float));

        if (! playing.load (std::memory_order_acquire) || buffer.left.empty())
            return;

        const double step = static_cast<double> (buffer.rate) / std::max (8000.0, deviceSampleRate);
        double pos = playHead.load (std::memory_order_relaxed);
        const int limit = juce::jmin (buffer.numFrames(), playLimitEnd.load (std::memory_order_relaxed));
        const bool stereo = buffer.isStereo();
        const bool doLoop = buffer.loops && ! hasSelection() && buffer.loopTo > buffer.loopFrom + 4;

        for (int i = 0; i < numSamples; ++i)
        {
            if (doLoop && pos >= static_cast<double> (buffer.loopTo))
                pos = static_cast<double> (buffer.loopFrom) + std::fmod (pos - buffer.loopFrom, static_cast<double> (buffer.loopTo - buffer.loopFrom));
            else if (pos >= static_cast<double> (limit))
            {
                playing.store (false, std::memory_order_release);
                break;
            }

            const size_t idx = static_cast<size_t> (juce::jlimit (0, buffer.numFrames() - 1, static_cast<int> (pos)));
            const float l = buffer.left[idx];
            const float r = stereo ? buffer.right[idx] : l;
            if (numOutputChannels >= 1 && outputChannelData[0] != nullptr) outputChannelData[0][i] = l;
            if (numOutputChannels >= 2 && outputChannelData[1] != nullptr) outputChannelData[1][i] = r;
            pos += step;
        }
        playHead.store (pos, std::memory_order_relaxed);
    }

    void AudioEditorContent::timerCallback()
    {
        if (isPlaying())
            repaint();
    }

    bool AudioEditorContent::keyPressed (const juce::KeyPress& key)
    {
        if (key == juce::KeyPress::spaceKey)
        {
            togglePlayback();
            return true;
        }
        return false;
    }

    // ---- Edit Menu Operations (Manual p. 42) ----

    std::pair<int, int> AudioEditorContent::targetRange() const
    {
        if (hasSelection())
            return { juce::jlimit (0, buffer.numFrames(), selStart),
                     juce::jlimit (0, buffer.numFrames(), selEnd) };
        return { 0, buffer.numFrames() };
    }

    template <typename Fn>
    void AudioEditorContent::applyToTargetChannels (Fn&& fn)
    {
        const auto [i0, i1] = targetRange();
        if (i1 <= i0) return;
        pushUndo();
        if (channelMask != ChannelEditMask::RightOnly)
            fn (buffer.left, i0, i1);
        if (buffer.isStereo() && channelMask != ChannelEditMask::LeftOnly)
            fn (buffer.right, i0, i1);
        if (onInfoChanged != nullptr) onInfoChanged();
        repaint();
    }

    void AudioEditorContent::copySelection()
    {
        const auto [i0, i1] = targetRange();
        if (i1 <= i0) return;
        clipboard = {};
        clipboard.rate = buffer.rate;
        clipboard.left.assign (buffer.left.begin() + i0, buffer.left.begin() + i1);
        if (buffer.isStereo())
            clipboard.right.assign (buffer.right.begin() + i0, buffer.right.begin() + i1);
    }

    void AudioEditorContent::pasteAtCursor (bool merge)
    {
        if (clipboard.left.empty()) return;
        pushUndo();
        const int ins = juce::jlimit (0, buffer.numFrames(), hasSelection() ? selStart : cursorFrame);
        if (merge)
        {
            const int n = static_cast<int> (clipboard.left.size());
            if (ins + n > buffer.numFrames())
            {
                buffer.left.resize (static_cast<size_t> (ins + n), 0.0f);
                if (buffer.isStereo()) buffer.right.resize (static_cast<size_t> (ins + n), 0.0f);
            }
            for (int i = 0; i < n; ++i)
                buffer.left[static_cast<size_t> (ins + i)] = juce::jlimit (-1.0f, 1.0f, buffer.left[static_cast<size_t> (ins + i)] + clipboard.left[static_cast<size_t> (i)]);
            if (buffer.isStereo() && ! clipboard.right.empty())
                for (int i = 0; i < n; ++i)
                    buffer.right[static_cast<size_t> (ins + i)] = juce::jlimit (-1.0f, 1.0f, buffer.right[static_cast<size_t> (ins + i)] + clipboard.right[static_cast<size_t> (i)]);
        }
        else
        {
            buffer.left.insert (buffer.left.begin() + ins, clipboard.left.begin(), clipboard.left.end());
            if (buffer.isStereo())
            {
                const auto& rSrc = clipboard.isStereo() ? clipboard.right : clipboard.left;
                buffer.right.insert (buffer.right.begin() + ins, rSrc.begin(), rSrc.end());
            }
        }
        buffer.playTo = buffer.numFrames();
        viewFrameCount = buffer.numFrames();
        if (onInfoChanged != nullptr) onInfoChanged();
        repaint();
    }

    void AudioEditorContent::clearSelectionToSilence()
    {
        applyToTargetChannels ([] (std::vector<float>& ch, int i0, int i1)
        {
            std::fill (ch.begin() + i0, ch.begin() + i1, 0.0f);
        });
    }

    void AudioEditorContent::selectAll()
    {
        selStart = 0;
        selEnd   = buffer.numFrames();
        if (onInfoChanged != nullptr) onInfoChanged();
        repaint();
    }

    void AudioEditorContent::selectNone()
    {
        selStart = 0;
        selEnd   = 0;
        if (onInfoChanged != nullptr) onInfoChanged();
        repaint();
    }

    void AudioEditorContent::addRightChannel()
    {
        if (buffer.isStereo()) return;
        pushUndo();
        buffer.right.assign (buffer.left.size(), 0.0f);
        repaint();
    }

    void AudioEditorContent::mergeToMono()
    {
        if (! buffer.isStereo()) return;
        pushUndo();
        for (size_t i = 0; i < buffer.left.size(); ++i)
            buffer.left[i] = 0.5f * (buffer.left[i] + buffer.right[i]);
        buffer.right.clear();
        repaint();
    }

    void AudioEditorContent::cutOutsideSelection()
    {
        if (! hasSelection()) return;
        const int i0 = juce::jlimit (0, buffer.numFrames(), selStart);
        const int i1 = juce::jlimit (i0 + 1, buffer.numFrames(), selEnd);
        pushUndo();
        buffer.left.assign (buffer.left.begin() + i0, buffer.left.begin() + i1);
        if (! buffer.right.empty())
            buffer.right.assign (buffer.right.begin() + i0, buffer.right.begin() + i1);
        buffer.playFrom = 0;
        buffer.playTo   = buffer.numFrames();
        buffer.loopFrom = 0;
        buffer.loopTo   = buffer.numFrames();
        selStart = 0; selEnd = 0;
        viewStartFrame = 0; viewFrameCount = buffer.numFrames();
        if (onInfoChanged != nullptr) onInfoChanged();
        repaint();
    }

    // ---- DSP Menu Operations (Manual pp. 44-46) ----

    void AudioEditorContent::dspGainDb (float db)
    {
        const float lin = std::pow (10.0f, db / 20.0f);
        applyToTargetChannels ([lin] (std::vector<float>& ch, int i0, int i1)
        {
            for (int i = i0; i < i1; ++i)
                ch[static_cast<size_t> (i)] = juce::jlimit (-1.0f, 1.0f, ch[static_cast<size_t> (i)] * lin);
        });
    }

    void AudioEditorContent::dspInvert()
    {
        applyToTargetChannels ([] (std::vector<float>& ch, int i0, int i1)
        {
            for (int i = i0; i < i1; ++i)
                ch[static_cast<size_t> (i)] = -ch[static_cast<size_t> (i)];
        });
    }

    void AudioEditorContent::dspAddNoise()
    {
        applyToTargetChannels ([] (std::vector<float>& ch, int i0, int i1)
        {
            std::mt19937 rng (19951001u);
            std::uniform_real_distribution<float> dist (-0.18f, 0.18f);
            for (int i = i0; i < i1; ++i)
                ch[static_cast<size_t> (i)] = juce::jlimit (-1.0f, 1.0f, ch[static_cast<size_t> (i)] + dist (rng));
        });
    }

    void AudioEditorContent::dspNormalise()
    {
        const auto [i0, i1] = targetRange();
        if (i1 <= i0) return;
        float peak = 0.0f;
        for (int i = i0; i < i1; ++i)
        {
            if (channelMask != ChannelEditMask::RightOnly)
                peak = std::max (peak, std::abs (buffer.left[static_cast<size_t> (i)]));
            if (buffer.isStereo() && channelMask != ChannelEditMask::LeftOnly)
                peak = std::max (peak, std::abs (buffer.right[static_cast<size_t> (i)]));
        }
        if (peak < 1e-6f) return;
        const float scale = 0.99f / peak;
        applyToTargetChannels ([scale] (std::vector<float>& ch, int a, int b)
        {
            for (int i = a; i < b; ++i)
                ch[static_cast<size_t> (i)] *= scale;
        });
    }

    void AudioEditorContent::dspReverse()
    {
        applyToTargetChannels ([] (std::vector<float>& ch, int i0, int i1)
        {
            std::reverse (ch.begin() + i0, ch.begin() + i1);
        });
    }

    void AudioEditorContent::dspShowWaterfallFft()
    {
        const auto [i0, i1] = targetRange();
        juce::DialogWindow::LaunchOptions opts;
        opts.content.setOwned (new WaterfallFftView (buffer.left, i0, i1, buffer.rate));
        opts.dialogTitle                  = "Analyse - " + buffer.name;
        opts.dialogBackgroundColour       = palette::panelBase;
        opts.escapeKeyTriggersCloseButton = true;
        opts.useNativeTitleBar            = false;
        opts.resizable                    = false;
        opts.launchAsync();
    }

    void AudioEditorContent::dspShowFadeDialog()
    {
        auto* aw = new juce::AlertWindow ("Fade", "Apply Logarithmic or Linear Fade In (Up) / Out (Down):",
                                          juce::MessageBoxIconType::NoIcon);
        aw->addComboBox ("curve", { "Linear (Lin)", "Logarithmic (Log)" }, "Curve:");
        aw->addComboBox ("dir",   { "Up (Fade In)", "Down (Fade Out)" }, "Direction:");
        aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw] (int res)
        {
            const bool isLog = aw->getComboBoxComponent ("curve")->getSelectedItemIndex() == 1;
            const bool isOut = aw->getComboBoxComponent ("dir")->getSelectedItemIndex() == 1;
            delete aw;
            if (res != 1) return;
            applyToTargetChannels ([isLog, isOut] (std::vector<float>& ch, int i0, int i1)
            {
                const int len = juce::jmax (1, i1 - i0);
                for (int i = i0; i < i1; ++i)
                {
                    float t = static_cast<float> (i - i0) / static_cast<float> (len);
                    if (isOut) t = 1.0f - t;
                    const float g = isLog ? std::sqrt (t) : t;
                    ch[static_cast<size_t> (i)] *= g;
                }
            });
        }), false);
    }

    void AudioEditorContent::dspShowFilterDialog (int mode)
    {
        const juce::String title = (mode == 0) ? "High Pass Filter" : ((mode == 1) ? "Low Pass Filter" : "Quick Filter");
        auto* aw = new juce::AlertWindow (title, "Select cutoff frequency, slope, and gain:",
                                          juce::MessageBoxIconType::NoIcon);
        if (mode == 2)
            aw->addComboBox ("type", { "Lo Pass", "Hi Pass" }, "Filter Type:");
        aw->addTextEditor ("freq", "2930", "Frequency (Hz):");
        aw->addComboBox ("slope", { "6 dB/Oct", "12 dB/Oct" }, "Slope:");
        aw->addTextEditor ("gain", "0", "Gain (%):");
        aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, mode] (int res)
        {
            const bool hiPass = (mode == 0) || (mode == 2 && aw->getComboBoxComponent ("type")->getSelectedItemIndex() == 1);
            const double freq = juce::jlimit (30.0, 20000.0, aw->getTextEditorContents ("freq").getDoubleValue());
            const bool twoPole = aw->getComboBoxComponent ("slope")->getSelectedItemIndex() == 1;
            const double gainPct = juce::jlimit (-90.0, 200.0, aw->getTextEditorContents ("gain").getDoubleValue());
            delete aw;
            if (res != 1) return;

            const double sr = std::max (4000, buffer.rate);
            const double rc = 1.0 / (2.0 * juce::MathConstants<double>::pi * freq);
            const double dt = 1.0 / sr;
            const float alphaLp = static_cast<float> (dt / (rc + dt));
            const float alphaHp = static_cast<float> (rc / (rc + dt));
            const float gMult   = static_cast<float> (1.0 + gainPct * 0.01);

            applyToTargetChannels ([=] (std::vector<float>& ch, int i0, int i1)
            {
                const int passes = twoPole ? 2 : 1;
                for (int pass = 0; pass < passes; ++pass)
                {
                    float prevIn = ch[static_cast<size_t> (i0)];
                    float prevOut = prevIn;
                    for (int i = i0; i < i1; ++i)
                    {
                        const float x = ch[static_cast<size_t> (i)];
                        const float y = hiPass ? (alphaHp * (prevOut + x - prevIn))
                                               : (prevOut + alphaLp * (x - prevOut));
                        prevIn  = x;
                        prevOut = y;
                        ch[static_cast<size_t> (i)] = juce::jlimit (-1.0f, 1.0f, y);
                    }
                }
                for (int i = i0; i < i1; ++i)
                    ch[static_cast<size_t> (i)] = juce::jlimit (-1.0f, 1.0f, ch[static_cast<size_t> (i)] * gMult);
            });
        }), false);
    }

    void AudioEditorContent::dspShowGraphicEq()
    {
        // MESA II 7-band EQ Filter (30, 75, 200, 500, 1200, 3000, 7500 Hz, Manual p. 44)
        auto* aw = new juce::AlertWindow ("EQ Filter (7-Band Graphic)", "Enter band gains in dB (-12 to +12):",
                                          juce::MessageBoxIconType::NoIcon);
        static const char* bands[7] = { "30", "75", "200", "500", "1200", "3000", "7500" };
        for (const char* hz : bands)
            aw->addTextEditor (hz, "0", juce::String (hz) + " Hz (dB):");
        aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw] (int res)
        {
            static const double freqs[7] = { 30.0, 75.0, 200.0, 500.0, 1200.0, 3000.0, 7500.0 };
            static const char* bnames[7] = { "30", "75", "200", "500", "1200", "3000", "7500" };
            double db[7] {};
            for (int b = 0; b < 7; ++b)
                db[b] = juce::jlimit (-12.0, 12.0, aw->getTextEditorContents (bnames[b]).getDoubleValue());
            delete aw;
            if (res != 1) return;

            const double sr = std::max (4000, buffer.rate);
            applyToTargetChannels ([=] (std::vector<float>& ch, int i0, int i1)
            {
                for (int b = 0; b < 7; ++b)
                {
                    if (std::abs (db[b]) < 0.05 || freqs[b] >= sr * 0.48) continue;
                    // Peaking biquad (Audio EQ Cookbook)
                    const double A     = std::pow (10.0, db[b] / 40.0);
                    const double w0    = 2.0 * juce::MathConstants<double>::pi * freqs[b] / sr;
                    const double alpha = std::sin (w0) / (2.0 * 1.4);
                    const double b0    = 1.0 + alpha * A;
                    const double b1    = -2.0 * std::cos (w0);
                    const double b2    = 1.0 - alpha * A;
                    const double a0    = 1.0 + alpha / A;
                    const double a1    = -2.0 * std::cos (w0);
                    const double a2    = 1.0 - alpha / A;

                    double z1 = 0.0, z2 = 0.0;
                    for (int i = i0; i < i1; ++i)
                    {
                        const double x = ch[static_cast<size_t> (i)];
                        const double y = (b0 / a0) * x + z1;
                        z1 = (b1 / a0) * x - (a1 / a0) * y + z2;
                        z2 = (b2 / a0) * x - (a2 / a0) * y;
                        ch[static_cast<size_t> (i)] = static_cast<float> (juce::jlimit (-1.0, 1.0, y));
                    }
                }
            });
        }), false);
    }

    void AudioEditorContent::dspShowTimeStretchDialog()
    {
        // MESA II Time Stretch Dialog wired to Akai S1000 v4.4 ROM CYCLIC & INTELL (Manual p. 46)
        const auto [i0, i1] = targetRange();
        const int origLen = juce::jmax (32, i1 - i0);

        auto* aw = new juce::AlertWindow ("Time Stretch (Akai S1000 ROM)",
                                          "Original Length: " + juce::String (origLen) + " sample points",
                                          juce::MessageBoxIconType::NoIcon);
        aw->addTextEditor ("pct", "150.0", "Stretch Ratio (%):");
        aw->addComboBox ("type", {
            "Speech/Music (S1000 INTELL)",
            "Rhythm/Drums (S1000 INTELL Clean)",
            "Musical Tones / Bass (S1000 INTELL Fine)",
            "Classic Jungle Metallic (S1000 CYCLIC)"
        }, "Type:");
        aw->addComboBox ("qual", { "Best (slow)", "Medium", "Quick" }, "Quality:");
        aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

        aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, i0, i1] (int res)
        {
            const double pct = juce::jlimit (25.0, 400.0, aw->getTextEditorContents ("pct").getDoubleValue());
            const int typeIdx = aw->getComboBoxComponent ("type")->getSelectedItemIndex();
            const int qualIdx = aw->getComboBoxComponent ("qual")->getSelectedItemIndex();
            delete aw;
            if (res != 1) return;

            s950::headless::TimeStretchConfig cfg;
            cfg.enabled      = true;
            cfg.ratio        = pct / 100.0;
            cfg.intelligent  = (typeIdx != 3);
            cfg.cleanLag     = (typeIdx == 1);
            cfg.cycleSamples = 950;
            cfg.width        = (typeIdx == 2) ? 2 : 1;
            cfg.qual         = (qualIdx == 0) ? 90 : ((qualIdx == 1) ? 45 : 15);

            pushUndo();
            auto stretchSpan = [&] (std::vector<float>& ch)
            {
                std::vector<float> slice (ch.begin() + i0, ch.begin() + i1);
                std::vector<float> out;
                s950::headless::processTimeStretch (slice, buffer.rate, cfg, out);
                ch.erase (ch.begin() + i0, ch.begin() + i1);
                ch.insert (ch.begin() + i0, out.begin(), out.end());
            };

            stretchSpan (buffer.left);
            if (buffer.isStereo())
                stretchSpan (buffer.right);

            buffer.playTo  = buffer.numFrames();
            buffer.loopTo  = juce::jmin (buffer.numFrames(), static_cast<int> (std::lround (buffer.loopTo * cfg.ratio)));
            viewStartFrame = 0;
            viewFrameCount = buffer.numFrames();
            selStart = 0; selEnd = 0;
            if (onInfoChanged != nullptr) onInfoChanged();
            repaint();
        }), false);
    }

    // ---- Layout & Waveform Rendering (Manual p. 47) ----

    juce::Rectangle<int> AudioEditorContent::headerBarRect() const
    {
        return { 6, 4, getWidth() - 12, 22 };
    }

    juce::Rectangle<int> AudioEditorContent::overviewRect() const
    {
        return { 6, 30, getWidth() - 12, 64 };
    }

    juce::Rectangle<int> AudioEditorContent::editAreaRect() const
    {
        return { 6, 100, getWidth() - 12, juce::jmax (100, getHeight() - 106) };
    }

    int AudioEditorContent::xToFrame (float x, juce::Rectangle<int> area, int vStart, int vLen) const
    {
        const float norm = (x - static_cast<float> (area.getX())) / static_cast<float> (juce::jmax (1, area.getWidth()));
        return juce::jlimit (0, buffer.numFrames(), vStart + static_cast<int> (std::lround (norm * static_cast<float> (vLen))));
    }

    float AudioEditorContent::frameToX (int frame, juce::Rectangle<int> area, int vStart, int vLen) const
    {
        if (vLen <= 0) return static_cast<float> (area.getX());
        const float norm = static_cast<float> (frame - vStart) / static_cast<float> (vLen);
        return static_cast<float> (area.getX()) + norm * static_cast<float> (area.getWidth());
    }

    void AudioEditorContent::resized()
    {
        const auto hb = headerBarRect();
        playBtn.setBounds (hb.getX(), hb.getY(), 102, 20);
        sendToSamplerBtn.setBounds (hb.getX() + 108, hb.getY(), 164, 20);
    }

    void AudioEditorContent::drawWaveform (juce::Graphics& g, juce::Rectangle<int> area, int startF, int countF, bool isOverview)
    {
        g.setColour (palette::waveBgTeal);
        g.fillRect (area);

        const int rulerH = (showRuler && ! isOverview) ? 16 : (showRuler ? 12 : 0);
        if (rulerH > 0)
        {
            const juce::Rectangle<int> rr (area.getX(), area.getY(), area.getWidth(), rulerH);
            g.setColour (palette::platinumFace);
            g.fillRect (rr);
            g.setColour (palette::borderBlack);
            g.drawHorizontalLine (rr.getBottom(), static_cast<float> (rr.getX()), static_cast<float> (rr.getRight()));
            g.setFont (uiFont (8.5f, false));

            const int ticks = 6;
            for (int t = 0; t <= ticks; ++t)
            {
                const int tx = rr.getX() + (t * rr.getWidth()) / ticks;
                const int fr = startF + (t * countF) / ticks;
                g.drawVerticalLine (tx, static_cast<float> (rr.getBottom() - 4), static_cast<float> (rr.getBottom()));
                if (t < ticks)
                {
                    juce::String lbl;
                    if (rulerUnit == RulerUnit::SamplePoints) lbl = juce::String (fr);
                    else if (rulerUnit == RulerUnit::Seconds) lbl = juce::String (static_cast<double> (fr) / buffer.rate, 2) + "s";
                    else                                      lbl = juce::String (static_cast<int> (std::lround (1000.0 * fr / buffer.rate))) + "ms";
                    g.drawText (lbl, tx + 2, rr.getY(), 64, rulerH, juce::Justification::centredLeft);
                }
            }
        }

        const auto waveArea = area.withTrimmedTop (rulerH);
        if (waveArea.getHeight() <= 8 || buffer.left.empty())
            return;

        // Selection purple-blue highlight
        if (hasSelection())
        {
            const float sx0 = juce::jlimit (static_cast<float> (waveArea.getX()), static_cast<float> (waveArea.getRight()),
                                            frameToX (selStart, waveArea, startF, countF));
            const float sx1 = juce::jlimit (static_cast<float> (waveArea.getX()), static_cast<float> (waveArea.getRight()),
                                            frameToX (selEnd, waveArea, startF, countF));
            if (sx1 > sx0)
            {
                g.setColour (palette::waveSelectBg);
                g.fillRect (sx0, static_cast<float> (waveArea.getY()), sx1 - sx0, static_cast<float> (waveArea.getHeight()));
            }
        }

        auto paintChannel = [&] (const std::vector<float>& ch, juce::Rectangle<int> chRect, bool dimmed)
        {
            const float midY = static_cast<float> (chRect.getCentreY());
            const float halfH = static_cast<float> (chRect.getHeight()) * 0.46f * (isOverview ? 1.0f : verticalGain);

            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.drawHorizontalLine (static_cast<int> (midY), static_cast<float> (chRect.getX()), static_cast<float> (chRect.getRight()));

            g.setColour (dimmed ? palette::waveYellow.withAlpha (0.28f) : palette::waveYellow);
            const int w = chRect.getWidth();
            const int total = static_cast<int> (ch.size());

            if (countF <= w * 2)
            {
                juce::Path p;
                bool started = false;
                for (int i = 0; i <= countF; ++i)
                {
                    const int idx = startF + i;
                    if (idx < 0 || idx >= total) continue;
                    const float x = frameToX (idx, chRect, startF, countF);
                    const float y = juce::jlimit (static_cast<float> (chRect.getY()), static_cast<float> (chRect.getBottom()),
                                                  midY - ch[static_cast<size_t> (idx)] * halfH);
                    if (! started) { p.startNewSubPath (x, y); started = true; }
                    else           { p.lineTo (x, y); }
                }
                g.strokePath (p, juce::PathStrokeType (1.15f));
            }
            else
            {
                for (int px = 0; px < w; ++px)
                {
                    const int f0 = juce::jlimit (0, total - 1, startF + (px * countF) / w);
                    const int f1 = juce::jlimit (f0 + 1, total, startF + ((px + 1) * countF) / w);
                    float mn = 1.0f, mx = -1.0f;
                    const int step = juce::jmax (1, (f1 - f0) / 24);
                    for (int f = f0; f < f1; f += step)
                    {
                        const float v = ch[static_cast<size_t> (f)];
                        if (v < mn) mn = v;
                        if (v > mx) mx = v;
                    }
                    const float y0 = juce::jlimit (static_cast<float> (chRect.getY()), static_cast<float> (chRect.getBottom()), midY - mx * halfH);
                    const float y1 = juce::jlimit (static_cast<float> (chRect.getY()), static_cast<float> (chRect.getBottom()), midY - mn * halfH);
                    g.drawVerticalLine (chRect.getX() + px, y0, juce::jmax (y0 + 1.0f, y1));
                }
            }
        };

        if (buffer.isStereo())
        {
            const int half = waveArea.getHeight() / 2;
            paintChannel (buffer.left,  waveArea.withHeight (half - 1), channelMask == ChannelEditMask::RightOnly);
            g.setColour (palette::platinumFace);
            g.drawHorizontalLine (waveArea.getY() + half, static_cast<float> (waveArea.getX()), static_cast<float> (waveArea.getRight()));
            paintChannel (buffer.right, waveArea.withTrimmedTop (half + 1), channelMask == ChannelEditMask::LeftOnly);
        }
        else
        {
            paintChannel (buffer.left, waveArea, false);
        }

        // Red Start & End Markers + Blue Loop Start & End Markers (Manual p. 47)
        auto drawMarker = [&] (int frame, juce::Colour col, bool topHandle)
        {
            if (frame < startF || frame > startF + countF) return;
            const float x = frameToX (frame, waveArea, startF, countF);
            g.setColour (col);
            g.drawVerticalLine (static_cast<int> (x), static_cast<float> (waveArea.getY()), static_cast<float> (waveArea.getBottom()));
            const float cy = topHandle ? static_cast<float> (waveArea.getY() + 5) : static_cast<float> (waveArea.getBottom() - 5);
            g.fillEllipse (x - 3.5f, cy - 3.5f, 7.0f, 7.0f);
        };

        drawMarker (buffer.playFrom, palette::markerRed, true);
        drawMarker (buffer.playTo > 0 ? buffer.playTo : buffer.numFrames(), palette::markerRed, true);
        if (buffer.loops)
        {
            drawMarker (buffer.loopFrom, palette::markerBlue, false);
            drawMarker (buffer.loopTo,   palette::markerBlue, false);
        }

        // Dotted Overview Viewport Box (Manual p. 47)
        if (isOverview && viewFrameCount < buffer.numFrames())
        {
            const float vx0 = frameToX (viewStartFrame, waveArea, 0, buffer.numFrames());
            const float vx1 = frameToX (viewStartFrame + viewFrameCount, waveArea, 0, buffer.numFrames());
            g.setColour (juce::Colours::white);
            const float dash[2] = { 3.0f, 3.0f };
            g.drawDashedLine ({ vx0, static_cast<float> (waveArea.getY() + 1), vx1, static_cast<float> (waveArea.getY() + 1) }, dash, 2, 1.0f);
            g.drawDashedLine ({ vx0, static_cast<float> (waveArea.getBottom() - 1), vx1, static_cast<float> (waveArea.getBottom() - 1) }, dash, 2, 1.0f);
            g.drawDashedLine ({ vx0, static_cast<float> (waveArea.getY()), vx0, static_cast<float> (waveArea.getBottom()) }, dash, 2, 1.0f);
            g.drawDashedLine ({ vx1, static_cast<float> (waveArea.getY()), vx1, static_cast<float> (waveArea.getBottom()) }, dash, 2, 1.0f);
        }

        // Live Playback Head
        if (isPlaying())
        {
            const int ph = static_cast<int> (playHead.load (std::memory_order_relaxed));
            if (ph >= startF && ph <= startF + countF)
            {
                g.setColour (juce::Colours::white);
                g.drawVerticalLine (static_cast<int> (frameToX (ph, waveArea, startF, countF)),
                                    static_cast<float> (waveArea.getY()), static_cast<float> (waveArea.getBottom()));
            }
        }

        g.setColour (palette::borderBlack);
        g.drawRect (area, 1);
    }

    void AudioEditorContent::paint (juce::Graphics& g)
    {
        drawSpeckledPanel (g, getLocalBounds(), false);

        const auto hb = headerBarRect();
        g.setColour (juce::Colours::white);
        g.setFont (uiFont (10.5f, true));
        const juce::String info = buffer.name + "  (" + juce::String (buffer.rate) + " Hz | "
                                + (buffer.isStereo() ? "Stereo" : "Mono") + " | "
                                + juce::String (buffer.numFrames()) + " pts)";
        g.drawText (info, hb.getX() + 280, hb.getY(), hb.getWidth() - 284, 20, juce::Justification::centredRight, true);

        drawWaveform (g, overviewRect(), 0, juce::jmax (1, buffer.numFrames()), true);
        drawWaveform (g, editAreaRect(), viewStartFrame, juce::jmax (1, viewFrameCount), false);
    }

    void AudioEditorContent::mouseMove (const juce::MouseEvent& e)
    {
        const auto ea = editAreaRect();
        if (ea.contains (e.getPosition()))
        {
            cursorFrame = xToFrame (e.position.x, ea, viewStartFrame, viewFrameCount);
            if (onInfoChanged != nullptr) onInfoChanged();
        }
    }

    void AudioEditorContent::mouseDown (const juce::MouseEvent& e)
    {
        grabKeyboardFocus();
        const auto ov = overviewRect();
        const auto ea = editAreaRect();

        // Modifier shortcuts matching Manual pp. 49-50 (Cmd=Arrow/Select toggle, Opt=Zoom, Ctrl=Speaker)
        WaveTool effTool = currentTool;
        if (e.mods.isCtrlDown())     effTool = WaveTool::Speaker;
        else if (e.mods.isAltDown()) effTool = WaveTool::Zoom;
        else if (e.mods.isCommandDown())
            effTool = (currentTool == WaveTool::Arrow) ? WaveTool::Selection : WaveTool::Arrow;

        if (ov.contains (e.getPosition()))
        {
            dragKind = DragViewport;
            const int clickedF = xToFrame (e.position.x, ov, 0, juce::jmax (1, buffer.numFrames()));
            viewStartFrame = juce::jlimit (0, juce::jmax (0, buffer.numFrames() - viewFrameCount), clickedF - viewFrameCount / 2);
            repaint();
            return;
        }

        if (! ea.contains (e.getPosition()))
            return;

        const int f = xToFrame (e.position.x, ea, viewStartFrame, viewFrameCount);
        cursorFrame = f;

        if (effTool == WaveTool::DragSend)
        {
            pushToSamplerMemory();
            return;
        }
        if (effTool == WaveTool::Speaker)
        {
            dragKind = DragSpeaker;
            startPlaybackFrom (f);
            return;
        }
        if (effTool == WaveTool::Zoom)
        {
            zoomHorizontal (e.mods.isShiftDown() ? 1.8f : 0.55f);
            return;
        }
        if (effTool == WaveTool::Pencil)
        {
            pushUndo();
            dragKind = DragPencil;
            lastPencilFrame = -1;
            mouseDrag (e);
            return;
        }
        if (effTool == WaveTool::Arrow)
        {
            const float xStart = frameToX (buffer.playFrom, ea, viewStartFrame, viewFrameCount);
            const float xEnd   = frameToX (buffer.playTo > 0 ? buffer.playTo : buffer.numFrames(), ea, viewStartFrame, viewFrameCount);
            const float xLpSt  = frameToX (buffer.loopFrom, ea, viewStartFrame, viewFrameCount);
            const float xLpEnd = frameToX (buffer.loopTo, ea, viewStartFrame, viewFrameCount);

            if (buffer.loops && std::abs (e.position.x - xLpSt) < 9.0f)       dragKind = DragLoopStart;
            else if (buffer.loops && std::abs (e.position.x - xLpEnd) < 9.0f) dragKind = DragLoopEnd;
            else if (std::abs (e.position.x - xStart) < 9.0f)                 dragKind = DragStartMarker;
            else if (std::abs (e.position.x - xEnd) < 9.0f)                   dragKind = DragEndMarker;
            return;
        }

        // Default: Selection I-Beam Tool (Manual p. 11 & p. 49)
        dragKind = DragSelect;
        if (e.mods.isShiftDown() && hasSelection())
        {
            dragAnchorFrame = (std::abs (f - selStart) < std::abs (f - selEnd)) ? selEnd : selStart;
            selStart = juce::jmin (dragAnchorFrame, f);
            selEnd   = juce::jmax (dragAnchorFrame, f);
        }
        else
        {
            dragAnchorFrame = f;
            selStart = f;
            selEnd   = f;
        }
        if (onInfoChanged != nullptr) onInfoChanged();
        repaint();
    }

    void AudioEditorContent::mouseDrag (const juce::MouseEvent& e)
    {
        const auto ov = overviewRect();
        const auto ea = editAreaRect();

        if (dragKind == DragViewport)
        {
            const int clickedF = xToFrame (e.position.x, ov, 0, juce::jmax (1, buffer.numFrames()));
            viewStartFrame = juce::jlimit (0, juce::jmax (0, buffer.numFrames() - viewFrameCount), clickedF - viewFrameCount / 2);
            repaint();
            return;
        }

        const int f = xToFrame (e.position.x, ea, viewStartFrame, viewFrameCount);
        cursorFrame = f;

        switch (dragKind)
        {
            case DragStartMarker:
                buffer.playFrom = juce::jlimit (0, juce::jmax (0, buffer.playTo - 4), f);
                break;
            case DragEndMarker:
                buffer.playTo = juce::jlimit (buffer.playFrom + 4, buffer.numFrames(), f);
                break;
            case DragLoopStart:
                buffer.loopFrom = juce::jlimit (0, juce::jmax (0, buffer.loopTo - 4), f);
                break;
            case DragLoopEnd:
                buffer.loopTo = juce::jlimit (buffer.loopFrom + 4, buffer.numFrames(), f);
                break;
            case DragSelect:
                selStart = juce::jmin (dragAnchorFrame, f);
                selEnd   = juce::jmax (dragAnchorFrame, f);
                break;
            case DragPencil:
            {
                const int rulerH = showRuler ? 16 : 0;
                const auto wa = ea.withTrimmedTop (rulerH);
                const bool editRight = buffer.isStereo() && (e.y > wa.getCentreY());
                auto& ch = editRight ? buffer.right : buffer.left;
                const auto lane = buffer.isStereo()
                                    ? (editRight ? wa.withTrimmedTop (wa.getHeight() / 2) : wa.withHeight (wa.getHeight() / 2))
                                    : wa;
                const float val = juce::jlimit (-1.0f, 1.0f,
                    (static_cast<float> (lane.getCentreY()) - e.position.y) / (static_cast<float> (lane.getHeight()) * 0.46f * verticalGain));
                const int idx = juce::jlimit (0, static_cast<int> (ch.size()) - 1, f);
                if (lastPencilFrame >= 0 && lastPencilFrame != idx)
                {
                    const int a = juce::jmin (lastPencilFrame, idx);
                    const int b = juce::jmax (lastPencilFrame, idx);
                    const float v0 = ch[static_cast<size_t> (lastPencilFrame)];
                    for (int k = a; k <= b; ++k)
                    {
                        const float t = static_cast<float> (k - lastPencilFrame) / static_cast<float> (idx - lastPencilFrame);
                        ch[static_cast<size_t> (k)] = v0 + t * (val - v0);
                    }
                }
                else
                {
                    ch[static_cast<size_t> (idx)] = val;
                }
                lastPencilFrame = idx;
                break;
            }
            default:
                break;
        }
        if (onInfoChanged != nullptr) onInfoChanged();
        repaint();
    }

    void AudioEditorContent::mouseUp (const juce::MouseEvent&)
    {
        if (dragKind == DragSpeaker)
            stopPlayback();
        dragKind = DragIdle;
        lastPencilFrame = -1;
    }

    // =========================================================================
    // AudioToolBarContent (Floating 2x7 Tool Bar, Manual pp. 49-50)
    // =========================================================================

    AudioToolBarContent::AudioToolBarContent (AudioEditorContent& ed) : editor (ed)
    {
        static const char* labels[14] = {
            "Arr", "I-Sel",
            "Zoom", "Spkr",
            "Send", "Pen",
            "Play", "Fit",
            "V+",   "V-",
            "H+",   "H-",
            "Rule", "Loop"
        };
        static const char* tips[14] = {
            "Arrow Tool (drag Red Start/End & Blue Loop markers)",
            "Selection Tool (drag to highlight range for DSP)",
            "Zoom Tool (click to zoom in, Shift-click to zoom out)",
            "Speaker Tool (click & hold anywhere on waveform to audition)",
            "Drag / Send Tool (send edited waveform to Sampler Memory)",
            "Pencil Tool (draw sample points directly)",
            "Play / Stop (Spacebar)",
            "Fit selection or full waveform to window",
            "Vertical Zoom Enlarge", "Vertical Zoom Shrink",
            "Horizontal Zoom Enlarge", "Horizontal Zoom Shrink",
            "Ruler Switch (show/hide ruler)",
            "Loop Switch (enable/disable blue loop markers)"
        };

        for (int i = 0; i < 14; ++i)
        {
            auto* b = btns.add (new juce::TextButton (labels[i]));
            b->setTooltip (tips[i]);
            if (i < 6)
                b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xffb8c4de)); // MESA II blue tool tint (Manual p. 49)
            addAndMakeVisible (b);
            b->onClick = [this, i]
            {
                switch (i)
                {
                    case 0: editor.setTool (WaveTool::Arrow); break;
                    case 1: editor.setTool (WaveTool::Selection); break;
                    case 2: editor.setTool (WaveTool::Zoom); break;
                    case 3: editor.setTool (WaveTool::Speaker); break;
                    case 4: editor.pushToSamplerMemory(); break;
                    case 5: editor.setTool (WaveTool::Pencil); break;
                    case 6: editor.togglePlayback(); break;
                    case 7: editor.zoomToFit(); break;
                    case 8: editor.zoomVertical (1.35f); break;
                    case 9: editor.zoomVertical (1.0f / 1.35f); break;
                    case 10: editor.zoomHorizontal (0.6f); break;
                    case 11: editor.zoomHorizontal (1.65f); break;
                    case 12: editor.setRulerVisible (! editor.isRulerVisible()); break;
                    case 13: editor.toggleLoopEnabled(); break;
                    default: break;
                }
                refreshState();
            };
        }
        setSize (92, 186);
        refreshState();
    }

    void AudioToolBarContent::refreshState()
    {
        if (btns.size() < 14) return;
        const int activeTool = static_cast<int> (editor.getTool());
        for (int i = 0; i < 6; ++i)
            btns[i]->setToggleState (i == activeTool, juce::dontSendNotification);
        btns[12]->setToggleState (editor.isRulerVisible(), juce::dontSendNotification);
        btns[13]->setToggleState (editor.isLoopEnabled(), juce::dontSendNotification);
    }

    void AudioToolBarContent::paint (juce::Graphics& g)
    {
        drawSpeckledPanel (g, getLocalBounds(), false);
    }

    void AudioToolBarContent::resized()
    {
        const int bw = (getWidth() - 10) / 2;
        const int bh = (getHeight() - 10) / 7;
        for (int i = 0; i < btns.size(); ++i)
            btns[i]->setBounds (4 + (i % 2) * (bw + 2), 4 + (i / 2) * bh, bw, bh - 2);
    }

    // =========================================================================
    // AudioInfoBarContent (Floating Info Bar, Manual p. 51)
    // =========================================================================

    AudioInfoBarContent::AudioInfoBarContent (AudioEditorContent& ed) : editor (ed)
    {
        for (int i = 0; i < 11; ++i)
        {
            auto* f = fields.add (new juce::Label());
            f->setFont (uiFont (10.0f, i == 0));
            f->setJustificationType (i == 0 ? juce::Justification::centred : juce::Justification::centredLeft);
            const bool editable = (i != 3 && i != 10); // Length & Cursor are read-only
            f->setEditable (editable, editable, false);
            if (editable)
                f->setColour (juce::Label::backgroundColourId, juce::Colours::white);
            addAndMakeVisible (f);
            f->onTextChange = [this] { commitEdits(); };
        }
        setSize (150, 226);
        refreshFromEditor();
    }

    void AudioInfoBarContent::refreshFromEditor()
    {
        if (fields.size() < 11) return;
        updating = true;
        const auto& b = editor.getBuffer();
        fields[0]->setText (b.name, juce::dontSendNotification);
        fields[1]->setText (juce::String (b.rate), juce::dontSendNotification);
        fields[2]->setText (juce::String (static_cast<int> (std::lround (b.rootPitch))), juce::dontSendNotification);
        fields[3]->setText (juce::String (b.numFrames()), juce::dontSendNotification);
        fields[4]->setText (juce::String (b.playFrom), juce::dontSendNotification);
        fields[5]->setText (juce::String (b.playTo > 0 ? b.playTo : b.numFrames()), juce::dontSendNotification);
        fields[6]->setText (juce::String (b.loopFrom), juce::dontSendNotification);
        fields[7]->setText (juce::String (b.loopTo), juce::dontSendNotification);
        fields[8]->setText (juce::String (editor.getSelectionStart()), juce::dontSendNotification);
        fields[9]->setText (juce::String (editor.getSelectionEnd()), juce::dontSendNotification);
        fields[10]->setText (juce::String (editor.getCursorFrame()), juce::dontSendNotification);
        updating = false;
        repaint();
    }

    void AudioInfoBarContent::commitEdits()
    {
        if (updating || fields.size() < 11) return;
        editor.setSampleMetadata (
            fields[0]->getText(),
            fields[1]->getText().getIntValue(),
            fields[2]->getText().getIntValue(),
            fields[4]->getText().getIntValue(),
            fields[5]->getText().getIntValue(),
            fields[6]->getText().getIntValue(),
            fields[7]->getText().getIntValue(),
            fields[8]->getText().getIntValue(),
            fields[9]->getText().getIntValue());
    }

    void AudioInfoBarContent::paint (juce::Graphics& g)
    {
        drawSpeckledPanel (g, getLocalBounds(), false);
        static const char* names[11] = {
            "", "Rate :", "Note :", "Length :", "Start :", "End :", "Lp st :", "Lp end :", "Sel st :", "Sel end :", "Cursor :"
        };
        g.setColour (juce::Colours::black);
        g.setFont (uiFont (9.5f, true));
        for (int i = 1; i < 11 && i < fields.size(); ++i)
        {
            const auto r = fields[i]->getBounds();
            g.drawText (names[i], 4, r.getY(), 54, r.getHeight(), juce::Justification::centredRight);
            drawRecessedBox (g, r, (i == 3 || i == 10) ? palette::readoutBg : juce::Colours::white);
        }
        if (! fields.isEmpty())
            drawRecessedBox (g, fields[0]->getBounds(), juce::Colours::white);
    }

    void AudioInfoBarContent::resized()
    {
        if (fields.size() < 11) return;
        fields[0]->setBounds (6, 6, getWidth() - 12, 18);
        for (int i = 1; i < 11; ++i)
            fields[i]->setBounds (62, 28 + (i - 1) * 19, getWidth() - 68, 17);
    }

    // =========================================================================
    // RecordWindowContent (Manual p. 52)
    // =========================================================================

    RecordWindowContent::RecordWindowContent (MesaClient& c) : client (c)
    {
        client.addListener (this);
        for (auto* b : { &rate44Btn, &rate22Btn, &monoBtn, &stereoBtn, &resampleBtn, &recBtn, &stopBtn })
            addAndMakeVisible (b);

        rate44Btn.setToggleState (true, juce::dontSendNotification);
        stereoBtn.setToggleState (true, juce::dontSendNotification);
        resampleBtn.setClickingTogglesState (true);
        resampleBtn.setToggleState (true, juce::dontSendNotification);

        rate44Btn.onClick = [this] { chosenRate = 44100; rate44Btn.setToggleState (true, juce::dontSendNotification); rate22Btn.setToggleState (false, juce::dontSendNotification); };
        rate22Btn.onClick = [this] { chosenRate = 22050; rate44Btn.setToggleState (false, juce::dontSendNotification); rate22Btn.setToggleState (true, juce::dontSendNotification); };
        monoBtn.onClick   = [this] { chosenStereo = false; monoBtn.setToggleState (true, juce::dontSendNotification); stereoBtn.setToggleState (false, juce::dontSendNotification); };
        stereoBtn.onClick = [this] { chosenStereo = true;  monoBtn.setToggleState (false, juce::dontSendNotification); stereoBtn.setToggleState (true, juce::dontSendNotification); };

        addAndMakeVisible (secsBox);
        secsBox.setText ("4.0");
        addAndMakeVisible (nameBox);
        nameBox.setText ("NEW SAMPLE");

        recBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xffd9463c));
        recBtn.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
        recBtn.onClick = [this]
        {
            const double secs = juce::jlimit (0.25, 60.0, secsBox.getText().getDoubleValue());
            client.armSamplerRecording (chosenRate, chosenStereo, secs, resampleBtn.getToggleState());
        };
        stopBtn.onClick = [this] { client.stopSamplerRecording(); };

        setSize (360, 154);
    }

    RecordWindowContent::~RecordWindowContent()
    {
        client.removeListener (this);
    }

    void RecordWindowContent::mesaStateChanged()
    {
        const bool isRec = (client.getSnapshot().recordState == 1 || client.getSnapshot().recordState == 2);
        if (wasRecording && ! isRec && onRecordingFinished != nullptr)
            onRecordingFinished();
        wasRecording = isRec;
        repaint();
    }

    void RecordWindowContent::paint (juce::Graphics& g)
    {
        const auto b = getLocalBounds();
        drawSpeckledPanel (g, b, false);

        g.setColour (juce::Colours::black);
        g.setFont (uiFont (10.0f, true));
        g.drawText ("Secs :", 196, 12, 42, 18, juce::Justification::centredRight);
        g.drawText ("Name :", 196, 36, 42, 18, juce::Justification::centredRight);

        // Progress / level meter strip (Manual p. 52)
        const juce::Rectangle<int> meter (12, 120, b.getWidth() - 24, 18);
        drawRecessedBox (g, meter, juce::Colour (0xff2b2d30));
        const double prog = client.getSnapshot().recordProgress;
        const int fillW = static_cast<int> (std::lround (prog * (meter.getWidth() - 4)));
        if (fillW > 0)
        {
            g.setColour (client.getSnapshot().recordState == 2 ? palette::knobRed : palette::knobGreen);
            g.fillRect (meter.getX() + 2, meter.getY() + 2, fillW, meter.getHeight() - 4);
        }
        for (int tx = meter.getX() + 16; tx < meter.getRight() - 4; tx += 16)
        {
            g.setColour (juce::Colours::white.withAlpha (0.35f));
            g.drawVerticalLine (tx, static_cast<float> (meter.getY() + 3), static_cast<float> (meter.getBottom() - 3));
        }
    }

    void RecordWindowContent::resized()
    {
        rate44Btn.setBounds (12, 12, 82, 20);
        rate22Btn.setBounds (12, 36, 82, 20);
        monoBtn.setBounds   (102, 12, 76, 20);
        stereoBtn.setBounds (102, 36, 76, 20);
        resampleBtn.setBounds (12, 62, 166, 20);

        secsBox.setBounds (242, 12, 104, 20);
        nameBox.setBounds (242, 36, 104, 20);

        recBtn.setBounds  (196, 88, 72, 22);
        stopBtn.setBounds (274, 88, 72, 22);
    }

    // =========================================================================
    // MidiKeyboardContent (Cmd+K, Manual p. 53)
    // =========================================================================

    MidiKeyboardContent::MidiKeyboardContent (MesaClient& c) : client (c)
    {
        for (int ch = 1; ch <= 16; ++ch)
        {
            auto* b = chanBtns.add (new juce::TextButton (juce::String (ch)));
            b->setToggleState (ch == 1, juce::dontSendNotification);
            addAndMakeVisible (b);
            b->onClick = [this, ch]
            {
                midiChannel = ch;
                for (int i = 0; i < chanBtns.size(); ++i)
                    chanBtns[i]->setToggleState ((i + 1) == midiChannel, juce::dontSendNotification);
            };
        }

        addAndMakeVisible (velBox);
        velBox.setText ("100", juce::dontSendNotification);
        velBox.setFont (uiFont (10.5f, true));
        velBox.setJustificationType (juce::Justification::centred);
        velBox.setEditable (true, true, false);
        velBox.setColour (juce::Label::backgroundColourId, juce::Colours::white);
        velBox.onTextChange = [this]
        {
            velocity = juce::jlimit (1, 127, velBox.getText().getIntValue());
            velBox.setText (juce::String (velocity), juce::dontSendNotification);
        };

        addAndMakeVisible (panicBtn);
        panicBtn.onClick = [this] { client.sendAllNotesOff (midiChannel); };

        addAndMakeVisible (sustainBtn);
        sustainBtn.setClickingTogglesState (true);
        sustainBtn.onClick = [this]
        {
            client.sendControlChange (midiChannel, 64, sustainBtn.getToggleState() ? 127 : 0);
        };

        addAndMakeVisible (randBtn);
        randBtn.onStateChange = [this]
        {
            if (randBtn.isDown() && heldNote < 0)
            {
                static std::mt19937 rng (481000u);
                std::uniform_int_distribution<int> dist (FirstKey, LastKey);
                heldNote = dist (rng);
                client.sendNoteOn (midiChannel, heldNote, velocity);
                repaint();
            }
            else if (! randBtn.isDown() && heldNote >= 0)
            {
                client.sendNoteOff (midiChannel, heldNote);
                heldNote = -1;
                repaint();
            }
        };

        setSize (470, 148);
    }

    MidiKeyboardContent::~MidiKeyboardContent()
    {
        if (heldNote >= 0)
            client.sendNoteOff (midiChannel, heldNote);
    }

    juce::Rectangle<int> MidiKeyboardContent::keysArea() const
    {
        return { 10, 8, getWidth() - 20, 56 };
    }

    int MidiKeyboardContent::noteAtPoint (juce::Point<int> pt) const
    {
        const auto ka = keysArea();
        if (! ka.contains (pt)) return -1;

        static const int whiteSemis[7] = { 0, 2, 4, 5, 7, 9, 11 };
        const int totalWhites = 36; // 5 octaves C1..C6
        const float ww = static_cast<float> (ka.getWidth()) / static_cast<float> (totalWhites);

        // Check black keys first (top 60% of keyboard height)
        if (pt.y < ka.getY() + (ka.getHeight() * 60) / 100)
        {
            int wIdx = 0;
            for (int n = FirstKey; n <= LastKey; ++n)
            {
                const int pc = n % 12;
                const bool black = (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10);
                if (! black)
                {
                    ++wIdx;
                }
                else
                {
                    const float bx = static_cast<float> (ka.getX()) + static_cast<float> (wIdx) * ww - ww * 0.32f;
                    const juce::Rectangle<float> br (bx, static_cast<float> (ka.getY()), ww * 0.64f, static_cast<float> (ka.getHeight()) * 0.60f);
                    if (br.contains (pt.toFloat()))
                        return n;
                }
            }
        }

        const int wClicked = juce::jlimit (0, totalWhites - 1, static_cast<int> ((static_cast<float> (pt.x - ka.getX())) / ww));
        const int oct = wClicked / 7;
        const int deg = wClicked % 7;
        return juce::jlimit (FirstKey, LastKey, FirstKey + oct * 12 + whiteSemis[deg]);
    }

    void MidiKeyboardContent::paint (juce::Graphics& g)
    {
        drawSpeckledPanel (g, getLocalBounds(), false);

        const auto ka = keysArea();
        g.setColour (juce::Colours::white);
        g.fillRect (ka);

        const int totalWhites = 36;
        const float ww = static_cast<float> (ka.getWidth()) / static_cast<float> (totalWhites);

        // White keys
        int wIdx = 0;
        for (int n = FirstKey; n <= LastKey; ++n)
        {
            const int pc = n % 12;
            if (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10) continue;
            const float x = static_cast<float> (ka.getX()) + static_cast<float> (wIdx) * ww;
            const juce::Rectangle<float> kr (x, static_cast<float> (ka.getY()), ww, static_cast<float> (ka.getHeight()));
            if (n == heldNote)
            {
                g.setColour (palette::knobCyan);
                g.fillRect (kr);
            }
            g.setColour (palette::borderBlack);
            g.drawRect (kr, 1.0f);

            if (pc == 0)
            {
                g.setColour (juce::Colours::black);
                g.setFont (uiFont (9.5f, false));
                g.drawText ("C" + juce::String ((n / 12) - 2), static_cast<int> (x), ka.getBottom() + 1, static_cast<int> (ww * 2.2f), 13, juce::Justification::centredLeft);
            }
            ++wIdx;
        }

        // Black keys
        wIdx = 0;
        for (int n = FirstKey; n <= LastKey; ++n)
        {
            const int pc = n % 12;
            if (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10)
            {
                const float bx = static_cast<float> (ka.getX()) + static_cast<float> (wIdx) * ww - ww * 0.32f;
                const juce::Rectangle<float> br (bx, static_cast<float> (ka.getY()), ww * 0.64f, static_cast<float> (ka.getHeight()) * 0.60f);
                g.setColour (n == heldNote ? palette::knobOrange : juce::Colours::black);
                g.fillRect (br);
                g.setColour (palette::borderBlack);
                g.drawRect (br, 1.0f);
            }
            else
            {
                ++wIdx;
            }
        }

        g.setColour (juce::Colours::black);
        g.setFont (uiFont (10.0f, true));
        g.drawText ("Velocity", velBox.getRight() + 4, velBox.getY(), 58, 18, juce::Justification::centredLeft);
        drawRecessedBox (g, velBox.getBounds(), juce::Colours::white);
    }

    void MidiKeyboardContent::resized()
    {
        for (int i = 0; i < 16 && i < chanBtns.size(); ++i)
        {
            const int row = i / 8;
            const int col = i % 8;
            chanBtns[i]->setBounds (10 + col * 30, 80 + row * 20, 28, 18);
        }
        velBox.setBounds (262, 80, 42, 18);
        panicBtn.setBounds (10, 122, 122, 19);
        sustainBtn.setBounds (144, 122, 82, 19);
        randBtn.setBounds (262, 122, 72, 19);
    }

    void MidiKeyboardContent::mouseDown (const juce::MouseEvent& e)
    {
        const int n = noteAtPoint (e.getPosition());
        if (n >= 0)
        {
            heldNote = n;
            client.sendNoteOn (midiChannel, heldNote, velocity);
            repaint();
        }
    }

    void MidiKeyboardContent::mouseDrag (const juce::MouseEvent& e)
    {
        const int n = noteAtPoint (e.getPosition());
        if (n >= 0 && n != heldNote)
        {
            if (heldNote >= 0) client.sendNoteOff (midiChannel, heldNote);
            heldNote = n;
            client.sendNoteOn (midiChannel, heldNote, velocity);
            repaint();
        }
    }

    void MidiKeyboardContent::mouseUp (const juce::MouseEvent&)
    {
        if (heldNote >= 0)
        {
            client.sendNoteOff (midiChannel, heldNote);
            heldNote = -1;
            repaint();
        }
    }
}
