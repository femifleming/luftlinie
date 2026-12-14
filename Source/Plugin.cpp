#include "Plugin.h"
#include "Editor.h"

namespace ll
{
using APF = juce::AudioParameterFloat;
using API = juce::AudioParameterInt;
using APC = juce::AudioParameterChoice;
using APB = juce::AudioParameterBool;

static double offBeats (int i) { static const double b[] = { 0, 0.25, 0.5, 0.75, 1, 2 }; return b[std::clamp (i, 0, 5)]; }

static juce::StringArray names (const char* (*fn) (int), int n)
{
    juce::StringArray a;
    for (int i = 0; i < n; ++i) a.add (fn (i));
    return a;
}

juce::AudioProcessorValueTreeState::ParameterLayout Processor::layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout L;
    auto add = [&] (auto* p) { L.add (std::unique_ptr<juce::RangedAudioParameter> (p)); };
    using Attr = juce::AudioParameterFloatAttributes;
    auto pct = Attr().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100)) + " %"; })
                     .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue() / 100.0f; });
    auto unit = [] (const char* u, int dec) {
        return Attr().withStringFromValueFunction ([u, dec] (float v, int) { return (dec ? juce::String (v, dec) : juce::String (juce::roundToInt (v))) + u; })
                     .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); }); };
    auto pid = [] (const char* s) { return juce::ParameterID (s, 1); };
    const juce::StringArray noteNames = [] { juce::StringArray a; for (int i = 0; i < 128; ++i) a.add (noteName (i)); return a; }();
    static const char* keys[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

    // ---- the mapping both share
    add (new APC (pid ("root"), "Root", juce::StringArray (keys, 12), 9));
    add (new APC (pid ("scale"), "Scale", names (scaleName, kNumScales), kScTraffic));
    add (new APC (pid ("low"), "Lowest note", noteNames, isLotse ? 24 : 45));
    add (new APC (pid ("high"), "Highest note", noteNames, isLotse ? 108 : 88));
    add (new APC (pid ("pitchSrc"), "Pitch from", names (pitchSrcName, kNumPitchSrc), kPAltitude));
    add (new APC (pid ("velSrc"), "Velocity from", names (velSrcName, kNumVelSrc), kVDistance));
    add (new API (pid ("velMin"), "Velocity min", 1, 127, 36));
    add (new API (pid ("velMax"), "Velocity max", 1, 127, 118));
    add (new APC (pid ("chanMode"), "Channels", names (chanModeName, kNumChanModes), kChFixed));
    add (new API (pid ("channel"), "Channel", 1, 16, 1));
    add (new APF (pid ("doppler"), "Doppler", juce::NormalisableRange<float> (0.f, 1.f), 0.25f, pct));
    add (new APC (pid ("bendRange"), "Bend range", juce::StringArray { "2", "12", "24", "48" }, 3));
    add (new APC (pid ("sync"), "Clock", juce::StringArray { "host transport", "host tempo, free", "internal" }, 1));
    add (new APF (pid ("bpm"), "Internal tempo", juce::NormalisableRange<float> (30.f, 240.f, 0.1f), 96.f, unit (" bpm", 1)));
    add (new APC (pid ("sweep"), "Sweep", juce::StringArray { "1 beat", "2 beats", "1 bar", "2 bars", "4 bars", "8 bars", "16 bars" }, isLotse ? 2 : 3));
    add (new APC (pid ("rate"), "Rate", juce::StringArray { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/4T", "1/8T", "1/16T" }, 4));
    for (int i = 1; i <= 4; ++i)
    {
        const auto si = juce::String (i);
        L.add (std::make_unique<APC> (juce::ParameterID ("lane" + si + "src", 1), "CC lane " + si + " source", names (laneSrcName, kNumLaneSrc), isLotse ? 0 : (i == 1 ? kLnNearDist : i == 2 ? kLnMeanAlt : i == 3 ? kLnNearRadial : kLnDensity)));
        L.add (std::make_unique<API> (juce::ParameterID ("lane" + si + "cc", 1), "CC lane " + si + " number", 0, 127, 19 + i));
    }
    add (new API (pid ("laneCh"), "CC channel", 1, 16, 1));
    // ---- memory (K-Devices TATAT's Liv-Mem): a loop of what went out, let go of when the traffic changes
    add (new APF (pid ("memory"), "Memory", juce::NormalisableRange<float> (0.f, 1.f), 0.f, pct));
    add (new APC (pid ("memBars"), "Memory length", juce::StringArray { "1 bar", "2 bars", "4 bars", "8 bars" }, 1));
    add (new APB (pid ("memRenew"), "Renew with traffic", true));

    if (! isLotse)
    {
        add (new APC (pid ("mode"), "Mode", names (genModeName, kNumGenModes), kGSweep));
        add (new APF (pid ("length"), "Length", juce::NormalisableRange<float> (0.05f, 4.f, 0.f, 0.5f), 0.5f, unit (" beats", 2)));
        add (new APC (pid ("lenSrc"), "Length from", names (lenSrcName, kNumLenSrc), kLSpeed));
        add (new APF (pid ("prob"), "Probability", juce::NormalisableRange<float> (0.f, 1.f), 1.f, pct));
        add (new API (pid ("poly"), "Follow voices", 1, 16, 6));
        add (new APC (pid ("levelFt"), "Level step", juce::StringArray { "500 ft", "1000 ft", "2000 ft", "5000 ft" }, 1));
        add (new APF (pid ("ringKm"), "Range ring", juce::NormalisableRange<float> (1.f, 25.f, 0.5f), 5.f, unit (" km", 1)));
        add (new APC (pid ("sortBy"), "Board order", names (sortName, kNumSorts), kSortDistance));
        add (new API (pid ("maxStep"), "Max per step", 1, 16, 4));
        add (new APF (pid ("minKm"), "Range from", juce::NormalisableRange<float> (0.f, 250.f, 0.5f, 0.5f), 0.f, unit (" km", 1)));
        add (new APF (pid ("maxKm"), "Range to", juce::NormalisableRange<float> (1.f, 500.f, 0.5f, 0.5f), 500.f, unit (" km", 1)));
        add (new APB (pid ("phaseEv"), "Phase events", true));
        add (new APB (pid ("qCross"), "Quantise crossings", true));
#if LL_CONTRAIL && ! LL_LOTSE
        add (new APF (pid ("level"), "Voice level", juce::NormalisableRange<float> (-60.f, 0.f, 0.1f), -10.f,
            Attr().withStringFromValueFunction ([] (float v, int) { return v <= -59.9f ? juce::String ("off") : juce::String (v, 1) + " dB"; })));
        add (new APF (pid ("air"), "Air", juce::NormalisableRange<float> (0.f, 1.f), 0.35f, pct));
#endif
        // ---- lanes mode (Rhythm.h): Mesker's Autechre thesis, Farkmell, TidalCycles
        static const int defLen[] = { 3, 4, 5, 7, 8, 11, 13, 16 };
        for (int i = 1; i <= kLanes; ++i)
        {
            const auto si = juce::String (i);
            L.add (std::make_unique<APC> (juce::ParameterID ("ln" + si + "mode", 1), "Lane " + si + " mode", names (laneModeName, kNumLaneModes), kLmProb));
            L.add (std::make_unique<API> (juce::ParameterID ("ln" + si + "len", 1), "Lane " + si + " length", 1, 16, defLen[i - 1]));
        }
        add (new APF (pid ("warp"), "Warp", juce::NormalisableRange<float> (0.25f, 4.f, 0.f, 0.5f), 1.f, unit ("x", 2)));
        add (new API (pid ("div"), "Div", 1, 16, 4));
        add (new API (pid ("divUp"), "Div^", 1, 16, 1));
        add (new APF (pid ("stumble"), "Stumble", juce::NormalisableRange<float> (0.f, 120.f, 0.5f), 0.f, unit (" ms", 1)));
        add (new APF (pid ("swing"), "Swing", juce::NormalisableRange<float> (0.f, 0.9f), 0.f, pct));
        add (new APF (pid ("spiral"), "Spiral", juce::NormalisableRange<float> (-1.f, 1.f), 0.f, pct));
        add (new APF (pid ("micro"), "Rate from distance", juce::NormalisableRange<float> (0.f, 1.f), 0.f, pct));
        add (new APC (pid ("restart"), "Restart every", juce::StringArray { "never", "3", "4", "5", "6", "7", "9", "12", "16" }, 0));
        add (new APC (pid ("every"), "Every", juce::StringArray { "never", "2 cycles", "3 cycles", "4 cycles", "8 cycles" }, 0));
        add (new APC (pid ("everyOp"), "Every does", names (everyOpName, kNumEveryOps), kEoRev));
        add (new APF (pid ("degrade"), "Degrade", juce::NormalisableRange<float> (0.f, 1.f), 0.f, pct));
        add (new APC (pid ("offT"), "Off", juce::StringArray { "none", "1/16", "1/8", "3/16", "1/4", "1/2" }, 0));
        add (new API (pid ("offSemis"), "Off transpose", -24, 24, 12));
        add (new APF (pid ("events"), "Event types", juce::NormalisableRange<float> (0.f, 1.f), 0.5f, pct));
        add (new APF (pid ("bounce"), "Bounce ratio", juce::NormalisableRange<float> (0.5f, 0.97f), 0.9f, unit ("", 2)));
        add (new APB (pid ("drums"), "Drums (ch 10)", true));
        add (new APF (pid ("density"), "Density", juce::NormalisableRange<float> (0.f, 2.f), 1.f, pct));
        // ---- the phase (K-Devices DRIV / ESQ / MOOR, heard in Mark Fell's Multistability), each read from the sky
        add (new APF (pid ("pdWarp"), "Warp to nearest", juce::NormalisableRange<float> (-0.9f, 0.9f), 0.f, pct));
        add (new APF (pid ("squeeze"), "Squeeze by crowd", juce::NormalisableRange<float> (1.f, 4.f, 0.f, 0.6f), 1.f, unit ("x", 2)));
        add (new APF (pid ("durs"), "Durations by aircraft", juce::NormalisableRange<float> (0.f, 1.f), 0.f, pct));
    }
    else
    {
        add (new APC (pid ("focus"), "Focus", names (focusName, kNumFocus), kFNearest));
        add (new APF (pid ("gate"), "Gate", juce::NormalisableRange<float> (0.f, 1.f), 0.f, pct));
        add (new APB (pid ("quant"), "Quantise", true));
        add (new API (pid ("trRange"), "Transpose range", 0, 24, 12));
        add (new APF (pid ("bandFt"), "Altitude band", juce::NormalisableRange<float> (500.f, 10000.f, 100.f), 4000.f, unit (" ft", 0)));
        add (new API (pid ("harmony"), "Harmony", 0, 4, 2));
        add (new APF (pid ("sector"), "Sector", juce::NormalisableRange<float> (10.f, 360.f, 1.f), 90.f, unit (" deg", 0)));
        add (new APB (pid ("arp"), "Radar arp", false));
        add (new APF (pid ("ratchet"), "Ratchet", juce::NormalisableRange<float> (0.f, 1.f), 0.f, pct));
        add (new APF (pid ("echo"), "Echo", juce::NormalisableRange<float> (0.f, 1.f), 0.4f, pct));
        add (new APF (pid ("echoScale"), "Echo time scale", juce::NormalisableRange<float> (0.001f, 1.f, 0.f, 0.3f), 0.02f,
            Attr().withStringFromValueFunction ([] (float v, int) { return "1/" + juce::String (juce::roundToInt (1.0f / std::max (0.001f, v))); })
                  .withValueFromStringFunction ([] (const juce::String& t) { const float d = t.fromFirstOccurrenceOf ("/", false, false).getFloatValue(); return d > 0 ? 1.0f / d : t.getFloatValue(); })));
        add (new API (pid ("echoMax"), "Echo repeats", 0, 8, 3));
        add (new APF (pid ("velAmt"), "Velocity by distance", juce::NormalisableRange<float> (0.f, 1.f), 0.5f, pct));
        add (new APF (pid ("lenAmt"), "Length by speed", juce::NormalisableRange<float> (0.f, 1.f), 0.f, pct));
        add (new APB (pid ("dopplerOn"), "Doppler bend", true));
        add (new APB (pid ("thru"), "Input plays", true));
        add (new APF (pid ("events"), "Event types", juce::NormalisableRange<float> (0.f, 1.f), 0.f, pct));
        add (new APF (pid ("bounce"), "Bounce ratio", juce::NormalisableRange<float> (0.5f, 0.97f), 0.9f, unit ("", 2)));
        add (new APF (pid ("degrade"), "Degrade", juce::NormalisableRange<float> (0.f, 1.f), 0.f, pct));
        add (new APC (pid ("offT"), "Off", juce::StringArray { "none", "1/16", "1/8", "3/16", "1/4", "1/2" }, 0));
        add (new API (pid ("offSemis"), "Off transpose", -24, 24, 12));
        add (new APF (pid ("stumble"), "Stumble", juce::NormalisableRange<float> (0.f, 120.f, 0.5f), 0.f, unit (" ms", 1)));
    }
    return L;
}


Processor::Processor()
    : juce::AudioProcessor (isLotse ? BusesProperties()   // a MIDI effect: no audio at all
                                    : BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "params", layout())
{
    inBuf.reserve (4096);
    engine.configure (engine.settings());
    engine.start();
}

Processor::~Processor()
{
    engine.stop();
}

bool Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    if (isLotse) return l.getMainOutputChannelSet().isDisabled() || l.getMainOutputChannels() <= 2;
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() || l.getMainOutputChannelSet() == juce::AudioChannelSet::mono();
}

void Processor::setEngineSettings (const EngineSettings& s) { engine.configure (s); }

void Processor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
#if LL_CONTRAIL && ! LL_LOTSE
    synth.prepare (sampleRate);
#endif
    queue.clear();
    emitter.led.clear();
    gen.reset(); lotse.reset(); memory.reset();
#if JUCE_MAC || JUCE_LINUX
    if (wrapperType == wrapperType_Standalone && virtualOut == nullptr)
    {
        midiPortName = juce::String (JucePlugin_Name);
        virtualOut = juce::MidiOutput::createNewDevice (midiPortName);
        if (virtualOut == nullptr) midiPortName = {};
    }
#endif
}

void Processor::releaseResources() {}

void Processor::readParams (MapParams& m, GenParams& g, LotseParams& l)
{
    m.root = (int) p ("root"); m.scale = (int) p ("scale"); m.low = (int) p ("low"); m.high = std::max (m.low, (int) p ("high"));
    m.pitchSrc = (int) p ("pitchSrc"); m.velSrc = (int) p ("velSrc");
    m.velMin = (int) p ("velMin"); m.velMax = std::max (m.velMin, (int) p ("velMax"));
    m.chanMode = (int) p ("chanMode"); m.channel = (int) p ("channel");
    m.doppler = p ("doppler");
    static const double bends[] = { 2, 12, 24, 48 };
    m.bendRange = bends[std::clamp ((int) p ("bendRange"), 0, 3)];
    static const double sweeps[] = { 1, 2, 4, 8, 16, 32, 64 };
    const double sweepBeats = sweeps[std::clamp ((int) p ("sweep"), 0, 6)];
    g.rate = (int) p ("rate");
    g.sweepBeats = sweepBeats;
    if (! isLotse)
    {
        g.mode = (int) p ("mode"); g.lengthBeats = p ("length"); g.lenSrc = (int) p ("lenSrc"); g.prob = p ("prob");
        g.poly = (int) p ("poly");
        static const double lv[] = { 500, 1000, 2000, 5000 };
        g.levelFt = lv[std::clamp ((int) p ("levelFt"), 0, 3)];
        g.ringKm = p ("ringKm"); g.sortBy = (int) p ("sortBy"); g.maxPerStep = (int) p ("maxStep");
        g.minKm = p ("minKm"); g.maxKm = std::max (g.minKm + 0.5, (double) p ("maxKm"));
        g.phaseEvents = p ("phaseEv") > 0.5f; g.quantizeCrossings = p ("qCross") > 0.5f;
        auto& R = g.rhythm;
        static const char* modeIds[] = { "ln1mode", "ln2mode", "ln3mode", "ln4mode", "ln5mode", "ln6mode", "ln7mode", "ln8mode" };
        static const char* lenIds[] = { "ln1len", "ln2len", "ln3len", "ln4len", "ln5len", "ln6len", "ln7len", "ln8len" };
        for (int i = 0; i < kLanes; ++i) { R.mode[(size_t) i] = (int) p (modeIds[i]); R.len[(size_t) i] = (int) p (lenIds[i]); }
        R.warp = p ("warp"); R.div = (int) p ("div"); R.divUp = (int) p ("divUp"); R.stumbleMs = p ("stumble");
        R.swing = p ("swing"); R.spiral = p ("spiral"); R.microRate = p ("micro");
        static const int restarts[] = { 0, 3, 4, 5, 6, 7, 9, 12, 16 };
        R.restart = restarts[std::clamp ((int) p ("restart"), 0, 8)];
        static const int everys[] = { 0, 2, 3, 4, 8 };
        R.every = everys[std::clamp ((int) p ("every"), 0, 4)]; R.everyOp = (int) p ("everyOp");
        R.degrade = p ("degrade"); R.offBeats = offBeats ((int) p ("offT")); R.offSemis = (int) p ("offSemis");
        R.events = p ("events"); R.bounce = p ("bounce"); R.drums = p ("drums") > 0.5f; R.density = p ("density");
        R.pdWarp = p ("pdWarp"); R.squeeze = p ("squeeze"); R.durs = p ("durs");
    }
    else
    {
        l.focus = (int) p ("focus"); l.picked = picked.load();
        l.gate = p ("gate"); l.quantize = p ("quant") > 0.5f; l.transposeRange = (int) p ("trRange"); l.bandFt = p ("bandFt");
        l.harmony = (int) p ("harmony"); l.sectorDeg = p ("sector"); l.arp = p ("arp") > 0.5f; l.sweepBeats = sweepBeats;
        l.ratchet = p ("ratchet"); l.echo = p ("echo"); l.echoScale = p ("echoScale"); l.echoMax = (int) p ("echoMax");
        l.velAmt = p ("velAmt"); l.lenAmt = p ("lenAmt"); l.doppler = p ("dopplerOn") > 0.5f; l.thru = p ("thru") > 0.5f;
        l.events = p ("events"); l.bounce = p ("bounce"); l.degrade = p ("degrade");
        l.offBeats = offBeats ((int) p ("offT")); l.offSemis = (int) p ("offSemis"); l.stumbleMs = p ("stumble");
    }
}

void Processor::readLanes()
{
    static const char* srcIds[] = { "lane1src", "lane2src", "lane3src", "lane4src" };
    static const char* ccIds[] = { "lane1cc", "lane2cc", "lane3cc", "lane4cc" };
    for (int i = 0; i < 4; ++i)
    {
        lanes.src[(size_t) i] = (int) p (srcIds[i]);
        lanes.cc[(size_t) i] = (int) p (ccIds[i]);
    }
    lanes.channel = (int) p ("laneCh");
}

void Processor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    buffer.clear();
    juce::MidiBuffer out;
    emitter.panic (0, [&] (int off, uint8_t st, uint8_t d1, uint8_t d2, const Ev&) { out.addEvent (juce::MidiMessage (st, d1, d2), off); });
    queue.clear();
#if LL_CONTRAIL && ! LL_LOTSE
    synth.allOff();
#endif
    for (const auto m : midi) out.addEvent (m.getMessage(), m.samplePosition);   // input passes untouched
    midi.swapWith (out);
}

void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    const int n = buffer.getNumSamples();
    buffer.clear();
    const auto sky = engine.sky();

    MapParams mp; GenParams gp; LotseParams lp;
    readParams (mp, gp, lp);
    readLanes();

    // ---- clock
    Clock c;
    c.s0 = sampleClock; c.n = n; c.sr = sr;
    const int sync = (int) p ("sync");
    double bpm = p ("bpm");
    bool playing = true, haveHostBeat = false;
    double hostBeat = 0;
    if (sync != 2)
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
            {
                if (auto b = pos->getBpm()) bpm = *b;
                if (sync == 0)
                {
                    playing = pos->getIsPlaying();
                    if (auto q = pos->getPpqPosition()) { hostBeat = *q; haveHostBeat = true; }
                }
            }
    bpm = std::clamp (bpm, 20.0, 400.0);
    c.bpm = bpm;
    c.playing = playing;
    c.beat0 = (sync == 0 && haveHostBeat) ? hostBeat : internalBeat;
    c.data0 = sky->now();
    internalBeat += n / sr * bpm / 60.0;
    bpmNow.store (bpm); beatNow.store (c.beat0); playingNow.store (playing);

    if (sync == 0 && wasPlaying && ! playing)   // transport stopped: silence everything we started
    {
        queue.clear();
        gen.releaseFollow (c, queue, emitter.led);
        lotse.flush (c.s0, queue);
    }
    wasPlaying = playing;

    // ---- inputs
    inBuf.clear();
    for (const auto m : midi)
    {
        const auto msg = m.getMessage();
        if (msg.getRawDataSize() <= 3 && msg.getRawDataSize() >= 1)
        {
            const auto* d = msg.getRawData();
            inBuf.push_back ({ m.samplePosition, d[0], msg.getRawDataSize() > 1 ? d[1] : (uint8_t) 0, msg.getRawDataSize() > 2 ? d[2] : (uint8_t) 0 });
            if ((d[0] & 0xF0) == 0x90 && msg.getRawDataSize() > 2 && d[2] > 0) lastInNote.store (d[1]);
        }
    }
    midi.clear();

    if (! isLotse)
    {
        if (gp.mode != lastMode) { gen.releaseFollow (c, queue, emitter.led); lastMode = gp.mode; }
        if (playing) gen.process (*sky, gp, mp, c, queue, emitter.led);
        // the instrument also plays what comes in
        for (auto& e : inBuf) queue.push ({ c.s0 + e.offset, e.status, e.d1, e.d2 });
    }
    else
    {
        if (lp.arp != lastArp) { lotse.flush (c.s0, queue); lastArp = lp.arp; }
        if (playing || sync != 0) lotse.process (*sky, lp, mp, gp, c, inBuf.begin(), inBuf.end(), queue);
        else for (auto& e : inBuf) queue.push ({ c.s0 + e.offset, e.status, e.d1, e.d2 });
    }
    lanes.process (*sky, c, isLotse ? lotse.beamDeg.load() : gen.beamDeg.load(), queue);

    // ---- memory: schedule the loop's notes, then hold back live ones as they go out
    const double memAmt = p ("memory");
    static const int memBars[] = { 1, 2, 4, 8 };
    const uint32_t memKey = isLotse ? lotse.focusIcao.load() : (sky->planes.empty() ? 0u : sky->planes.front().icao);
    memory.begin (c.beat0, c.beatAt (c.s0 + n), memAmt, memBars[std::clamp ((int) p ("memBars"), 0, 3)], p ("memRenew") > 0.5f, memKey,
                  [&] (double b) { return c.sampleAtBeat (b); }, queue);

    // ---- emit
    portBuf.clear();
    int nOut = 0, evOut = 0;
    auto sink = [&] (int off, uint8_t st, uint8_t d1, uint8_t d2, const Ev& e)
    {
        const uint8_t type = st & 0xF0;
        juce::MidiMessage msg;
        if (type == 0xE0 && d1 == 0 && d2 == 0 && e.bend != 0.0f)
        {
            const int v = std::clamp ((int) std::lround (8192 + e.bend * 8191), 0, 16383);
            msg = juce::MidiMessage::pitchWheel ((st & 15) + 1, v);
        }
        else if (type == 0xC0 || type == 0xD0) msg = juce::MidiMessage (st, d1);
        else msg = juce::MidiMessage (st, d1, d2);
        midi.addEvent (msg, off);
        if (virtualOut) portBuf.addEvent (msg, off);
        ++evOut;
#if LL_CONTRAIL && ! LL_LOTSE
        if (! isLotse)
        {
            if (type == 0x90 && d2 > 0)
            {
                float air = p ("air");
                const int pi = e.icao ? sky->findIcao (e.icao) : -1;
                if (pi >= 0 && sky->planes[(size_t) pi].category7 == 4) air = std::min (1.0f, air * 1.8f);
                synth.noteOn (st & 15, d1, d2, e.pan, e.bend * (float) mp.bendRange, air);
                ++nOut;
            }
            else if (type == 0x80 || type == 0x90) synth.noteOff (st & 15, d1);
            else if (type == 0xE0) synth.bend (st & 15, ((int) msg.getPitchWheelValue() - 8192) / 8192.0f * (float) mp.bendRange);
        }
        else if (type == 0x90 && d2 > 0) ++nOut;   // note-ons out, for the meter
#else
        if (type == 0x90 && d2 > 0) ++nOut;   // note-ons out, for the meter
#endif
    };
    queue.popUntil (c.s0 + n, [&] (const Ev& e) {
        if (! memory.pass (e, c.beatAt (e.t), memAmt, memKey)) return;
        const int off = (int) std::clamp<int64_t> (e.t - c.s0, 0, n - 1);
        emitter.emit (e, off, sink);
    });
    if (virtualOut && ! portBuf.isEmpty()) virtualOut->sendBlockOfMessagesNow (portBuf);
    notesOut += nOut; eventsOut += evOut;
    soundingNow.store (emitter.led.sounding());

#if LL_CONTRAIL && ! LL_LOTSE
    if (! isLotse && buffer.getNumChannels() > 0)
    {
        const float level = p ("level") <= -59.9f ? 0.0f : juce::Decibels::decibelsToGain (p ("level"));
        float* L = buffer.getWritePointer (0);
        float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
        if (R) synth.render (L, R, n, level);
        else
        {
            std::vector<float> tmp ((size_t) n, 0.0f);   // mono hosts only
            synth.render (L, tmp.data(), n, level);
            for (int i = 0; i < n; ++i) L[i] = 0.5f * (L[i] + tmp[(size_t) i]);
        }
        voicesNow.store (synth.activeVoices());
        peakL.store (std::max (peakL.load() * 0.9f, buffer.getMagnitude (0, 0, n)));
        if (R) peakR.store (std::max (peakR.load() * 0.9f, buffer.getMagnitude (1, 0, n)));
    }
#endif
    sampleClock += n;
}

void Processor::getStateInformation (juce::MemoryBlock& dest)
{
    auto st = apvts.copyState();
    const auto s = engine.settings();
    juce::ValueTree e ("engine");
    e.setProperty ("source", (int) s.source, nullptr);
    e.setProperty ("lat", s.lat, nullptr); e.setProperty ("lon", s.lon, nullptr); e.setProperty ("elev", s.elevFt, nullptr);
    e.setProperty ("name", juce::String (s.refName), nullptr); e.setProperty ("code", juce::String (s.refCode), nullptr);
    e.setProperty ("radius", s.radiusKm, nullptr); e.setProperty ("poll", s.pollSec, nullptr);
    e.setProperty ("failover", s.failover, nullptr); e.setProperty ("routes", s.routes, nullptr);
    e.setProperty ("learn", s.learn, nullptr);
    e.setProperty ("localUrl", juce::String (s.localUrl), nullptr);
    e.setProperty ("sbsHost", juce::String (s.sbsHost), nullptr); e.setProperty ("sbsPort", s.sbsPort, nullptr);
    e.setProperty ("replay", juce::String (s.replayFile), nullptr);
    e.setProperty ("picked", juce::String::toHexString ((int) picked.load()), nullptr);
    st.removeChild (st.getChildWithName ("engine"), nullptr);
    st.appendChild (e, nullptr);
    if (auto xml = st.createXml()) copyXmlToBinary (*xml, dest);
}

void Processor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto st = juce::ValueTree::fromXml (*xml);
    if (! st.isValid()) return;
    auto e = st.getChildWithName ("engine");
    if (e.isValid())
    {
        EngineSettings s = engine.settings();
        s.source = (Source) std::clamp ((int) e.getProperty ("source", (int) s.source), 0, (int) Source::Synthetic);
        s.lat = e.getProperty ("lat", s.lat); s.lon = e.getProperty ("lon", s.lon); s.elevFt = e.getProperty ("elev", s.elevFt);
        s.refName = e.getProperty ("name", juce::String (s.refName)).toString().toStdString();
        s.refCode = e.getProperty ("code", juce::String (s.refCode)).toString().toStdString();
        s.radiusKm = std::clamp ((double) e.getProperty ("radius", s.radiusKm), 5.0, 460.0);
        s.pollSec = std::clamp ((double) e.getProperty ("poll", s.pollSec), 1.0, 120.0);
        s.failover = e.getProperty ("failover", s.failover); s.routes = e.getProperty ("routes", s.routes);
        s.learn = e.getProperty ("learn", s.learn);
        s.localUrl = e.getProperty ("localUrl", juce::String (s.localUrl)).toString().toStdString();
        s.sbsHost = e.getProperty ("sbsHost", juce::String (s.sbsHost)).toString().toStdString();
        s.sbsPort = e.getProperty ("sbsPort", s.sbsPort);
        s.replayFile = e.getProperty ("replay", juce::String (s.replayFile)).toString().toStdString();
        s.record = false;
        picked.store ((uint32_t) e.getProperty ("picked", "0").toString().getHexValue32());
        engine.configure (s);
        st.removeChild (e, nullptr);
    }
    apvts.replaceState (st);
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ll::Processor(); }
