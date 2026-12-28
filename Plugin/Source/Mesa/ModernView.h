#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include <set>
#include "MesaClient.h"
#include "EditorUI.h"
#include "WebFocus.h"

namespace mesa::modern
{
    const juce::Colour kBackground { 0xffd7d9d4 };

    /** The default window: editor.html in a web view, fed from the sampler. */
    class ModernView : public juce::Component,
                       private MesaClient::Listener,
                       private juce::Timer
    {
    public:
        std::function<void()> onChangesShown;

        bool changesShown() const { return showChanges; }
        void setChangesShown (bool shown)
        {
            showChanges = shown;
            browser->emitEventIfBrowserIsVisible ("changes", shown);
            if (onChangesShown) onChangesShown();
        }

        explicit ModernView (MesaClient& c) : client (c)
        {
            browser = std::make_unique<juce::WebBrowserComponent> (
                juce::WebBrowserComponent::Options()
                    .withNativeIntegrationEnabled()
                    .withKeepPageLoadedWhenBrowserIsHidden()
                    .withResourceProvider ([] (const juce::String&) { return page(); })
                    .withEventListener ("ui", [this] (const juce::var& m) { handle (m); }));
            addAndMakeVisible (*browser);
            client.addListener (this);
            browser->goToURL (juce::WebBrowserComponent::getResourceProviderRoot());
            setSize (1440, 900);
            startTimer (500);
        }

        /** A hidden editor must not leave a note sounding. */
        void visibilityChanged() override { if (! isVisible()) release(); }

        ~ModernView() override
        {
            release();
            client.removeListener (this);
        }

        void showTab (const juce::String& name) { browser->emitEventIfBrowserIsVisible ("tab", name); }
        void undo() { browser->emitEventIfBrowserIsVisible ("undo", true); }
        void resized() override { browser->setBounds (getLocalBounds()); }

        /** So the typing keys play without a click first. */
        void takeKeys()
        {
           #if JUCE_MAC
            if (auto* peer = getPeer())
                focusWebView (peer->getNativeHandle());
           #endif
        }

    private:
        static std::optional<juce::WebBrowserComponent::Resource> page()
        {
            const auto* data = reinterpret_cast<const std::byte*> (EditorUI::editor_html);
            return juce::WebBrowserComponent::Resource { { data, data + EditorUI::editor_htmlSize }, "text/html" };
        }

        /** The editor goes when its sampler does: after a connection to Atlantis
            is lost and none comes back. Hardware over MIDI is left alone. */
        void timerCallback() override
        {
            if (client.getTransportMode() != TransportMode::Scsi)
                lostFor = -1;
            else if (client.getSnapshot().connected)
                lostFor = 0;
            else if (lostFor >= 0 && ++lostFor >= 4)
                juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }

        int channel() const { return juce::jmax (1, client.getSnapshot().midiChannel); }

        void release()
        {
            for (const int note : held)
                client.sendNoteOff (channel(), note);
            held.clear();
        }

        void apply (const juce::String& type, const juce::var& m)
        {
            if (type == "param")
            {
                const int offset = m["offset"], value = m["value"];
                client.writeKeygroupParam (static_cast<uint16_t> (offset),
                                           { static_cast<uint8_t> (static_cast<int8_t> (juce::jlimit (-128, 127, value))) });
                return;
            }
            // A loop edit leaves the audio alone, and the page already shows it: do not fetch it back.
            const int mode = m["mode"];
            const bool wasCurrent = client.getSnapshot().editRevision == revision;
            const juce::ScopedValueSetter<bool> quiet (loopInFlight, wasCurrent);
            client.setSampleLoop (sampleIndex, m["from"], m["to"], mode > 0, mode == 2);
            if (wasCurrent) revision = client.getSnapshot().editRevision;
        }

        void handle (const juce::var& m)
        {
            const auto type = m["t"].toString();
            if (type == "param" || type == "loop")
            {
                // The page has one edit in flight and keeps only the newest while it waits.
                apply (type, m);
                browser->emitEventIfBrowserIsVisible ("done", type);
                return;
            }
            if (type == "ready")
            {
                ready = true;
                lastState.clear();
                lastPcm.clear();
                browser->emitEventIfBrowserIsVisible ("changes", showChanges);
                revision = -2;
                mesaStateChanged();
                takeKeys();
            }
            else if (type == "changes")
            {
                showChanges = m["shown"];
                if (onChangesShown) onChangesShown();
            }
            else if (type == "note")
            {
                const int note = m["note"];
                if (static_cast<bool> (m["on"]))
                {
                    held.insert (note);
                    client.sendNoteOn (channel(), note, 110);
                }
                else if (held.erase (note) > 0)
                {
                    client.sendNoteOff (channel(), note);
                }
            }
            else if (type == "sample")
            {
                sampleIndex = m["index"];
                revision = -2;
                mesaStateChanged();
            }
        }

        void mesaStateChanged() override
        {
            if (! ready) return;
            const auto& snap = client.getSnapshot();
            const int count = static_cast<int> (snap.samples.size());
            sampleIndex = juce::jlimit (0, juce::jmax (0, count - 1), sampleIndex);

            auto* state = new juce::DynamicObject();
            state->setProperty ("connected", snap.connected);
            state->setProperty ("model", juce::String (snap.model));
            state->setProperty ("sample", sampleIndex);
            juce::Array<juce::var> names;
            // A sample loaded from a file is named by its path: show the file's name.
            for (const auto& s : snap.samples)
                names.add (s.name.fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false));
            state->setProperty ("samples", names);
            const auto program = static_cast<size_t> (juce::jmax (0, snap.activeProgram));
            state->setProperty ("program", program < snap.programs.size() ? juce::String (snap.programs[program].name) : juce::String());
            const double root = count > 0 ? snap.samples[static_cast<size_t> (sampleIndex)].rootPitch : 60.0;
            state->setProperty ("root", juce::roundToInt (root));

            auto* p = new juce::DynamicObject();
            if (! snap.keygroups.empty())
            {
                const auto& k = snap.keygroups.front();
                const std::pair<const char*, int> values[] = {
                    { "cutoff", k.filter }, { "velf", k.velToFilter }, { "keyf", k.keyToFilter },
                    { "a", k.vcaA }, { "d", k.vcaD }, { "s", k.vcaS }, { "r", k.vcaR },
                    { "fa", k.vcfA }, { "fd", k.vcfD }, { "fs", k.vcfS }, { "fr", k.vcfR }, { "famt", k.vcfAmount },
                    { "loud", k.loudness }, { "semi", k.semi } };
                for (const auto& [name, value] : values)
                    p->setProperty (name, value);
            }
            state->setProperty ("p", juce::var (p));

            const juce::var v (state);
            if (const auto text = juce::JSON::toString (v); text != lastState)
            {
                lastState = text;
                browser->emitEventIfBrowserIsVisible ("state", v);
            }
            if (snap.editRevision != revision && ! loopInFlight)
            {
                revision = snap.editRevision;
                sendAudio();
            }
        }

        void sendAudio()
        {
            SampleAudioBuffer buffer;
            if (client.getSnapshot().samples.empty() || ! client.fetchSampleAudio (sampleIndex, buffer))
                buffer = {};
            juce::MemoryOutputStream pcm;
            for (const float x : buffer.left)
                pcm.writeShort (static_cast<short> (juce::jlimit (-32768, 32767, juce::roundToInt (x * 32768.0f))));
            auto* a = new juce::DynamicObject();
            a->setProperty ("key", sampleIndex);
            // A loop edit leaves the audio as it was: send it only when it changed.
            if (const auto encoded = juce::Base64::toBase64 (pcm.getData(), pcm.getDataSize()); encoded != lastPcm)
            {
                lastPcm = encoded;
                a->setProperty ("pcm", encoded);
            }
            a->setProperty ("rate", buffer.rate);
            a->setProperty ("from", buffer.loopFrom);
            a->setProperty ("to", buffer.loopTo);
            a->setProperty ("loops", buffer.loops);
            a->setProperty ("alternates", buffer.alternates);
            browser->emitEventIfBrowserIsVisible ("audio", juce::var (a));
        }

        MesaClient& client;
        std::unique_ptr<juce::WebBrowserComponent> browser;
        juce::String lastState, lastPcm;
        std::set<int> held;
        int sampleIndex = 0, revision = -2;
        bool ready = false, loopInFlight = false, showChanges = true;
        int lostFor = -1;   // half seconds since the sampler went; -1 until there has been one
    };
}
