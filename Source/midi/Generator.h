// Luftlinie's note generator. Six ways of reading the sky:
//   sweep     a radar beam turns once every N beats; each aircraft it crosses plays (sample-accurate crossing time)
//   board     the departures board as a step sequencer: each step plays the next row (sorted by distance, bearing,
//             altitude or callsign)
//   crossing  events in the data itself: an aircraft crossing a flight level (every N ft), a range ring
//             (every N km), or changing phase (take-off, landing, holding...) plays, optionally quantised to the grid
//   markov    the learned Markov model of the flows (in sweep order) chooses the next flow; its nearest member plays
//   squawk    each aircraft's transponder code read as four octal scale degrees, one aircraft per bar
//   follow    N voices each follow one aircraft continuously, re-articulating when it moves to a new scale note;
//             with MPE, pitch bend carries the Doppler shift and the glide between notes; without it, a voice whose note
//             another voice already holds takes the nearest free scale note, so N aircraft sound as N voices
//   lanes     eight lanes over a 16-step cycle (Rhythm.h): the sky as Autechre's probability grid, Farkmell's grids
//             and table, euclid, event types (rolls, retriggers, constrictions, bounces), restarts, swing, spirals
#pragma once
#include "Mapper.h"
#include "Rhythm.h"
#include <atomic>

namespace ll
{
enum GenMode { kGSweep, kGBoard, kGCrossing, kGMarkov, kGSquawk, kGFollow, kGLanes, kNumGenModes };
inline const char* genModeName (int m) { static const char* n[] = { "sweep", "board", "crossing", "markov", "squawk", "follow", "lanes" }; return n[std::clamp (m, 0, kNumGenModes - 1)]; }
enum SortBy { kSortDistance, kSortBearing, kSortAltitude, kSortCallsign, kNumSorts };
inline const char* sortName (int s) { static const char* n[] = { "distance", "bearing", "altitude", "callsign" }; return n[std::clamp (s, 0, kNumSorts - 1)]; }

inline double rateBeats (int idx)   // 1/1 .. 1/32 with triplets
{
    static const double r[] = { 4.0, 2.0, 1.0, 0.5, 0.25, 0.125, 2.0 / 3.0, 1.0 / 3.0, 1.0 / 6.0 };
    return r[std::clamp (idx, 0, 8)];
}
inline const char* rateName (int idx) { static const char* n[] = { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/4T", "1/8T", "1/16T" }; return n[std::clamp (idx, 0, 8)]; }

struct Clock
{
    int64_t s0 = 0;        // absolute sample of the block start
    int n = 0;             // block length
    double sr = 48000;
    double bpm = 120;
    double beat0 = 0;      // beat position (quarter notes) at s0
    bool playing = true;
    double data0 = 0;      // data time (unix s) at s0
    double beatAt (int64_t s) const { return beat0 + (double) (s - s0) / sr * bpm / 60.0; }
    int64_t sampleAtBeat (double b) const { return s0 + (int64_t) std::llround ((b - beat0) * 60.0 / bpm * sr); }
    double dataAt (int64_t s) const { return data0 + (double) (s - s0) / sr; }
    double samplesPerBeat() const { return sr * 60.0 / bpm; }
};

struct GenParams
{
    int mode = kGSweep;
    int rate = 4;              // index into rateBeats
    double sweepBeats = 8;     // beats per beam revolution
    double beamOffset = 0;     // degrees
    double lengthBeats = 0.5;
    int lenSrc = kLSpeed;
    double prob = 1.0;
    int poly = 6;
    double levelFt = 1000, ringKm = 5;
    int sortBy = kSortDistance;
    int maxPerStep = 4;
    double minKm = 0, maxKm = 1000;
    bool phaseEvents = true;
    bool quantizeCrossings = true;
    RhythmParams rhythm;
};

// what the lanes page shows (written on the audio thread, read by the UI)
struct LanesView
{
    std::array<std::atomic<float>, kLanes * kSteps> prob {};
    std::array<std::atomic<float>, kSteps + 1> pos {};
    std::array<std::atomic<double>, kLanes> firedAt {};      // beat of the last hit per lane
    std::array<std::atomic<int>, kLanes> firedType {}, firedStep {};
    std::array<std::atomic<int>, kSteps> table {};
    std::atomic<int> step { -1 }, cycle { 0 }, restartStart { 0 };
    std::atomic<double> cycleBeats { 4 }, cycleStart { 0 };
};

// what the UI shows: recent notes and which aircraft played them
struct Hit { double when = 0; uint32_t icao = 0; int note = 0, vel = 0, ch = 0; float cents = 0; };
class HitLog
{
public:
    void push (const Hit& h) { const auto i = w.load (std::memory_order_relaxed); buf[i & 255] = h; w.store (i + 1, std::memory_order_release); }
    template <typename F> void recent (int max, F&& f) const
    {
        const auto e = w.load (std::memory_order_acquire);
        for (uint32_t k = 0; k < (uint32_t) std::min<int> (max, 255) && k < e; ++k) f (buf[(e - 1 - k) & 255]);
    }
    uint32_t count() const { return w.load(); }
private:
    std::array<Hit, 256> buf {};
    std::atomic<uint32_t> w { 0 };
};

class Generator
{
public:
    Mapper map;
    HitLog hits;
    std::atomic<double> beamDeg { 0 };     // for the UI
    std::atomic<int> boardRow { -1 };
    LanesView view;

    Generator() { idxBuf.reserve (2048); okBuf.reserve (2048); }

    void reset()
    {
        lastBeam = -1; lastStep = -1e9; prevN = 0; markovA = markovB = kFlows; follow.fill ({});
        lnCycle = INT64_MIN; lnLast = INT64_MIN;
    }

    // writes note-on / note-off events (absolute sample times) for this block
    void process (const Sky& sky, const GenParams& g, const MapParams& mp, const Clock& c, EventQueue& out, NoteLedger& led)
    {
        map.prepare (mp, sky);
        const double b0 = c.beat0, b1 = c.beatAt (c.s0 + c.n);
        switch (g.mode)
        {
            case kGSweep:    sweep (sky, g, c, b0, b1, out, led); break;
            case kGBoard:    stepped (sky, g, c, b0, b1, out, led, kGBoard); break;
            case kGMarkov:   stepped (sky, g, c, b0, b1, out, led, kGMarkov); break;
            case kGSquawk:   stepped (sky, g, c, b0, b1, out, led, kGSquawk); break;
            case kGCrossing: crossing (sky, g, c, out, led); break;
            case kGFollow:   followVoices (sky, g, c, out, led); break;
            case kGLanes:    lanes (sky, g, c, b0, b1, out, led); break;
            default: break;
        }
        if (g.mode != kGFollow) releaseFollow (c, out, led);
        if (g.mode != kGCrossing) prevN = 0;
    }

    // ends every sounding follow voice (mode change, transport stop)
    void releaseFollow (const Clock& c, EventQueue& out, NoteLedger& led)
    {
        for (auto& v : follow)
            if (v.note >= 0) { noteOff (c.s0, v.ch, v.note, out, led); v = {}; }
    }

private:
    struct Prev { uint32_t icao; double alt, dist; int phase; };
    std::array<Prev, 512> prev {};
    int prevN = 0;
    double lastBeam = -1;
    double lastStep = -1e9;
    int markovA = kFlows, markovB = kFlows;
    uint32_t stepCounter = 0;
    struct FVoice { uint32_t icao = 0; int note = -1, want = -1, ch = 0; int64_t since = 0; };   // want: the aircraft's own note, note: the one played
    std::array<FVoice, 16> follow {};

    bool inRange (const Plane::At& a, const GenParams& g) const { return a.dist >= g.minKm * 1000 && a.dist <= g.maxKm * 1000; }

    double lengthFor (const Plane& p, const Plane::At& a, const GenParams& g) const
    {
        double k = 1;
        switch (g.lenSrc)
        {
            case kLSpeed:    k = std::clamp (1.6 - p.gsKt / 450.0, 0.25, 1.6); break;   // fast = short
            case kLDistance: k = std::clamp (0.3 + a.dist / map.radius * 1.5, 0.3, 1.8); break;
            case kLAltitude: k = has (p.altFt) ? std::clamp (0.3 + p.altFt / 25000.0, 0.3, 2.0) : 1; break;
            default: break;
        }
        return std::max (0.02, g.lengthBeats * k);
    }

    void noteOn (int64_t t, const NoteOut& n, uint32_t icao, EventQueue& out, NoteLedger& led, bool mpe)
    {
        if (mpe) out.push ({ t, (uint8_t) (0xE0 | n.ch), 0, 0, icao, n.pan, n.bend });   // bend before the note (MPE)
        out.push ({ t, (uint8_t) (0x90 | n.ch), (uint8_t) n.note, (uint8_t) n.vel, icao, n.pan, n.bend });
        (void) led;   // overlaps are resolved when the events are emitted (Emitter)
        hits.push ({ 0, icao, n.note, n.vel, n.ch, (float) n.cents });
    }
    static void noteOff (int64_t t, int ch, int note, EventQueue& out, NoteLedger&)
    {
        out.push ({ t, (uint8_t) (0x80 | ch), (uint8_t) note, 0 });
    }

    void play (const Sky& sky, const Plane& p, const Plane::At& a, int64_t t, const GenParams& g, const Clock& c,
               EventQueue& out, NoteLedger& led, int voice, int noteOverride = -1)
    {
        if (g.prob < 1.0 && hash01 (p.icao, (uint32_t) (t / 64)) > g.prob) return;
        NoteOut n = map.note (p, a, voice);
        if (noteOverride >= 0) n.note = std::clamp (noteOverride, 0, 127);
        const bool mpe = map.P.chanMode == kChMpe;
        noteOn (t, n, p.icao, out, led, mpe);
        const int64_t len = (int64_t) (lengthFor (p, a, g) * c.samplesPerBeat());
        noteOff (t + std::max<int64_t> (16, len), n.ch, n.note, out, led);
        (void) sky;
    }

    void sweep (const Sky& sky, const GenParams& g, const Clock& c, double b0, double b1, EventQueue& out, NoteLedger& led)
    {
        const double per = std::max (0.25, g.sweepBeats);
        const double a0 = (b0 / per) * 360.0 + g.beamOffset, a1 = (b1 / per) * 360.0 + g.beamOffset;
        beamDeg.store (geo::wrap360 (a1));
        if (a1 <= a0) return;
        int played = 0;
        for (const auto& p : sky.planes)
        {
            const auto at = p.at (c.data0);
            if (! inRange (at, g)) continue;
            // the beam crossed bearing B if some k makes B + 360k fall in (a0, a1]
            const double k = std::ceil ((a0 - at.bearing) / 360.0);
            const double hitA = at.bearing + 360.0 * k;
            if (hitA <= a0 || hitA > a1) continue;
            const double hb = (hitA - g.beamOffset) / 360.0 * per;
            const int64_t t = std::clamp (c.sampleAtBeat (hb), c.s0, c.s0 + c.n - 1);
            play (sky, p, p.at (c.dataAt (t)), t, g, c, out, led, played);
            if (++played >= 64) break;
        }
    }

    std::vector<int> idxBuf, okBuf;
    const std::vector<int>& order (const Sky& sky, int sortBy, double tData)
    {
        auto& idx = idxBuf;
        idx.clear();
        for (int i = 0; i < (int) sky.planes.size(); ++i) idx.push_back (i);
        auto key = [&] (int i) -> double {
            const auto& p = sky.planes[(size_t) i];
            const auto a = p.at (tData);
            switch (sortBy)
            {
                case kSortBearing: return a.bearing;
                case kSortAltitude: return has (p.altFt) ? p.altFt : 0;
                case kSortCallsign: { const auto l = p.label(); double v = 0; for (int k = 0; k < 6; ++k) v = v * 64 + (k < (int) l.size() ? (unsigned char) l[(size_t) k] - 32 : 0); return v; }
                default: return a.dist;
            }
        };
        // the flying first, the apron below (the board page shows the same order)
        std::sort (idx.begin(), idx.end(), [&] (int x, int y) {
            const bool gx = sky.planes[(size_t) x].onGround, gy = sky.planes[(size_t) y].onGround;
            return gx != gy ? gy : key (x) < key (y); });
        return idxBuf;
    }

    void stepped (const Sky& sky, const GenParams& g, const Clock& c, double b0, double b1, EventQueue& out, NoteLedger& led, int mode)
    {
        const double step = rateBeats (g.rate);
        double next = std::ceil (b0 / step - 1e-9) * step;
        for (; next < b1; next += step)
        {
            if (next <= lastStep + 1e-9) continue;
            lastStep = next;
            const int64_t t = std::clamp (c.sampleAtBeat (next), c.s0, c.s0 + c.n - 1);
            const double td = c.dataAt (t);
            const int stepIdx = (int) std::llround (next / step);
            ++stepCounter;
            if (sky.planes.empty()) continue;
            if (mode == kGBoard)
            {
                const auto& idx = order (sky, g.sortBy, td);
                auto& ok = okBuf; ok.clear();
                for (int i : idx) if (inRange (sky.planes[(size_t) i].at (td), g)) ok.push_back (i);
                if (ok.empty()) continue;
                const int row = ((stepIdx % (int) ok.size()) + (int) ok.size()) % (int) ok.size();
                boardRow.store (ok[(size_t) row]);
                const auto& p = sky.planes[(size_t) ok[(size_t) row]];
                play (sky, p, p.at (td), t, g, c, out, led, row);
            }
            else if (mode == kGMarkov)
            {
                // sample the next flow from the learned sequence model; play its nearest member; "none" = rest
                const double u = hash01 ((uint32_t) stepIdx, 0x51ed27u);
                const int s = sky.fleet.sample (markovA, markovB, u);
                markovA = markovB; markovB = s;
                if (s >= kFlows) continue;
                int best = -1; double bd = 1e30;
                for (int i = 0; i < (int) sky.planes.size(); ++i)
                {
                    const auto& p = sky.planes[(size_t) i];
                    if (p.flow != s) continue;
                    const auto a = p.at (td);
                    if (! inRange (a, g)) continue;
                    if (a.dist < bd) { bd = a.dist; best = i; }
                }
                if (best < 0) continue;
                const auto& p = sky.planes[(size_t) best];
                play (sky, p, p.at (td), t, g, c, out, led, s);
            }
            else   // squawk: one aircraft per 4 steps, its 4 octal digits as scale degrees above an altitude-chosen base
            {
                const auto& idx = order (sky, g.sortBy, td);
                auto& ok = okBuf; ok.clear();
                for (int i : idx) if (! sky.planes[(size_t) i].squawkStr.empty() && inRange (sky.planes[(size_t) i].at (td), g)) ok.push_back (i);
                if (ok.empty()) continue;
                const int bar = (int) std::floor (stepIdx / 4.0);
                const int digit = ((stepIdx % 4) + 4) % 4;
                const auto& p = sky.planes[(size_t) ok[(size_t) (((bar % (int) ok.size()) + (int) ok.size()) % (int) ok.size())]];
                boardRow.store (ok[(size_t) (((bar % (int) ok.size()) + (int) ok.size()) % (int) ok.size())]);
                const int d = p.squawkStr.size() > (size_t) digit ? std::clamp (p.squawkStr[(size_t) digit] - '0', 0, 7) : 0;
                const auto a = p.at (td);
                const int base = map.scale.noteToDegree (map.scale.map01 (map.pitch01 (p, a), map.P.low, map.P.high - 12));
                play (sky, p, a, t, g, c, out, led, digit, map.scale.degreeToNote (base + d));
                if (d == 7)   // 7: a ratchet (the emergency codes start with 7)
                    play (sky, p, a, std::min (t + (int64_t) (step * c.samplesPerBeat() * 0.5), c.s0 + c.n - 1), g, c, out, led, digit, map.scale.degreeToNote (base + d));
            }
        }
    }

    void crossing (const Sky& sky, const GenParams& g, const Clock& c, EventQueue& out, NoteLedger& led)
    {
        const double td = c.data0 + c.n / c.sr;
        std::array<Prev, 512> next {};
        int nn = 0;
        int played = 0;
        const double step = rateBeats (g.rate);
        for (const auto& p : sky.planes)
        {
            if (nn >= 512) break;
            const auto a = p.at (td);
            const double alt = has (p.altFt) ? p.altFt + p.vrateFpm / 60.0 * (td - p.t0) : 0;
            next[(size_t) nn++] = { p.icao, alt, a.dist, p.phase };
            const Prev* old = nullptr;
            for (int i = 0; i < prevN; ++i) if (prev[(size_t) i].icao == p.icao) { old = &prev[(size_t) i]; break; }
            if (old == nullptr || ! inRange (a, g) || played >= g.maxPerStep * 4) continue;
            bool fire = false; int forced = -1;
            if (g.levelFt > 0 && std::floor (alt / g.levelFt) != std::floor (old->alt / g.levelFt) && ! p.onGround) fire = true;
            if (g.ringKm > 0 && std::floor (a.dist / (g.ringKm * 1000)) != std::floor (old->dist / (g.ringKm * 1000))) fire = true;
            if (g.phaseEvents && old->phase != p.phase)
            {
                fire = true;
                // landings low, take-offs high: a phase change plays the root an octave above/below
                forced = map.scale.quantize (p.phase == kLanding || p.phase == kGround ? map.P.low : (p.phase == kTakeoff ? map.P.high : -1));
                if (p.phase != kLanding && p.phase != kGround && p.phase != kTakeoff) forced = -1;
            }
            if (! fire) continue;
            int64_t t = c.s0 + c.n - 1;
            if (g.quantizeCrossings && c.playing)
            {
                const double b = std::ceil (c.beatAt (t) / step) * step;
                t = c.sampleAtBeat (b);   // may land in a later block: the queue holds it
            }
            play (sky, p, a, t, g, c, out, led, played, forced);
            ++played;
        }
        prev = next; prevN = nn;
    }

    // ---------------------------------------------------------------- lanes
    SkyMatrix mtx;
    std::array<double, kSteps + 1> lnPos {};
    int64_t lnCycle = INT64_MIN, lnLast = INT64_MIN, lnRestartAt = 0;
    int lnRestartStart = 0;
    double lnCycBeats = 0;
    std::array<SubHit, 48> subs {};

    void lanes (const Sky& sky, const GenParams& g, const Clock& c, double b0, double b1, EventQueue& out, NoteLedger& led)
    {
        const auto& R = g.rhythm;
        const double stepBeats = std::max (1.0 / 64, (double) std::max (1, R.divUp) / std::max (1, R.div));
        const double cycBeats = stepBeats * kSteps;
        const double spb = c.samplesPerBeat();
        view.cycleBeats.store (cycBeats);
        // the transport jumped back (a loop, a locate) or the step size changed: forget what was played
        if (lnLast != INT64_MIN && (b0 < (double) lnCycle * lnCycBeats - 1e-6 || std::abs (cycBeats - lnCycBeats) > 1e-9)) { lnLast = INT64_MIN; lnCycle = INT64_MIN; }
        lnCycBeats = cycBeats;
        int64_t cyc = (int64_t) std::floor (b0 / cycBeats);
        for (; cyc * cycBeats < b1; ++cyc)
        {
            if (cyc != lnCycle)
            {
                // a new cycle: read the sky once, freeze its timing for the whole cycle
                lnCycle = cyc;
                mtx.build (sky, c.dataAt (std::clamp (c.sampleAtBeat (cyc * cycBeats), c.s0, c.s0 + c.n)), map.radius, R.density);
                stepPositions (R, mtx, lnPos);
                for (int i = 0; i <= kSteps; ++i) view.pos[(size_t) i].store ((float) lnPos[(size_t) i]);
                for (int l = 0; l < kLanes; ++l) for (int s = 0; s < kSteps; ++s) view.prob[(size_t) (l * kSteps + s)].store (mtx.prob[(size_t) l][(size_t) s]);
                for (int s = 0; s < kSteps; ++s) view.table[(size_t) s].store (mtx.table[(size_t) s]);
                view.cycle.store ((int) cyc); view.cycleStart.store (cyc * cycBeats);
            }
            for (int i = 0; i < kSteps; ++i)
            {
                const double sb = (cyc + lnPos[(size_t) i]) * cycBeats;
                if (sb < b0 - 1e-9 || sb >= b1) continue;
                const int64_t counter = cyc * kSteps + i;
                if (counter <= lnLast) continue;
                lnLast = counter;
                int64_t t = std::max (c.sampleAtBeat (sb), c.s0);   // may round just past the block: the queue keeps it
                if (R.stumbleMs > 0) t += (int64_t) (rhash ((uint32_t) counter, 0x57u) * R.stumbleMs * 0.001 * c.sr);   // Farkmell's stumble
                // pattern restarting: every N steps jump to the step the nearest aircraft points at
                if (R.restart > 0 && counter % R.restart == 0)
                {
                    lnRestartAt = counter;
                    lnRestartStart = sky.planes.empty() ? 0
                        : std::clamp ((int) std::floor (geo::wrap360 (sky.planes.front().at (c.dataAt (t)).bearing) / (360.0 / kSteps)), 0, kSteps - 1);
                    view.restartStart.store (lnRestartStart);
                }
                const int ps = patternStep (R, counter, cyc, lnRestartStart, lnRestartAt, 0x1234u);
                view.step.store (ps);
                const double stepS = (lnPos[(size_t) i + 1] - lnPos[(size_t) i]) * cycBeats * spb;
                for (int l = 0; l < kLanes; ++l)
                {
                    if (! laneFires (R, mtx, l, counter, ps, lnRestartStart)) continue;
                    if (R.degrade > 0 && rhash ((uint32_t) counter, 0xDE6u + (uint32_t) l) < R.degrade) continue;   // degradeBy
                    // the aircraft behind the hit: the one in this cell, else the nearest in the band, else the l-th nearest
                    int pi = mtx.plane[(size_t) l][(size_t) ps];
                    if (pi < 0) { double bd = 1e30; for (int k = 0; k < (int) sky.planes.size(); ++k) if (bandOf (sky.planes[(size_t) k]) == l) { const double d = sky.planes[(size_t) k].at (c.data0).dist; if (d < bd) { bd = d; pi = k; } } }
                    if (pi < 0 && ! sky.planes.empty()) pi = std::min (l, (int) sky.planes.size() - 1);
                    const Plane* P = pi >= 0 ? &sky.planes[(size_t) pi] : nullptr;
                    const auto w = P ? eventWeights (*P) : std::array<double, kNumEventTypes> { 1, 0, 0, 0, 0, 0, 0, 0, 0 };
                    const int type = chooseEvent (w, R.events, rhash ((uint32_t) counter, 0xE1u + (uint32_t) l), rhash ((uint32_t) counter, 0xE2u + (uint32_t) l));
                    view.firedAt[(size_t) l].store (sb); view.firedType[(size_t) l].store (type); view.firedStep[(size_t) l].store (ps);
                    lanesHit (P, l, type, t, stepS, spb, R, c, out, led, 0);
                    if (R.offBeats > 0) lanesHit (P, l, type, t + (int64_t) (R.offBeats * spb), stepS, spb, R, c, out, led, R.offSemis);
                }
            }
        }
    }

    void lanesHit (const Plane* P, int lane, int type, int64_t t, double stepS, double spb, const RhythmParams& R, const Clock& c,
                   EventQueue& out, NoteLedger& led, int semis)
    {
        NoteOut n;
        if (P) { const auto a = P->at (c.dataAt (t)); n = map.note (*P, a, lane); }
        if (R.drums) { n.note = drumNote (lane); n.ch = 9; n.bend = 0; n.cents = 0; }
        else if (! P) n.note = map.scale.quantize (map.P.low + lane * 3);
        n.note = std::clamp (n.note + semis, 0, 127);
        if (semis != 0) n.vel = std::max (1, n.vel * 7 / 10);
        const int k = expandEvent (type, stepS, spb, c.sr, R.bounce, rhash ((uint32_t) t, 0x77u), subs);
        const uint32_t icao = P ? P->icao : 0;
        for (int j = 0; j < k; ++j)
        {
            if (out.size() + 2 >= out.q.capacity()) break;   // never a note-on whose note-off could not be queued
            NoteOut s = n;
            s.vel = std::clamp ((int) std::lround (n.vel * subs[(size_t) j].vel), 1, 127);
            const int64_t at = t + (int64_t) subs[(size_t) j].dt;
            const double gap = j + 1 < k ? subs[(size_t) j + 1].dt - subs[(size_t) j].dt : stepS;
            const int64_t len = std::max<int64_t> (16, (int64_t) std::min (gap * 0.85, R.drums ? 0.1 * c.sr : stepS * 0.9));
            noteOn (at, s, icao, out, led, false);
            noteOff (at + len, s.ch, s.note, out, led);
        }
    }

    // the scale note nearest to 'note' that no other voice holds on this channel (low aircraft often share one height)
    int freeNote (int voice, int ch, int note) const
    {
        auto taken = [&] (int nn)
        {
            for (int w = 0; w < 16; ++w)
                if (w != voice && follow[(size_t) w].note == nn && follow[(size_t) w].ch == ch) return true;
            return false;
        };
        if (! taken (note)) return note;
        const int deg = map.scale.noteToDegree (note);
        for (int d = 1; d <= 32; ++d)
            for (int nn : { map.scale.degreeToNote (deg + d), map.scale.degreeToNote (deg - d) })
                if (nn >= std::max (0, map.P.low) && nn <= std::min (127, map.P.high) && ! taken (nn)) return nn;
        return note;   // more voices than notes in the range
    }

    void followVoices (const Sky& sky, const GenParams& g, const Clock& c, EventQueue& out, NoteLedger& led)
    {
        const int n = std::clamp (g.poly, 1, 16);
        const double td = c.data0;
        // the n nearest in range
        std::array<int, 16> want; want.fill (-1);
        int k = 0;
        for (int i = 0; i < (int) sky.planes.size() && k < n; ++i)
            if (inRange (sky.planes[(size_t) i].at (td), g)) want[(size_t) k++] = i;
        const bool mpe = map.P.chanMode == kChMpe;
        const int64_t minHold = (int64_t) (rateBeats (g.rate) * c.samplesPerBeat());
        for (int v = 0; v < 16; ++v)
        {
            auto& fv = follow[(size_t) v];
            const int pi = v < n ? want[(size_t) v] : -1;
            if (pi < 0) { if (fv.note >= 0) { noteOff (c.s0, fv.ch, fv.note, out, led); fv = {}; } continue; }
            const auto& p = sky.planes[(size_t) pi];
            const auto a = p.at (td);
            NoteOut no = map.note (p, a, v);
            if (fv.note >= 0 && fv.icao == p.icao)
            {
                if (mpe)   // glide: bend toward the exact pitch + Doppler, within the bend range
                {
                    const float bend = map.bendValue (no.cents);
                    out.push ({ c.s0, (uint8_t) (0xE0 | fv.ch), 0, 0, p.icao, no.pan, bend });
                }
                if (no.note == fv.want || c.s0 - fv.since < minHold) continue;
            }
            if (fv.note >= 0) noteOff (c.s0, fv.ch, fv.note, out, led);
            if (g.prob < 1.0 && hash01 (p.icao, (uint32_t) no.note) > g.prob) { fv = {}; continue; }
            const int wanted = no.note;
            no.note = freeNote (v, no.ch, wanted);
            noteOn (c.s0, no, p.icao, out, led, mpe);
            fv.icao = p.icao; fv.note = no.note; fv.want = wanted; fv.ch = no.ch; fv.since = c.s0;
        }
    }
};
}
