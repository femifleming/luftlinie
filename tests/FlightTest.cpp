// FlightTest (LuftlinieTest / LotseTest): the whole processor, offline and deterministic.
//   parsers on recorded adsb.lol / adsb.fi / OpenSky responses, the engine on that data (Kalman predictions against
//   the next recording), the simulator through the engine (phases, runway in use, movements), every mode / chain
//   setting through processBlock (note balance, ranges, finite audio under the ceiling), state round trip, the
//   editor on every page (screenshots with --shots <dir>), optional live check (--live).
// LUFTLINIE_DIR is pointed at a temporary folder: tests never touch the user's learned models or recordings.
#include "Plugin.h"
#include "Editor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cstdio>

using namespace ll;
static int fails = 0, checks = 0;
#define CHECK(cond, ...) do { ++checks; if (! (cond)) { ++fails; std::printf ("FAIL %s:%d  ", __FILE__, __LINE__); std::printf (__VA_ARGS__); std::printf ("\n"); std::fflush (stdout); } } while (0)

static juce::String fixture (const char* name) { return juce::File (LL_TEST_DATA_DIR).getChildFile (name).loadFileAsString(); }

static void parsers()
{
    const auto b = parseReadsb (fixture ("adsblol_lhr_1.json"), Source::AdsbLol, 0);
    CHECK (b.error.empty() && b.reports.size() > 50, "adsb.lol parse: %d reports (%s)", (int) b.reports.size(), b.error.c_str());
    CHECK (b.t > 1.7e9 && b.t < 2.2e9, "adsb.lol 'now' in seconds: %f", b.t);
    int sane = 0, ground = 0;
    for (auto& r : b.reports)
    {
        sane += r.lat > 49.5 && r.lat < 53.5 && r.lon > -3 && r.lon < 2 && (r.onGround || (r.altBaro > -1500 && r.altBaro < 60000) || ! has (r.altBaro));
        ground += r.onGround;
    }
    CHECK (sane == (int) b.reports.size(), "adsb.lol positions in the box %d/%d", sane, (int) b.reports.size());
    const auto f = parseReadsb (fixture ("adsbfi_lhr.json"), Source::AdsbFi, 0);
    CHECK (f.error.empty() && f.reports.size() > 50, "adsb.fi parse: %d", (int) f.reports.size());
    int withDesc = 0; for (auto& r : f.reports) withDesc += ! r.desc.empty();
    CHECK (withDesc > 10, "adsb.fi type descriptions %d", withDesc);
    const auto o = parseOpenSky (fixture ("opensky_lhr.json"), 0);
    CHECK (o.error.empty() && o.reports.size() > 10, "OpenSky parse: %d (%s)", (int) o.reports.size(), o.error.c_str());
    int conv = 0; for (auto& r : o.reports) conv += r.onGround || (has (r.altBaro) && r.altBaro > 100 && r.altBaro < 50000);
    CHECK (conv > (int) o.reports.size() / 2, "OpenSky metres -> feet %d", conv);
    std::map<uint32_t, Report> st;
    parseSbsLine ("MSG,3,1,1,4CA2D6,1,2026/12/03,13:43:00.000,2026/12/03,13:43:00.000,,37000,,,51.50000,-0.40000,,,0,0,0,0", st, 100);
    parseSbsLine ("MSG,4,1,1,4CA2D6,1,2026/12/03,13:43:00.000,2026/12/03,13:43:00.000,,,452.0,275.3,,,-64,,,,,0", st, 101);
    parseSbsLine ("MSG,1,1,1,4CA2D6,1,2026/12/03,13:43:00.000,2026/12/03,13:43:00.000,RYR1AB  ,,,,,,,,,,,", st, 101);
    CHECK (st.size() == 1 && st.begin()->second.callsign == "RYR1AB" && std::abs (st.begin()->second.gs - 452) < 0.01 && std::abs (st.begin()->second.lat - 51.5) < 1e-6, "SBS merge");
    const auto bad = parseReadsb ("<html>busy</html>", Source::AdsbLol, 0);
    CHECK (! bad.error.empty(), "garbage is an error");
}

static void engineOnRecordings()
{
    Engine e;   // not started: integrated synchronously
    EngineSettings s; s.routes = false; s.learn = true;
    e.configure (s);
    juce::String bodies[] = { fixture ("adsblol_lhr_1.json"), fixture ("adsblol_lhr_2.json"), fixture ("adsblol_lhr_3.json") };
    std::vector<Batch> bs;
    for (auto& b : bodies) bs.push_back (parseReadsb (b, Source::AdsbLol, 0));
    const double local0 = 1000.0;
    e.ingest (bs[0], local0);
    e.ingest (bs[1], local0 + (bs[1].t - bs[0].t));
    const auto sky2 = e.sky();
    CHECK (sky2->planes.size() > 50, "engine planes %d", (int) sky2->planes.size());
    // predict every aircraft to the third recording and compare with what it then reported
    int n = 0; double errSum = 0; std::vector<double> errs;
    geo::Enu enu ({ s.lat, s.lon, s.elevFt * geo::kFt });
    for (auto& r : bs[2].reports)
    {
        const int i = sky2->findIcao (r.icao);
        if (i < 0 || r.onGround || ! has (r.altBaro)) continue;
        const auto& p = sky2->planes[(size_t) i];
        if (r.t - p.t0 < 3 || r.t - p.t0 > 20) continue;
        const auto a = p.at (r.t);
        const auto m = enu.fwd ({ r.lat, r.lon, r.altBaro * geo::kFt });
        const double err = std::hypot (a.x - m.x, a.y - m.y);
        errs.push_back (err); errSum += err; ++n;
    }
    std::sort (errs.begin(), errs.end());
    const double median = errs.empty() ? 1e9 : errs[errs.size() / 2];
    CHECK (n > 20, "prediction pairs %d", n);
    CHECK (median < 250, "median prediction error %.0f m over ~5-15 s", median);
    std::printf ("  prediction: %d aircraft, median %.0f m, mean %.0f m\n", n, median, n ? errSum / n : 0);
    e.ingest (bs[2], local0 + (bs[2].t - bs[0].t));
    const auto sky3 = e.sky();
    int routes = 0, phases[kNumPhases] {};
    for (auto& p : sky3->planes) { routes += ! p.route.empty(); phases[p.phase]++; }
    CHECK (routes == 0, "routes off means no lookups");
    CHECK (phases[kCruise] + phases[kClimb] + phases[kDescent] + phases[kApproach] > 20, "airborne phases classified");
    CHECK (sky3->fleet.aliveCount() >= 2, "flows learned from real traffic: %d", sky3->fleet.aliveCount());
}

static void simulator()
{
    Engine e;
    EngineSettings s; s.routes = false; s.source = Source::Synthetic; s.simCount = 32;
    e.configure (s);
    Simulator sim; sim.reset (s, *geography());
    double t = 1e9;
    int landingsSeen = 0;
    std::set<uint32_t> landed;
    for (int i = 0; i < 1500; ++i)   // 25 simulated minutes at 1 s
    {
        t += 1;
        e.ingest (sim.step (t), t);
        if (i % 30 == 0)
            for (auto& p : e.sky()->planes) if (p.phase == kLanding && landed.insert (p.icao).second) ++landingsSeen;
    }
    const auto sk = e.sky();
    if (getenv ("LL_DEBUG_SIM"))
        for (auto& p : sk->planes)
            std::printf ("  %s %s trk %.0f alt %.0f agl %.0f gs %.0f vs %.0f x %.0f y %.0f\n", p.callsign.c_str(), phaseName (p.phase), p.track, p.altFt, p.aglFt, p.gsKt, p.vrateFpm, p.x, p.y);
    CHECK (sk->planes.size() >= 20, "simulated planes %d", (int) sk->planes.size());
    CHECK (landingsSeen > 0, "landing phase seen in the simulation");
    bool arrivals = false;
    for (auto& u : sk->runways) arrivals |= u.arrivals && u.airport == "LHR";
    CHECK (arrivals, "runway in use found at LHR (%d candidates)", (int) sk->runways.size());
    CHECK (sk->landingsPerHour + sk->takeoffsPerHour > 0, "movements counted");
    CHECK (sk->fleet.aliveCount() >= 3, "simulated flows %d", sk->fleet.aliveCount());
    int holding = 0; for (auto& p : sk->planes) holding += p.phase == kHolding;
    std::printf ("  simulator: %d planes, runways %d, landings/h %.0f, take-offs/h %.0f, holding %d\n",
                 (int) sk->planes.size(), (int) sk->runways.size(), sk->landingsPerHour, sk->takeoffsPerHour, holding);
}

struct MidiCheck
{
    std::array<int, 16 * 128> on {};
    int ons = 0, bad = 0, ccs = 0, bends = 0;
    void feed (const juce::MidiBuffer& m)
    {
        for (const auto ev : m)
        {
            const auto msg = ev.getMessage();
            if (msg.isNoteOn()) { if (on[(size_t) ((msg.getChannel() - 1) * 128 + msg.getNoteNumber())]++ > 0) ++bad; ++ons; }
            else if (msg.isNoteOff()) { if (on[(size_t) ((msg.getChannel() - 1) * 128 + msg.getNoteNumber())]-- <= 0) ++bad; }
            else if (msg.isController()) ++ccs;
            else if (msg.isPitchWheel()) ++bends;
        }
    }
    int hanging() const { int h = 0; for (int v : on) h += v != 0; return h; }
};

static void setParam (Processor& p, const char* id, float plain)
{
    if (auto* prm = p.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
}

static std::unique_ptr<Processor> makeProcessor (int seconds)
{
    auto p = std::make_unique<Processor>();
    p->engine.stop();   // feed it ourselves
    EngineSettings s; s.routes = false; s.source = Source::Synthetic; s.simCount = 30;
    p->engine.configure (s);
    Simulator sim; sim.reset (s, *geography());
    const double t0 = juce::Time::currentTimeMillis() / 1000.0 - seconds;
    for (int i = 0; i < seconds; ++i) p->engine.ingest (sim.step (t0 + i), t0 + i);
    return p;
}

static void processing()
{
    auto p = makeProcessor (240);
    p->setPlayConfigDetails (0, 2, 48000, 512);
    p->prepareToPlay (48000, 512);
    juce::AudioBuffer<float> buf (2, 512);
    const int modes = Processor::isLotse ? 6 : kNumGenModes;
    for (int mode = 0; mode < modes; ++mode)
        for (int variant = 0; variant < 3; ++variant)
        {
            if (! Processor::isLotse) { setParam (*p, "mode", (float) mode); setParam (*p, "rate", (float) (2 + variant)); setParam (*p, "chanMode", (float) variant);
                                        setParam (*p, "events", 0.4f * (float) variant); setParam (*p, "restart", (float) variant); setParam (*p, "every", (float) variant);
                                        setParam (*p, "offT", (float) variant); setParam (*p, "spiral", variant == 2 ? 0.6f : 0.f); setParam (*p, "drums", variant == 1 ? 0.f : 1.f);
                                        setParam (*p, "ln3mode", (float) kLmGrid); setParam (*p, "ln5mode", (float) kLmTable); setParam (*p, "ln7mode", (float) kLmEuclid); }
            else
            {
                setParam (*p, "focus", (float) (mode % kNumFocus)); setParam (*p, "arp", mode == 3 ? 1.f : 0.f);
                setParam (*p, "harmony", (float) variant); setParam (*p, "ratchet", variant == 2 ? 0.7f : 0.f); setParam (*p, "lenAmt", mode == 4 ? 0.6f : 0.f);
                setParam (*p, "gate", mode == 5 ? 0.5f : 0.f);
                setParam (*p, "events", variant == 1 ? 1.f : 0.f); setParam (*p, "stumble", mode == 2 ? 30.f : 0.f);
                setParam (*p, "offT", mode == 1 ? 2.f : 0.f); setParam (*p, "degrade", mode == 4 ? 0.3f : 0.f);
            }
            setParam (*p, "sweep", 1);   // fast sweep: many crossings in the test window
            setParam (*p, "sync", 2); setParam (*p, "bpm", 150);
            MidiCheck mc;
            float peak = 0; bool finite = true;
            juce::Random rng (mode * 10 + variant);
            std::array<bool, 128> held {};
            for (int b = 0; b < 1200; ++b)   // ~13 s
            {
                juce::MidiBuffer m;
                if (Processor::isLotse || b % 40 == 0)
                {
                    const int note = 40 + rng.nextInt (40);
                    if (rng.nextInt (6) == 0) { if (! held[(size_t) note]) m.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) (20 + rng.nextInt (100))), rng.nextInt (512)); else m.addEvent (juce::MidiMessage::noteOff (1, note), rng.nextInt (512)); held[(size_t) note] = ! held[(size_t) note]; }
                }
                buf.clear();
                p->processBlock (buf, m);
                mc.feed (m);
                for (int c = 0; c < buf.getNumChannels(); ++c)
                    for (int i = 0; i < 512; ++i) { const float v = buf.getSample (c, i); finite &= std::isfinite (v); peak = std::max (peak, std::abs (v)); }
            }
            // release, then bypass flushes everything
            juce::MidiBuffer m;
            for (int n = 0; n < 128; ++n) if (held[(size_t) n]) m.addEvent (juce::MidiMessage::noteOff (1, n), 0);
            p->processBlock (buf, m); mc.feed (m);
            juce::MidiBuffer e2;
            p->processBlockBypassed (buf, e2); mc.feed (e2);
            CHECK (mc.ons > 0, "mode %d variant %d made no notes", mode, variant);
            CHECK (mc.bad == 0 && mc.hanging() == 0, "mode %d variant %d: bad %d hanging %d", mode, variant, mc.bad, mc.hanging());
            CHECK (finite && peak <= 1.0f, "audio finite and under 0 dBFS (peak %.3f)", peak);
            if (mode == 0 && variant == 0) CHECK (Processor::isLotse || mc.ccs > 0, "CC lanes sent %d", mc.ccs);
            if (! Processor::isLotse && mode == kGLanes && variant != 1)   // the FM drums (channel 10) sound
                CHECK (peak > 0.02f, "lanes variant %d: drums peak %.3f", variant, peak);
        }
    // state round trip (parameters + engine settings)
    setParam (*p, "scale", 3); setParam (*p, "root", 7);
    auto s = p->engineSettings(); s.radiusKm = 150; s.refCode = "RJTT"; s.refName = "Tokyo Haneda International Airport"; s.lat = 35.55; s.lon = 139.78;
    p->setEngineSettings (s);
    p->picked.store (0x4ca2d6);
    juce::MemoryBlock mb; p->getStateInformation (mb);
    Processor q; q.engine.stop();
    q.setStateInformation (mb.getData(), (int) mb.getSize());
    const auto qs = q.engineSettings();
    CHECK (qs.refCode == "RJTT" && std::abs (qs.radiusKm - 150) < 1e-6 && std::abs (qs.lat - 35.55) < 1e-9, "engine settings restored");
    CHECK ((int) q.apvts.getRawParameterValue ("scale")->load() == 3 && (int) q.apvts.getRawParameterValue ("root")->load() == 7, "parameters restored");
    CHECK (q.picked.load() == 0x4ca2d6, "picked aircraft restored");
    p->releaseResources();
}

static void editorShots (const juce::String& dir, bool live)
{
    std::unique_ptr<Processor> p;
    if (live)
    {
        p = std::make_unique<Processor>();
        EngineSettings s; s.routes = true; s.source = Source::AdsbLol; p->engine.configure (s);
        for (int i = 0; i < 300 && p->engine.sky()->planes.empty(); ++i) juce::Thread::sleep (100);
        juce::Thread::sleep (25000);   // several polls, and routes for the first aircraft (hexdb.io, 1.5 s apart)
        int routed = 0; for (auto& pl : p->engine.sky()->planes) routed += ! pl.from.empty();
        std::printf ("  live: %d aircraft, %d with routes, source %s\n", (int) p->engine.sky()->planes.size(), routed, p->engine.sky()->status.c_str());
        CHECK (routed > 0, "routes resolved");
    }
    else
    {
        // the recorded London traffic, replayed through the engine, so the shots show real aircraft
        p = std::make_unique<Processor>();
        p->engine.stop();
        EngineSettings s; s.routes = false; p->engine.configure (s);
        const double local = juce::Time::currentTimeMillis() / 1000.0;
        Batch bs[3] = { parseReadsb (fixture ("adsblol_lhr_1.json"), Source::AdsbLol, 0), parseReadsb (fixture ("adsblol_lhr_2.json"), Source::AdsbLol, 0),
                        parseReadsb (fixture ("adsblol_lhr_3.json"), Source::AdsbLol, 0) };
        for (auto& b : bs) p->engine.ingest (b, local - (bs[2].t - b.t));
    }
    p->setPlayConfigDetails (0, 2, 48000, 512);
    p->prepareToPlay (48000, 512);
    setParam (*p, "sync", 2);
    std::unique_ptr<Editor> ed (dynamic_cast<Editor*> (p->createEditor()));
    CHECK (ed != nullptr, "editor");
    if (! ed) return;
    ed->setSize (1240, 800);
    juce::AudioBuffer<float> buf (2, 512);
    if (! p->engine.sky()->planes.empty()) p->picked.store (p->engine.sky()->planes[3 % p->engine.sky()->planes.size()].icao);
    for (int i = 0; i < ed->pageCount(); ++i)
    {
        ed->showPage (i, false);
        // the lanes page in its own mode, with the Autechre / Farkmell options on, so the shot shows them working
        if (! Processor::isLotse) setParam (*p, "mode", ed->page (i).title() == "lanes" ? (float) kGLanes : (float) kGSweep);
        if (! Processor::isLotse && ed->page (i).title() == "lanes")
        {
            setParam (*p, "ln3mode", (float) kLmGrid); setParam (*p, "ln5mode", (float) kLmTable); setParam (*p, "ln1mode", (float) kLmEuclid);
            setParam (*p, "swing", 0.4f); setParam (*p, "micro", 0.6f); setParam (*p, "events", 0.8f); setParam (*p, "restart", 2.f);
            setParam (*p, "pdWarp", 0.55f); setParam (*p, "durs", 0.7f); setParam (*p, "squeeze", 1.6f); setParam (*p, "memory", 0.5f);
        }
        if (Processor::isLotse) setParam (*p, "events", ed->page (i).title() == "lanes" ? 0.8f : 0.f);
        if (Processor::isLotse) setParam (*p, "memory", ed->page (i).title() == "lanes" ? 0.5f : 0.f);
        for (int f = 0; f < 90; ++f)   // 1.5 s of frames with audio running
        {
            for (int k = 0; k < (ed->page (i).title() == "lanes" ? 14 : 2); ++k) { juce::MidiBuffer m; if (Processor::isLotse && f % 6 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 48 + (f / 6) % 24, (juce::uint8) 100), 0); p->processBlock (buf, m); }
            ed->renderFrame();
            if (f % 3 == 0) ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);   // headless: paint so the motion runs
            juce::Thread::sleep (16);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
        }
        // LL_SHOT_SCALE=2 draws the shots at twice the size (for the video manual's zooms)
        const float shotScale = juce::jlimit (1.0f, 4.0f, juce::String (std::getenv ("LL_SHOT_SCALE") ? std::getenv ("LL_SHOT_SCALE") : "1").getFloatValue());
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, shotScale);
        CHECK (img.isValid(), "page %d snapshot", i);
        if (dir.isNotEmpty())
        {
            juce::File d (dir); d.createDirectory();
            juce::File f = d.getChildFile (juce::String (i + 1) + "-" + ed->page (i).title() + ".png");
            f.deleteFile();
            juce::FileOutputStream out (f);
            juce::PNGImageFormat().writeImageToStream (img, out);
        }
    }
    // every page survives resizing and an empty sky
    ed->setSize (980, 640);
    for (int i = 0; i < ed->pageCount(); ++i) { ed->showPage (i, false); ed->renderFrame(); }
    ed.reset();
    p->releaseResources();
}

// --render <out.wav> <seconds> [param=value ...]: the instrument on the simulated sky, in real time, to a WAV
// (the video manual's sound demos). The sky is fed one simulator step per second of audio, as the engine would be.
static int render (const juce::String& out, double seconds, const juce::StringArray& kv)
{
    auto p = std::make_unique<Processor>();
    p->engine.stop();
    EngineSettings s; s.routes = false; s.source = Source::Synthetic; s.simCount = 34;
    p->engine.configure (s);
    Simulator sim; sim.reset (s, *geography());
    double t = juce::Time::currentTimeMillis() / 1000.0 - 180;
    for (int i = 0; i < 180; ++i) p->engine.ingest (sim.step (t + i), t + i);
    t += 180;
    p->setPlayConfigDetails (0, 2, 48000, 512);
    p->prepareToPlay (48000, 512);
    setParam (*p, "sync", 2);
    for (auto& a : kv) setParam (*p, a.upToFirstOccurrenceOf ("=", false, false).toRawUTF8(), a.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
    juce::AudioBuffer<float> all (2, (int) (seconds * 48000) + 512), buf (2, 512);
    all.clear();
    const double wall0 = juce::Time::getMillisecondCounterHiRes() / 1000.0;
    int done = 0, nextIngest = 48000;
    while (done < (int) (seconds * 48000))
    {
        juce::MidiBuffer m;
        buf.clear();
        p->processBlock (buf, m);
        for (int c = 0; c < 2; ++c) all.copyFrom (c, done, buf, c, 0, 512);
        done += 512;
        if (done >= nextIngest)
        {
            nextIngest += 48000;
            while (juce::Time::getMillisecondCounterHiRes() / 1000.0 - wall0 < done / 48000.0) juce::Thread::sleep (5);
            t += 1; p->engine.ingest (sim.step (t), juce::Time::currentTimeMillis() / 1000.0);
        }
    }
    juce::File f (out); f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (f);
    auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (48000).withNumChannels (2).withBitsPerSample (24));
    if (! w) return 1;
    w->writeFromAudioSampleBuffer (all, 0, (int) (seconds * 48000));
    std::printf ("rendered %s (%.1f s, peak %.3f)\n", out.toRawUTF8(), seconds, all.getMagnitude (0, all.getNumSamples()));
    if (p->apvts.getRawParameterValue ("memory")->load() > 0)
        std::printf ("  memory: %d notes in the loop, state %d, renewed %d times\n", p->memory.notes.load(), p->memory.state.load(), p->memory.renewals.load());
    return 0;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("luftlinie-test-" + juce::String (juce::Time::currentTimeMillis()));
    tmp.createDirectory();
#if JUCE_WINDOWS
    _putenv_s ("LUFTLINIE_DIR", tmp.getFullPathName().toRawUTF8());
#else
    setenv ("LUFTLINIE_DIR", tmp.getFullPathName().toRawUTF8(), 1);
#endif
    if (argc > 3 && juce::String (argv[1]) == "--render")
    {
        juce::StringArray kv; for (int i = 4; i < argc; ++i) kv.add (argv[i]);
        const int r = render (argv[2], juce::String (argv[3]).getDoubleValue(), kv);
        tmp.deleteRecursively();
        return r;
    }
    juce::String shots; bool live = false;
    for (int i = 1; i < argc; ++i)
    {
        if (juce::String (argv[i]) == "--shots" && i + 1 < argc) shots = argv[++i];
        if (juce::String (argv[i]) == "--live") live = true;
    }
    std::printf ("%s test\n", JucePlugin_Name);
    parsers();
    engineOnRecordings();
    simulator();
    processing();
    editorShots (shots, live);
    tmp.deleteRecursively();
    std::printf ("%s: %d checks, %d failed\n", JucePlugin_Name, checks, fails);
    return fails ? 1 : 0;
}
