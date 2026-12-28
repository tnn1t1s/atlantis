#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include "MesaClient.h"

namespace mesa::modern
{
    namespace colour
    {
        const juce::Colour bg      { 0xff101418 };
        const juce::Colour panel   { 0xff171d23 };
        const juce::Colour line    { 0xff2a333c };
        const juce::Colour text    { 0xffe8edf0 };
        const juce::Colour dim     { 0xff8b98a3 };
        const juce::Colour wave    { 0xff6fc3df };
        const juce::Colour accent  { 0xfff0a94a };
        const juce::Colour good    { 0xff7ad08f };
    }

    struct Look : public juce::LookAndFeel_V4
    {
        Look()
        {
            setColour (juce::TextButton::buttonColourId,   colour::panel);
            setColour (juce::TextButton::buttonOnColourId, colour::accent);
            setColour (juce::TextButton::textColourOffId,  colour::text);
            setColour (juce::TextButton::textColourOnId,   colour::bg);
            setColour (juce::ComboBox::backgroundColourId, colour::panel);
            setColour (juce::ComboBox::textColourId,       colour::text);
            setColour (juce::ComboBox::outlineColourId,    colour::line);
            setColour (juce::PopupMenu::backgroundColourId, colour::panel);
            setColour (juce::PopupMenu::textColourId,      colour::text);
            setColour (juce::Slider::trackColourId,        colour::accent);
            setColour (juce::Slider::backgroundColourId,   colour::line);
            setColour (juce::Slider::thumbColourId,        colour::text);
            setColour (juce::Slider::textBoxTextColourId,  colour::text);
            setColour (juce::Slider::textBoxOutlineColourId, colour::line);
            setColour (juce::Label::textColourId,          colour::text);
        }
    };

    struct Loop
    {
        int  from = 0, to = 0;
        bool on = false, alternating = false;
        bool operator== (const Loop& o) const { return from == o.from && to == o.to && on == o.on && alternating == o.alternating; }
    };

    /** The whole sample with its loop; drag either edge. */
    class Overview : public juce::Component
    {
    public:
        const std::vector<float>* audio = nullptr;
        Loop loop;
        std::function<void (bool isStart, int frame)> onDrag;   // while dragging
        std::function<void()> onDragEnd;

        void paint (juce::Graphics& g) override
        {
            g.setColour (colour::panel);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
            if (audio == nullptr || audio->empty())
            {
                g.setColour (colour::dim);
                g.drawText ("No sample", getLocalBounds(), juce::Justification::centred);
                return;
            }
            const int n = static_cast<int> (audio->size());
            const float mid = getHeight() * 0.5f, amp = getHeight() * 0.44f;
            if (loop.on)
            {
                g.setColour (colour::accent.withAlpha (0.10f));
                g.fillRect (juce::Rectangle<float> (x (loop.from), 0.0f, x (loop.to) - x (loop.from), static_cast<float> (getHeight())));
            }
            g.setColour (colour::wave);
            for (int px = 0; px < getWidth(); ++px)
            {
                const int a = static_cast<int> (static_cast<juce::int64> (px) * n / getWidth());
                const int b = juce::jmax (a + 1, static_cast<int> (static_cast<juce::int64> (px + 1) * n / getWidth()));
                float lo = 0.0f, hi = 0.0f;
                for (int i = a; i < juce::jmin (b, n); ++i) { lo = juce::jmin (lo, (*audio)[static_cast<size_t> (i)]); hi = juce::jmax (hi, (*audio)[static_cast<size_t> (i)]); }
                g.drawVerticalLine (px, mid - hi * amp, mid - lo * amp + 1.0f);
            }
            if (loop.on)
            {
                g.setColour (colour::accent);
                g.fillRect (x (loop.from) - 1.0f, 0.0f, 2.0f, static_cast<float> (getHeight()));
                g.fillRect (x (loop.to) - 1.0f, 0.0f, 2.0f, static_cast<float> (getHeight()));
                g.setFont (juce::Font (juce::FontOptions (12.0f)));
                g.drawText ("start", juce::Rectangle<float> (x (loop.from) + 4, 4, 40, 14), juce::Justification::left);
                g.drawText ("end", juce::Rectangle<float> (x (loop.to) - 44, 4, 40, 14), juce::Justification::right);
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            dragStart = std::abs (e.position.x - x (loop.from)) < std::abs (e.position.x - x (loop.to));
            mouseDrag (e);
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (audio == nullptr || audio->empty() || ! loop.on || onDrag == nullptr) return;
            onDrag (dragStart, juce::jlimit (0, static_cast<int> (audio->size()),
                                             static_cast<int> (e.position.x / static_cast<float> (getWidth()) * static_cast<float> (audio->size()))));
        }
        void mouseUp (const juce::MouseEvent&) override { if (onDragEnd != nullptr) onDragEnd(); }

    private:
        bool dragStart = true;
        float x (int frame) const
        {
            return audio == nullptr || audio->empty() ? 0.0f
                 : static_cast<float> (frame) * static_cast<float> (getWidth()) / static_cast<float> (audio->size());
        }
    };

    /** What the ear hears at the wrap: the last samples of the loop, then the first. */
    class Join : public juce::Component
    {
    public:
        const std::vector<float>* audio = nullptr;
        Loop loop;
        static constexpr int kSide = 600;

        void paint (juce::Graphics& g) override
        {
            g.setColour (colour::panel);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
            if (audio == nullptr || audio->empty() || ! loop.on) return;
            const int n = static_cast<int> (audio->size());
            const float mid = getHeight() * 0.5f, centre = getWidth() * 0.5f;
            float peak = 0.05f;
            auto frameAt = [&] (int k) { return loop.alternating ? (k < 0 ? loop.to + k : loop.to - 1 - k)
                                                                 : (k < 0 ? loop.to + k : loop.from + k); };
            for (int k = -kSide; k < kSide; ++k)
                if (const int f = frameAt (k); f >= 0 && f < n) peak = juce::jmax (peak, std::abs ((*audio)[static_cast<size_t> (f)]));
            g.setColour (colour::line);
            g.drawHorizontalLine (static_cast<int> (mid), 0.0f, static_cast<float> (getWidth()));
            auto trace = [&] (int a, int b, juce::Colour c)
            {
                juce::Path p;
                bool started = false;
                for (int k = a; k < b; ++k)
                {
                    const int f = frameAt (k);
                    if (f < 0 || f >= n) continue;
                    const float px = centre + static_cast<float> (k) / kSide * centre;
                    const float py = mid - (*audio)[static_cast<size_t> (f)] / peak * getHeight() * 0.42f;
                    if (! started) { p.startNewSubPath (px, py); started = true; } else p.lineTo (px, py);
                }
                g.setColour (c);
                g.strokePath (p, juce::PathStrokeType (1.5f));
            };
            trace (-kSide, 1, colour::wave);
            trace (0, kSide, colour::accent);
            g.setColour (colour::text.withAlpha (0.5f));
            g.drawVerticalLine (static_cast<int> (centre), 8.0f, static_cast<float> (getHeight()) - 8.0f);
            g.setColour (colour::dim);
            g.setFont (juce::Font (juce::FontOptions (12.0f)));
            g.drawText ("end of loop", getLocalBounds().reduced (10, 6), juce::Justification::topLeft);
            g.drawText (loop.alternating ? "played backwards" : "start of loop", getLocalBounds().reduced (10, 6), juce::Justification::topRight);
        }
    };

    /** An octave and a half from the F below the root. */
    class Keys : public juce::Component
    {
    public:
        std::function<void (int note, bool down)> onNote;

        void paint (juce::Graphics& g) override
        {
            for (int pass = 0; pass < 2; ++pass)
                for (int note = kLow; note <= kHigh; ++note)
                {
                    if (isBlack (note) != (pass == 1)) continue;
                    const auto r = keyRect (note);
                    g.setColour (note == held ? colour::accent : (pass == 1 ? colour::bg : colour::text));
                    g.fillRoundedRectangle (r.reduced (1.0f), 3.0f);
                    if (pass == 0)
                    {
                        g.setColour (colour::dim);
                        g.setFont (juce::Font (juce::FontOptions (11.0f)));
                        g.drawText (juce::MidiMessage::getMidiNoteName (note, true, true, 3), r.withTrimmedTop (r.getHeight() - 18), juce::Justification::centred);
                    }
                }
        }
        void mouseDown (const juce::MouseEvent& e) override { press (noteAt (e.position)); }
        void mouseDrag (const juce::MouseEvent& e) override { press (noteAt (e.position)); }
        void mouseUp   (const juce::MouseEvent&)   override { press (-1); }

        void press (int note)
        {
            if (note == held) return;
            if (held >= 0 && onNote) onNote (held, false);
            held = note;
            if (held >= 0 && onNote) onNote (held, true);
            repaint();
        }

    private:
        static constexpr int kLow = 53, kHigh = 77;
        int held = -1;
        static bool isBlack (int n) { const int p = n % 12; return p == 1 || p == 3 || p == 6 || p == 8 || p == 10; }
        static int whitesBelow (int note) { int c = 0; for (int i = kLow; i < note; ++i) if (! isBlack (i)) ++c; return c; }
        juce::Rectangle<float> keyRect (int note) const
        {
            const float w = static_cast<float> (getWidth()) / static_cast<float> (whitesBelow (kHigh + 1));
            const float left = static_cast<float> (whitesBelow (note)) * w;
            return isBlack (note) ? juce::Rectangle<float> (left - w * 0.3f, 0, w * 0.6f, getHeight() * 0.6f)
                                  : juce::Rectangle<float> (left, 0, w, static_cast<float> (getHeight()));
        }
        int noteAt (juce::Point<float> p) const
        {
            for (int pass = 1; pass >= 0; --pass)
                for (int note = kLow; note <= kHigh; ++note)
                    if (isBlack (note) == (pass == 1) && keyRect (note).contains (p)) return note;
            return -1;
        }
    };

    /** The default window: Sound and Loop. */
    class ModernView : public juce::Component,
                       private MesaClient::Listener
    {
    public:
        std::function<void()> onClassic;

        explicit ModernView (MesaClient& c) : client (c)
        {
            setLookAndFeel (&look);
            client.addListener (this);

            for (auto* b : { &soundTab, &loopTab })
            {
                b->setClickingTogglesState (true);
                b->setRadioGroupId (1);
                b->onClick = [this] { showTab (loopTab.getToggleState()); };
                addAndMakeVisible (*b);
            }
            soundTab.setToggleState (true, juce::dontSendNotification);

            classic.onClick = [this] { if (onClassic) onClassic(); };
            addAndMakeVisible (classic);

            samplePicker.onChange = [this]
            {
                sampleIndex = samplePicker.getSelectedItemIndex();
                history.clear();
                loadSample();
            };
            addAndMakeVisible (samplePicker);
            addAndMakeVisible (overview);
            addChildComponent (join);
            addAndMakeVisible (keys);
            addAndMakeVisible (hold);
            hold.setClickingTogglesState (true);
            hold.onClick = [this] { keys.press (hold.getToggleState() ? 60 : -1); };
            keys.onNote = [this] (int note, bool down)
            {
                const int ch = juce::jmax (1, client.getSnapshot().midiChannel);
                if (down) client.sendNoteOn (ch, note, 110); else client.sendNoteOff (ch, note);
            };

            cutoff.setRange (0, 99, 1);
            cutoff.setSliderStyle (juce::Slider::LinearHorizontal);
            cutoff.setTextBoxStyle (juce::Slider::TextBoxRight, false, 40, 22);
            cutoff.onValueChange = [this] { client.writeKeygroupParam (7, { static_cast<uint8_t> (cutoff.getValue()) }); };
            addAndMakeVisible (cutoff);
            cutoffLabel.setText ("Filter cutoff", juce::dontSendNotification);
            addAndMakeVisible (cutoffLabel);

            overview.onDrag = [this] (bool isStart, int frame)
            {
                if (! dragging) { history.push_back (loop); dragging = true; }
                auto next = loop;
                const int z = nearestCrossing (frame);
                if (isStart) next.from = juce::jmin (z, next.to - 32); else next.to = juce::jmax (z, next.from + 32);
                preview (next);
            };
            overview.onDragEnd = [this] { if (dragging) { dragging = false; send(); } };

            startBack.onClick = [this] { step (true, -1); };
            startOn.onClick   = [this] { step (true, 1); };
            endBack.onClick   = [this] { step (false, -1); };
            endOn.onClick     = [this] { step (false, 1); };
            mode.addItemList ({ "Loop off", "Forward", "Forward and back" }, 1);
            mode.onChange = [this]
            {
                auto next = loop;
                next.on = mode.getSelectedItemIndex() > 0;
                next.alternating = mode.getSelectedItemIndex() == 2;
                if (next.on && next.to <= next.from) { next.from = 0; next.to = static_cast<int> (buffer.left.size()); }
                change (next);
            };
            find.onClick = [this] { findBetter(); };
            undo.onClick = [this]
            {
                if (history.empty()) return;
                preview (history.back());
                history.pop_back();
                send();
            };
            for (auto* comp : std::initializer_list<juce::Component*> { &startBack, &startOn, &endBack, &endOn, &mode, &find, &undo })
                addChildComponent (comp);

            setSize (1200, 760);
            mesaStateChanged();
        }

        ~ModernView() override
        {
            keys.press (-1);
            client.removeListener (this);
            setLookAndFeel (nullptr);
        }

        void showLoop() { loopTab.setToggleState (true, juce::sendNotificationSync); showTab (true); }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colour::bg);
            auto r = getLocalBounds().reduced (24);
            const auto& snap = client.getSnapshot();
            g.setColour (colour::dim);
            g.setFont (juce::Font (juce::FontOptions (13.0f)));
            const juce::String state = ! snap.connected ? juce::String ("Not connected. Open Atlantis, or choose a sampler in the Sampler menu.")
                                     : juce::String (snap.model == "s1000" ? "S1000" : "S950") + " connected";
            g.drawText (state, r.removeFromBottom (18), juce::Justification::left);

            if (buffer.left.empty()) return;
            const double rate = juce::jmax (1, buffer.rate);
            juce::String info = juce::String (static_cast<int> (buffer.left.size())) + " samples   "
                              + juce::String (rate / 1000.0, 1) + " kHz   root "
                              + juce::MidiMessage::getMidiNoteName (juce::roundToInt (buffer.rootPitch), true, true, 3);
            if (loopTab.getToggleState() && loop.on)
                info = "start " + juce::String (loop.from) + "   end " + juce::String (loop.to) + "   length "
                     + juce::String (loop.to - loop.from) + " samples, " + juce::String ((loop.to - loop.from) * 1000.0 / rate, 1) + " ms";
            g.setColour (colour::text);
            g.setFont (juce::Font (juce::FontOptions (16.0f)));
            g.drawText (info, infoArea, juce::Justification::left);

            if (loopTab.getToggleState() && loop.on)
            {
                const float m = mismatch (loop.from, loop.to);
                g.setColour (m < 0.15f ? colour::good : colour::accent);
                g.drawText (loop.alternating ? juce::String ("Plays forward, then back")
                                             : "Join difference " + juce::String (juce::roundToInt (m * 100.0f)) + "% (lower is smoother)",
                            infoArea, juce::Justification::right);
            }
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (24);
            auto top = r.removeFromTop (34);
            soundTab.setBounds (top.removeFromLeft (100));
            top.removeFromLeft (6);
            loopTab.setBounds (top.removeFromLeft (100));
            top.removeFromLeft (20);
            samplePicker.setBounds (top.removeFromLeft (260));
            classic.setBounds (top.removeFromRight (130));
            r.removeFromBottom (28);
            auto keyRow = r.removeFromBottom (120);
            hold.setBounds (keyRow.removeFromLeft (100).removeFromTop (36));
            keys.setBounds (keyRow.withTrimmedLeft (8));
            r.removeFromBottom (18);
            r.removeFromTop (14);

            const bool isLoop = loopTab.getToggleState();
            overview.setBounds (r.removeFromTop (isLoop ? r.getHeight() * 38 / 100 : r.getHeight() - 90));
            infoArea = r.removeFromTop (34);
            if (isLoop)
            {
                auto controls = r.removeFromBottom (36);
                r.removeFromBottom (10);
                join.setBounds (r);
                auto place = [&] (juce::Component& comp, int w, int gap) { comp.setBounds (controls.removeFromLeft (w)); controls.removeFromLeft (gap); };
                place (startBack, 90, 4); place (startOn, 90, 20); place (endBack, 90, 4); place (endOn, 90, 20);
                place (mode, 180, 20); place (find, 110, 8); place (undo, 80, 0);
            }
            else
            {
                auto row = r.removeFromTop (30);
                cutoffLabel.setBounds (row.removeFromLeft (100));
                cutoff.setBounds (row.removeFromLeft (360));
            }
        }

    private:
        void showTab (bool isLoop)
        {
            join.setVisible (isLoop);
            for (auto* comp : std::initializer_list<juce::Component*> { &startBack, &startOn, &endBack, &endOn, &mode, &find, &undo })
                comp->setVisible (isLoop);
            cutoff.setVisible (! isLoop);
            cutoffLabel.setVisible (! isLoop);
            resized();
            repaint();
        }

        void mesaStateChanged() override
        {
            const auto& snap = client.getSnapshot();
            juce::StringArray names;
            // A sample loaded from a file is named by its path: show the file's name.
            for (const auto& s : snap.samples) names.add (s.name.fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false));
            if (names != shownNames)
            {
                shownNames = names;
                samplePicker.clear (juce::dontSendNotification);
                for (int i = 0; i < names.size(); ++i) samplePicker.addItem (names[i], i + 1);
                sampleIndex = names.isEmpty() ? -1 : juce::jlimit (0, names.size() - 1, sampleIndex);
                samplePicker.setSelectedItemIndex (sampleIndex, juce::dontSendNotification);
                revision = -2;
            }
            if (snap.editRevision != revision && ! dragging)
            {
                revision = snap.editRevision;
                loadSample();
            }
            if (! snap.keygroups.empty() && ! cutoff.isMouseButtonDown())
                cutoff.setValue (snap.keygroups.front().filter, juce::dontSendNotification);
            repaint();
        }

        void loadSample()
        {
            SampleAudioBuffer next;
            if (sampleIndex >= 0 && client.fetchSampleAudio (sampleIndex, next))
                buffer = std::move (next);
            else
                buffer = {};
            loop = { buffer.loopFrom, buffer.loopTo, buffer.loops, buffer.alternates };
            apply();
        }

        void apply()
        {
            overview.audio = &buffer.left;
            join.audio = &buffer.left;
            overview.loop = join.loop = loop;
            mode.setSelectedItemIndex (! loop.on ? 0 : (loop.alternating ? 2 : 1), juce::dontSendNotification);
            overview.repaint();
            join.repaint();
            repaint();
        }

        void preview (const Loop& next) { loop = next; apply(); }
        void send() { if (sampleIndex >= 0) client.setSampleLoop (sampleIndex, loop.from, loop.to, loop.on, loop.alternating); }
        void change (const Loop& next)
        {
            if (next == loop) return;
            history.push_back (loop);
            preview (next);
            send();
        }

        bool rising (int i) const { return buffer.left[static_cast<size_t> (i - 1)] <= 0.0f && buffer.left[static_cast<size_t> (i)] > 0.0f; }

        int crossingFrom (int frame, int dir) const
        {
            const int n = static_cast<int> (buffer.left.size());
            for (int i = frame + dir; i > 0 && i < n; i += dir)
                if (rising (i)) return i;
            return frame;
        }

        int nearestCrossing (int frame) const
        {
            const int n = static_cast<int> (buffer.left.size());
            for (int d = 0; d < n; ++d)
                for (const int i : { frame - d, frame + d })
                    if (i > 0 && i < n && rising (i)) return i;
            return frame;
        }

        void step (bool isStart, int dir)
        {
            if (! loop.on || buffer.left.empty()) return;
            auto next = loop;
            if (isStart) next.from = juce::jmin (crossingFrom (next.from, dir), next.to - 32);
            else         next.to   = juce::jmax (crossingFrom (next.to, dir), next.from + 32);
            change (next);
        }

        /** How unlike the audio after the start is from the audio after the end: 0 is identical. */
        float mismatch (int from, int to) const
        {
            const int n = static_cast<int> (buffer.left.size());
            double diff = 0.0, energy = 1.0e-9;
            for (int k = -256; k < 256; ++k)
            {
                if (from + k < 0 || to + k >= n || to + k < 0) continue;
                const double a = buffer.left[static_cast<size_t> (from + k)], b = buffer.left[static_cast<size_t> (to + k)];
                diff += (a - b) * (a - b);
                energy += a * a + b * b;
            }
            return static_cast<float> (diff / energy);
        }

        /** Rising crossings near both ends, keeping the length within a fifth of what it is now. */
        void findBetter()
        {
            if (! loop.on || buffer.left.empty()) return;
            const int n = static_cast<int> (buffer.left.size()), length = loop.to - loop.from;
            std::vector<int> starts, ends;
            for (int i = 1; i < n; ++i)
            {
                if (! rising (i)) continue;
                if (std::abs (i - loop.from) <= 2000) starts.push_back (i);
                if (std::abs (i - loop.to) <= juce::jmax (2000, length / 5)) ends.push_back (i);
            }
            auto best = loop;
            float bestScore = mismatch (loop.from, loop.to);
            for (const int a : starts)
                for (const int b : ends)
                {
                    if (b - a < juce::jmax (32, length * 4 / 5) || b - a > length * 6 / 5) continue;
                    if (const float s = mismatch (a, b); s < bestScore) { bestScore = s; best.from = a; best.to = b; }
                }
            change (best);
        }

        MesaClient& client;
        Look look;
        juce::TextButton soundTab { "Sound" }, loopTab { "Loop" }, classic { "Classic view" }, hold { "Hold C" };
        juce::TextButton startBack { "< Start" }, startOn { "Start >" }, endBack { "< End" }, endOn { "End >" };
        juce::TextButton find { "Find join" }, undo { "Undo" };
        juce::ComboBox samplePicker, mode;
        juce::Slider cutoff;
        juce::Label cutoffLabel;
        Overview overview;
        Join join;
        Keys keys;
        juce::Rectangle<int> infoArea;
        juce::StringArray shownNames;
        SampleAudioBuffer buffer;
        Loop loop;
        std::vector<Loop> history;
        int sampleIndex = 0, revision = -2;
        bool dragging = false;
    };
}
