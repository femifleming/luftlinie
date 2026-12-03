// HostCheck: loads the built plug-ins the way a DAW does (VST3 everywhere, Audio Unit on macOS), switches them to
// the simulator through their saved state (no network), plays them for a minute of audio with MIDI in, and checks:
// MIDI out balanced (every note-on ends), notes produced, audio finite and under 0 dBFS, state round trip,
// the editor opens and closes, bypass/reset leave nothing hanging.
//   HostCheck <plugin path> [<plugin path> ...]
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <cstdio>

static int fails = 0, checks = 0;
#define CHECK(cond, ...) do { ++checks; if (! (cond)) { ++fails; std::printf ("FAIL %s:%d  ", __FILE__, __LINE__); std::printf (__VA_ARGS__); std::printf ("\n"); std::fflush (stdout); } } while (0)

static void checkOne (juce::AudioPluginFormatManager& fm, const juce::String& path)
{
    juce::OwnedArray<juce::PluginDescription> found;
    for (auto* f : fm.getFormats())
        if (f->fileMightContainThisPluginType (path)) f->findAllTypesForFile (found, path);
    CHECK (found.size() > 0, "no plug-in in %s", path.toRawUTF8());
    for (auto* d : found)
    {
        std::printf ("== %s (%s)\n", d->name.toRawUTF8(), d->pluginFormatName.toRawUTF8());
        juce::String err;
        const double sr = 48000; const int bs = 512;
        auto inst = fm.createPluginInstance (*d, sr, bs, err);
        CHECK (inst != nullptr, "instantiate: %s", err.toRawUTF8());
        if (! inst) continue;
        const bool isFx = d->name.containsIgnoreCase ("Lotse");
        CHECK (inst->producesMidi(), "produces MIDI");
        CHECK (inst->acceptsMidi(), "accepts MIDI");
        // simulator source via the saved state (keeps the test offline)
        juce::MemoryBlock st;
        inst->getStateInformation (st);
        if (auto xml = juce::AudioProcessor::getXmlFromBinary (st.getData(), (int) st.getSize()))
        {
            if (auto* e = xml->getChildByName ("engine")) { e->setAttribute ("source", 6); e->setAttribute ("routes", 0); }
            else
            {
                auto* e2 = xml->createNewChildElement ("engine");
                e2->setAttribute ("source", 6); e2->setAttribute ("routes", 0);
            }
            juce::MemoryBlock nb;
            juce::AudioProcessor::copyXmlToBinary (*xml, nb);
            inst->setStateInformation (nb.getData(), (int) nb.getSize());
        }
        else std::printf ("   state wrapped by the format (AU property list): playing the default live source\n");
        // fast clock: internal 160 bpm, one-beat sweep
        for (auto* p : inst->getParameters())
        {
            const auto n = p->getName (64);
            if (n == "Clock") p->setValueNotifyingHost (1.0f);
            if (n == "Internal tempo") p->setValueNotifyingHost ((160.0f - 30.0f) / 210.0f);
            if (n == "Sweep") p->setValueNotifyingHost (0.0f);
        }
        inst->setPlayConfigDetails (0, isFx ? 0 : 2, sr, bs);
        inst->prepareToPlay (sr, bs);
        juce::Thread::sleep (2500);   // the simulator publishes its first pictures
        juce::AudioBuffer<float> buf (2, bs);
        std::array<int, 16 * 128> on {};
        int ons = 0, bad = 0; float peak = 0; bool finite = true;
        juce::Random rng (1);
        const int blocks = (int) (60 * sr / bs);
        for (int b = 0; b < blocks; ++b)
        {
            juce::MidiBuffer m;
            if (b % 20 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 48 + rng.nextInt (24), (juce::uint8) 100), rng.nextInt (bs));
            if (b % 20 == 10) for (int n = 48; n < 72; ++n) m.addEvent (juce::MidiMessage::noteOff (1, n), 0);
            buf.clear();
            inst->processBlock (buf, m);
            for (const auto ev : m)
            {
                const auto msg = ev.getMessage();
                const int k = (msg.getChannel() - 1) * 128 + msg.getNoteNumber();
                if (msg.isNoteOn()) { if (on[(size_t) k]++ > 0) ++bad; ++ons; }
                else if (msg.isNoteOff()) { if (on[(size_t) k] > 0) on[(size_t) k]--; }
            }
            for (int c = 0; c < buf.getNumChannels(); ++c)
                for (int i = 0; i < bs; ++i) { const float v = buf.getSample (c, i); finite &= std::isfinite (v); peak = std::max (peak, std::abs (v)); }
            if (b % 400 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
        }
        juce::MidiBuffer m2;
        inst->processBlockBypassed (buf, m2);
        for (const auto ev : m2) { const auto msg = ev.getMessage(); if (msg.isNoteOff()) { const int k = (msg.getChannel() - 1) * 128 + msg.getNoteNumber(); if (on[(size_t) k] > 0) on[(size_t) k]--; } }
        int hanging = 0; for (int v : on) hanging += v != 0;
        std::printf ("   %d notes out, peak %.3f, hanging %d\n", ons, peak, hanging);
        CHECK (ons > 20, "notes out %d", ons);
        CHECK (bad == 0 && hanging == 0, "note balance: double on %d, hanging %d", bad, hanging);
        CHECK (finite && peak <= 1.0f, "audio finite and under 0 dBFS (%.3f)", peak);
        // state round trip
        juce::MemoryBlock s1, s2;
        inst->getStateInformation (s1);
        inst->setStateInformation (s1.getData(), (int) s1.getSize());
        inst->getStateInformation (s2);
        CHECK (s1.getSize() > 100 && std::abs ((int) s1.getSize() - (int) s2.getSize()) < 64, "state round trip %d / %d bytes", (int) s1.getSize(), (int) s2.getSize());
        // editor
        if (inst->hasEditor())
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (inst->createEditorAndMakeActive());
            CHECK (ed != nullptr, "editor");
            if (ed)
            {
                CHECK (ed->getWidth() >= 900 && ed->getHeight() >= 600, "editor size %dx%d", ed->getWidth(), ed->getHeight());
                for (int i = 0; i < 30; ++i) { juce::MessageManager::getInstance()->runDispatchLoopUntil (20); }
                inst->editorBeingDeleted (ed.get());
            }
        }
        inst->releaseResources();
        inst.reset();
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("luftlinie-hostcheck-" + juce::String (juce::Time::currentTimeMillis()));
    tmp.createDirectory();
#if JUCE_WINDOWS
    _putenv_s ("LUFTLINIE_DIR", tmp.getFullPathName().toRawUTF8());
#else
    setenv ("LUFTLINIE_DIR", tmp.getFullPathName().toRawUTF8(), 1);
#endif
    juce::AudioPluginFormatManager fm;
    juce::addDefaultFormatsToManager (fm);
    for (int i = 1; i < argc; ++i) checkOne (fm, argv[i]);
    tmp.deleteRecursively();
    std::printf ("HostCheck: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
