#include "SamplerWindows.h"

#include <cmath>

namespace mesa::ui
{
    juce::String midiNoteToName (int note)
    {
        static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const int clamped = juce::jlimit (0, 127, note);
        const int oct = (clamped / 12) - 2; // Akai S1000 convention: MIDI 24 = C0, 60 = C3
        return juce::String (names[clamped % 12]) + juce::String (oct);
    }

    int nameToMidiNote (const juce::String& text, int fallback)
    {
        const auto s = text.trim().toUpperCase();
        if (s.isEmpty()) return fallback;
        if (s.containsOnly ("0123456789"))
            return juce::jlimit (0, 127, s.getIntValue());

        int pos = 0;
        int semi = -1;
        switch (static_cast<char> (s[0]))
        {
            case 'C': semi = 0; break;
            case 'D': semi = 2; break;
            case 'E': semi = 4; break;
            case 'F': semi = 5; break;
            case 'G': semi = 7; break;
            case 'A': semi = 9; break;
            case 'B': semi = 11; break;
            default: return fallback;
        }
        pos = 1;
        if (pos < s.length() && s[pos] == '#') { ++semi; ++pos; }
        else if (pos < s.length() && s[pos] == 'B') { --semi; ++pos; }
        const int oct = s.substring (pos).getIntValue();
        return juce::jlimit (0, 127, (oct + 2) * 12 + semi);
    }

    // =========================================================================
    // ProgramSelectorBar (Manual p. 21)
    // =========================================================================

    ProgramSelectorBar::ProgramSelectorBar (MesaClient& c) : client (c)
    {
        client.addListener (this);

        addAndMakeVisible (programBox);
        programBox.onChange = [this]
        {
            if (updating) return;
            const int idx = programBox.getSelectedId() - 1;
            if (idx >= 0) client.selectProgram (idx);
        };

        addAndMakeVisible (soloBtn);
        soloBtn.setClickingTogglesState (true);

        addAndMakeVisible (minusKgBtn);
        minusKgBtn.onClick = [this] { client.deleteKeygroup (client.getPrimaryKeygroup()); };

        addAndMakeVisible (kgCountLabel);
        kgCountLabel.setFont (uiFont (10.5f, true));
        kgCountLabel.setJustificationType (juce::Justification::centred);

        addAndMakeVisible (plusKgBtn);
        plusKgBtn.onClick = [this] { client.addKeygroup(); };

        addAndMakeVisible (allKgBtn);
        allKgBtn.setButtonText (juce::String::fromUTF8 ("\xe2\x88\x9e")); // ∞ symbol (Manual p. 21)
        allKgBtn.setTooltip ("Batch-edit all keygroups simultaneously");
        allKgBtn.onClick = [this] { client.setEditAllKeygroups (! client.isEditingAllKeygroups()); };

        mesaStateChanged();
    }

    ProgramSelectorBar::~ProgramSelectorBar()
    {
        client.removeListener (this);
    }

    void ProgramSelectorBar::rebuildKeygroupButtons()
    {
        const auto& snap = client.getSnapshot();
        const int count  = juce::jmax (1, static_cast<int> (snap.keygroups.size()));

        if (kgBtns.size() != count)
        {
            kgBtns.clear();
            for (int i = 0; i < count; ++i)
            {
                auto* b = kgBtns.add (new juce::TextButton (juce::String (i + 1)));
                addAndMakeVisible (b);
                b->onClick = [this, i]
                {
                    const bool shift = juce::ModifierKeys::currentModifiers.isShiftDown();
                    client.selectKeygroup (i, shift);
                };
            }
            resized();
        }

        const bool all = client.isEditingAllKeygroups();
        allKgBtn.setToggleState (all, juce::dontSendNotification);
        const auto& sel = client.getSelectedKeygroups();
        for (int i = 0; i < kgBtns.size(); ++i)
        {
            const bool isSel = ! all && (sel.count (i) > 0);
            kgBtns[i]->setToggleState (isSel, juce::dontSendNotification);
        }
    }

    void ProgramSelectorBar::mesaStateChanged()
    {
        updating = true;
        const auto& snap = client.getSnapshot();

        programBox.clear (juce::dontSendNotification);
        if (snap.programs.empty())
        {
            programBox.addItem ("TEST PROGRAM", 1);
            programBox.setSelectedId (1, juce::dontSendNotification);
        }
        else
        {
            for (size_t i = 0; i < snap.programs.size(); ++i)
                programBox.addItem (juce::String (i + 1) + ": " + snap.programs[i].name, static_cast<int> (i + 1));
            programBox.setSelectedId (juce::jlimit (1, static_cast<int> (snap.programs.size()), snap.activeProgram + 1),
                                      juce::dontSendNotification);
        }

        kgCountLabel.setText (juce::String (juce::jmax (1, static_cast<int> (snap.keygroups.size()))), juce::dontSendNotification);
        rebuildKeygroupButtons();
        updating = false;
        repaint();
    }

    void ProgramSelectorBar::paint (juce::Graphics& g)
    {
        const auto b = getLocalBounds();
        drawSpeckledPanel (g, b, false);

        g.setColour (juce::Colours::black);
        g.setFont (uiFont (10.5f, true));
        g.drawText ("Program", 8, 4, 52, 18, juce::Justification::centredLeft);
        g.drawText ("Keygroups", 278, 4, 62, 18, juce::Justification::centredLeft);
        g.drawText ("Keygroups to Edit", 8, 26, 104, 18, juce::Justification::centredLeft);

        drawRecessedBox (g, kgCountLabel.getBounds());

        // Right-aligned live connection & voice badge
        const auto& snap = client.getSnapshot();
        const juce::Rectangle<int> statusRect (b.getWidth() - 252, 4, 244, 18);
        drawRecessedBox (g, statusRect, juce::Colour (0xffcfd2d6));
        g.setColour (snap.connected ? juce::Colour (0xff1d8f3c) : juce::Colour (0xffa83228));
        g.fillEllipse (static_cast<float> (statusRect.getX() + 6), static_cast<float> (statusRect.getY() + 5), 8.0f, 8.0f);
        g.setColour (juce::Colours::black);
        g.setFont (uiFont (9.5f, false));
        const juce::String badge = client.getConnectionSummary()
                                 + (snap.connected ? (" | V:" + juce::String (snap.activeVoices)) : "");
        g.drawText (badge, statusRect.withTrimmedLeft (18), juce::Justification::centredLeft, true);
    }

    void ProgramSelectorBar::resized()
    {
        programBox.setBounds (60, 4, 162, 18);
        soloBtn.setBounds (228, 4, 42, 18);
        minusKgBtn.setBounds (340, 4, 20, 18);
        kgCountLabel.setBounds (362, 4, 28, 18);
        plusKgBtn.setBounds (392, 4, 20, 18);

        allKgBtn.setBounds (114, 26, 26, 18);
        int x = 144;
        for (int i = 0; i < kgBtns.size(); ++i)
        {
            const int w = (i >= 9) ? 24 : 20;
            kgBtns[i]->setBounds (x, 26, w, 18);
            x += w + 2;
        }
    }

    // =========================================================================
    // ControlCenterContent::SectionSlot (Manual pp. 22-27)
    // =========================================================================

    class ControlCenterContent::SectionSlot : public juce::Component
    {
    public:
        SectionSlot (MesaClient& c, SectionId initialSection)
            : client (c), section (initialSection)
        {
            addAndMakeVisible (headerBox);
            headerBox.addItem ("Output & Levels",       SecOutputLevels);
            headerBox.addItem ("MIDI Setup",            SecMidiSetup);
            headerBox.addItem ("Tuning & Bend",         SecTuningBend);
            headerBox.addItem ("Filter 1 (18 dB LPF)",  SecFilter1);
            headerBox.addItem ("Modulation",            SecModulation);
            headerBox.addItem ("LFO 1 (Pitch)",         SecLfo1);
            headerBox.addItem ("LFO 2 (Pan)",           SecLfo2);
            headerBox.addItem ("Velocity Zone 1",       SecVelocityZone);
            headerBox.addItem ("Envelope 1 (Amp)",      SecEnvelope1);
            headerBox.addItem ("Envelope 2 (Filt/Pch)", SecEnvelope2);
            headerBox.addItem ("Temperament",           SecTemperament);
            headerBox.addItem ("(Blank)",               SecBlank);
            headerBox.setSelectedId (section, juce::dontSendNotification);
            headerBox.onChange = [this]
            {
                setSection (static_cast<SectionId> (headerBox.getSelectedId()));
            };

            buildControls();
        }

        void setSection (SectionId next)
        {
            if (section == next) return;
            section = next;
            headerBox.setSelectedId (section, juce::dontSendNotification);
            buildControls();
            syncFromSnapshot();
            resized();
            repaint();
        }

        SectionId getSection() const { return section; }

        void syncFromSnapshot()
        {
            syncing = true;
            const auto& snap = client.getSnapshot();
            const bool cont  = client.getSendContinuousData();

            // The filter's slope belongs to the machine: 36 dB/oct on the S950, 18 on the S1000.
            headerBox.changeItemText (SecFilter1, snap.model == "s1000" ? "Filter 1 (18 dB LPF)" : "Filter 1 (36 dB LPF)");
            headerBox.setSelectedId (section, juce::dontSendNotification);
            for (auto* k : knobs) k->setContinuousStreaming (cont);
            if (envCanvas != nullptr) envCanvas->setContinuousStreaming (cont);

            const KeygroupState kg = (! snap.keygroups.empty())
                                       ? snap.keygroups[static_cast<size_t> (client.getPrimaryKeygroup())]
                                       : KeygroupState {};
            const ProgramSummary prog = (! snap.programs.empty() && snap.activeProgram < static_cast<int> (snap.programs.size()))
                                          ? snap.programs[static_cast<size_t> (snap.activeProgram)]
                                          : ProgramSummary {};

            switch (section)
            {
                case SecOutputLevels:
                    if (knobs.size() >= 3)
                    {
                        knobs[0]->setValue (juce::jlimit (0, 99, 50 + kg.loudness), false, false);
                        knobs[1]->setValue (kg.pan, false, false);
                        knobs[2]->setValue (kg.velToLoud, false, false);
                    }
                    for (int i = 0; i < buttons.size(); ++i)
                        buttons[i]->setToggleState (kg.outputPort == i, juce::dontSendNotification);
                    break;

                case SecMidiSetup:
                    if (knobs.size() >= 4)
                    {
                        knobs[0]->setValue (prog.progNum, false, false);
                        knobs[1]->setValue (snap.midiOmni ? 0 : snap.midiChannel, false, false);
                        knobs[2]->setValue (prog.polyphony, false, false);
                        knobs[3]->setValue (snap.masterTranspose, false, false);
                    }
                    if (! buttons.isEmpty())
                        buttons[0]->setToggleState (prog.posXfade, juce::dontSendNotification);
                    break;

                case SecTuningBend:
                    if (knobs.size() >= 3)
                    {
                        knobs[0]->setValue (snap.masterTranspose, false, false);
                        knobs[1]->setValue (snap.masterTune, false, false);
                        knobs[2]->setValue (snap.bendRange, false, false);
                    }
                    break;

                case SecFilter1:
                    if (knobs.size() >= 4)
                    {
                        knobs[0]->setValue (kg.filter, false, false);
                        knobs[1]->setValue (kg.velToFilter, false, false);
                        knobs[2]->setValue (kg.vcfAmount, false, false);
                        knobs[3]->setValue (kg.keyToFilter, false, false);
                    }
                    break;

                case SecModulation:
                    if (knobs.size() >= 4)
                    {
                        knobs[0]->setValue (kg.env2ToPitch, false, false);
                        knobs[1]->setValue (kg.velToLoud, false, false);
                        knobs[2]->setValue (kg.velToA, false, false);
                        knobs[3]->setValue (kg.velToR, false, false);
                    }
                    break;

                case SecLfo1:
                    if (knobs.size() >= 5)
                    {
                        knobs[0]->setValue (kg.lfo1Rate, false, false);
                        knobs[1]->setValue (kg.lfo1Depth, false, false);
                        knobs[2]->setValue (kg.lfo1Delay, false, false);
                        knobs[3]->setValue (kg.lfo1Mw, false, false);
                        knobs[4]->setValue (kg.lfo1Press, false, false);
                    }
                    if (! buttons.isEmpty())
                        buttons[0]->setToggleState (kg.lfo1Desync, juce::dontSendNotification);
                    break;

                case SecLfo2:
                    if (knobs.size() >= 3)
                    {
                        knobs[0]->setValue (kg.lfo2Rate, false, false);
                        knobs[1]->setValue (kg.lfo2Depth, false, false);
                        knobs[2]->setValue (kg.lfo2Delay, false, false);
                    }
                    break;

                case SecVelocityZone:
                    if (knobs.size() >= 7)
                    {
                        knobs[0]->setValue (kg.velLo, false, false);
                        knobs[1]->setValue (kg.velHi, false, false);
                        knobs[2]->setValue (kg.semi, false, false);
                        knobs[3]->setValue (kg.cent, false, false);
                        knobs[4]->setValue (kg.filter, false, false);
                        knobs[5]->setValue (kg.loudness, false, false);
                        knobs[6]->setValue (kg.pan, false, false);
                    }
                    if (sampleCombo != nullptr)
                    {
                        sampleCombo->clear (juce::dontSendNotification);
                        int selId = 0;
                        for (size_t i = 0; i < snap.samples.size(); ++i)
                        {
                            sampleCombo->addItem (snap.samples[i].name, static_cast<int> (i + 1));
                            if (snap.samples[i].name.equalsIgnoreCase (kg.sample.trim()))
                                selId = static_cast<int> (i + 1);
                        }
                        if (selId > 0) sampleCombo->setSelectedId (selId, juce::dontSendNotification);
                        else           sampleCombo->setText (kg.sample, juce::dontSendNotification);
                    }
                    if (buttons.size() >= 4)
                    {
                        buttons[0]->setToggleState (! kg.oneShot, juce::dontSendNotification);
                        buttons[1]->setToggleState (kg.oneShot,   juce::dontSendNotification);
                        buttons[2]->setToggleState (! kg.constPitch, juce::dontSendNotification);
                        buttons[3]->setToggleState (kg.constPitch,   juce::dontSendNotification);
                    }
                    break;

                case SecEnvelope1:
                    if (envCanvas != nullptr) envCanvas->setValues (kg.vcaA, kg.vcaD, kg.vcaS, kg.vcaR);
                    if (envBoxes.size() >= 4)
                    {
                        envBoxes[0]->setText (juce::String (kg.vcaA), juce::dontSendNotification);
                        envBoxes[1]->setText (juce::String (kg.vcaD), juce::dontSendNotification);
                        envBoxes[2]->setText (juce::String (kg.vcaS), juce::dontSendNotification);
                        envBoxes[3]->setText (juce::String (kg.vcaR), juce::dontSendNotification);
                    }
                    if (knobs.size() >= 2)
                    {
                        knobs[0]->setValue (kg.velToA, false, false);
                        knobs[1]->setValue (kg.velToR, false, false);
                    }
                    break;

                case SecEnvelope2:
                    if (envCanvas != nullptr) envCanvas->setValues (kg.vcfA, kg.vcfD, kg.vcfS, kg.vcfR);
                    if (envBoxes.size() >= 4)
                    {
                        envBoxes[0]->setText (juce::String (kg.vcfA), juce::dontSendNotification);
                        envBoxes[1]->setText (juce::String (kg.vcfD), juce::dontSendNotification);
                        envBoxes[2]->setText (juce::String (kg.vcfS), juce::dontSendNotification);
                        envBoxes[3]->setText (juce::String (kg.vcfR), juce::dontSendNotification);
                    }
                    if (knobs.size() >= 2)
                    {
                        knobs[0]->setValue (kg.vcfAmount, false, false);
                        knobs[1]->setValue (kg.env2ToPitch, false, false);
                    }
                    break;

                case SecTemperament:
                    for (int i = 0; i < juce::jmin (12, knobs.size()); ++i)
                        knobs[i]->setValue (snap.temperament[static_cast<size_t> (i)], false, false);
                    break;

                case SecBlank:
                    break;
            }
            syncing = false;
        }

        void paint (juce::Graphics& g) override
        {
            const auto b = getLocalBounds();
            drawSpeckledPanel (g, b, section == SecBlank);

            if ((section == SecEnvelope1 || section == SecEnvelope2) && envBoxes.size() >= 4)
            {
                static const char* adsrNames[4] = { "A", "D", "S", "R" };
                g.setFont (uiFont (10.0f, true));
                for (int i = 0; i < 4; ++i)
                {
                    const auto r = envBoxes[i]->getBounds();
                    g.setColour (juce::Colours::black);
                    g.drawText (adsrNames[i], r.getX() - 13, r.getY(), 12, r.getHeight(), juce::Justification::centredRight);
                    drawRecessedBox (g, r);
                }
            }
            if (section == SecVelocityZone && sampleCombo != nullptr)
            {
                g.setColour (juce::Colours::black);
                g.setFont (uiFont (10.0f, false));
                const auto r = sampleCombo->getBounds();
                g.drawText ("Sample", 8, r.getY(), 46, r.getHeight(), juce::Justification::centredLeft);
            }
        }

        void resized() override
        {
            const auto b = getLocalBounds();
            headerBox.setBounds (4, 4, juce::jmin (168, b.getWidth() - 8), 18);
            const auto body = b.withTrimmedTop (26).reduced (6, 4);

            if (section == SecBlank) return;

            if (section == SecEnvelope1 || section == SecEnvelope2)
            {
                const int rightW = 104;
                const int graphH = juce::jmax (54, body.getHeight() - 44);
                if (envCanvas != nullptr)
                    envCanvas->setBounds (body.getX(), body.getY(), juce::jmax (80, body.getWidth() - rightW - 8), graphH);

                const int rowY = body.getY() + graphH + 6;
                for (int i = 0; i < envBoxes.size(); ++i)
                    envBoxes[i]->setBounds (body.getX() + 14 + i * 48, rowY, 30, 16);

                if (templateCombo != nullptr)
                    templateCombo->setBounds (body.getX(), rowY + 20, 136, 17);

                const int kx = body.getRight() - rightW;
                for (int i = 0; i < knobs.size(); ++i)
                    knobs[i]->setBounds (kx + i * 52, body.getY(), 48, juce::jmin (66, body.getHeight()));
                return;
            }

            if (section == SecTemperament)
            {
                const int cols = 12;
                const int kw = juce::jmax (26, body.getWidth() / cols);
                for (int i = 0; i < knobs.size(); ++i)
                    knobs[i]->setBounds (body.getX() + i * kw, body.getY() + 4, kw - 2, juce::jmin (68, body.getHeight() - 26));
                if (templateCombo != nullptr)
                    templateCombo->setBounds (body.getX(), body.getBottom() - 20, 160, 18);
                return;
            }

            if (section == SecVelocityZone)
            {
                // Row 1: Lo V, Hi V, Semi, Cent
                const int kw4 = body.getWidth() / 4;
                for (int i = 0; i < 4 && i < knobs.size(); ++i)
                    knobs[i]->setBounds (body.getX() + i * kw4, body.getY(), kw4 - 2, 52);
                // Row 2: Filter, Loud, Pan
                const int kw3 = body.getWidth() / 3;
                for (int i = 4; i < 7 && i < knobs.size(); ++i)
                    knobs[i]->setBounds (body.getX() + (i - 4) * kw3, body.getY() + 55, kw3 - 2, 52);
                if (sampleCombo != nullptr)
                    sampleCombo->setBounds (body.getX() + 48, body.getY() + 112, body.getWidth() - 52, 18);
                if (buttons.size() >= 4)
                {
                    const int bw = (body.getWidth() - 4) / 2;
                    buttons[0]->setBounds (body.getX(),          body.getY() + 135, bw, 18);
                    buttons[1]->setBounds (body.getX() + bw + 4, body.getY() + 135, bw, 18);
                    buttons[2]->setBounds (body.getX(),          body.getY() + 156, bw, 18);
                    buttons[3]->setBounds (body.getX() + bw + 4, body.getY() + 156, bw, 18);
                }
                return;
            }

            if (section == SecOutputLevels)
            {
                const int kw = body.getWidth() / 3;
                for (int i = 0; i < 3 && i < knobs.size(); ++i)
                    knobs[i]->setBounds (body.getX() + i * kw, body.getY(), kw - 2, 58);
                // Output routing buttons L+R, 1..8
                const int cols = 3;
                const int bw = (body.getWidth() - 8) / cols;
                for (int i = 0; i < buttons.size(); ++i)
                    buttons[i]->setBounds (body.getX() + (i % cols) * (bw + 4), body.getY() + 66 + (i / cols) * 22, bw, 19);
                return;
            }

            // Generic 2- or 3-column rotary knob layout + bottom toggle buttons
            const int cols = (knobs.size() >= 5) ? 3 : ((knobs.size() == 4) ? 2 : juce::jmax (1, knobs.size()));
            const int kw   = body.getWidth() / cols;
            for (int i = 0; i < knobs.size(); ++i)
                knobs[i]->setBounds (body.getX() + (i % cols) * kw, body.getY() + (i / cols) * 60, kw - 2, 56);

            const int btnY = body.getY() + ((knobs.size() + cols - 1) / cols) * 60 + 4;
            for (int i = 0; i < buttons.size(); ++i)
                buttons[i]->setBounds (body.getX() + i * 86, juce::jmin (body.getBottom() - 20, btnY), 82, 18);
        }

    private:
        static uint8_t s8 (int v) { return static_cast<uint8_t> (static_cast<int8_t> (juce::jlimit (-128, 127, v))); }
        static uint8_t u8 (int v) { return static_cast<uint8_t> (juce::jlimit (0, 255, v)); }

        MesaKnob* addKnob (const juce::String& name, int mn, int mx, int def, juce::Colour col,
                           std::function<void (int)> onCommit, bool showLR = false)
        {
            auto* k = knobs.add (new MesaKnob (name, mn, mx, def, col, showLR));
            addAndMakeVisible (k);
            k->onValueChange = [this, fn = std::move (onCommit)] (int val, bool)
            {
                if (! syncing && fn != nullptr) fn (val);
            };
            return k;
        }

        void buildControls()
        {
            knobs.clear();
            buttons.clear();
            envBoxes.clear();
            envCanvas.reset();
            sampleCombo.reset();
            templateCombo.reset();

            switch (section)
            {
                case SecOutputLevels:
                {
                    addKnob ("Gain", 0, 99, 80, palette::knobRed, [this] (int v) { client.writeProgramParam (27, { u8 (v) }); });
                    addKnob ("Pan", -50, 50, 0, palette::knobRed, [this] (int v) { client.writeProgramParam (26, { s8 (v) }); }, true);
                    addKnob ("Vel", -50, 50, 20, palette::knobRed, [this] (int v) { client.writeProgramParam (28, { s8 (v) }); });
                    static const char* outs[9] = { "L+R", "Out 1", "Out 2", "Out 3", "Out 4", "Out 5", "Out 6", "Out 7", "Out 8" };
                    for (int i = 0; i < 9; ++i)
                    {
                        auto* b = buttons.add (new juce::TextButton (outs[i]));
                        addAndMakeVisible (b);
                        b->onClick = [this, i]
                        {
                            if (! syncing)
                                client.writeKeygroupParam (136, { u8 (i) });
                        };
                    }
                    break;
                }

                case SecMidiSetup:
                {
                    addKnob ("Program", 1, 128, 1, palette::knobCyan, [this] (int v) { client.writeProgramParam (15, { u8 (v - 1) }); });
                    addKnob ("Channel", 0, 16, 0, palette::knobCyan, [this] (int v)
                    {
                        client.writeProgramParam (16, { v == 0 ? uint8_t (0xFF) : u8 (v - 1) });
                    });
                    addKnob ("Polyphony", 1, 16, 16, palette::knobCyan, [this] (int v) { client.writeProgramParam (18, { u8 (v - 1) }); });
                    addKnob ("Transpose", -24, 24, 0, palette::knobCyan, [this] (int v) { client.writeMasterParam (3, { s8 (v) }); });
                    auto* xf = buttons.add (new juce::TextButton ("KG XFade"));
                    xf->setClickingTogglesState (true);
                    addAndMakeVisible (xf);
                    xf->onClick = [this, xf]
                    {
                        if (! syncing) client.writeProgramParam (56, { xf->getToggleState() ? uint8_t (1) : uint8_t (0) });
                    };
                    break;
                }

                case SecTuningBend:
                {
                    addKnob ("Semi", -24, 24, 0, palette::knobCyan, [this] (int v) { client.writeMasterParam (3, { s8 (v) }); });
                    addKnob ("Cent", -50, 50, 0, palette::knobCyan, [this] (int v) { client.writeMasterParam (2, { s8 (v) }); });
                    addKnob ("Bend", 0, 12, 2, palette::knobCyan,   [this] (int v) { client.writeProgramParam (39, { u8 (v) }); });
                    break;
                }

                case SecFilter1:
                {
                    // Strict S1000 hardware fidelity: 18 dB/oct non-resonant LPF (cutoff + Vel, Env2, Key)
                    addKnob ("f (Cutoff)", 0, 99, 99, palette::knobGreen, [this] (int v) { client.writeKeygroupParam (7, { u8 (v) }); });
                    addKnob ("Vel -> f", -50, 50, 0, palette::knobGreen,  [this] (int v) { client.writeKeygroupParam (9, { s8 (v) }); });
                    addKnob ("Env2 -> f", -50, 50, 0, palette::knobGreen, [this] (int v) { client.writeKeygroupParam (28, { s8 (v) }); });
                    addKnob ("Key -> f", -50, 50, 0, palette::knobGreen,  [this] (int v) { client.writeKeygroupParam (8, { s8 (v) }); });
                    break;
                }

                case SecModulation:
                {
                    addKnob ("Env2->Pch", -50, 50, 0, palette::knobGold, [this] (int v) { client.writeKeygroupParam (29, { s8 (v) }); });
                    addKnob ("Vel->Loud", -50, 50, 20, palette::knobGold,[this] (int v) { client.writeProgramParam (28, { s8 (v) }); });
                    addKnob ("Vel->Atk", -50, 50, 0, palette::knobGold,  [this] (int v) { client.writeKeygroupParam (16, { s8 (v) }); });
                    addKnob ("Vel->Rel", -50, 50, 0, palette::knobGold,  [this] (int v) { client.writeKeygroupParam (17, { s8 (v) }); });
                    break;
                }

                case SecLfo1:
                {
                    addKnob ("Rate", 0, 99, 50, palette::knobLavender,  [this] (int v) { client.writeProgramParam (29, { u8 (v) }); });
                    addKnob ("Depth", 0, 99, 0, palette::knobLavender,  [this] (int v) { client.writeProgramParam (30, { u8 (v) }); });
                    addKnob ("Delay", 0, 99, 0, palette::knobLavender,  [this] (int v) { client.writeProgramParam (31, { u8 (v) }); });
                    addKnob ("Wheel", 0, 99, 30, palette::knobLavender, [this] (int v) { client.writeProgramParam (36, { u8 (v) }); });
                    addKnob ("Pres", 0, 99, 0, palette::knobLavender,   [this] (int v) { client.writeProgramParam (37, { u8 (v) }); });
                    auto* ds = buttons.add (new juce::TextButton ("Desync"));
                    ds->setClickingTogglesState (true);
                    addAndMakeVisible (ds);
                    ds->onClick = [this, ds]
                    {
                        if (! syncing) client.writeProgramParam (59, { ds->getToggleState() ? uint8_t (1) : uint8_t (0) });
                    };
                    break;
                }

                case SecLfo2:
                {
                    addKnob ("Pan Rate", 0, 99, 0, palette::knobLavender,  [this] (int v) { client.writeProgramParam (73, { u8 (v) }); });
                    addKnob ("Pan Depth", 0, 99, 0, palette::knobLavender, [this] (int v) { client.writeProgramParam (74, { u8 (v) }); });
                    addKnob ("Pan Delay", 0, 99, 0, palette::knobLavender, [this] (int v) { client.writeProgramParam (75, { u8 (v) }); });
                    break;
                }

                case SecVelocityZone:
                {
                    addKnob ("Lo V", 0, 127, 0, palette::knobOrange,   [this] (int v) { client.writeKeygroupParam (46, { u8 (v) }); });
                    addKnob ("Hi V", 0, 127, 127, palette::knobOrange, [this] (int v) { client.writeKeygroupParam (47, { u8 (v) }); });
                    addKnob ("Semi", -50, 50, 0, palette::knobOrange,  [this] (int v) { client.writeKeygroupParam (6, { s8 (v) }); });
                    addKnob ("Cent", 0, 99, 0, palette::knobOrange,    [this] (int v)
                    {
                        const uint8_t frac = u8 (static_cast<int> (std::lround (v * 255.0 / 99.0)));
                        client.writeKeygroupParam (5, { frac });
                    });
                    addKnob ("Filter", 0, 99, 99, palette::knobOrange, [this] (int v) { client.writeKeygroupParam (7, { u8 (v) }); });
                    addKnob ("Loud", -50, 50, 0, palette::knobOrange,  [this] (int v) { client.writeKeygroupParam (51, { s8 (v) }); });
                    addKnob ("Pan", -50, 50, 0, palette::knobOrange,   [this] (int v) { client.writeKeygroupParam (53, { s8 (v) }); }, true);

                    sampleCombo = std::make_unique<juce::ComboBox>();
                    addAndMakeVisible (*sampleCombo);
                    sampleCombo->onChange = [this]
                    {
                        if (! syncing && sampleCombo->getSelectedId() > 0)
                            client.assignKeygroupSample (client.getPrimaryKeygroup(), sampleCombo->getText());
                    };

                    auto* lpBtn = buttons.add (new juce::TextButton ("As Samp"));
                    auto* nlBtn = buttons.add (new juce::TextButton ("One-Shot"));
                    auto* trBtn = buttons.add (new juce::TextButton ("Track"));
                    auto* cnBtn = buttons.add (new juce::TextButton ("Constant"));
                    for (auto* b : buttons) addAndMakeVisible (b);
                    lpBtn->onClick = [this] { if (! syncing) client.writeKeygroupParam (54, { 0 }); };
                    nlBtn->onClick = [this] { if (! syncing) client.writeKeygroupParam (54, { 3 }); };
                    trBtn->onClick = [this] { if (! syncing) client.writeKeygroupParam (132, { 0 }); };
                    cnBtn->onClick = [this] { if (! syncing) client.writeKeygroupParam (132, { 1 }); };
                    break;
                }

                case SecEnvelope1:
                case SecEnvelope2:
                {
                    const bool isEnv1 = (section == SecEnvelope1);
                    const uint16_t baseOff = isEnv1 ? 12 : 20;

                    envCanvas = std::make_unique<MesaEnvelopeCanvas>();
                    addAndMakeVisible (*envCanvas);
                    envCanvas->onEnvelopeChanged = [this, baseOff] (int a, int d, int s, int r, bool)
                    {
                        if (syncing) return;
                        client.writeKeygroupParam (baseOff, { u8 (a), u8 (d), u8 (s), u8 (r) });
                    };

                    for (int i = 0; i < 4; ++i)
                    {
                        auto* lbl = envBoxes.add (new juce::Label());
                        lbl->setFont (uiFont (10.0f, false));
                        lbl->setJustificationType (juce::Justification::centred);
                        lbl->setEditable (true, true, false);
                        addAndMakeVisible (lbl);
                        lbl->onTextChange = [this, baseOff, i, lbl]
                        {
                            if (syncing) return;
                            const int val = juce::jlimit (0, 99, lbl->getText().getIntValue());
                            client.writeKeygroupParam (static_cast<uint16_t> (baseOff + i), { u8 (val) });
                        };
                    }

                    templateCombo = std::make_unique<juce::ComboBox>();
                    templateCombo->setTextWhenNothingSelected ("Template...");
                    templateCombo->addItem ("Organ Gate (0/0/99/8)",       1);
                    templateCombo->addItem ("Fast Pluck (0/32/0/18)",      2);
                    templateCombo->addItem ("Brass Punch (6/28/78/20)",    3);
                    templateCombo->addItem ("Lush Jungle Pad (42/50/88/55)",4);
                    templateCombo->addItem ("Slow Strings (55/40/92/60)",  5);
                    addAndMakeVisible (*templateCombo);
                    templateCombo->onChange = [this, baseOff]
                    {
                        if (syncing) return;
                        static const uint8_t presets[5][4] = {
                            { 0, 0, 99, 8 }, { 0, 32, 0, 18 }, { 6, 28, 78, 20 }, { 42, 50, 88, 55 }, { 55, 40, 92, 60 }
                        };
                        const int id = templateCombo->getSelectedId() - 1;
                        if (id >= 0 && id < 5)
                            client.writeKeygroupParam (baseOff, { presets[id][0], presets[id][1], presets[id][2], presets[id][3] });
                    };

                    if (isEnv1)
                    {
                        addKnob ("V-A", -50, 50, 0, palette::knobGold, [this] (int v) { client.writeKeygroupParam (16, { s8 (v) }); });
                        addKnob ("V-R", -50, 50, 0, palette::knobGold, [this] (int v) { client.writeKeygroupParam (17, { s8 (v) }); });
                    }
                    else
                    {
                        addKnob ("->Filt", -50, 50, 0, palette::knobGold,  [this] (int v) { client.writeKeygroupParam (28, { s8 (v) }); });
                        addKnob ("->Pitch", -50, 50, 0, palette::knobGold, [this] (int v) { client.writeKeygroupParam (29, { s8 (v) }); });
                    }
                    break;
                }

                case SecTemperament:
                {
                    static const char* notes[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
                    for (int i = 0; i < 12; ++i)
                    {
                        addKnob (notes[i], -50, 50, 0, palette::knobRed, [this, i] (int v)
                        {
                            // Store locally & send Akai PDATA offset 44..55
                            std::vector<uint8_t> twelve (12, 0);
                            const auto& t = client.getSnapshot().temperament;
                            for (int k = 0; k < 12; ++k)
                                twelve[static_cast<size_t> (k)] = s8 (k == i ? v : t[static_cast<size_t> (k)]);
                            client.writeProgramParam (44, twelve);
                        });
                    }
                    break;
                }

                case SecBlank:
                    break;
            }
        }

        MesaClient&                   client;
        SectionId                     section;
        juce::ComboBox                headerBox;
        juce::OwnedArray<MesaKnob>    knobs;
        juce::OwnedArray<juce::TextButton> buttons;
        juce::OwnedArray<juce::Label> envBoxes;
        std::unique_ptr<MesaEnvelopeCanvas> envCanvas;
        std::unique_ptr<juce::ComboBox>     sampleCombo;
        std::unique_ptr<juce::ComboBox>     templateCombo;
        bool                          syncing = false;
    };

    // =========================================================================
    // ControlCenterContent (Cmd+1, Manual p. 22)
    // =========================================================================

    ControlCenterContent::ControlCenterContent (MesaClient& c)
        : client (c), selectorBar (c)
    {
        client.addListener (this);
        addAndMakeVisible (selectorBar);

        // Authentic 7-card MESA II Control Center layout (with Envelope 1 & Envelope 2 both accessible)
        static const SectionId defaults[7] = {
            SecOutputLevels, // 0: Col 1 top
            SecTuningBend,   // 1: Col 1 bottom
            SecFilter1,      // 2: Col 2 top
            SecLfo1,         // 3: Col 2 bottom
            SecVelocityZone, // 4: Col 3 top
            SecMidiSetup,    // 5: Col 4 top
            SecEnvelope1     // 6: Col 3+4 bottom wide ADSR card (popup swaps to Envelope 2 / Temperament!)
        };
        for (SectionId s : defaults)
        {
            auto* slot = slots.add (new SectionSlot (client, s));
            addAndMakeVisible (slot);
        }
        setSize (780, 466);
        mesaStateChanged();
    }

    ControlCenterContent::~ControlCenterContent()
    {
        client.removeListener (this);
    }

    void ControlCenterContent::mesaStateChanged()
    {
        for (auto* s : slots)
            s->syncFromSnapshot();
    }

    void ControlCenterContent::paint (juce::Graphics& g)
    {
        g.fillAll (palette::panelDark);
    }

    void ControlCenterContent::resized()
    {
        const auto b = getLocalBounds().reduced (4);
        selectorBar.setBounds (b.getX(), b.getY(), b.getWidth(), 48);

        const auto grid = b.withTrimmedTop (52);
        const int colW = (grid.getWidth() - 12) / 4;
        const int topH = (grid.getHeight() * 55) / 100;
        const int botH = grid.getHeight() - topH - 4;

        if (slots.size() >= 7)
        {
            // Col 1: Output & Levels (tall 68%) + Tuning & Bend (32%)
            const int c1Top = (grid.getHeight() * 64) / 100;
            slots[0]->setBounds (grid.getX(),                grid.getY(),              colW, c1Top);
            slots[1]->setBounds (grid.getX(),                grid.getY() + c1Top + 4,  colW, grid.getHeight() - c1Top - 4);

            // Col 2: Filter 1 + LFO 1
            slots[2]->setBounds (grid.getX() + (colW + 4),   grid.getY(),              colW, topH);
            slots[3]->setBounds (grid.getX() + (colW + 4),   grid.getY() + topH + 4,   colW, botH);

            // Col 3 & 4 top: Velocity Zone 1 + MIDI Setup
            slots[4]->setBounds (grid.getX() + (colW + 4)*2, grid.getY(),              colW, topH);
            slots[5]->setBounds (grid.getX() + (colW + 4)*3, grid.getY(),              grid.getWidth() - (colW + 4)*3, topH);

            // Col 3 & 4 bottom wide: Envelope 1 (or Envelope 2 / Temperament)
            slots[6]->setBounds (grid.getX() + (colW + 4)*2, grid.getY() + topH + 4,   grid.getWidth() - (colW + 4)*2, botH);
        }
    }

    // =========================================================================
    // SampleAssignKeySpanContent (Cmd+2, Manual p. 28)
    // =========================================================================

    SampleAssignKeySpanContent::SampleAssignKeySpanContent (MesaClient& c) : client (c)
    {
        client.addListener (this);
        for (auto* b : { &addKgBtn, &dupKgBtn, &delKgBtn, &vxfadeBtn })
            addAndMakeVisible (b);

        addKgBtn.onClick  = [this] { client.addKeygroup(); };
        dupKgBtn.onClick  = [this] { client.duplicateKeygroup (client.getPrimaryKeygroup()); };
        delKgBtn.onClick  = [this] { client.deleteKeygroup (client.getPrimaryKeygroup()); };
        vxfadeBtn.setClickingTogglesState (true);
        vxfadeBtn.onClick = [this]
        {
            client.writeKeygroupParam (30, { vxfadeBtn.getToggleState() ? uint8_t (1) : uint8_t (0) });
        };
        setSize (780, 310);
    }

    SampleAssignKeySpanContent::~SampleAssignKeySpanContent()
    {
        client.removeListener (this);
    }

    void SampleAssignKeySpanContent::mesaStateChanged()
    {
        const auto& snap = client.getSnapshot();
        if (! snap.keygroups.empty())
            vxfadeBtn.setToggleState (snap.keygroups[static_cast<size_t> (client.getPrimaryKeygroup())].velXfade,
                                      juce::dontSendNotification);
        repaint();
    }

    juce::Rectangle<int> SampleAssignKeySpanContent::pianoRect() const
    {
        return { LeftColsW, 28, juce::jmax (120, getWidth() - LeftColsW - RightColsW - 6), 36 };
    }

    juce::Rectangle<int> SampleAssignKeySpanContent::gridRect() const
    {
        return { 6, 66, getWidth() - 12, juce::jmax (60, getHeight() - 72) };
    }

    float SampleAssignKeySpanContent::noteToX (int note) const
    {
        const auto pr = pianoRect();
        const float span = static_cast<float> (LastNote - FirstNote + 1);
        return static_cast<float> (pr.getX()) + (static_cast<float> (note - FirstNote) / span) * static_cast<float> (pr.getWidth());
    }

    int SampleAssignKeySpanContent::xToNote (float x) const
    {
        const auto pr = pianoRect();
        const float norm = (x - static_cast<float> (pr.getX())) / static_cast<float> (juce::jmax (1, pr.getWidth()));
        return juce::jlimit (FirstNote, LastNote, FirstNote + static_cast<int> (std::floor (norm * (LastNote - FirstNote + 1))));
    }

    void SampleAssignKeySpanContent::resized()
    {
        addKgBtn.setBounds (6, 4, 82, 19);
        dupKgBtn.setBounds (92, 4, 88, 19);
        delKgBtn.setBounds (184, 4, 82, 19);
        vxfadeBtn.setBounds (270, 4, 74, 19);
    }

    void SampleAssignKeySpanContent::paint (juce::Graphics& g)
    {
        g.fillAll (palette::panelBase);
        drawSpeckledPanel (g, getLocalBounds(), false);

        if (dragNoteReadout.isNotEmpty())
        {
            g.setColour (juce::Colours::black);
            g.setFont (uiFont (10.5f, true));
            g.drawText ("Note: " + dragNoteReadout, 360, 4, 120, 19, juce::Justification::centredLeft);
        }

        // Top Piano Keyboard (C0 .. G8, Manual p. 28)
        const auto pr = pianoRect();
        g.setColour (juce::Colours::white);
        g.fillRect (pr);
        g.setColour (palette::borderBlack);
        g.drawRect (pr, 1);

        const float keyW = static_cast<float> (pr.getWidth()) / static_cast<float> (LastNote - FirstNote + 1);
        for (int n = FirstNote; n <= LastNote; ++n)
        {
            const int pc = n % 12;
            const bool black = (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10);
            const float x = noteToX (n);
            if (n == activePianoNote)
            {
                g.setColour (palette::knobCyan);
                g.fillRect (x, static_cast<float> (pr.getY() + 1), juce::jmax (2.0f, keyW), static_cast<float> (pr.getHeight() - 14));
            }
            else if (black)
            {
                g.setColour (juce::Colours::black);
                g.fillRect (x, static_cast<float> (pr.getY() + 1), juce::jmax (2.0f, keyW), static_cast<float> (pr.getHeight() - 20));
            }
            else if (pc == 0 || pc == 5)
            {
                g.setColour (juce::Colour (0xffb0b0b0));
                g.drawVerticalLine (static_cast<int> (x), static_cast<float> (pr.getY() + 1), static_cast<float> (pr.getBottom() - 13));
            }

            if (pc == 0)
            {
                g.setColour (juce::Colours::black);
                g.setFont (uiFont (8.5f, false));
                g.drawText ("c" + juce::String ((n / 12) - 2), static_cast<int> (x) + 1, pr.getBottom() - 12, 22, 11, juce::Justification::centredLeft);
            }
        }

        // Column headers matching Manual p. 28: kg | lo | hi | sample | C0..C8 | vel lo | vel hi | keybd
        const auto gr = gridRect();
        drawRecessedBox (g, gr, palette::envCanvasBg);

        const int hdrY = gr.getY() + 1;
        g.setColour (palette::platinumFace);
        g.fillRect (gr.getX() + 1, hdrY, gr.getWidth() - 2, 16);
        g.setColour (palette::borderBlack);
        g.drawHorizontalLine (hdrY + 16, static_cast<float> (gr.getX()), static_cast<float> (gr.getRight()));
        g.setFont (uiFont (9.5f, true));
        g.drawText ("kg",     gr.getX() + 2,   hdrY, 22, 16, juce::Justification::centred);
        g.drawText ("lo",     gr.getX() + 26,  hdrY, 34, 16, juce::Justification::centred);
        g.drawText ("hi",     gr.getX() + 62,  hdrY, 34, 16, juce::Justification::centred);
        g.drawText ("sample", gr.getX() + 100, hdrY, 120, 16, juce::Justification::centredLeft);

        const int rx = pr.getRight() + 2;
        g.drawText ("v.lo",  rx,      hdrY, 32, 16, juce::Justification::centred);
        g.drawText ("v.hi",  rx + 34, hdrY, 32, 16, juce::Justification::centred);
        g.drawText ("keybd", rx + 68, hdrY, 42, 16, juce::Justification::centred);

        // Octave vertical guide lines across span canvas
        for (int n = FirstNote; n <= LastNote; n += 12)
        {
            g.setColour (juce::Colour (0xffc4c4be));
            g.drawVerticalLine (static_cast<int> (noteToX (n)), static_cast<float> (hdrY + 17), static_cast<float> (gr.getBottom() - 1));
        }

        // Keygroup rows
        const auto& snap = client.getSnapshot();
        const int rowH = 22;
        const int primaryKg = client.getPrimaryKeygroup();
        for (size_t i = 0; i < snap.keygroups.size(); ++i)
        {
            const int ry = hdrY + 17 + static_cast<int> (i) * rowH;
            if (ry + rowH > gr.getBottom()) break;
            const auto& kg = snap.keygroups[i];
            const bool sel = (! client.isEditingAllKeygroups() && client.getSelectedKeygroups().count (static_cast<int> (i)) > 0)
                          || (client.isEditingAllKeygroups());

            if (static_cast<int> (i) == primaryKg)
            {
                g.setColour (juce::Colour (0xffdde4f0));
                g.fillRect (gr.getX() + 1, ry, LeftColsW - gr.getX() - 1, rowH - 1);
            }

            g.setColour (juce::Colour (0xffd2cfc4));
            g.fillRect (gr.getX() + 1, ry, 96, rowH - 1);
            g.setColour (juce::Colour (0xffe8e2cc));
            g.fillRect (gr.getX() + 98, ry, LeftColsW - gr.getX() - 99, rowH - 1);
            g.fillRect (rx, ry, RightColsW - 8, rowH - 1);

            g.setColour (juce::Colours::black);
            g.setFont (uiFont (10.0f, sel));
            g.drawText (juce::String (i + 1),            gr.getX() + 2,   ry, 22,  rowH, juce::Justification::centred);
            g.drawText (midiNoteToName (kg.lowKey),      gr.getX() + 26,  ry, 34,  rowH, juce::Justification::centred);
            g.drawText (midiNoteToName (kg.highKey),     gr.getX() + 62,  ry, 34,  rowH, juce::Justification::centred);
            g.drawText (kg.sample.isEmpty() ? "(none)" : kg.sample, gr.getX() + 102, ry, 118, rowH, juce::Justification::centredLeft, true);

            // Draggable horizontal blue key-span bar (Manual p. 28)
            const float x0 = noteToX (juce::jlimit (FirstNote, LastNote, kg.lowKey));
            const float x1 = noteToX (juce::jlimit (FirstNote, LastNote, kg.highKey) + 1);
            const juce::Rectangle<float> bar (x0, static_cast<float> (ry + 2), juce::jmax (4.0f, x1 - x0), static_cast<float> (rowH - 5));
            g.setColour (kg.sounding ? palette::knobCyan : (sel ? palette::spanBarBlue : palette::spanBarBlue.withAlpha (0.65f)));
            g.fillRect (bar);
            g.setColour (palette::borderBlack);
            g.drawRect (bar, 1.0f);

            g.setColour (juce::Colours::black);
            g.drawText (juce::String (kg.velLo), rx,      ry, 32, rowH, juce::Justification::centred);
            g.drawText (juce::String (kg.velHi), rx + 34, ry, 32, rowH, juce::Justification::centred);
            g.drawText (kg.constPitch ? "const" : "track", rx + 68, ry, 42, rowH, juce::Justification::centred);

            g.setColour (juce::Colour (0xffbabab4));
            g.drawHorizontalLine (ry + rowH - 1, static_cast<float> (gr.getX() + 1), static_cast<float> (gr.getRight() - 1));
        }
    }

    void SampleAssignKeySpanContent::mouseDown (const juce::MouseEvent& e)
    {
        const auto pr = pianoRect();
        if (pr.contains (e.getPosition()))
        {
            dragMode = DragPiano;
            activePianoNote = xToNote (e.position.x);
            dragNoteReadout = midiNoteToName (activePianoNote);
            client.sendNoteOn (juce::jmax (1, client.getSnapshot().midiChannel), activePianoNote, 108);
            repaint();
            return;
        }

        const auto gr = gridRect();
        const int rowStart = gr.getY() + 18;
        if (e.y < rowStart) return;
        const int kgIdx = (e.y - rowStart) / 22;
        const auto& snap = client.getSnapshot();
        if (kgIdx < 0 || kgIdx >= static_cast<int> (snap.keygroups.size()))
            return;

        client.selectKeygroup (kgIdx, e.mods.isShiftDown());
        const auto& kg = snap.keygroups[static_cast<size_t> (kgIdx)];

        // Sample popup column click
        if (e.x >= gr.getX() + 98 && e.x < LeftColsW)
        {
            juce::PopupMenu m;
            for (size_t s = 0; s < snap.samples.size(); ++s)
                m.addItem (static_cast<int> (s + 1), snap.samples[s].name, true,
                           snap.samples[s].name.equalsIgnoreCase (kg.sample.trim()));
            m.showMenuAsync (juce::PopupMenu::Options {}, [this, kgIdx, samps = snap.samples] (int res)
            {
                if (res > 0 && res <= static_cast<int> (samps.size()))
                    client.assignKeygroupSample (kgIdx, samps[static_cast<size_t> (res - 1)].name);
            });
            return;
        }

        // Right-side track/const toggle click
        const int rx = pr.getRight() + 2;
        if (e.x >= rx + 66)
        {
            client.writeKeygroupParam (132, { kg.constPitch ? uint8_t (0) : uint8_t (1) }, kgIdx);
            return;
        }

        // Span bar drag (left edge, right edge, or move whole span)
        if (e.x >= pr.getX() && e.x <= pr.getRight())
        {
            const float x0 = noteToX (juce::jmax (FirstNote, kg.lowKey));
            const float x1 = noteToX (juce::jmin (LastNote, kg.highKey) + 1);
            dragKg         = kgIdx;
            dragOrigLow    = juce::jmax (FirstNote, kg.lowKey);
            dragOrigHigh   = juce::jmin (LastNote, kg.highKey);
            dragAnchorNote = xToNote (e.position.x);

            if (std::abs (e.position.x - x0) <= 7.0f)      dragMode = DragLow;
            else if (std::abs (e.position.x - x1) <= 7.0f) dragMode = DragHigh;
            else                                           dragMode = DragMove;
        }
    }

    void SampleAssignKeySpanContent::mouseDrag (const juce::MouseEvent& e)
    {
        if (dragMode == DragPiano)
        {
            const int n = xToNote (e.position.x);
            if (n != activePianoNote)
            {
                const int ch = juce::jmax (1, client.getSnapshot().midiChannel);
                if (activePianoNote >= 0) client.sendNoteOff (ch, activePianoNote);
                activePianoNote = n;
                dragNoteReadout = midiNoteToName (activePianoNote);
                client.sendNoteOn (ch, activePianoNote, 108);
                repaint();
            }
            return;
        }

        if (dragKg < 0 || dragMode == DragNone) return;
        const int curNote = xToNote (e.position.x);
        int lo = dragOrigLow, hi = dragOrigHigh;

        if (dragMode == DragLow)
        {
            lo = juce::jmin (curNote, hi);
            dragNoteReadout = midiNoteToName (lo);
        }
        else if (dragMode == DragHigh)
        {
            hi = juce::jmax (curNote, lo);
            dragNoteReadout = midiNoteToName (hi);
        }
        else if (dragMode == DragMove)
        {
            const int delta = curNote - dragAnchorNote;
            const int width = dragOrigHigh - dragOrigLow;
            lo = juce::jlimit (FirstNote, LastNote - width, dragOrigLow + delta);
            hi = lo + width;
            dragNoteReadout = midiNoteToName (lo) + ".." + midiNoteToName (hi);
        }

        if (client.getSendContinuousData())
            client.writeKeygroupParam (3, { static_cast<uint8_t> (lo), static_cast<uint8_t> (hi) }, dragKg);
        repaint();
    }

    void SampleAssignKeySpanContent::mouseUp (const juce::MouseEvent& e)
    {
        if (dragMode == DragPiano && activePianoNote >= 0)
        {
            client.sendNoteOff (juce::jmax (1, client.getSnapshot().midiChannel), activePianoNote);
            activePianoNote = -1;
        }
        else if (dragKg >= 0 && (dragMode == DragLow || dragMode == DragHigh || dragMode == DragMove))
        {
            const int curNote = xToNote (e.position.x);
            int lo = dragOrigLow, hi = dragOrigHigh;
            if (dragMode == DragLow)       lo = juce::jmin (curNote, hi);
            else if (dragMode == DragHigh) hi = juce::jmax (curNote, lo);
            else
            {
                const int width = dragOrigHigh - dragOrigLow;
                lo = juce::jlimit (FirstNote, LastNote - width, dragOrigLow + (curNote - dragAnchorNote));
                hi = lo + width;
            }
            client.writeKeygroupParam (3, { static_cast<uint8_t> (lo), static_cast<uint8_t> (hi) }, dragKg);
        }
        dragMode = DragNone;
        dragKg   = -1;
        dragNoteReadout.clear();
        repaint();
    }

    // =========================================================================
    // MemoryContent (Cmd+3, Manual p. 29)
    // =========================================================================

    struct MemoryContent::ProgramListModel : public juce::ListBoxModel
    {
        MemoryContent& owner;
        explicit ProgramListModel (MemoryContent& o) : owner (o) {}

        int getNumRows() override { return static_cast<int> (owner.client.getSnapshot().programs.size()); }

        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
        {
            const auto& progs = owner.client.getSnapshot().programs;
            if (row < 0 || row >= static_cast<int> (progs.size())) return;
            const auto& p = progs[static_cast<size_t> (row)];
            const bool isActive = (row == owner.client.getSnapshot().activeProgram);

            if (selected) g.fillAll (palette::listSelect);
            g.setColour (selected ? juce::Colours::white : juce::Colours::black);
            g.setFont (uiFont (10.5f, isActive));
            const juce::String bullet = isActive ? juce::String::fromUTF8 ("\xe2\x80\xa2 ") : "  ";
            g.drawText (bullet + p.name, 4, 0, w - 60, h, juce::Justification::centredLeft, true);
            g.drawText (juce::String (p.progNum), w - 54, 0, 24, h, juce::Justification::centred);
            g.drawText (owner.client.getSnapshot().midiOmni ? "OM" : juce::String (owner.client.getSnapshot().midiChannel),
                        w - 28, 0, 24, h, juce::Justification::centred);
        }

        void listBoxItemClicked (int row, const juce::MouseEvent&) override
        {
            owner.client.selectProgram (row);
        }

        void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override
        {
            owner.renameProgramDialog();
        }
    };

    struct MemoryContent::SampleListModel : public juce::ListBoxModel
    {
        MemoryContent& owner;
        explicit SampleListModel (MemoryContent& o) : owner (o) {}

        int getNumRows() override { return static_cast<int> (owner.client.getSnapshot().samples.size()); }

        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
        {
            const auto& samps = owner.client.getSnapshot().samples;
            if (row < 0 || row >= static_cast<int> (samps.size())) return;
            const auto& s = samps[static_cast<size_t> (row)];

            if (selected) g.fillAll (palette::listSelect);
            g.setColour (selected ? juce::Colours::white : juce::Colours::black);
            g.setFont (uiFont (10.5f, s.used));
            const juce::String bullet = s.used ? juce::String::fromUTF8 ("\xe2\x80\xa2 ") : "  ";
            g.drawText (bullet + s.name, 4, 0, w - 62, h, juce::Justification::centredLeft, true);
            g.setFont (uiFont (9.5f, false));
            const int kb = static_cast<int> ((static_cast<int64_t> (s.frames) * s.channels * 2 + 1023) / 1024);
            g.drawText (juce::String (kb) + "K", w - 58, 0, 54, h, juce::Justification::centredRight);
        }

        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override
        {
            if (owner.onOpenSampleInAudioEditor != nullptr)
                owner.onOpenSampleInAudioEditor (row);
        }
    };

    MemoryContent::MemoryContent (MesaClient& c) : client (c)
    {
        client.addListener (this);
        progModel = std::make_unique<ProgramListModel> (*this);
        sampModel = std::make_unique<SampleListModel> (*this);

        progList.setModel (progModel.get());
        progList.setRowHeight (18);
        sampList.setModel (sampModel.get());
        sampList.setRowHeight (18);
        addAndMakeVisible (progList);
        addAndMakeVisible (sampList);

        for (auto* b : { &speakerBtn, &newProgBtn, &dupProgBtn, &delProgBtn, &importSampBtn, &editWaveBtn, &exportSampBtn, &delSampBtn })
            addAndMakeVisible (b);

        speakerBtn.onStateChange = [this]
        {
            auditionSelected (speakerBtn.isDown());
        };
        newProgBtn.onClick = [this] { newProgramDialog(); };
        dupProgBtn.onClick = [this] { client.duplicateCurrentProgram (""); };
        delProgBtn.onClick = [this] { client.deleteProgram (client.getSnapshot().activeProgram); };

        importSampBtn.onClick = [this] { importAudioDialog(); };
        editWaveBtn.onClick   = [this]
        {
            const int idx = juce::jmax (0, sampList.getSelectedRow());
            if (idx < static_cast<int> (client.getSnapshot().samples.size()) && onOpenSampleInAudioEditor != nullptr)
                onOpenSampleInAudioEditor (idx);
        };
        exportSampBtn.onClick = [this] { exportAudioDialog(); };
        delSampBtn.onClick    = [this] { client.deleteSample (sampList.getSelectedRow()); };

        setSize (440, 340);
        mesaStateChanged();
    }

    MemoryContent::~MemoryContent()
    {
        client.removeListener (this);
    }

    void MemoryContent::auditionSelected (bool down)
    {
        const int ch = juce::jmax (1, client.getSnapshot().midiChannel);
        if (down && auditionNote < 0)
        {
            auditionNote = 60;
            client.sendNoteOn (ch, auditionNote, 112);
        }
        else if (! down && auditionNote >= 0)
        {
            client.sendNoteOff (ch, auditionNote);
            auditionNote = -1;
        }
    }

    void MemoryContent::newProgramDialog()
    {
        auto* aw = new juce::AlertWindow ("New Program", "Please name the program (up to 12 Akai characters):",
                                          juce::MessageBoxIconType::NoIcon);
        aw->addTextEditor ("name", "NEW PROGRAM", "Name:");
        aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw] (int res)
        {
            const juce::String nm = aw->getTextEditorContents ("name").trim();
            delete aw;
            if (res == 1 && nm.isNotEmpty())
                client.createNewProgram (nm);
        }), false);
    }

    void MemoryContent::renameProgramDialog()
    {
        const auto& snap = client.getSnapshot();
        const int idx = snap.activeProgram;
        const juce::String cur = (idx >= 0 && idx < static_cast<int> (snap.programs.size()))
                                   ? snap.programs[static_cast<size_t> (idx)].name : "PROGRAM";
        auto* aw = new juce::AlertWindow ("Rename Current Program", "Enter new program name:",
                                          juce::MessageBoxIconType::NoIcon);
        aw->addTextEditor ("name", cur, "Name:");
        aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, idx] (int res)
        {
            const juce::String nm = aw->getTextEditorContents ("name").trim();
            delete aw;
            if (res == 1 && nm.isNotEmpty())
                client.renameProgram (idx, nm);
        }), false);
    }

    void MemoryContent::importAudioDialog()
    {
        activeChooser = std::make_unique<juce::FileChooser> ("Import Sample (WAV / AIFF)", juce::File {}, "*.wav;*.aif;*.aiff");
        activeChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this] (const juce::FileChooser& fc)
            {
                const auto f = fc.getResult();
                if (! f.existsAsFile()) return;
                SampleAudioBuffer buf;
                juce::String err;
                if (client.importAudioFileToBuffer (f, buf, err))
                    client.uploadSampleAudio (buf, -1);
            });
    }

    void MemoryContent::exportAudioDialog()
    {
        const int idx = juce::jmax (0, sampList.getSelectedRow());
        SampleAudioBuffer buf;
        if (! client.fetchSampleAudio (idx, buf)) return;

        activeChooser = std::make_unique<juce::FileChooser> ("Export Sample as WAV or AIFF",
                                                             juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile (buf.name + ".wav"),
                                                             "*.wav;*.aiff");
        activeChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
            [this, buf] (const juce::FileChooser& fc)
            {
                const auto f = fc.getResult();
                if (f != juce::File {})
                {
                    juce::String err;
                    client.exportBufferToAudioFile (buf, f, err);
                }
            });
    }

    bool MemoryContent::isInterestedInFileDrag (const juce::StringArray& files)
    {
        for (const auto& p : files)
            if (p.endsWithIgnoreCase (".wav") || p.endsWithIgnoreCase (".aif") || p.endsWithIgnoreCase (".aiff")
                || p.endsWithIgnoreCase (".iso") || p.endsWithIgnoreCase (".hda") || p.endsWithIgnoreCase (".img")
                || p.endsWithIgnoreCase (".akai") || p.endsWithIgnoreCase (".hfe") || p.endsWithIgnoreCase (".json"))
                return true;
        return false;
    }

    void MemoryContent::filesDropped (const juce::StringArray& files, int, int)
    {
        for (const auto& path : files)
        {
            const juce::File f (path);
            if (f.hasFileExtension (".wav;.aif;.aiff"))
            {
                SampleAudioBuffer buf;
                juce::String err;
                if (client.importAudioFileToBuffer (f, buf, err))
                    client.uploadSampleAudio (buf, -1);
            }
            else
            {
                juce::String err;
                client.mountDiskFile (f, err);
            }
        }
    }

    void MemoryContent::mesaStateChanged()
    {
        progList.updateContent();
        sampList.updateContent();
        progList.selectRow (client.getSnapshot().activeProgram, false, true);
        if (sampList.getSelectedRow() < 0 && ! client.getSnapshot().samples.empty())
            sampList.selectRow (0);
        repaint();
    }

    void MemoryContent::paint (juce::Graphics& g)
    {
        const auto b = getLocalBounds();
        drawSpeckledPanel (g, b, false);

        // Classic MESA II Memory Summary Header (Manual p. 29)
        const auto& snap = client.getSnapshot();
        g.setColour (juce::Colours::white);
        g.setFont (uiFont (10.5f, false));
        g.drawText ("Programs in memory : " + juce::String (snap.programs.size()), 12, 8, 170, 15, juce::Justification::centredLeft);
        g.drawText ("Samples in memory : "  + juce::String (snap.samples.size()),  12, 23, 170, 15, juce::Justification::centredLeft);
        const juce::String activeName = (! snap.programs.empty() && snap.activeProgram < static_cast<int> (snap.programs.size()))
                                          ? snap.programs[static_cast<size_t> (snap.activeProgram)].name : "(none)";
        g.drawText ("Program being edited : " + activeName, 12, 38, 280, 15, juce::Justification::centredLeft);

        const int pct = snap.totalRamKb > 0 ? juce::jlimit (0, 100, (snap.freeRamKb * 100) / snap.totalRamKb) : 100;
        g.drawText ("Free memory : " + juce::String (snap.freeRamKb) + " K", b.getWidth() - 190, 8, 130, 15, juce::Justification::centredRight);
        g.drawText (juce::String (pct) + "%", b.getWidth() - 110, 23, 50, 15, juce::Justification::centredRight);

        // Column headers
        const int colW = (b.getWidth() - 16) / 2;
        const int hy   = 58;
        drawRecessedBox (g, { 6, hy, colW, 18 }, palette::platinumFace);
        drawRecessedBox (g, { 10 + colW, hy, b.getWidth() - 16 - colW, 18 }, palette::platinumFace);
        g.setColour (juce::Colours::black);
        g.setFont (uiFont (10.0f, true));
        g.drawText ("Programs", 12, hy, colW - 60, 18, juce::Justification::centredLeft);
        g.drawText ("pnum", 6 + colW - 56, hy, 28, 18, juce::Justification::centred);
        g.drawText ("chan", 6 + colW - 28, hy, 26, 18, juce::Justification::centred);
        g.drawText ("Samples", 16 + colW, hy, colW - 20, 18, juce::Justification::centredLeft);
    }

    void MemoryContent::resized()
    {
        const auto b = getLocalBounds();
        speakerBtn.setBounds (b.getWidth() - 52, 8, 44, 28);

        const int colW  = (b.getWidth() - 16) / 2;
        const int listH = juce::jmax (80, b.getHeight() - 134);
        progList.setBounds (6, 77, colW, listH);
        sampList.setBounds (10 + colW, 77, b.getWidth() - 16 - colW, listH);

        const int y1 = 81 + listH;
        const int bwL = (colW - 8) / 3;
        newProgBtn.setBounds (6,                  y1, bwL, 20);
        dupProgBtn.setBounds (6 + bwL + 4,        y1, bwL, 20);
        delProgBtn.setBounds (6 + (bwL + 4) * 2,  y1, colW - (bwL + 4) * 2, 20);

        const int rx = 10 + colW;
        const int rw = b.getWidth() - 16 - colW;
        importSampBtn.setBounds (rx, y1, rw, 20);
        const int bwR = (rw - 8) / 3;
        editWaveBtn.setBounds   (rx,                 y1 + 24, bwR, 20);
        exportSampBtn.setBounds (rx + bwR + 4,       y1 + 24, bwR, 20);
        delSampBtn.setBounds    (rx + (bwR + 4) * 2, y1 + 24, rw - (bwR + 4) * 2, 20);
    }

    // =========================================================================
    // DiskContent (Cmd+4, Manual p. 30)
    // =========================================================================

    struct DiskContent::VolumeListModel : public juce::ListBoxModel
    {
        DiskContent& owner;
        explicit VolumeListModel (DiskContent& o) : owner (o) {}

        int getNumRows() override
        {
            const auto& d = owner.client.getSnapshot().disk;
            if (owner.selectedPart < 0 || owner.selectedPart >= static_cast<int> (d.partitions.size()))
                return 0;
            return static_cast<int> (d.partitions[static_cast<size_t> (owner.selectedPart)].volumes.size());
        }

        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
        {
            const auto& d = owner.client.getSnapshot().disk;
            if (owner.selectedPart < 0 || owner.selectedPart >= static_cast<int> (d.partitions.size())) return;
            const auto& vols = d.partitions[static_cast<size_t> (owner.selectedPart)].volumes;
            if (row < 0 || row >= static_cast<int> (vols.size())) return;

            if (selected) g.fillAll (palette::listSelect);
            g.setColour (selected ? juce::Colours::white : juce::Colours::black);
            g.setFont (uiFont (10.5f, false));
            g.drawText (juce::String (row + 1).paddedLeft ('0', 2) + " - " + vols[static_cast<size_t> (row)].name,
                        6, 0, w - 12, h, juce::Justification::centredLeft, true);
        }

        void listBoxItemClicked (int row, const juce::MouseEvent&) override
        {
            owner.selectedVol = row;
            owner.progList.updateContent();
            owner.sampList.updateContent();
            owner.repaint();
        }
    };

    struct DiskContent::FileColModel : public juce::ListBoxModel
    {
        DiskContent& owner;
        juce::String wantType;
        std::vector<DiskFileEntry> items;

        FileColModel (DiskContent& o, juce::String t) : owner (o), wantType (std::move (t)) {}

        int getNumRows() override { return static_cast<int> (items.size()); }

        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
        {
            if (row < 0 || row >= static_cast<int> (items.size())) return;
            if (selected) g.fillAll (palette::listSelect);
            g.setColour (selected ? juce::Colours::white : juce::Colours::black);
            g.setFont (uiFont (10.0f, false));
            g.drawText (items[static_cast<size_t> (row)].name, 5, 0, w - 48, h, juce::Justification::centredLeft, true);
            g.setFont (uiFont (9.0f, false));
            g.drawText (juce::String ((items[static_cast<size_t> (row)].bytes + 1023) / 1024) + "K",
                        w - 44, 0, 40, h, juce::Justification::centredRight);
        }

        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override
        {
            if (row >= 0 && row < static_cast<int> (items.size()))
                owner.client.loadDiskItemToMemory (owner.selectedPart, owner.selectedVol,
                                                   items[static_cast<size_t> (row)].name,
                                                   items[static_cast<size_t> (row)].type);
        }
    };

    DiskContent::DiskContent (MesaClient& c) : client (c)
    {
        client.addListener (this);
        volModel     = std::make_unique<VolumeListModel> (*this);
        progColModel = std::make_unique<FileColModel> (*this, "p");
        sampColModel = std::make_unique<FileColModel> (*this, "s");

        for (auto* b : { &floppyBtn, &scsiBtn, &mountBtn, &loadBtn })
            addAndMakeVisible (b);
        addAndMakeVisible (partitionBox);

        volList.setModel (volModel.get());     volList.setRowHeight (17);
        progList.setModel (progColModel.get()); progList.setRowHeight (17);
        sampList.setModel (sampColModel.get()); sampList.setRowHeight (17);
        addAndMakeVisible (volList);
        addAndMakeVisible (progList);
        addAndMakeVisible (sampList);

        mountBtn.onClick = [this] { openDiskDialog(); };
        loadBtn.onClick  = [this] { loadSelectedToMemory(); };
        partitionBox.onChange = [this]
        {
            if (updating) return;
            selectedPart = juce::jmax (0, partitionBox.getSelectedId() - 1);
            selectedVol  = 0;
            rebuildLists();
        };

        setSize (440, 360);
        mesaStateChanged();
    }

    DiskContent::~DiskContent()
    {
        client.removeListener (this);
    }

    void DiskContent::openDiskDialog()
    {
        activeChooser = std::make_unique<juce::FileChooser> (
            "Mount Akai Floppy / SCSI Hard Disk / CD-ROM ISO", juce::File {},
            "*.iso;*.hda;*.bin;*.img;*.akai;*.hfe;*.wav;*.json");
        activeChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this] (const juce::FileChooser& fc)
            {
                const auto f = fc.getResult();
                if (f.existsAsFile())
                {
                    juce::String err;
                    client.mountDiskFile (f, err);
                }
            });
    }

    void DiskContent::loadSelectedToMemory()
    {
        const int pRow = progList.getSelectedRow();
        if (pRow >= 0 && pRow < static_cast<int> (progColModel->items.size()))
        {
            const auto& it = progColModel->items[static_cast<size_t> (pRow)];
            client.loadDiskItemToMemory (selectedPart, selectedVol, it.name, it.type);
            return;
        }
        const int sRow = sampList.getSelectedRow();
        if (sRow >= 0 && sRow < static_cast<int> (sampColModel->items.size()))
        {
            const auto& it = sampColModel->items[static_cast<size_t> (sRow)];
            client.loadDiskItemToMemory (selectedPart, selectedVol, it.name, it.type);
        }
    }

    bool DiskContent::isInterestedInFileDrag (const juce::StringArray& files)
    {
        for (const auto& p : files)
            if (p.endsWithIgnoreCase (".iso") || p.endsWithIgnoreCase (".hda") || p.endsWithIgnoreCase (".bin")
                || p.endsWithIgnoreCase (".img") || p.endsWithIgnoreCase (".akai") || p.endsWithIgnoreCase (".hfe"))
                return true;
        return false;
    }

    void DiskContent::filesDropped (const juce::StringArray& files, int, int)
    {
        if (! files.isEmpty())
        {
            juce::String err;
            client.mountDiskFile (juce::File (files[0]), err);
        }
    }

    void DiskContent::rebuildLists()
    {
        progColModel->items.clear();
        sampColModel->items.clear();
        const auto& d = client.getSnapshot().disk;
        if (d.mounted && selectedPart >= 0 && selectedPart < static_cast<int> (d.partitions.size()))
        {
            const auto& vols = d.partitions[static_cast<size_t> (selectedPart)].volumes;
            if (selectedVol >= 0 && selectedVol < static_cast<int> (vols.size()))
            {
                for (const auto& f : vols[static_cast<size_t> (selectedVol)].files)
                {
                    if (f.type == "p")      progColModel->items.push_back (f);
                    else if (f.type == "s") sampColModel->items.push_back (f);
                }
            }
        }
        volList.updateContent();
        volList.selectRow (selectedVol, false, true);
        progList.updateContent();
        sampList.updateContent();
        repaint();
    }

    void DiskContent::mesaStateChanged()
    {
        updating = true;
        const auto& d = client.getSnapshot().disk;
        floppyBtn.setToggleState (d.mounted && d.kind == "FLOPPY", juce::dontSendNotification);
        scsiBtn.setToggleState   (d.mounted && d.kind != "FLOPPY", juce::dontSendNotification);

        partitionBox.clear (juce::dontSendNotification);
        for (size_t i = 0; i < d.partitions.size(); ++i)
            partitionBox.addItem ("Partition " + d.partitions[i].letter, static_cast<int> (i + 1));

        if (! d.partitions.empty())
        {
            selectedPart = juce::jlimit (0, static_cast<int> (d.partitions.size()) - 1, selectedPart);
            partitionBox.setSelectedId (selectedPart + 1, juce::dontSendNotification);
            const int vCnt = static_cast<int> (d.partitions[static_cast<size_t> (selectedPart)].volumes.size());
            selectedVol = juce::jlimit (0, juce::jmax (0, vCnt - 1), selectedVol);
        }
        updating = false;
        rebuildLists();
    }

    void DiskContent::paint (juce::Graphics& g)
    {
        const auto b = getLocalBounds();
        drawSpeckledPanel (g, b, false);

        const auto& d = client.getSnapshot().disk;
        g.setColour (juce::Colours::white);
        g.setFont (uiFont (10.0f, false));
        const juce::String diskLabel = d.mounted ? juce::File (d.path).getFileName() : "(No disk image mounted - click Mount Image...)";
        g.drawText (diskLabel, 12, 32, b.getWidth() - 150, 16, juce::Justification::centredLeft, true);

        const int colW = (b.getWidth() - 16) / 2;
        const int fileHdrY = 148;
        drawRecessedBox (g, { 6, fileHdrY, colW, 18 }, palette::platinumFace);
        drawRecessedBox (g, { 10 + colW, fileHdrY, b.getWidth() - 16 - colW, 18 }, palette::platinumFace);
        g.setColour (juce::Colours::black);
        g.setFont (uiFont (10.0f, true));
        g.drawText ("Programs (double-click to load)", 12, fileHdrY, colW - 12, 18, juce::Justification::centredLeft);
        g.drawText ("Samples (double-click to load)", 16 + colW, fileHdrY, colW - 12, 18, juce::Justification::centredLeft);
    }

    void DiskContent::resized()
    {
        const auto b = getLocalBounds();
        floppyBtn.setBounds (6, 6, 58, 20);
        scsiBtn.setBounds (68, 6, 76, 20);
        partitionBox.setBounds (148, 6, 108, 20);
        mountBtn.setBounds (260, 6, 92, 20);
        loadBtn.setBounds (356, 6, b.getWidth() - 362, 20);

        volList.setBounds (6, 52, b.getWidth() - 12, 90);

        const int colW = (b.getWidth() - 16) / 2;
        const int fh   = juce::jmax (70, b.getHeight() - 174);
        progList.setBounds (6, 167, colW, fh);
        sampList.setBounds (10 + colW, 167, b.getWidth() - 16 - colW, fh);
    }

    // =========================================================================
    // QuickAccessContent (Cmd+5, Manual p. 31)
    // =========================================================================

    QuickAccessContent::QuickAccessContent (MesaClient& c) : client (c)
    {
        client.addListener (this);
        setSize (680, 260);
    }

    QuickAccessContent::~QuickAccessContent()
    {
        client.removeListener (this);
    }

    void QuickAccessContent::mesaStateChanged() { repaint(); }

    void QuickAccessContent::paint (juce::Graphics& g)
    {
        const auto b = getLocalBounds();
        drawSpeckledPanel (g, b, false);

        const auto inner = b.reduced (6);
        drawRecessedBox (g, inner, palette::envCanvasBg);

        static const char* cols[11] = { "KG", "Sample", "Pitch", "Loop", "Filter", "Loud", "Pan", "LoV", "HiV", "Semi", "Span" };
        static const int   colW[11] = { 30,   120,      54,      56,     52,       52,     52,    44,    44,    48,     112 };

        int x = inner.getX() + 1;
        const int hy = inner.getY() + 1;
        g.setColour (palette::platinumFace);
        g.fillRect (x, hy, inner.getWidth() - 2, 18);
        g.setColour (palette::borderBlack);
        g.setFont (uiFont (9.5f, true));
        for (int c = 0; c < 11; ++c)
        {
            g.drawText (cols[c], x, hy, colW[c], 18, juce::Justification::centred);
            x += colW[c];
        }
        g.drawHorizontalLine (hy + 18, static_cast<float> (inner.getX()), static_cast<float> (inner.getRight()));

        const auto& snap = client.getSnapshot();
        const int rowH = 20;
        for (size_t i = 0; i < snap.keygroups.size(); ++i)
        {
            const int ry = hy + 19 + static_cast<int> (i) * rowH;
            if (ry + rowH > inner.getBottom()) break;
            const auto& kg = snap.keygroups[i];

            const juce::String vals[11] = {
                juce::String (i + 1),
                kg.sample.isEmpty() ? "(none)" : kg.sample,
                kg.constPitch ? "Const" : "Track",
                kg.oneShot ? "NoLoop" : "Samp",
                juce::String (kg.filter),
                juce::String (kg.loudness),
                juce::String (kg.pan),
                juce::String (kg.velLo),
                juce::String (kg.velHi),
                juce::String (kg.semi),
                midiNoteToName (kg.lowKey) + ".." + midiNoteToName (kg.highKey)
            };

            int cx = inner.getX() + 1;
            for (int c = 0; c < 11; ++c)
            {
                const bool activeCell = (static_cast<int> (i) == selectedKg && c == selectedCol);
                if (activeCell)
                {
                    g.setColour (palette::listSelect);
                    g.fillRect (cx, ry, colW[c], rowH - 1);
                }
                g.setColour (activeCell ? juce::Colours::white : juce::Colours::black);
                g.setFont (uiFont (10.0f, activeCell));
                g.drawText (vals[c], cx + 2, ry, colW[c] - 4, rowH - 1,
                            c == 1 ? juce::Justification::centredLeft : juce::Justification::centred, true);
                g.setColour (juce::Colour (0xffc8c8c0));
                g.drawVerticalLine (cx + colW[c], static_cast<float> (ry), static_cast<float> (ry + rowH));
                cx += colW[c];
            }
            g.setColour (juce::Colour (0xffc2c2ba));
            g.drawHorizontalLine (ry + rowH - 1, static_cast<float> (inner.getX() + 1), static_cast<float> (inner.getRight() - 1));
        }
    }

    void QuickAccessContent::adjustField (int kgIdx, int colIdx, int delta)
    {
        const auto& snap = client.getSnapshot();
        if (kgIdx < 0 || kgIdx >= static_cast<int> (snap.keygroups.size())) return;
        const auto& kg = snap.keygroups[static_cast<size_t> (kgIdx)];
        auto s8 = [] (int v) { return static_cast<uint8_t> (static_cast<int8_t> (v)); };
        auto u8 = [] (int v) { return static_cast<uint8_t> (v); };

        switch (colIdx)
        {
            case 2: client.writeKeygroupParam (132, { kg.constPitch ? uint8_t (0) : uint8_t (1) }, kgIdx); break;
            case 3: client.writeKeygroupParam (54,  { kg.oneShot ? uint8_t (0) : uint8_t (3) }, kgIdx); break;
            case 4: client.writeKeygroupParam (7,   { u8 (juce::jlimit (0, 99, kg.filter + delta)) }, kgIdx); break;
            case 5: client.writeKeygroupParam (51,  { s8 (juce::jlimit (-50, 50, kg.loudness + delta)) }, kgIdx); break;
            case 6: client.writeKeygroupParam (53,  { s8 (juce::jlimit (-50, 50, kg.pan + delta)) }, kgIdx); break;
            case 7: client.writeKeygroupParam (46,  { u8 (juce::jlimit (0, kg.velHi, kg.velLo + delta)) }, kgIdx); break;
            case 8: client.writeKeygroupParam (47,  { u8 (juce::jlimit (kg.velLo, 127, kg.velHi + delta)) }, kgIdx); break;
            case 9: client.writeKeygroupParam (6,   { s8 (juce::jlimit (-50, 50, kg.semi + delta)) }, kgIdx); break;
            default: break;
        }
    }

    void QuickAccessContent::mouseDown (const juce::MouseEvent& e)
    {
        const auto inner = getLocalBounds().reduced (6);
        const int rowY = inner.getY() + 20;
        if (e.y < rowY) return;
        const int kgIdx = (e.y - rowY) / 20;
        if (kgIdx < 0 || kgIdx >= static_cast<int> (client.getSnapshot().keygroups.size())) return;

        static const int colW[11] = { 30, 120, 54, 56, 52, 52, 52, 44, 44, 48, 112 };
        int cx = inner.getX() + 1;
        int col = 0;
        for (int c = 0; c < 11; ++c)
        {
            if (e.x >= cx && e.x < cx + colW[c]) { col = c; break; }
            cx += colW[c];
        }

        selectedKg  = kgIdx;
        selectedCol = col;
        client.selectKeygroup (kgIdx, false);
        const int delta = e.mods.isRightButtonDown() ? -1 : 1;
        if (col >= 2 && col <= 9)
            adjustField (kgIdx, col, e.mods.isShiftDown() ? delta * 5 : delta);
        repaint();
    }

    // =========================================================================
    // MuteGroupsContent (Cmd+6, Manual p. 31)
    // =========================================================================

    MuteGroupsContent::MuteGroupsContent (MesaClient& c) : client (c)
    {
        client.addListener (this);
        setSize (680, 210);
    }

    MuteGroupsContent::~MuteGroupsContent()
    {
        client.removeListener (this);
    }

    void MuteGroupsContent::mesaStateChanged() { repaint(); }

    void MuteGroupsContent::paint (juce::Graphics& g)
    {
        const auto b = getLocalBounds();
        drawSpeckledPanel (g, b, false);

        const auto inner = b.reduced (6);
        drawRecessedBox (g, inner, palette::envCanvasBg);

        const int labelW = 116;
        const int cols   = 33; // Off + Groups 1..32
        const float cellW = static_cast<float> (inner.getWidth() - labelW - 2) / static_cast<float> (cols);

        const int hy = inner.getY() + 1;
        g.setColour (palette::platinumFace);
        g.fillRect (inner.getX() + 1, hy, inner.getWidth() - 2, 18);
        g.setColour (palette::borderBlack);
        g.setFont (uiFont (8.5f, true));
        g.drawText ("KG / Sample", inner.getX() + 4, hy, labelW - 6, 18, juce::Justification::centredLeft);
        for (int c = 0; c < cols; ++c)
        {
            const int cx = inner.getX() + labelW + static_cast<int> (c * cellW);
            g.drawText (c == 0 ? "Off" : juce::String (c), cx, hy, static_cast<int> (cellW) + 1, 18, juce::Justification::centred);
        }
        g.drawHorizontalLine (hy + 18, static_cast<float> (inner.getX()), static_cast<float> (inner.getRight()));

        const auto& snap = client.getSnapshot();
        const int rowH = 19;
        for (size_t i = 0; i < snap.keygroups.size(); ++i)
        {
            const int ry = hy + 19 + static_cast<int> (i) * rowH;
            if (ry + rowH > inner.getBottom()) break;
            const auto& kg = snap.keygroups[i];

            g.setColour (juce::Colours::black);
            g.setFont (uiFont (9.5f, false));
            g.drawText (juce::String (i + 1) + "  " + kg.sample, inner.getX() + 4, ry, labelW - 6, rowH, juce::Justification::centredLeft, true);

            for (int c = 0; c < cols; ++c)
            {
                const float cx = static_cast<float> (inner.getX() + labelW) + c * cellW;
                g.setColour (juce::Colour (0xffc8c8c0));
                g.drawVerticalLine (static_cast<int> (cx), static_cast<float> (ry), static_cast<float> (ry + rowH));
                if (kg.chokeGroup == c)
                {
                    g.setColour (palette::borderBlack);
                    g.fillEllipse (cx + cellW * 0.5f - 3.5f, static_cast<float> (ry) + rowH * 0.5f - 3.5f, 7.0f, 7.0f);
                }
            }
            g.setColour (juce::Colour (0xffc4c4bc));
            g.drawHorizontalLine (ry + rowH - 1, static_cast<float> (inner.getX() + 1), static_cast<float> (inner.getRight() - 1));
        }
    }

    void MuteGroupsContent::mouseDown (const juce::MouseEvent& e)
    {
        const auto inner = getLocalBounds().reduced (6);
        const int labelW = 116;
        const int rowStart = inner.getY() + 20;
        if (e.y < rowStart || e.x < inner.getX() + labelW) return;

        const int kgIdx = (e.y - rowStart) / 19;
        if (kgIdx < 0 || kgIdx >= static_cast<int> (client.getSnapshot().keygroups.size())) return;

        const float cellW = static_cast<float> (inner.getWidth() - labelW - 2) / 33.0f;
        const int grp = juce::jlimit (0, 32, static_cast<int> ((e.position.x - static_cast<float> (inner.getX() + labelW)) / cellW));
        const uint8_t wire = (grp == 0) ? 0xFFu : static_cast<uint8_t> (grp - 1);
        client.writeKeygroupParam (146, { wire }, kgIdx);
    }
}
