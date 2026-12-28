#include <juce_gui_extra/juce_gui_extra.h>

#include "MesaLookAndFeel.h"
#include "MesaClient.h"
#include "SamplerWindows.h"
#include "AudioEditorWindows.h"
#include "ModernView.h"

namespace mesa::app
{
    using namespace mesa::ui;

    /**
     * Coordinates all floating MESA II desktop windows and swaps the native macOS
     * top-of-screen menu bar dynamically depending on whether Sampler Editor,
     * Audio Editor, or MIDI Keyboard is active (Manual pp. 7, 16, 18-20, 41-46).
     */
    class MesaWorkspace final : public juce::MenuBarModel,
                                private juce::Timer
    {
    public:
        explicit MesaWorkspace (int initialScsiPort, juce::String screenshotOutPath)
            : screenshotPath (std::move (screenshotOutPath))
        {
            juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);

            // 1. Sampler Editor Windows
            controlCenterView = new ControlCenterContent (client);
            controlCenterWin  = makeWindow ("Control Center", EditorContext::SamplerEditor, controlCenterView, 22, 48, false);

            keySpanView = new SampleAssignKeySpanContent (client);
            keySpanWin  = makeWindow ("Sample Assign & Key Span", EditorContext::SamplerEditor, keySpanView, 22, 524, false);

            memoryView = new MemoryContent (client);
            memoryView->onOpenSampleInAudioEditor = [this] (int sampleIdx)
            {
                openSampleInAudioEditor (sampleIdx);
            };
            memoryWin = makeWindow ("Memory", EditorContext::SamplerEditor, memoryView, 814, 48, false);

            diskView = new DiskContent (client);
            diskWin  = makeWindow ("Disk", EditorContext::SamplerEditor, diskView, 814, 418, false);

            quickAccessView = new QuickAccessContent (client);
            quickAccessWin  = makeWindow ("Quick Access", EditorContext::SamplerEditor, quickAccessView, 120, 140, false);

            muteGroupsView = new MuteGroupsContent (client);
            muteGroupsWin  = makeWindow ("Mute groups", EditorContext::SamplerEditor, muteGroupsView, 160, 180, false);

            // 2. Audio Editor Windows (Main Waveform + Tool Bar + Info Bar + Record)
            audioEditorView = new AudioEditorContent (client);
            audioToolView   = new AudioToolBarContent (*audioEditorView);
            audioInfoView   = new AudioInfoBarContent (*audioEditorView);
            audioEditorView->onInfoChanged = [this]
            {
                if (audioInfoView != nullptr) audioInfoView->refreshFromEditor();
                if (audioToolView != nullptr) audioToolView->refreshState();
                if (audioEditorWin != nullptr)
                    audioEditorWin->setName ("Audio Editor - " + audioEditorView->getBuffer().name);
            };

            audioEditorWin = makeWindow ("Audio Editor - SINE", EditorContext::AudioEditor, audioEditorView, 180, 96, false);
            audioToolWin   = makeWindow ("Tools", EditorContext::AudioEditor, audioToolView, 80, 96, false);
            audioInfoWin   = makeWindow ("Info", EditorContext::AudioEditor, audioInfoView, 852, 96, false);

            recordView = new RecordWindowContent (client);
            recordView->onRecordingFinished = [this]
            {
                client.refreshFromSampler();
                const int n = static_cast<int> (client.getSnapshot().samples.size());
                if (n > 0) openSampleInAudioEditor (n - 1);
            };
            recordWin = makeWindow ("Record", EditorContext::AudioEditor, recordView, 320, 220, false);

            // 3. MIDI Keyboard Window
            keyboardView = new MidiKeyboardContent (client);
            keyboardWin  = makeWindow ("MIDI Keyboard", EditorContext::MidiKeyboard, keyboardView, 814, 640, false);

            // 4. The default window
            modernView = new mesa::modern::ModernView (client);
            modernView->onChangesShown = [this] { menuItemsChanged(); };
            modernWin = std::make_unique<ModernWindow>();
            modernWin->setContentOwned (modernView, true);
            if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            {
                // The page is drawn at 1440 x 900 and scales: fit it on the screen.
                const auto area = display->userArea;
                const double k = juce::jmin (1.0, (area.getWidth() - 40) / 1440.0, (area.getHeight() - 60) / 900.0);
                modernWin->centreWithSize (juce::roundToInt (1440 * k), juce::roundToInt (900 * k));
            }
            modernWin->setVisible (true);

           #if JUCE_MAC
            juce::MenuBarModel::setMacMainMenu (this);
           #endif

            client.autoConnect (initialScsiPort);

            if (screenshotPath.isNotEmpty())
                startTimer (650);
        }

        ~MesaWorkspace() override
        {
            stopTimer();
           #if JUCE_MAC
            juce::MenuBarModel::setMacMainMenu (nullptr);
           #endif
            modernWin.reset();
            recordWin.reset();
            audioInfoWin.reset();
            audioToolWin.reset();
            audioEditorWin.reset();
            keyboardWin.reset();
            muteGroupsWin.reset();
            quickAccessWin.reset();
            diskWin.reset();
            memoryWin.reset();
            keySpanWin.reset();
            controlCenterWin.reset();
            juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        }

        // ---- Dynamic Top-of-Screen macOS Menu Bar ----

        juce::StringArray getMenuBarNames() override
        {
            if (! classicMode)
                return { "File", "Edit", "View", "Sampler" };
            if (activeContext == EditorContext::AudioEditor)
                return { "File", "Edit", "Editors", "View", "DSP" };
            if (activeContext == EditorContext::MidiKeyboard)
                return { "File", "Editors" };
            return { "File", "Edit", "Editors", "Sampler", "Windows" };
        }

        juce::PopupMenu getMenuForIndex (int menuIndex, const juce::String& menuName) override
        {
            juce::ignoreUnused (menuIndex);
            juce::PopupMenu m;

            if (! classicMode)
                return getEditorMenu (menuName);

            if (menuName == "Editors")
            {
                m.addItem (300, "Back to Atlantis Editor");
                m.addSeparator();
                m.addItem (301, "Sampler Editor", true, activeContext == EditorContext::SamplerEditor);
                m.addItem (302, "Audio Editor",   true, activeContext == EditorContext::AudioEditor);
                m.addItem (303, "MIDI Keyboard",  true, activeContext == EditorContext::MidiKeyboard);
                return m;
            }

            if (menuName == "File")
            {
                if (activeContext == EditorContext::AudioEditor)
                {
                    m.addItem (401, "New Audio Buffer");
                    m.addItem (402, "Open Audio File (WAV / AIFF)...");
                    m.addItem (403, "Save Audio File As...");
                    m.addItem (404, "Send to Sampler Memory");
                    m.addSeparator();
                    m.addItem (405, "Record...");
                }
                else
                {
                    m.addItem (101, "New Program...");
                    m.addItem (102, "Mount Disk / ISO / WAV...");
                    m.addItem (103, "Save Active Program (.json)...");
                    m.addSeparator();
                    m.addItem (104, "Import Sample (WAV / AIFF)...");
                    m.addItem (105, "Export Selected Sample...");
                }
                m.addSeparator();
                m.addItem (199, "Quit Atlantis Editor");
                return m;
            }

            if (menuName == "Edit")
            {
                if (activeContext == EditorContext::AudioEditor)
                {
                    m.addItem (501, "Undo");
                    m.addSeparator();
                    m.addItem (502, "Copy");
                    m.addItem (503, "Paste");
                    m.addItem (504, "Paste + Merge");
                    m.addItem (505, "Clear to Silence");
                    m.addSeparator();
                    m.addItem (506, "Select All");
                    m.addItem (507, "Select None");
                    m.addItem (508, "Cut Outside Selection");
                    m.addSeparator();
                    m.addItem (509, "Add Right Channel");
                    m.addItem (510, "Merge To Mono");
                    m.addSeparator();
                    m.addItem (511, "Both Channels",      true, audioEditorView->getChannelMask() == ChannelEditMask::Both);
                    m.addItem (512, "Left Channel Only",  true, audioEditorView->getChannelMask() == ChannelEditMask::LeftOnly);
                    m.addItem (513, "Right Channel Only", true, audioEditorView->getChannelMask() == ChannelEditMask::RightOnly);
                }
                else
                {
                    m.addItem (201, "Duplicate Current Program");
                    m.addItem (202, "Duplicate Keygroup");
                    m.addSeparator();
                    m.addItem (203, "Select All Keygroups (Batch Edit)", true, client.isEditingAllKeygroups());
                }
                return m;
            }

            if (menuName == "Sampler")
            {
                const bool usingScsi = (client.getTransportMode() == TransportMode::Scsi);
                m.addItem (601, usingScsi ? "Use MIDI (Akai 48h SysEx)" : "Use SCSI (Atlantis Virtual SCSI)");
                m.addItem (602, "Send Continuous Data", true, client.getSendContinuousData());
                m.addItem (603, "Find Sampler...");
                m.addItem (604, "Refresh from Sampler");
                m.addSeparator();
                m.addItem (605, "Add Keygroup");
                m.addItem (606, "Delete Keygroup");
                return m;
            }

            if (menuName == "Windows")
            {
                m.addItem (701, "Control Center (Cmd+1)",           true, controlCenterWin->isVisible());
                m.addItem (702, "Sample Assign & Key Span (Cmd+2)", true, keySpanWin->isVisible());
                m.addItem (703, "Memory (Cmd+3)",                   true, memoryWin->isVisible());
                m.addItem (704, "Disk (Cmd+4)",                     true, diskWin->isVisible());
                m.addItem (705, "Quick Access (Cmd+5)",             true, quickAccessWin->isVisible());
                m.addItem (706, "Mute Groups (Cmd+6)",              true, muteGroupsWin->isVisible());
                m.addSeparator();
                m.addItem (707, "Audio Editor",                     true, audioEditorWin->isVisible());
                m.addItem (708, "MIDI Keyboard",                    true, keyboardWin->isVisible());
                return m;
            }

            if (menuName == "View")
            {
                m.addItem (801, "Tool Bar", true, audioToolWin->isVisible());
                m.addItem (802, "Info Bar", true, audioInfoWin->isVisible());
                m.addSeparator();
                m.addItem (803, "Sample Points", true, audioEditorView->getRulerUnit() == RulerUnit::SamplePoints);
                m.addItem (804, "Seconds",       true, audioEditorView->getRulerUnit() == RulerUnit::Seconds);
                m.addItem (805, "mS",            true, audioEditorView->getRulerUnit() == RulerUnit::Milliseconds);
                m.addSeparator();
                m.addItem (806, "Fit");
                return m;
            }

            if (menuName == "DSP")
            {
                m.addItem (901, "+3 dB");
                m.addItem (902, "-3 dB");
                m.addItem (903, "Analyse... (3D Waterfall FFT)");
                m.addItem (904, "EQ Filter... (7-Band)");
                m.addItem (905, "Fade...");
                m.addItem (906, "High Pass Filter...");
                m.addItem (907, "Invert");
                m.addItem (908, "Low Pass Filter...");
                m.addItem (909, "Noise");
                m.addItem (910, "Normalise");
                m.addItem (911, "Quick Filter...");
                m.addItem (912, "Reverse");
                m.addItem (913, "Time Stretch... (Akai S1000 ROM)");
                return m;
            }

            return m;
        }

        juce::PopupMenu getEditorMenu (const juce::String& menuName)
        {
            juce::PopupMenu m;
            if (menuName == "File")
            {
                m.addItem (101, "New Program...");
                m.addItem (102, "Mount Disk / ISO / WAV...");
                m.addItem (103, "Save Active Program (.json)...");
                m.addSeparator();
                m.addItem (104, "Import Sample (WAV / AIFF)...");
                m.addSeparator();
                m.addItem (199, "Quit Atlantis Editor");
            }
            else if (menuName == "Edit")
            {
                m.addItem (720, "Undo");
            }
            else if (menuName == "View")
            {
                m.addItem (710, "Sound");
                m.addItem (711, "Loop");
                m.addItem (700, modernView->changesShown() ? "Hide Changes" : "Show Changes");
                m.addSeparator();
                m.addItem (301, "MESA (Classic, for Purists)");
            }
            else if (menuName == "Sampler")
            {
                const bool usingScsi = (client.getTransportMode() == TransportMode::Scsi);
                m.addItem (601, usingScsi ? "Use MIDI (Akai 48h SysEx)" : "Use SCSI (Atlantis Virtual SCSI)");
                m.addItem (603, "Find Sampler...");
                m.addItem (604, "Refresh from Sampler");
            }
            return m;
        }

        /** The classic windows and the editor are never on screen together. */
        void setClassicMode (bool classic)
        {
            classicMode = classic;
            if (classic)
                modernWin->setVisible (false);
            else
            {
                for (auto* w : { controlCenterWin.get(), keySpanWin.get(), memoryWin.get(), diskWin.get(), quickAccessWin.get(),
                                 muteGroupsWin.get(), audioEditorWin.get(), audioToolWin.get(), audioInfoWin.get(),
                                 recordWin.get(), keyboardWin.get() })
                    w->setVisible (false);
                modernWin->setVisible (true);
                modernWin->toFront (true);
                modernView->takeKeys();
            }
            menuItemsChanged();
        }

        void menuItemSelected (int id, int) override
        {
            switch (id)
            {
                case 199: juce::JUCEApplication::getInstance()->systemRequestedQuit(); break;

                // Editors switcher
                case 700: modernView->setChangesShown (! modernView->changesShown()); break;
                case 300: setClassicMode (false); break;
                case 710: modernView->showTab ("sound"); break;
                case 711: modernView->showTab ("loop"); break;
                case 720: modernView->undo(); break;
                case 301:
                    setClassicMode (true);
                    setContext (EditorContext::SamplerEditor);
                    showAndFront (*controlCenterWin);
                    showAndFront (*memoryWin);
                    break;
                case 302:
                    setContext (EditorContext::AudioEditor);
                    showAndFront (*audioEditorWin);
                    showAndFront (*audioToolWin);
                    showAndFront (*audioInfoWin);
                    break;
                case 303:
                    setContext (EditorContext::MidiKeyboard);
                    showAndFront (*keyboardWin);
                    break;

                // Sampler File & Edit
                case 101: client.createNewProgram ("NEW PROGRAM"); break;
                case 102: openFileForSampler ("*.iso;*.hda;*.bin;*.img;*.akai;*.hfe;*.wav;*.json", false); break;
                case 103: saveProgramJsonDialog(); break;
                case 104: openFileForSampler ("*.wav;*.aif;*.aiff", true); break;
                case 105: exportCurrentAudioBufferDialog(); break;

                case 201: client.duplicateCurrentProgram (""); break;
                case 202: client.duplicateKeygroup (client.getPrimaryKeygroup()); break;
                case 203: client.setEditAllKeygroups (! client.isEditingAllKeygroups()); break;

                // Sampler Menu
                case 601:
                    client.setTransportMode (client.getTransportMode() == TransportMode::Scsi ? TransportMode::Midi : TransportMode::Scsi);
                    menuItemsChanged();
                    break;
                case 602:
                    client.setSendContinuousData (! client.getSendContinuousData());
                    menuItemsChanged();
                    break;
                case 603: showFindSamplerDialog(); break;
                case 604: client.refreshFromSampler(); break;
                case 605: client.addKeygroup(); break;
                case 606: client.deleteKeygroup (client.getPrimaryKeygroup()); break;

                // Windows Menu
                case 701: toggleWindow (*controlCenterWin); break;
                case 702: toggleWindow (*keySpanWin); break;
                case 703: toggleWindow (*memoryWin); break;
                case 704: toggleWindow (*diskWin); break;
                case 705: toggleWindow (*quickAccessWin); break;
                case 706: toggleWindow (*muteGroupsWin); break;
                case 707:
                    toggleWindow (*audioEditorWin);
                    audioToolWin->setVisible (audioEditorWin->isVisible());
                    audioInfoWin->setVisible (audioEditorWin->isVisible());
                    break;
                case 708: toggleWindow (*keyboardWin); break;

                // Audio Editor File
                case 401:
                {
                    SampleAudioBuffer blank;
                    blank.name = "UNTITLED";
                    blank.left.assign (44100, 0.0f);
                    audioEditorView->loadBuffer (std::move (blank));
                    break;
                }
                case 402: openAudioIntoEditorDialog(); break;
                case 403: exportCurrentAudioBufferDialog(); break;
                case 404: audioEditorView->pushToSamplerMemory(); break;
                case 405: showAndFront (*recordWin); break;

                // Audio Editor Edit
                case 501: audioEditorView->undo(); break;
                case 502: audioEditorView->copySelection(); break;
                case 503: audioEditorView->pasteAtCursor (false); break;
                case 504: audioEditorView->pasteAtCursor (true); break;
                case 505: audioEditorView->clearSelectionToSilence(); break;
                case 506: audioEditorView->selectAll(); break;
                case 507: audioEditorView->selectNone(); break;
                case 508: audioEditorView->cutOutsideSelection(); break;
                case 509: audioEditorView->addRightChannel(); break;
                case 510: audioEditorView->mergeToMono(); break;
                case 511: audioEditorView->setChannelMask (ChannelEditMask::Both); break;
                case 512: audioEditorView->setChannelMask (ChannelEditMask::LeftOnly); break;
                case 513: audioEditorView->setChannelMask (ChannelEditMask::RightOnly); break;

                // Audio Editor View
                case 801: toggleWindow (*audioToolWin); break;
                case 802: toggleWindow (*audioInfoWin); break;
                case 803: audioEditorView->setRulerUnit (RulerUnit::SamplePoints); break;
                case 804: audioEditorView->setRulerUnit (RulerUnit::Seconds); break;
                case 805: audioEditorView->setRulerUnit (RulerUnit::Milliseconds); break;
                case 806: audioEditorView->zoomToFit(); break;

                // Audio Editor DSP
                case 901: audioEditorView->dspGainDb (3.0f); break;
                case 902: audioEditorView->dspGainDb (-3.0f); break;
                case 903: audioEditorView->dspShowWaterfallFft(); break;
                case 904: audioEditorView->dspShowGraphicEq(); break;
                case 905: audioEditorView->dspShowFadeDialog(); break;
                case 906: audioEditorView->dspShowFilterDialog (0); break;
                case 907: audioEditorView->dspInvert(); break;
                case 908: audioEditorView->dspShowFilterDialog (1); break;
                case 909: audioEditorView->dspAddNoise(); break;
                case 910: audioEditorView->dspNormalise(); break;
                case 911: audioEditorView->dspShowFilterDialog (2); break;
                case 912: audioEditorView->dspReverse(); break;
                case 913: audioEditorView->dspShowTimeStretchDialog(); break;
                default: break;
            }
        }

    private:
        void timerCallback() override
        {
            stopTimer();
            if (screenshotPath.isEmpty()) return;

            // Show all signature windows, capture composite snapshot for visual verification, and exit cleanly
            if (! client.getSnapshot().samples.empty())
                openSampleInAudioEditor (0);
            else
            {
                audioEditorWin->setVisible (true);
                audioToolWin->setVisible (true);
                audioInfoWin->setVisible (true);
            }

            const juce::File out (screenshotPath);
            out.getParentDirectory().createDirectory();


            // Render a crisp 1500x980 composite desktop canvas showing MESA II's full window suite
            juce::Image desktop (juce::Image::ARGB, 1500, 980, true);
            {
                juce::Graphics g (desktop);
                g.fillAll (juce::Colour (0xff455064)); // Classic Mac OS 8 desktop slate blue

                auto blit = [&] (juce::Component* win, int x, int y)
                {
                    if (win == nullptr) return;
                    const auto snap = win->createComponentSnapshot (win->getLocalBounds());
                    g.setColour (juce::Colours::black.withAlpha (0.35f));
                    g.fillRect (x + 4, y + 4, snap.getWidth(), snap.getHeight());
                    g.drawImageAt (snap, x, y);
                };

                blit (controlCenterWin.get(), 14,  14);
                blit (memoryWin.get(),        808, 14);
                blit (keySpanWin.get(),       14,  512);
                blit (audioToolWin.get(),     808, 386);
                blit (audioEditorWin.get(),   908, 386);
                blit (keyboardWin.get(),      14,  812);
            }

            juce::PNGImageFormat png;
            if (std::unique_ptr<juce::FileOutputStream> stream (out.createOutputStream()); stream != nullptr)
                png.writeImageToStream (desktop, *stream);

            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }

        void setContext (EditorContext ctx)
        {
            if (activeContext == ctx) return;
            activeContext = ctx;
            menuItemsChanged();
        }

        std::unique_ptr<MesaWindow> makeWindow (const juce::String& title, EditorContext ctx,
                                                juce::Component* content, int x, int y, bool visible = true)
        {
            auto w = std::make_unique<MesaWindow> (title, ctx);
            w->setContentOwned (content, true);
            w->setTopLeftPosition (x, y);
            w->onActivated = [this] (EditorContext c) { setContext (c); };
            w->setVisible (visible);
            return w;
        }

        static void showAndFront (MesaWindow& w)
        {
            w.setVisible (true);
            w.toFront (true);
        }

        static void toggleWindow (MesaWindow& w)
        {
            if (w.isVisible()) w.setVisible (false);
            else               showAndFront (w);
        }

        void openSampleInAudioEditor (int sampleIdx)
        {
            SampleAudioBuffer buf;
            if (client.fetchSampleAudio (sampleIdx, buf))
            {
                audioEditorView->loadBuffer (std::move (buf));
                showAndFront (*audioEditorWin);
                showAndFront (*audioToolWin);
                showAndFront (*audioInfoWin);
                setContext (EditorContext::AudioEditor);
            }
        }

        void showFindSamplerDialog()
        {
            const auto beacons = scsi::discoverSamplers();
            const auto midiOuts = juce::MidiOutput::getAvailableDevices();
            const auto midiIns  = juce::MidiInput::getAvailableDevices();

            auto* aw = new juce::AlertWindow ("Find Sampler (SCSI & CoreMIDI)",
                                              "Select a live Atlantis sampler (Virtual SCSI) or MIDI interface:",
                                              juce::MessageBoxIconType::NoIcon);

            juce::StringArray scsiChoices;
            for (const auto& b : beacons)
                scsiChoices.add ("SCSI ID " + juce::String (b.scsiId) + " - "
                                 + (b.model == "s1000" ? "Atlantis S10000" : "Atlantis S9500")
                                 + " (" + b.wrapper + " | " + b.programName + ")");
            if (scsiChoices.isEmpty())
                scsiChoices.add ("(No running Atlantis instances found)");
            aw->addComboBox ("scsi", scsiChoices, "Virtual SCSI Samplers:");

            juce::StringArray outNames, inNames;
            outNames.add ("(None — Use Virtual SCSI above)");
            for (const auto& d : midiOuts) outNames.add (d.name);
            inNames.add ("(None)");
            for (const auto& d : midiIns) inNames.add (d.name);

            aw->addComboBox ("mout", outNames, "CoreMIDI Out (to Sampler):");
            aw->addComboBox ("min",  inNames,  "CoreMIDI In (from Sampler):");
            aw->addButton ("Connect", 1, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton ("Cancel",  0, juce::KeyPress (juce::KeyPress::escapeKey));

            aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, beacons, midiOuts, midiIns] (int res)
            {
                const int scsiIdx = aw->getComboBoxComponent ("scsi")->getSelectedItemIndex();
                const int moutIdx = aw->getComboBoxComponent ("mout")->getSelectedItemIndex();
                const int minIdx  = aw->getComboBoxComponent ("min")->getSelectedItemIndex();
                delete aw;
                if (res != 1) return;

                if (moutIdx > 0 && moutIdx <= midiOuts.size())
                {
                    const juce::String outId = midiOuts[moutIdx - 1].identifier;
                    const juce::String inId  = (minIdx > 0 && minIdx <= midiIns.size()) ? midiIns[minIdx - 1].identifier : juce::String();
                    client.connectMidiPorts (outId, inId);
                }
                else if (scsiIdx >= 0 && scsiIdx < static_cast<int> (beacons.size()))
                {
                    client.connectScsiPort (beacons[static_cast<size_t> (scsiIdx)].port,
                                            beacons[static_cast<size_t> (scsiIdx)].scsiId);
                }
                menuItemsChanged();
            }), false);
        }

        void openFileForSampler (const juce::String& pattern, bool isSampleImport)
        {
            fileChooser = std::make_unique<juce::FileChooser> (
                isSampleImport ? "Import Sample (WAV / AIFF)" : "Mount Akai Disk / ISO / JSON",
                juce::File {}, pattern);
            fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [this, isSampleImport] (const juce::FileChooser& fc)
                {
                    const auto f = fc.getResult();
                    if (! f.existsAsFile()) return;
                    juce::String err;
                    if (isSampleImport)
                    {
                        SampleAudioBuffer buf;
                        if (client.importAudioFileToBuffer (f, buf, err))
                            client.uploadSampleAudio (buf, -1);
                    }
                    else
                    {
                        client.mountDiskFile (f, err);
                    }
                });
        }

        void openAudioIntoEditorDialog()
        {
            fileChooser = std::make_unique<juce::FileChooser> ("Open Audio File into Audio Editor", juce::File {}, "*.wav;*.aif;*.aiff");
            fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [this] (const juce::FileChooser& fc)
                {
                    const auto f = fc.getResult();
                    if (! f.existsAsFile()) return;
                    SampleAudioBuffer buf;
                    juce::String err;
                    if (client.importAudioFileToBuffer (f, buf, err))
                        audioEditorView->loadBuffer (std::move (buf));
                });
        }

        void exportCurrentAudioBufferDialog()
        {
            const auto& b = audioEditorView->getBuffer();
            fileChooser = std::make_unique<juce::FileChooser> (
                "Save Sample As WAV or AIFF",
                juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile (b.name + ".wav"),
                "*.wav;*.aiff");
            fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                [this] (const juce::FileChooser& fc)
                {
                    const auto f = fc.getResult();
                    if (f != juce::File {})
                    {
                        juce::String err;
                        client.exportBufferToAudioFile (audioEditorView->getBuffer(), f, err);
                    }
                });
        }

        void saveProgramJsonDialog()
        {
            fileChooser = std::make_unique<juce::FileChooser> (
                "Save Active Program as Atlantis IR v2 JSON",
                juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile ("program.json"),
                "*.json");
            fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                [this] (const juce::FileChooser& fc)
                {
                    const auto f = fc.getResult();
                    if (f != juce::File {})
                        client.saveActiveProgramJson (f);
                });
        }

        struct ModernWindow : public juce::DocumentWindow
        {
            ModernWindow() : juce::DocumentWindow ("Atlantis Editor", mesa::modern::kBackground, juce::DocumentWindow::allButtons)
            {
                setUsingNativeTitleBar (true);
                setResizable (true, false);
                setResizeLimits (960, 600, 2880, 1800);
            }
            void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
            void activeWindowStatusChanged() override
            {
                juce::DocumentWindow::activeWindowStatusChanged();
                if (auto* view = dynamic_cast<mesa::modern::ModernView*> (getContentComponent()); view != nullptr && isActiveWindow())
                    view->takeKeys();
            }
        };

        mesa::modern::ModernView* modernView = nullptr;
        bool classicMode = false;
        std::unique_ptr<ModernWindow> modernWin;

        MesaLookAndFeel lookAndFeel;
        MesaClient      client;
        EditorContext   activeContext = EditorContext::SamplerEditor;
        juce::String    screenshotPath;

        ControlCenterContent*       controlCenterView = nullptr;
        SampleAssignKeySpanContent* keySpanView       = nullptr;
        MemoryContent*              memoryView        = nullptr;
        DiskContent*                diskView          = nullptr;
        QuickAccessContent*         quickAccessView   = nullptr;
        MuteGroupsContent*          muteGroupsView    = nullptr;
        AudioEditorContent*         audioEditorView   = nullptr;
        AudioToolBarContent*        audioToolView     = nullptr;
        AudioInfoBarContent*        audioInfoView     = nullptr;
        RecordWindowContent*        recordView        = nullptr;
        MidiKeyboardContent*        keyboardView      = nullptr;

        std::unique_ptr<MesaWindow> controlCenterWin;
        std::unique_ptr<MesaWindow> keySpanWin;
        std::unique_ptr<MesaWindow> memoryWin;
        std::unique_ptr<MesaWindow> diskWin;
        std::unique_ptr<MesaWindow> quickAccessWin;
        std::unique_ptr<MesaWindow> muteGroupsWin;
        std::unique_ptr<MesaWindow> audioEditorWin;
        std::unique_ptr<MesaWindow> audioToolWin;
        std::unique_ptr<MesaWindow> audioInfoWin;
        std::unique_ptr<MesaWindow> recordWin;
        std::unique_ptr<MesaWindow> keyboardWin;

        std::unique_ptr<juce::FileChooser> fileChooser;
    };

    class MesaApplication final : public juce::JUCEApplication
    {
    public:
        const juce::String getApplicationName() override    { return "Atlantis Editor"; }
        const juce::String getApplicationVersion() override { return "2.0.0"; }
        bool moreThanOneInstanceAllowed() override          { return true; }

        void initialise (const juce::String& commandLine) override
        {
            int scsiPort = 0;
            juce::String screenshotOut;

            const auto args = juce::StringArray::fromTokens (commandLine, true);
            for (int i = 0; i < args.size(); ++i)
            {
                if (args[i] == "--scsi-port" && i + 1 < args.size())
                    scsiPort = args[i + 1].unquoted().getIntValue();
                else if (args[i] == "--screenshot" && i + 1 < args.size())
                    screenshotOut = args[i + 1].unquoted();
            }

            workspace = std::make_unique<MesaWorkspace> (scsiPort, screenshotOut);
        }

        void shutdown() override
        {
            workspace.reset();
        }

        void systemRequestedQuit() override
        {
            quit();
        }

    private:
        std::unique_ptr<MesaWorkspace> workspace;
    };
}

START_JUCE_APPLICATION (mesa::app::MesaApplication)
