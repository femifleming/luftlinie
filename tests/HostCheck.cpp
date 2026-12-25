// HostCheck: loads the built plug-ins the way a DAW does (VST3 everywhere, Audio Unit on macOS), switches them to
// the simulator through their saved state (no network), plays them for a minute of audio with MIDI in, and checks:
// MIDI out balanced (every note-on ends), notes produced, not one sample of audio, state round trip,
// the editor opens and closes, bypass/reset leave nothing hanging.
// Run from an executable whose name contains "Live", the plug-ins take the host for Ableton Live and must show the one
// silent stereo output Live needs to load them; anywhere else they must have no audio buses at all.
//   HostCheck [--modes] <plugin path> [<plugin path> ...]
// --modes plays every mode instead: Luftlinie's seven generator modes and five channel modes, Lotse's focus modes and
// stages; each has to send notes, end them all, and the polyphonic ones have to sound several notes at once.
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
        const bool asLive = juce::File::getSpecialLocation (juce::File::hostApplicationPath).getFileNameWithoutExtension().contains ("Live");
        // a MIDI-effect Audio Unit always shows one (silent) stereo output: JUCE's wrapper adds it, the processor has none
        const int outs = asLive || d->pluginFormatName == "AudioUnit" ? 2 : 0;
        std::printf ("   category %s, %d in, %d out%s\n", d->category.toRawUTF8(), inst->getTotalNumInputChannels(), inst->getTotalNumOutputChannels(), asLive ? " (as Live)" : "");
        CHECK (inst->getTotalNumInputChannels() == 0 && inst->getTotalNumOutputChannels() == outs, "audio channels: %d in, %d out, wanted 0 / %d", inst->getTotalNumInputChannels(), inst->getTotalNumOutputChannels(), outs);
        if (d->pluginFormatName == "VST3") CHECK (d->category.contains ("Instrument"), "Live only lists VST3s whose category has 'Instrument' (%s)", d->category.toRawUTF8());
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
        inst->setPlayConfigDetails (0, outs, sr, bs);
        inst->prepareToPlay (sr, bs);
        juce::Thread::sleep (2500);   // the simulator publishes its first pictures
        juce::AudioBuffer<float> buf (outs, bs);
        std::array<int, 16 * 128> on {};
        int ons = 0, bad = 0; float peak = 0;
        juce::Random rng (1);
        const int blocks = (int) (60 * sr / bs);
        for (int b = 0; b < blocks; ++b)
        {
            juce::MidiBuffer m;
            if (b % 20 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 48 + rng.nextInt (24), (juce::uint8) 100), rng.nextInt (bs));
            if (b % 20 == 10) for (int n = 48; n < 72; ++n) m.addEvent (juce::MidiMessage::noteOff (1, n), 0);
            for (int c = 0; c < outs; ++c) juce::FloatVectorOperations::fill (buf.getWritePointer (c), 0.5f, bs);
            inst->processBlock (buf, m);
            for (const auto ev : m)
            {
                const auto msg = ev.getMessage();
                const int k = (msg.getChannel() - 1) * 128 + msg.getNoteNumber();
                if (msg.isNoteOn()) { if (on[(size_t) k]++ > 0) ++bad; ++ons; }
                else if (msg.isNoteOff()) { if (on[(size_t) k] > 0) on[(size_t) k]--; }
            }
            peak = std::max (peak, buf.getMagnitude (0, bs));
            if (b % 400 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
        }
        juce::MidiBuffer m2;
        inst->processBlockBypassed (buf, m2);
        for (const auto ev : m2) { const auto msg = ev.getMessage(); if (msg.isNoteOff()) { const int k = (msg.getChannel() - 1) * 128 + msg.getNoteNumber(); if (on[(size_t) k] > 0) on[(size_t) k]--; } }
        int hanging = 0; for (int v : on) hanging += v != 0;
        std::printf ("   %d notes out, peak %.3f, hanging %d\n", ons, peak, hanging);
        CHECK (ons > 20, "notes out %d", ons);
        CHECK (bad == 0 && hanging == 0, "note balance: double on %d, hanging %d", bad, hanging);
        CHECK (juce::exactlyEqual (peak, 0.0f), "silent, always (%.3f)", peak);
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
               #if JUCE_WINDOWS
                // on Windows a plug-in tells Live its size only once it sits in a window (JUCE, IPlugView::getSize)
                if (juce::PluginHostType().isAbletonLive())
                {
                    ed->addToDesktop (0);
                    ed->setVisible (true);
                    for (int i = 0; i < 50 && ed->getWidth() < 900; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                }
               #endif
                CHECK (ed->getWidth() >= 900 && ed->getHeight() >= 600, "editor size %dx%d", ed->getWidth(), ed->getHeight());
                for (int i = 0; i < 30; ++i) { juce::MessageManager::getInstance()->runDispatchLoopUntil (20); }
                inst->editorBeingDeleted (ed.get());
            }
        }
        inst->releaseResources();
        inst.reset();
    }
}

// ---- --modes
struct Heard { int ons = 0, most = 0, dbl = 0, hanging = 0, bends = 0, channels = 0; };

// plays the plug-in for some seconds; chord: three held notes go in. The sky moves in real time, so the modes that wait
// for an aircraft to move (crossing, follow) are played in real time, the others as fast as they go.
static Heard listen (juce::AudioPluginInstance& inst, double seconds, bool realTime, bool chord)
{
    const double sr = 48000; const int bs = 512;
    juce::AudioBuffer<float> buf (std::max (inst.getTotalNumInputChannels(), inst.getTotalNumOutputChannels()), bs);
    std::array<int, 16 * 128> on {};
    Heard h; int sounding = 0, chans = 0;
    auto hear = [&] (const juce::MidiBuffer& m)
    {
        for (const auto ev : m)
        {
            const auto msg = ev.getMessage();
            if (msg.isPitchWheel()) ++h.bends;
            if (! msg.isNoteOnOrOff()) continue;
            int& c = on[(size_t) ((msg.getChannel() - 1) * 128 + msg.getNoteNumber())];
            if (msg.isNoteOn()) { ++h.ons; h.dbl += c > 0; sounding += c == 0; c = 1; chans |= 1 << (msg.getChannel() - 1); }
            else { sounding -= c > 0; c = 0; }
            h.most = std::max (h.most, sounding);
        }
    };
    const int blocks = (int) (seconds * sr / bs);
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    for (int b = 0; b < blocks; ++b)
    {
        juce::MidiBuffer m;
        if (chord && b % 60 == 0)  for (int n : { 48, 55, 64 }) m.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100), 0);
        if (chord && b % 60 == 45) for (int n : { 48, 55, 64 }) m.addEvent (juce::MidiMessage::noteOff (1, n), 0);
        inst.processBlock (buf, m);
        hear (m);
        if (realTime) while (juce::Time::getMillisecondCounterHiRes() - t0 < b * 1000.0 * bs / sr) juce::Thread::sleep (2);
        if (b % 50 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
    }
    juce::MidiBuffer off;
    inst.processBlockBypassed (buf, off);
    hear (off);
    for (int v : on) h.hanging += v != 0;
    for (int c = 0; c < 16; ++c) h.channels += (chans >> c) & 1;
    return h;
}

static void checkModes (juce::AudioPluginFormatManager& fm, const juce::String& path)
{
    juce::OwnedArray<juce::PluginDescription> found;
    for (auto* f : fm.getFormats())
        if (f->fileMightContainThisPluginType (path)) f->findAllTypesForFile (found, path);
    CHECK (found.size() == 1, "one plug-in in %s", path.toRawUTF8());
    if (found.isEmpty()) return;
    const bool lotse = found[0]->name == "Lotse";
    std::printf ("== %s, every mode\n", found[0]->name.toRawUTF8());

    using Set = std::vector<std::pair<const char*, float>>;   // parameter name, normalised value
    auto play = [&] (const juce::String& what, const Set& set, double seconds, bool realTime, int wantTogether, int atMost = 128)
    {
        juce::String err;
        auto inst = fm.createPluginInstance (*found[0], 48000, 512, err);
        CHECK (inst != nullptr, "instantiate: %s", err.toRawUTF8());
        if (! inst) return Heard();
        juce::MemoryBlock st;
        inst->getStateInformation (st);
        if (auto xml = juce::AudioProcessor::getXmlFromBinary (st.getData(), (int) st.getSize()))   // the simulator, no network
        {
            auto* e = xml->getChildByName ("engine");
            if (! e) e = xml->createNewChildElement ("engine");
            e->setAttribute ("source", 6); e->setAttribute ("routes", 0);
            juce::MemoryBlock nb;
            juce::AudioProcessor::copyXmlToBinary (*xml, nb);
            inst->setStateInformation (nb.getData(), (int) nb.getSize());
        }
        Set all { { "Clock", 1.0f }, { "Internal tempo", 130.0f / 210.0f } };
        all.insert (all.end(), set.begin(), set.end());
        for (auto& [name, value] : all)
        {
            juce::AudioProcessorParameter* hit = nullptr;
            for (auto* p : inst->getParameters()) if (p->getName (64) == name) { hit = p; break; }
            CHECK (hit != nullptr, "no parameter '%s'", name);
            if (hit) hit->setValueNotifyingHost (value);
        }
        inst->prepareToPlay (48000, 512);
        juce::Thread::sleep (2000);   // the simulator publishes its first pictures
        const auto h = listen (*inst, seconds, realTime, lotse);
        std::printf ("   %-22s %5d notes, %2d at once, %2d channels, %5d bends\n", what.toRawUTF8(), h.ons, h.most, h.channels, h.bends);
        CHECK (h.ons > 0, "%s: no notes", what.toRawUTF8());
        CHECK (h.dbl == 0 && h.hanging == 0, "%s: double on %d, hanging %d", what.toRawUTF8(), h.dbl, h.hanging);
        CHECK (h.most >= wantTogether && h.most <= atMost, "%s: %d notes at once, wanted %d to %d", what.toRawUTF8(), h.most, wantTogether, atMost);
        inst->releaseResources();
        return h;
    };

    if (! lotse)
    {
        const float two = std::pow ((2.0f - 0.05f) / 3.95f, 0.5f);   // Length: two beats, so that notes overlap
        static const char* modes[] = { "sweep", "board", "crossing", "markov", "squawk", "follow", "lanes" };
        for (int m = 0; m < 7; ++m)
        {
            Set s { { "Mode", (float) m / 6.0f }, { "Length", two } };
            if (m == 2) { s.push_back ({ "Level step", 0.0f }); s.push_back ({ "Range ring", 0.0f }); }
            play (modes[m], s, m == 2 ? 10 : m == 5 ? 5 : 20, m == 2 || m == 5, m == 2 ? 1 : 2);
        }
        play ("follow, 1 voice", { { "Mode", 5.0f / 6.0f }, { "Follow voices", 0.0f } }, 4, true, 1, 1);
        play ("follow, 16 voices", { { "Mode", 5.0f / 6.0f }, { "Follow voices", 1.0f } }, 4, true, 7, 16);
        static const char* chans[] = { "fixed", "category", "flow", "phase", "MPE" };
        for (int c = 0; c < 5; ++c)
        {
            const auto h = play (juce::String ("channels: ") + chans[c], { { "Channels", (float) c / 4.0f }, { "Length", two } }, 20, false, 2);
            CHECK (c == 0 ? h.channels == 1 : h.channels > 1, "channels %s: %d used", chans[c], h.channels);
            if (c == 4) CHECK (h.bends > 0, "MPE without pitch bend");
        }
    }
    else
    {
        static const char* focus[] = { "nearest", "beam", "highest", "anomalous", "picked" };
        for (int f = 0; f < 5; ++f) play (juce::String ("focus: ") + focus[f], { { "Focus", (float) f / 4.0f } }, 12, false, 3);
        play ("radar arp", { { "Radar arp", 1.0f }, { "Sweep", 0.0f } }, 12, false, 1);
        play ("harmony 4", { { "Harmony", 1.0f }, { "Sector", 1.0f }, { "Echo", 0.0f } }, 12, false, 4);
        play ("ratchet", { { "Ratchet", 1.0f } }, 12, false, 3);
        play ("echo", { { "Echo", 1.0f }, { "Echo repeats", 1.0f } }, 12, false, 3);
        play ("event types", { { "Event types", 1.0f } }, 12, false, 2);
        play ("off + stumble", { { "Off", 0.4f }, { "Stumble", 0.5f } }, 12, false, 3);
        play ("length by speed", { { "Length by speed", 1.0f } }, 12, false, 3);
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("luftlinie-hostcheck-" + juce::Uuid().toString());
    tmp.createDirectory();
#if JUCE_WINDOWS
    _putenv_s ("LUFTLINIE_DIR", tmp.getFullPathName().toRawUTF8());
#else
    setenv ("LUFTLINIE_DIR", tmp.getFullPathName().toRawUTF8(), 1);
#endif
    juce::AudioPluginFormatManager fm;
    juce::addDefaultFormatsToManager (fm);
    const bool modes = argc > 1 && juce::String (argv[1]) == "--modes";
    for (int i = modes ? 2 : 1; i < argc; ++i)
        if (modes) checkModes (fm, argv[i]); else checkOne (fm, argv[i]);
    tmp.deleteRecursively();
    std::printf ("HostCheck: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
