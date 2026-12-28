#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

namespace mesa::ui
{
    // Authentic MESA II color palette sampled directly from the Mac Operator's Manual screenshots
    namespace palette
    {
        static const juce::Colour panelBase      { 0xff84868a }; // Brushed/speckled slate-grey metal card
        static const juce::Colour panelDark      { 0xff64666a }; // Window gutter / recessed trough
        static const juce::Colour platinumFace   { 0xffd6d6d6 }; // Classic Mac OS 8 Platinum control face
        static const juce::Colour platinumLight  { 0xfff4f4f4 }; // Top/left bevel highlight
        static const juce::Colour platinumShadow { 0xff86888c }; // Bottom/right bevel shadow
        static const juce::Colour borderBlack    { 0xff18191b }; // Crisp 1px Classic Mac black outline
        static const juce::Colour readoutBg      { 0xffdedfe2 }; // Recessed numeric value box
        static const juce::Colour listBg         { 0xffececec }; // Classic Mac list background
        static const juce::Colour listSelect     { 0xff2b4c7e }; // Selection highlight blue
        static const juce::Colour envCanvasBg    { 0xffecece6 }; // Envelope speckled white canvas
        static const juce::Colour envCurveRed    { 0xffdf3024 }; // Envelope red line & handles
        static const juce::Colour spanBarBlue    { 0xff6b7ea8 }; // Sample Assign & Key Span bar fill
        static const juce::Colour waveBgTeal     { 0xff1a3f45 }; // Audio Editor dark teal canvas
        static const juce::Colour waveYellow     { 0xfff2dc38 }; // Audio Editor bright yellow waveform
        static const juce::Colour waveSelectBg   { 0xff5a54cc }; // Audio Editor inverted selection purple-blue
        static const juce::Colour markerRed      { 0xffe52e24 }; // Audio Editor Start/End trim markers
        static const juce::Colour markerBlue     { 0xff2d8cff }; // Audio Editor Loop Start/End markers

        // Section-coded knob pointer colors (MESA II Manual pp. 22-27)
        static const juce::Colour knobRed        { 0xffff4538 }; // Output & Levels, Temperament
        static const juce::Colour knobCyan       { 0xff4cc8ff }; // MIDI Setup, Tuning & Bend
        static const juce::Colour knobGreen      { 0xff3be078 }; // Filter 1
        static const juce::Colour knobLavender   { 0xffa694ff }; // LFO 1 & LFO 2
        static const juce::Colour knobOrange     { 0xffff9e2c }; // Velocity Zones 1..4
        static const juce::Colour knobGold       { 0xfff6d33b }; // Envelopes 1 & 2, Modulation
    }

    inline juce::Font uiFont (float height = 11.0f, bool bold = false)
    {
        juce::FontOptions opts (height);
        juce::Font f (opts);
        f.setTypefaceName ("Geneva");
        if (bold) f.setBold (true);
        return f;
    }

    inline juce::Font monoFont (float height = 11.0f, bool bold = false)
    {
        juce::FontOptions opts (height);
        juce::Font f (opts);
        f.setTypefaceName ("Monaco");
        if (bold) f.setBold (true);
        return f;
    }

    /// Draw MESA II's signature speckled slate-grey metal card with Classic Mac bevels.
    inline void drawSpeckledPanel (juce::Graphics& g, juce::Rectangle<int> bounds, bool sunken = false)
    {
        if (bounds.isEmpty()) return;
        g.setColour (sunken ? palette::panelDark : palette::panelBase);
        g.fillRect (bounds);

        // Deterministic fine stipple pattern (fast, cached look without allocations)
        g.setColour (juce::Colours::white.withAlpha (0.045f));
        for (int y = bounds.getY() + 2; y < bounds.getBottom() - 2; y += 3)
        {
            const int shift = (y * 7) % 5;
            for (int x = bounds.getX() + 2 + shift; x < bounds.getRight() - 2; x += 5)
                g.fillRect (x, y, 1, 1);
        }
        g.setColour (juce::Colours::black.withAlpha (0.055f));
        for (int y = bounds.getY() + 3; y < bounds.getBottom() - 2; y += 4)
        {
            const int shift = (y * 11) % 6;
            for (int x = bounds.getX() + 1 + shift; x < bounds.getRight() - 2; x += 6)
                g.fillRect (x, y, 1, 1);
        }

        // Outer 1px black frame + inner 3D Platinum bevel
        g.setColour (palette::borderBlack);
        g.drawRect (bounds, 1);
        const auto inner = bounds.reduced (1);
        if (inner.getWidth() > 2 && inner.getHeight() > 2)
        {
            g.setColour (sunken ? juce::Colour (0xff3c3e40) : juce::Colour (0xff9a9ca0));
            g.drawHorizontalLine (inner.getY(), static_cast<float> (inner.getX()), static_cast<float> (inner.getRight() - 1));
            g.drawVerticalLine (inner.getX(), static_cast<float> (inner.getY()), static_cast<float> (inner.getBottom() - 1));

            g.setColour (sunken ? juce::Colour (0xff94969a) : juce::Colour (0xff484a4d));
            g.drawHorizontalLine (inner.getBottom() - 1, static_cast<float> (inner.getX()), static_cast<float> (inner.getRight()));
            g.drawVerticalLine (inner.getRight() - 1, static_cast<float> (inner.getY()), static_cast<float> (inner.getBottom()));
        }
    }

    /// Draw a recessed Classic Mac readout box.
    inline void drawRecessedBox (juce::Graphics& g, juce::Rectangle<int> r, juce::Colour fill = palette::readoutBg)
    {
        g.setColour (fill);
        g.fillRect (r);
        g.setColour (juce::Colour (0xff3b3d40));
        g.drawHorizontalLine (r.getY(), static_cast<float> (r.getX()), static_cast<float> (r.getRight() - 1));
        g.drawVerticalLine (r.getX(), static_cast<float> (r.getY()), static_cast<float> (r.getBottom() - 1));
        g.setColour (palette::platinumLight);
        g.drawHorizontalLine (r.getBottom() - 1, static_cast<float> (r.getX() + 1), static_cast<float> (r.getRight()));
        g.drawVerticalLine (r.getRight() - 1, static_cast<float> (r.getY() + 1), static_cast<float> (r.getBottom()));
    }

    /**
     * Classic Mac OS 8 Platinum + Akai MESA II LookAndFeel.
     */
    class MesaLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        MesaLookAndFeel()
        {
            setColour (juce::ResizableWindow::backgroundColourId, palette::panelDark);
            setColour (juce::Label::textColourId, juce::Colours::black);
            setColour (juce::TextButton::buttonColourId, palette::platinumFace);
            setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff4267a6));
            setColour (juce::TextButton::textColourOffId, juce::Colours::black);
            setColour (juce::TextButton::textColourOnId, juce::Colours::white);
            setColour (juce::ComboBox::backgroundColourId, palette::platinumFace);
            setColour (juce::ComboBox::textColourId, juce::Colours::black);
            setColour (juce::ComboBox::outlineColourId, palette::borderBlack);
            setColour (juce::PopupMenu::backgroundColourId, palette::platinumFace);
            setColour (juce::PopupMenu::textColourId, juce::Colours::black);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, palette::listSelect);
            setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
            setColour (juce::ListBox::backgroundColourId, palette::listBg);
            setColour (juce::TextEditor::backgroundColourId, juce::Colours::white);
            setColour (juce::TextEditor::textColourId, juce::Colours::black);
            setColour (juce::TextEditor::outlineColourId, palette::borderBlack);
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                   const juce::Colour& bg, bool highlighted, bool down) override
        {
            const auto r = button.getLocalBounds();
            const bool toggled = button.getToggleState();
            const bool pressed = down || toggled;

            juce::Colour base = toggled ? button.findColour (juce::TextButton::buttonOnColourId) : bg;
            if (highlighted && ! pressed)
                base = base.brighter (0.06f);
            else if (down && ! toggled)
                base = juce::Colour (0xff888a8e);

            g.setColour (base);
            g.fillRect (r);
            g.setColour (palette::borderBlack);
            g.drawRect (r, 1);

            const auto inner = r.reduced (1);
            if (inner.getWidth() > 2 && inner.getHeight() > 2)
            {
                g.setColour (pressed ? juce::Colour (0xff2b2d30) : palette::platinumLight);
                g.drawHorizontalLine (inner.getY(), static_cast<float> (inner.getX()), static_cast<float> (inner.getRight() - 1));
                g.drawVerticalLine (inner.getX(), static_cast<float> (inner.getY()), static_cast<float> (inner.getBottom() - 1));

                g.setColour (pressed ? juce::Colour (0xff9ea0a4) : palette::platinumShadow);
                g.drawHorizontalLine (inner.getBottom() - 1, static_cast<float> (inner.getX()), static_cast<float> (inner.getRight()));
                g.drawVerticalLine (inner.getRight() - 1, static_cast<float> (inner.getY()), static_cast<float> (inner.getBottom()));
            }
        }

        juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override
        {
            return uiFont (juce::jmin (11.5f, static_cast<float> (buttonHeight) * 0.62f), true);
        }

        void drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                           int, int, int, int, juce::ComboBox& box) override
        {
            const juce::Rectangle<int> r (0, 0, width, height);
            g.setColour (isButtonDown ? juce::Colour (0xffb2b4b8) : box.findColour (juce::ComboBox::backgroundColourId));
            g.fillRect (r);
            g.setColour (palette::borderBlack);
            g.drawRect (r, 1);

            const auto inner = r.reduced (1);
            g.setColour (palette::platinumLight);
            g.drawHorizontalLine (inner.getY(), static_cast<float> (inner.getX()), static_cast<float> (inner.getRight() - 1));
            g.drawVerticalLine (inner.getX(), static_cast<float> (inner.getY()), static_cast<float> (inner.getBottom() - 1));
            g.setColour (palette::platinumShadow);
            g.drawHorizontalLine (inner.getBottom() - 1, static_cast<float> (inner.getX()), static_cast<float> (inner.getRight()));
            g.drawVerticalLine (inner.getRight() - 1, static_cast<float> (inner.getY()), static_cast<float> (inner.getBottom()));

            // Classic Mac popup downward triangle on right
            const int arrowZoneX = width - 16;
            g.setColour (palette::platinumShadow);
            g.drawVerticalLine (arrowZoneX, 2.0f, static_cast<float> (height - 2));
            juce::Path tri;
            const float cx = static_cast<float> (width - 8);
            const float cy = static_cast<float> (height) * 0.5f;
            tri.addTriangle (cx - 3.5f, cy - 2.0f, cx + 3.5f, cy - 2.0f, cx, cy + 2.5f);
            g.setColour (palette::borderBlack);
            g.fillPath (tri);
        }

        juce::Font getComboBoxFont (juce::ComboBox&) override
        {
            return uiFont (10.5f, true);
        }

        void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
        {
            label.setBounds (4, 1, juce::jmax (10, box.getWidth() - 20), box.getHeight() - 2);
            label.setFont (getComboBoxFont (box));
        }

        void drawDocumentWindowTitleBar (juce::DocumentWindow& window, juce::Graphics& g,
                                         int w, int h, int titleSpaceX, int titleSpaceW,
                                         const juce::Image*, bool) override
        {
            const bool active = window.isActiveWindow();
            g.setColour (active ? juce::Colour (0xffd8d8d8) : juce::Colour (0xffe6e6e6));
            g.fillRect (0, 0, w, h);

            // Classic Mac OS 8 Platinum horizontal title-bar pinstripes when active
            if (active)
            {
                for (int y = 4; y < h - 4; y += 2)
                {
                    g.setColour (juce::Colour (0xfff6f6f6));
                    g.drawHorizontalLine (y, 4.0f, static_cast<float> (w - 4));
                    g.setColour (juce::Colour (0xff9e9ea2));
                    g.drawHorizontalLine (y + 1, 4.0f, static_cast<float> (w - 4));
                }
            }

            g.setColour (palette::borderBlack);
            g.drawHorizontalLine (h - 1, 0.0f, static_cast<float> (w));

            const auto title = window.getName();
            const auto f = uiFont (11.5f, true);
            g.setFont (f);
            const int tw = juce::GlyphArrangement::getStringWidthInt (f, title) + 14;
            const int tx = titleSpaceX + (titleSpaceW - tw) / 2;
            const juce::Rectangle<int> pill (juce::jmax (titleSpaceX, tx), 2, juce::jmin (tw, titleSpaceW), h - 4);
            g.setColour (active ? juce::Colour (0xffd8d8d8) : juce::Colour (0xffe6e6e6));
            g.fillRect (pill);
            g.setColour (active ? juce::Colours::black : juce::Colour (0xff707070));
            g.drawText (title, pill, juce::Justification::centred, true);
        }
    };

    /**
     * MESA II 3D Spherical Rotary Knob with section-colored pointer, top title label,
     * and click-to-type recessed numeric value box underneath (Manual pp. 22-27).
     */
    class MesaKnob : public juce::Component
    {
    public:
        std::function<void (int newValue, bool isFinalCommit)> onValueChange;

        MesaKnob (juce::String titleText, int minVal, int maxVal, int defaultVal,
                  juce::Colour pointerCol, bool showLRMarkers = false)
            : title (std::move (titleText)),
              minValue (minVal),
              maxValue (maxVal),
              defaultValue (defaultVal),
              value (defaultVal),
              pointerColour (pointerCol),
              drawLR (showLRMarkers)
        {
            addAndMakeVisible (valueBox);
            valueBox.setFont (uiFont (10.0f, false));
            valueBox.setJustificationType (juce::Justification::centred);
            valueBox.setEditable (false, true, false);
            valueBox.setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
            valueBox.setColour (juce::Label::textColourId, juce::Colours::black);
            valueBox.setColour (juce::TextEditor::backgroundColourId, juce::Colours::white);
            valueBox.setColour (juce::TextEditor::textColourId, juce::Colours::black);
            valueBox.onTextChange = [this]
            {
                const int parsed = valueBox.getText().trim().getIntValue();
                setValue (parsed, true, true);
            };
            refreshText();
        }

        void setRange (int mn, int mx)
        {
            minValue = mn;
            maxValue = juce::jmax (mn + 1, mx);
            setValue (value, false, false);
        }

        int getValue() const { return value; }

        void setValue (int newVal, bool notify, bool isFinal)
        {
            const int clamped = juce::jlimit (minValue, maxValue, newVal);
            const bool changed = (clamped != value);
            value = clamped;
            refreshText();
            repaint();
            if (notify && (changed || isFinal) && onValueChange != nullptr)
                onValueChange (value, isFinal);
        }

        void setContinuousStreaming (bool enabled) { streamDuringDrag = enabled; }

        void resized() override
        {
            valueBox.setBounds (2, getHeight() - 15, getWidth() - 4, 14);
        }

        void paint (juce::Graphics& g) override
        {
            const auto b = getLocalBounds();
            // Top label
            g.setColour (juce::Colours::black);
            g.setFont (uiFont (10.0f, false));
            g.drawText (title, 0, 0, b.getWidth(), 13, juce::Justification::centred, true);

            // Knob sphere area
            const int availH = juce::jmax (18, b.getHeight() - 30);
            const int diam   = juce::jmin (b.getWidth() - 6, availH);
            const float cx   = static_cast<float> (b.getWidth()) * 0.5f;
            const float cy   = 13.0f + static_cast<float> (availH) * 0.5f;
            const float rad  = static_cast<float> (diam) * 0.5f;
            const juce::Rectangle<float> knobRect (cx - rad, cy - rad, rad * 2.0f, rad * 2.0f);

            if (drawLR)
            {
                g.setFont (uiFont (8.5f, false));
                g.setColour (juce::Colours::black);
                g.drawText ("L", static_cast<int> (knobRect.getX() - 4), static_cast<int> (knobRect.getBottom() - 9), 10, 10, juce::Justification::centredLeft);
                g.drawText ("R", static_cast<int> (knobRect.getRight() - 6), static_cast<int> (knobRect.getBottom() - 9), 10, 10, juce::Justification::centredRight);
            }

            // Drop shadow
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.fillEllipse (knobRect.translated (1.0f, 1.5f));

            // 3D dark-charcoal shaded sphere matching MESA II Manual p. 22
            juce::ColourGradient grad (juce::Colour (0xff9da1a8), cx - rad * 0.38f, cy - rad * 0.38f,
                                       juce::Colour (0xff1c1e21), cx + rad * 0.55f, cy + rad * 0.55f, true);
            g.setGradientFill (grad);
            g.fillEllipse (knobRect);

            g.setColour (palette::borderBlack);
            g.drawEllipse (knobRect, 1.0f);

            // Coloured pointer indicator (-135 deg .. +135 deg)
            const float norm = (maxValue > minValue)
                                 ? static_cast<float> (value - minValue) / static_cast<float> (maxValue - minValue)
                                 : 0.0f;
            const float angle = juce::MathConstants<float>::pi * (-0.75f + norm * 1.5f);
            const float sx = std::sin (angle);
            const float cyA = -std::cos (angle);
            const float r0 = rad * 0.15f;
            const float r1 = rad * 0.86f;

            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.drawLine (cx + sx * r0 + 0.7f, cy + cyA * r0 + 0.7f, cx + sx * r1 + 0.7f, cy + cyA * r1 + 0.7f, 2.4f);
            g.setColour (pointerColour);
            g.drawLine (cx + sx * r0, cy + cyA * r0, cx + sx * r1, cy + cyA * r1, 2.2f);

            // Recessed readout box underneath
            drawRecessedBox (g, valueBox.getBounds());
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu() || e.getNumberOfClicks() >= 2)
            {
                if (e.mods.isAltDown())
                    setValue (defaultValue, true, true);
                else
                    valueBox.showEditor();
                return;
            }
            if (e.mods.isAltDown())
            {
                setValue (defaultValue, true, true);
                return;
            }
            dragStartValue = value;
            dragStartY     = e.y;
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            const int dy    = dragStartY - e.y;
            const int span  = juce::jmax (1, maxValue - minValue);
            const float sens = e.mods.isShiftDown() ? 260.0f : 110.0f;
            const int delta = static_cast<int> (std::lround (static_cast<float> (dy * span) / sens));
            setValue (dragStartValue + delta, streamDuringDrag, false);
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (onValueChange != nullptr)
                onValueChange (value, true);
        }

        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
        {
            const int step = (wheel.deltaY > 0.0f) ? 1 : ((wheel.deltaY < 0.0f) ? -1 : 0);
            if (step != 0)
                setValue (value + step, true, true);
        }

    private:
        void refreshText()
        {
            valueBox.setText (juce::String (value), juce::dontSendNotification);
        }

        juce::String title;
        int          minValue = 0, maxValue = 99, defaultValue = 0, value = 0;
        int          dragStartValue = 0, dragStartY = 0;
        bool         streamDuringDrag = true;
        juce::Colour pointerColour;
        bool         drawLR = false;
        juce::Label  valueBox;
    };

    /**
     * Interactive MESA II ADSR Red-Breakpoint Envelope Canvas (Manual p. 27).
     */
    class MesaEnvelopeCanvas : public juce::Component
    {
    public:
        std::function<void (int a, int d, int s, int r, bool isFinal)> onEnvelopeChanged;

        void setValues (int a, int d, int s, int r)
        {
            attack  = juce::jlimit (0, 99, a);
            decay   = juce::jlimit (0, 99, d);
            sustain = juce::jlimit (0, 99, s);
            release = juce::jlimit (0, 99, r);
            repaint();
        }

        void setContinuousStreaming (bool on) { streamDuringDrag = on; }

        void paint (juce::Graphics& g) override
        {
            const auto b = getLocalBounds();
            drawRecessedBox (g, b, palette::envCanvasBg);

            // Subtle classic speckled paper texture inside envelope display
            g.setColour (juce::Colours::black.withAlpha (0.04f));
            for (int y = 3; y < b.getHeight() - 3; y += 3)
                for (int x = 3 + ((y * 5) % 4); x < b.getWidth() - 3; x += 5)
                    g.fillRect (x, y, 1, 1);

            const auto pts = computePoints();

            // Subtle grid baseline
            g.setColour (juce::Colour (0xffc8c8c2));
            g.drawHorizontalLine (static_cast<int> (pts[0].y), 4.0f, static_cast<float> (b.getWidth() - 4));

            // Red ADSR curve
            juce::Path path;
            path.startNewSubPath (pts[0]);
            for (size_t i = 1; i < pts.size(); ++i)
                path.lineTo (pts[i]);
            g.setColour (palette::envCurveRed);
            g.strokePath (path, juce::PathStrokeType (1.6f));

            // Red hollow square handles (5x5 px, Manual p. 27)
            for (size_t i = 1; i < pts.size(); ++i)
            {
                const juce::Rectangle<float> hr (pts[i].x - 3.0f, pts[i].y - 3.0f, 6.0f, 6.0f);
                g.setColour (palette::envCanvasBg);
                g.fillRect (hr);
                g.setColour (palette::envCurveRed);
                g.drawRect (hr, 1.3f);
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            const auto pts = computePoints();
            dragHandle = -1;
            float bestDist = 18.0f;
            for (int i = 1; i <= 4; ++i)
            {
                const float d = pts[static_cast<size_t> (i)].getDistanceFrom (e.position);
                if (d < bestDist)
                {
                    bestDist   = d;
                    dragHandle = i;
                }
            }
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragHandle < 1) return;
            const auto inner = getLocalBounds().reduced (6).toFloat();
            const float segW = inner.getWidth() / 3.4f;
            const auto pts   = computePoints();

            if (dragHandle == 1) // Attack peak X
            {
                const float norm = (e.position.x - inner.getX()) / segW;
                attack = juce::jlimit (0, 99, static_cast<int> (std::lround (norm * 99.0f)));
            }
            else if (dragHandle == 2) // Decay X + Sustain Y
            {
                const float normX = (e.position.x - pts[1].x) / segW;
                const float normY = 1.0f - ((e.position.y - inner.getY()) / inner.getHeight());
                decay   = juce::jlimit (0, 99, static_cast<int> (std::lround (normX * 99.0f)));
                sustain = juce::jlimit (0, 99, static_cast<int> (std::lround (normY * 99.0f)));
            }
            else if (dragHandle == 3) // Sustain hold Y
            {
                const float normY = 1.0f - ((e.position.y - inner.getY()) / inner.getHeight());
                sustain = juce::jlimit (0, 99, static_cast<int> (std::lround (normY * 99.0f)));
            }
            else if (dragHandle == 4) // Release end X
            {
                const float normX = (e.position.x - pts[3].x) / segW;
                release = juce::jlimit (0, 99, static_cast<int> (std::lround (normX * 99.0f)));
            }

            repaint();
            if (streamDuringDrag && onEnvelopeChanged != nullptr)
                onEnvelopeChanged (attack, decay, sustain, release, false);
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (dragHandle >= 1 && onEnvelopeChanged != nullptr)
                onEnvelopeChanged (attack, decay, sustain, release, true);
            dragHandle = -1;
        }

    private:
        std::array<juce::Point<float>, 5> computePoints() const
        {
            const auto inner = getLocalBounds().reduced (6).toFloat();
            const float segW = inner.getWidth() / 3.4f;
            const float x0 = inner.getX();
            const float yBot = inner.getBottom();
            const float yTop = inner.getY();

            const float x1 = x0 + (static_cast<float> (attack) / 99.0f) * segW;
            const float y1 = yTop;

            const float x2 = x1 + (static_cast<float> (decay) / 99.0f) * segW;
            const float y2 = yBot - (static_cast<float> (sustain) / 99.0f) * inner.getHeight();

            const float x3 = juce::jmax (x2 + 16.0f, inner.getX() + inner.getWidth() * 0.68f);
            const float y3 = y2;

            const float x4 = juce::jmin (inner.getRight(), x3 + (static_cast<float> (release) / 99.0f) * segW);
            const float y4 = yBot;

            return { { { x0, yBot }, { x1, y1 }, { x2, y2 }, { x3, y3 }, { x4, y4 } } };
        }

        int  attack = 0, decay = 30, sustain = 99, release = 25;
        int  dragHandle = -1;
        bool streamDuringDrag = true;
    };

    enum class EditorContext
    {
        SamplerEditor = 0,
        AudioEditor   = 1,
        MidiKeyboard  = 2
    };

    /**
     * Classic Mac floating window that notifies MESA's menu coordinator when activated
     * so the top-of-screen macOS Menu Bar dynamically switches to the active Editor's menus.
     */
    class MesaWindow : public juce::DocumentWindow
    {
    public:
        std::function<void (EditorContext)> onActivated;
        std::function<void()>               onCloseRequested;

        MesaWindow (const juce::String& name, EditorContext ctx, int buttons = juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton)
            : juce::DocumentWindow (name, palette::panelDark, buttons),
              context (ctx)
        {
            setUsingNativeTitleBar (false);
            setTitleBarHeight (20);
            setResizable (true, false);
        }

        EditorContext getEditorContext() const { return context; }

        void activeWindowStatusChanged() override
        {
            juce::DocumentWindow::activeWindowStatusChanged();
            if (isActiveWindow() && onActivated != nullptr)
                onActivated (context);
        }

        void closeButtonPressed() override
        {
            if (onCloseRequested != nullptr)
                onCloseRequested();
            else
                setVisible (false);
        }

    private:
        EditorContext context;
    };
}
