// CoreCheck: the parts that decide what is played, without JUCE. Geodesy against known values, the Kalman filters
// on noisy simulated flights, the phase model on a whole flight profile, the flow learner and the Markov model,
// scales, the generator's timing, Lotse's chain, and the emitter's note bookkeeping under random abuse.
#include "flight/Sky.h"
#include "midi/Lanes.h"
#include "midi/Memory.h"
#include <chrono>
#include <cstdio>
#include <random>
#include <set>

namespace ll { double Sky::now() const { return t0 + clockOffset; } }
using namespace ll;

static int fails = 0, checks = 0;
#define CHECK(cond, ...) do { ++checks; if (! (cond)) { ++fails; std::printf ("FAIL %s:%d  ", __FILE__, __LINE__); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

static void geodesy()
{
    // Heathrow -> Haneda: 9,594 km great circle (mean-radius sphere)
    const double d = geo::distance (51.47075, -0.45991, 35.54968, 139.78696);
    CHECK (std::abs (d - 9594e3) < 15e3, "LHR-HND distance %.0f m", d);
    // initial bearing London -> Tokyo is about 31 degrees (great circle over the pole region)
    const double b = geo::bearing (51.47075, -0.45991, 35.54968, 139.78696);
    CHECK (std::abs (b - 31.6) < 1.5, "LHR-HND bearing %.2f", b);
    // ENU round trip at FL370, 80 km away
    geo::Enu e ({ 51.47, -0.46, 25 });
    const geo::LLA p { 52.1, 0.55, 11277 };
    const auto v = e.fwd (p);
    const auto q = e.inv (v);
    CHECK (std::abs (q.lat - p.lat) < 1e-8 && std::abs (q.lon - p.lon) < 1e-8 && std::abs (q.alt - p.alt) < 1e-3, "ENU round trip");
    CHECK (std::abs (std::hypot (v.x, v.y) - geo::distance (51.47, -0.46, 52.1, 0.55)) < 400, "ENU horizontal ~ great circle");
    double la, lo;
    geo::destination (51.0, 0.0, 90.0, 100000, la, lo);
    CHECK (std::abs (geo::distance (51.0, 0.0, la, lo) - 100000) < 1, "destination distance");
    CHECK (std::abs (geo::alongFraction (0, 0, 0, 10, 0, 5) - 0.5) < 1e-6, "along-track fraction");
}

static Report rep (const geo::Enu& e, double t, double x, double y, double altFt, double gs, double trk, double vr, bool gnd = false)
{
    Report r;
    const auto l = e.inv ({ x, y, altFt * geo::kFt });
    r.lat = l.lat; r.lon = l.lon; r.t = t; r.altBaro = gnd ? kNaN : altFt; r.onGround = gnd;
    r.gs = gs; r.track = trk; r.baroRate = vr; r.nacP = 9; r.nacV = 2; r.icao = 0xabcdef; r.callsign = "TEST1";
    return r;
}

// the same noise on every platform: std::normal_distribution is not specified bit-for-bit across standard libraries
struct Gauss
{
    double operator() (std::mt19937& g) const
    {
        const double u1 = (g() + 0.5) / 4294967296.0, u2 = (g() + 0.5) / 4294967296.0;
        return std::sqrt (-2.0 * std::log (u1)) * std::cos (6.283185307179586 * u2);
    }
};

static void kalman()
{
    geo::Enu e ({ 51.47, -0.46, 25 });
    std::mt19937 rng (7);
    Gauss N;
    Tracker tk; Track tr;
    const double v = 230;   // m/s eastbound
    double maxErr = 0, posErr = 0, velErr = 0;
    for (int i = 0; i < 40; ++i)
    {
        const double t = 1000 + i * 5.0;
        const double x = -40000 + v * (t - 1000), y = 3000;
        auto r = rep (e, t, x + N (rng) * 15, y + N (rng) * 15, 35000, v / geo::kKt + N (rng) * 1.0, 90 + N (rng) * 0.3, 0);
        tk.update (tr, r, e, 83);
        if (i > 10)
        {
            maxErr = std::max (maxErr, std::hypot (tr.h.s[0] - x, tr.h.s[2] - y));
            posErr += std::pow (std::hypot (tr.h.s[0] - x, tr.h.s[2] - y), 2) / 29.0;
            velErr += std::pow (std::hypot (tr.h.s[1] - v, tr.h.s[3]), 2) / 29.0;
        }
    }
    CHECK (std::sqrt (posErr) < 15 && maxErr < 35, "kalman position error rms %.1f m, max %.1f m (raw 2-D noise is 21 m rms)", std::sqrt (posErr), maxErr);
    CHECK (std::sqrt (velErr) < 1.2, "kalman velocity rms error %.2f m/s", std::sqrt (velErr));
    CHECK (tr.posSigma() < 20, "kalman sigma %.1f", tr.posSigma());
    CHECK (std::abs (tr.trackDeg() - 90) < 1, "track %.2f", tr.trackDeg());
    // a turn: rate one (3 deg/s) to the right, the filter keeps up and reports the turn rate
    Track tt; Tracker t2;
    double hdg = 0, x = 0, y = 0;
    for (int i = 0; i < 40; ++i)
    {
        const double t = 2000 + i * 2.0;
        auto r = rep (e, t, x, y, 8000, 210 / 1.0, hdg, 0);
        r.trackRate = kNaN;
        t2.update (tt, r, e, 83);
        hdg = geo::wrap360 (hdg + 6); x += 108 * std::sin (geo::rad (hdg)) * 2; y += 108 * std::cos (geo::rad (hdg)) * 2;
    }
    CHECK (std::abs (tt.turnRate - 3.0) < 0.6, "turn rate %.2f deg/s", tt.turnRate);
    CHECK (std::abs (tt.turnWindow) > 180, "turn window %.0f", tt.turnWindow);
}

static void phases()
{
    geo::Enu e ({ 51.47, -0.46, 25 });
    Tracker tk; Track tr;
    struct Seg { int phase; int n; double gs, alt0, alt1, vr; bool gnd; };
    const Seg segs[] = {
        { kGround, 30, 15, 83, 83, 0, true }, { kTakeoff, 8, -1, 83, 83, 0, true }, { kClimb, 40, 290, 1500, 24000, 2600, false },
        { kCruise, 60, 470, 37000, 37000, 0, false }, { kDescent, 40, 300, 30000, 8000, -1800, false },
        { kApproach, 30, 150, 3500, 600, -750, false }, { kLanding, 8, -2, 83, 83, 0, true },
    };
    double t = 0, x = 0;
    int correct = 0, total = 0;
    for (auto& s : segs)
    {
        int ok = 0;
        for (int i = 0; i < s.n; ++i)
        {
            const double gs = s.gs >= 0 ? s.gs : (s.gs == -1 ? 40 + 14.0 * i : 135 - 13.0 * i);   // rolls: +-2.7 kt/s
            t += 5; x += gs * geo::kKt * 5;
            const double alt = s.alt0 + (s.alt1 - s.alt0) * i / std::max (1, s.n - 1);
            tk.update (tr, rep (e, t, x, 0, alt, gs, 90, s.vr, s.gnd), e, 83);
            if (i >= s.n / 3) { ok += tr.phase == s.phase; ++total; }
        }
        correct += ok;
        CHECK (ok >= (s.n - s.n / 3) * 0.6, "phase %s recognised %d/%d (last %s)", phaseName (s.phase), ok, s.n - s.n / 3, phaseName (tr.phase));
    }
    CHECK (correct > total * 0.8, "phase accuracy %d/%d", correct, total);
}

static void learning()
{
    Fleet f;
    std::mt19937 rng (3);
    Gauss N;
    double now = 1e6;
    std::vector<int> idsW, idsE;
    for (int i = 0; i < 2000; ++i)
    {
        now += 1;
        double an;
        // westbound stream at FL370 north of the field, eastbound at FL360 south
        const int a = f.observe (Fleet::feature (-30000 + N (rng) * 15000, 20000 + N (rng) * 1500, 270 + N (rng) * 3, 37000 + N (rng) * 300), kCruise, now, an);
        const int b = f.observe (Fleet::feature (-30000 + N (rng) * 15000, -20000 + N (rng) * 1500, 90 + N (rng) * 3, 36000 + N (rng) * 300), kCruise, now, an);
        if (i > 1000) { idsW.push_back (a); idsE.push_back (b); }
    }
    int same = 0;
    for (size_t i = 0; i < idsW.size(); ++i) same += idsW[i] == idsE[i];
    CHECK (same == 0, "two streams share a flow %d times", same);
    double an;
    f.observe (Fleet::feature (-30000, 20000, 180, 37000), kCruise, now, an, false);   // southbound in the westbound stream
    CHECK (an > 3, "anomaly of a crossing aircraft %.2f", an);
    f.observe (Fleet::feature (-30000, 20000, 270, 37000), kCruise, now, an, false);
    CHECK (an < 2, "anomaly of a stream member %.2f", an);
    CHECK (f.aliveCount() >= 2, "flows alive %d", f.aliveCount());
    const auto m = f.trafficScale();
    int n = 0; for (int i = 0; i < 12; ++i) n += (m >> i) & 1;
    CHECK (n >= 3 && n <= 7, "traffic scale has %d notes", n);
    // 270 deg = sector 9 -> pitch class 63 mod 12 = 3, 90 deg = sector 3 -> 9
    CHECK ((m & (1 << 3)) && (m & (1 << 9)), "traffic scale from the two directions (mask %03x)", m);
    // markov: 0 1 2 0 1 2 ...
    Fleet g;
    for (int k = 0; k < 50; ++k) g.learnSequence ({ 0, 1, 2, 0, 1, 2, 0, 1, 2 });
    CHECK (g.prob (0, 1, 2) > 0.8, "markov p(2|0,1) = %.2f", g.prob (0, 1, 2));
    double s = 0; for (int k = 0; k < Fleet::S; ++k) s += g.prob (0, 1, k);
    CHECK (std::abs (s - 1) < 1e-9, "markov sums to %.6f", s);
    CHECK (g.sample (0, 1, 0.5) == 2, "markov sample");
}

static void scales()
{
    Scale sc; sc.set (scaleMask (kScMajor, 0), 0);
    CHECK (sc.quantize (61) == 60 && sc.quantize (66) == 65 && sc.quantize (64) == 64, "major quantise");
    CHECK (sc.degreeToNote (7) == 12 && sc.degreeToNote (-1) == -1 && sc.noteToDegree (64) == 37, "degrees");
    for (int i = 0; i <= 100; ++i)
    {
        const int n = sc.map01 (i / 100.0, 48, 72);
        CHECK (n >= 48 && n <= 72 && sc.contains (n), "map01 %d", n);
    }
    sc.set (scaleMask (kScPentMin, 0), 9);
    CHECK (sc.quantize (70) == 69 || sc.quantize (70) == 72, "A minor pentatonic quantise %d", sc.quantize (70));
    CHECK (noteName (60) == "C4" && noteName (69) == "A4", "note names");
}

static Sky makeSky (int n, unsigned seed)
{
    Sky s;
    s.t0 = 5000; s.radiusM = 60000;
    std::mt19937 rng (seed);
    std::uniform_real_distribution<double> U (0, 1);
    for (int i = 0; i < n; ++i)
    {
        Plane p;
        p.icao = 0x400000u + (uint32_t) i;
        p.callsign = "TST" + std::to_string (i);
        p.t0 = 5000;
        const double b = U (rng) * 360, d = 2000 + U (rng) * 55000;
        p.x = d * std::sin (geo::rad (b)); p.y = d * std::cos (geo::rad (b)); p.z = U (rng) * 12000;
        p.vx = (U (rng) - 0.5) * 400; p.vy = (U (rng) - 0.5) * 400; p.vz = (U (rng) - 0.5) * 10;
        p.altFt = p.z / geo::kFt; p.gsKt = std::hypot (p.vx, p.vy) / geo::kKt; p.track = geo::wrap360 (geo::deg (std::atan2 (p.vx, p.vy)));
        p.squawkStr = "7" + std::to_string ((int) (U (rng) * 8)) + std::to_string ((int) (U (rng) * 8)) + "1";
        p.flow = (int) (U (rng) * 4); p.phase = (int) (U (rng) * 8); p.anomaly = U (rng) * 3;
        s.planes.push_back (p);
    }
    std::sort (s.planes.begin(), s.planes.end(), [] (const Plane& a, const Plane& b) { return a.x * a.x + a.y * a.y < b.x * b.x + b.y * b.y; });
    for (int k = 0; k < 4; ++k) { s.fleet.flows[(size_t) k].alive = true; s.fleet.flows[(size_t) k].m[4] = k; }
    for (int k = 0; k < 30; ++k) s.fleet.learnSequence ({ 0, 1, 2, 3, 1, 0 });
    return s;
}

struct Balance
{
    std::array<int, 16 * 128> on {};
    int ons = 0, offs = 0, bad = 0, outOfRange = 0;
    void operator() (int off, uint8_t st, uint8_t d1, uint8_t d2, const Ev&)
    {
        if (off < 0) ++bad;
        const int t = st & 0xF0, ch = st & 15;
        if (t == 0x90 && d2 > 0) { if (on[(size_t) (ch * 128 + d1)]++ > 0) ++bad; ++ons; if (d1 > 127) ++outOfRange; }
        else if (t == 0x80 || t == 0x90) { if (on[(size_t) (ch * 128 + d1)]-- <= 0) ++bad; ++offs; }
    }
    int hanging() const { int h = 0; for (int v : on) h += v != 0; return h; }
};

static void generator()
{
    // timing: an aircraft due east, a 4-beat sweep at 120 bpm: the beam reaches 90 degrees at beat 1 = 0.5 s
    Sky s; s.t0 = 100; s.radiusM = 60000;
    Plane p; p.icao = 1; p.t0 = 100; p.x = 10000; p.y = 0; p.z = 3000; p.altFt = 9842; p.callsign = "EAST1";
    s.planes.push_back (p);
    Generator g; EventQueue q; NoteLedger led;
    GenParams gp; gp.mode = kGSweep; gp.sweepBeats = 4;
    MapParams mp;
    int64_t hitAt = -1;
    for (int b = 0; b < 100; ++b)
    {
        Clock c; c.s0 = b * 512; c.n = 512; c.sr = 48000; c.bpm = 120; c.beat0 = c.s0 / 48000.0 * 2.0; c.data0 = 100 + c.s0 / 48000.0;
        g.process (s, gp, mp, c, q, led);
        q.forEach ([&] (Ev& e) { if ((e.status & 0xF0) == 0x90 && hitAt < 0) hitAt = e.t; });
    }
    CHECK (hitAt >= 23999 && hitAt <= 24001, "sweep hit at sample %lld (want 24000)", (long long) hitAt);

    // follow is polyphonic even when all aircraft fly at one height: a note each, or in MPE a channel each
    for (int mpe = 0; mpe < 2; ++mpe)
    {
        Sky one = makeSky (8, 3);
        for (auto& pl : one.planes) pl.altFt = 2000;
        Generator gen; EventQueue qq; NoteLedger ll8;
        GenParams G; G.mode = kGFollow; G.poly = 8;
        MapParams M; M.chanMode = mpe ? kChMpe : kChFixed;
        Clock c; c.n = 256; c.data0 = 5000;
        gen.process (one, G, M, c, qq, ll8);
        std::set<int> notes, chans; int ons = 0;
        qq.forEach ([&] (Ev& e) { if ((e.status & 0xF0) == 0x90) { ++ons; notes.insert (e.d1); chans.insert (e.status & 15); } });
        CHECK (ons == 8 && (mpe ? chans.size() == 8 && notes.size() == 1 : chans.size() == 1 && notes.size() == 8),
               "follow, 8 aircraft at one height: %d notes on, %d different, %d channels", ons, (int) notes.size(), (int) chans.size());
    }

    // every mode, random skies, long runs: notes balanced through the emitter, nothing hangs, all in range
    for (int mode = 0; mode < kNumGenModes; ++mode)
        for (int seed = 1; seed <= 4; ++seed)
        {
            Sky sk = makeSky (5 + seed * 9, (unsigned) seed);
            Generator gen; EventQueue qq; Emitter em; Balance bal;
            GenParams G; G.mode = mode; G.rate = seed % 6; G.sweepBeats = 2; G.poly = 8; G.prob = seed == 2 ? 0.5 : 1.0;
            G.levelFt = 500; G.ringKm = 2;
            MapParams M; M.chanMode = seed % 5; M.scale = seed % kNumScales; M.low = 30; M.high = 96;
            int64_t s0 = 0;
            for (int b = 0; b < 4000; ++b)
            {
                Clock c; c.s0 = s0; c.n = 256; c.sr = 44100; c.bpm = 140; c.beat0 = s0 / 44100.0 * 140 / 60; c.data0 = 5000 + s0 / 44100.0;
                gen.process (sk, G, M, c, qq, em.led);
                qq.popUntil (s0 + 256, [&] (const Ev& e) { em.emit (e, (int) (e.t - s0), bal); });
                s0 += 256;
            }
            // stop: release follow voices and drain the queue
            Clock c; c.s0 = s0; c.n = 256; c.sr = 44100; c.bpm = 140;
            gen.releaseFollow (c, qq, em.led);
            qq.popUntil (INT64_MAX, [&] (const Ev& e) { em.emit (e, 0, bal); });
            CHECK (bal.ons > 0, "mode %s seed %d produced no notes", genModeName (mode), seed);
            CHECK (bal.bad == 0 && bal.hanging() == 0, "mode %s seed %d: bad %d hanging %d", genModeName (mode), seed, bal.bad, bal.hanging());
        }
}

static void lotse()
{
    std::mt19937 rng (11);
    for (int variant = 0; variant < 8; ++variant)
    {
        Sky sk = makeSky (12 + variant * 5, 100u + (unsigned) variant);
        Lotse L; EventQueue q; Emitter em; Balance bal;
        LotseParams P; P.focus = variant % kNumFocus; P.harmony = variant % 5; P.arp = variant % 3 == 1; P.ratchet = (variant % 2) * 0.8;
        P.echo = variant % 4 ? 0.6 : 0; P.echoScale = 0.01; P.echoMax = 4; P.lenAmt = variant == 5 ? 0.6 : 0; P.gate = variant == 6 ? 0.7 : 0;
        P.thru = variant != 7;
        P.events = variant % 2 ? 1.0 : 0.0; P.stumbleMs = variant == 3 ? 40 : 0; P.offBeats = variant == 4 || variant == 7 ? 0.5 : 0;
        P.degrade = variant == 2 ? 0.3 : 0; P.bounce = 0.85;
        MapParams M; M.scale = variant % kNumScales;
        GenParams G;
        int64_t s0 = 0;
        std::array<bool, 128> held {};
        int ins = 0;
        for (int b = 0; b < 3000; ++b)
        {
            std::vector<InEv> in;
            for (int k = 0; k < 2; ++k)
            {
                const int note = 36 + (int) (rng() % 60);
                const int off = (int) (rng() % 256);
                if (rng() % 9 == 0)
                {
                    if (! held[(size_t) note]) { in.push_back ({ off, 0x90, (uint8_t) note, (uint8_t) (1 + rng() % 126) }); held[(size_t) note] = true; ++ins; }
                    else { in.push_back ({ off, 0x80, (uint8_t) note, 0 }); held[(size_t) note] = false; }
                }
            }
            std::sort (in.begin(), in.end(), [] (auto& a, auto& b) { return a.offset < b.offset; });
            Clock c; c.s0 = s0; c.n = 256; c.sr = 48000; c.bpm = 110; c.beat0 = s0 / 48000.0 * 110 / 60; c.data0 = 5000 + s0 / 48000.0;
            L.process (sk, P, M, G, c, in.begin(), in.end(), q);
            q.popUntil (s0 + 256, [&] (const Ev& e) { em.emit (e, (int) (e.t - s0), bal); });
            s0 += 256;
        }
        // release what is held, flush, drain
        std::vector<InEv> in;
        for (int n = 0; n < 128; ++n) if (held[(size_t) n]) in.push_back ({ 0, 0x80, (uint8_t) n, 0 });
        Clock c; c.s0 = s0; c.n = 256; c.sr = 48000; c.bpm = 110; c.beat0 = s0 / 48000.0 * 110 / 60; c.data0 = 5000;
        L.process (sk, P, M, G, c, in.begin(), in.end(), q);
        L.flush (s0, q);
        q.popUntil (INT64_MAX, [&] (const Ev& e) { em.emit (e, 0, bal); });
        CHECK (ins > 100, "variant %d: %d inputs", variant, ins);
        CHECK (bal.ons > 0, "variant %d: no output", variant);
        CHECK (bal.bad == 0 && bal.hanging() == 0, "lotse variant %d: bad %d hanging %d (ons %d offs %d)", variant, bal.bad, bal.hanging(), bal.ons, bal.offs);
    }
}

static void emitter()
{
    Emitter em; Balance bal;
    // the same note from two sources overlapping: on, on, off, off -> on, off+on, (held), off
    Ev on { 0, 0x90, 60, 100 }, off { 0, 0x80, 60, 0 };
    em.emit (on, 0, bal); em.emit (on, 1, bal); em.emit (off, 2, bal);
    CHECK (bal.hanging() == 1, "still sounding after one of two offs");
    em.emit (off, 3, bal);
    CHECK (bal.hanging() == 0 && bal.bad == 0, "overlap resolved");
    em.emit (off, 4, bal);   // a stray off is swallowed
    CHECK (bal.bad == 0, "stray off swallowed");
    em.emit (on, 5, bal);
    em.panic (6, bal);
    CHECK (bal.hanging() == 0, "panic releases");
}

static void lanes()
{
    Sky sk = makeSky (20, 5);
    Lanes ln; EventQueue q;
    int ccs = 0;
    for (int b = 0; b < 200; ++b)
    {
        Clock c; c.s0 = b * 512; c.n = 512; c.sr = 48000; c.data0 = 5000 + b * 512 / 48000.0;
        ln.process (sk, c, b * 1.0, q);
    }
    q.popUntil (INT64_MAX, [&] (const Ev& e) { if ((e.status & 0xF0) == 0xB0) { ++ccs; CHECK (e.d2 <= 127 && e.d1 <= 127, "cc range"); } });
    CHECK (ccs > 4, "lanes sent %d CCs", ccs);
    for (int s = 0; s < kNumLaneSrc; ++s)
    {
        const double v = Lanes::measure (s, sk, 5000, 123);
        CHECK (v >= 0 && v <= 1, "lane source %s = %f", laneSrcName (s), v);
    }
}

// runs the generator over a sky; returns the note-on times; checks the balance
static std::vector<int64_t> runLanes (const Sky& sk, const GenParams& G, const MapParams& M, int blocks, int& bad, int& hanging, bool jump = false)
{
    Generator gen; EventQueue qq; Emitter em; Balance bal;
    std::vector<int64_t> ons;
    int64_t s0 = 0; double beat = 0;
    for (int b = 0; b < blocks; ++b)
    {
        if (jump && b == blocks / 2) beat = 1.0;   // the host loops back
        Clock c; c.s0 = s0; c.n = 256; c.sr = 48000; c.bpm = 120; c.beat0 = beat; c.data0 = 5000 + s0 / 48000.0;
        gen.process (sk, G, M, c, qq, em.led);
        qq.popUntil (s0 + 256, [&] (const Ev& e) { if ((e.status & 0xF0) == 0x90 && e.d2 > 0) ons.push_back (e.t); em.emit (e, (int) (e.t - s0), bal); });
        s0 += 256; beat += 256 / 48000.0 * 2.0;
    }
    qq.popUntil (INT64_MAX, [&] (const Ev& e) { em.emit (e, 0, bal); });
    bad = bal.bad; hanging = bal.hanging();
    return ons;
}

static void rhythm()
{
    // euclid
    int k38 = 0, k516 = 0;
    for (int i = 0; i < 8; ++i) k38 += euclid (3, 8, i);
    for (int i = 0; i < 16; ++i) k516 += euclid (5, 16, i, 3);
    CHECK (k38 == 3 && k516 == 5, "euclid hit counts %d %d", k38, k516);
    CHECK (euclid (3, 8, 0) && ! euclid (3, 8, 1) && ! euclid (0, 8, 0) && euclid (9, 8, 4), "euclid pattern");
    // event types
    std::array<SubHit, 48> o {};
    const double sr = 48000, spb = 24000, step = 6000;
    CHECK (expandEvent (kEvSingle, step, spb, sr, 0.9, 0.5, o) == 1, "single is one hit");
    for (int r = 2; r <= 5; ++r)
    {
        const int n = expandEvent (kEvRoll2 + r - 2, step, spb, sr, 0.9, 0.5, o);
        CHECK (n == r && std::abs (o[(size_t) n - 1].dt - step * (r - 1) / r) < 1e-6, "roll %d: %d hits", r, n);
    }
    { const int n = expandEvent (kEvDelay32, step, spb, sr, 0.9, 0.5, o); CHECK (n == 2 && o[1].dt == spb / 8 && o[1].vel == 0.5f, "1/32 delay: an eighth of a beat, half velocity"); }
    { const int n = expandEvent (kEvRetrig, step, spb, sr, 0.9, 0.0, o); CHECK (n == 6 && std::abs (o[1].dt - 0.02 * sr) < 1e-6, "retrigger at 20 ms: %d hits", n); }
    {
        const int n = expandEvent (kEvConstrict, step, spb, sr, 0.9, 0.5, o);
        bool shrinking = n > 10;
        for (int i = 2; i < n; ++i) shrinking &= (o[(size_t) i].dt - o[(size_t) i - 1].dt) < (o[(size_t) i - 1].dt - o[(size_t) i - 2].dt) + 1e-9;
        CHECK (shrinking && (o[(size_t) n - 1].dt - o[(size_t) n - 2].dt) < 0.0025 * sr, "constriction accelerates toward audio rate");
    }
    {
        const int n = expandEvent (kEvBounce, step, spb, sr, 0.9, 0.5, o);
        const double r1 = (o[2].dt - o[1].dt) / (o[1].dt - o[0].dt), r2 = (o[5].dt - o[4].dt) / (o[4].dt - o[3].dt);
        CHECK (n > 8 && std::abs (r1 - 0.9) < 1e-9 && std::abs (r2 - 0.9) < 1e-9 && o[(size_t) n - 1].vel < o[0].vel, "bouncing ball x0.9 (%d hits)", n);
    }
    for (int e = 0; e < kNumEventTypes; ++e)
    {
        const int n = expandEvent (e, step, spb, sr, 0.97, 1.0, o);
        bool ok = n >= 1 && n <= 48 && o[0].dt == 0;
        for (int i = 1; i < n; ++i) ok &= o[(size_t) i].dt > o[(size_t) i - 1].dt && o[(size_t) i].vel > 0 && o[(size_t) i].vel <= 1;
        CHECK (ok, "event %s well formed (%d hits)", eventTypeName (e), n);
    }
    // the sky picks event types: holding aircraft roll, landing ones bounce
    { Plane p; p.phase = kHolding; auto w = eventWeights (p); CHECK (w[kEvRoll3] + w[kEvRoll4] > w[kEvBounce] + w[kEvConstrict], "holding rolls"); }
    { Plane p; p.phase = kLanding; auto w = eventWeights (p); CHECK (w[kEvBounce] > 1.5 && chooseEvent (w, 0.0, 0.5, 0.99) == kEvSingle, "landing bounces; amount 0 = single"); }
    // step positions: monotone, 0..1; swing lengthens the even steps; spiral + accelerates
    {
        RhythmParams R; std::array<float, kSteps> rate; rate.fill (1); std::array<double, kSteps + 1> pos {};
        stepPositions (R, rate, pos);
        CHECK (std::abs (pos[4] - 0.25) < 1e-9 && pos[kSteps] == 1.0, "straight steps are even");
        R.swing = 0.5; stepPositions (R, rate, pos);
        CHECK (pos[1] - pos[0] > pos[2] - pos[1] && std::abs (pos[2] - 0.125) < 1e-9, "swing keeps pairs, lengthens the first");
        R.swing = 0; R.spiral = 1; stepPositions (R, rate, pos);
        CHECK (pos[1] - pos[0] > 3.5 * (pos[16] - pos[15]), "spiral accelerates across the cycle");
        R.spiral = 0; R.microRate = 1; rate[3] = 1.6f; stepPositions (R, rate, pos);
        bool mono = true; for (int i = 0; i < kSteps; ++i) mono &= pos[(size_t) i + 1] > pos[(size_t) i];
        CHECK (mono && pos[4] - pos[3] > pos[3] - pos[2], "far aircraft play loose (Lazar rate table)");
    }
    // the sky matrix: an aircraft due east at 9842 ft lands in band 4 (6-10k), sector 5
    {
        Sky s; s.t0 = 100; s.radiusM = 60000;
        Plane p; p.icao = 7; p.t0 = 100; p.x = 10000; p.y = 0; p.z = 3000; p.altFt = 9842; p.squawk = 1234; s.planes.push_back (p);
        SkyMatrix m; m.build (s, 100, 60000, 1);
        CHECK (bandOf (p) == 3 && m.prob[3][4] > 0.5f && m.prob[3][5] == 0 && m.plane[3][4] == 0 && m.count[3] == 1, "sky matrix cell %.2f", m.prob[3][4]);
        CHECK (m.table[0] == 1234 % 8 && m.table[1] == -1, "repeat table from squawks");
    }
    // Farkmell grid timing: lane 1 grid, length 4, div 4 at 120 bpm: a hit every beat, exactly on the sample
    Sky sk = makeSky (20, 9);
    {
        GenParams G; G.mode = kGLanes; G.rhythm.mode.fill (kLmOff); G.rhythm.mode[0] = kLmGrid; G.rhythm.len[0] = 4; G.rhythm.events = 0;
        MapParams M; int bad = 0, hang = 0;
        const auto ons = runLanes (sk, G, M, 1875, bad, hang);   // 10 s = 20 beats
        bool exact = ons.size() == 20;
        for (size_t i = 0; i < ons.size(); ++i) { exact &= ons[i] == (int64_t) i * 24000; if (ons[i] != (int64_t) i * 24000) std::printf ("  grid hit %d at %lld\n", (int) i, (long long) ons[i]); }
        CHECK (exact && bad == 0 && hang == 0, "grid len 4: %d hits, first %lld, second %lld", (int) ons.size(), ons.empty() ? -1LL : (long long) ons[0], ons.size() > 1 ? (long long) ons[1] : -1LL);
        G.rhythm.warp = 1.5;   // period 6
        const auto o2 = runLanes (sk, G, M, 1875, bad, hang);
        CHECK (o2.size() == 14 && o2[1] == 36000, "warp 1.5 -> every 6 steps (%d)", (int) o2.size());
        G.rhythm.mode[0] = kLmEuclid; G.rhythm.len[0] = 8;   // k = aircraft in band 1 (ground) capped at 8
        const auto o3 = runLanes (sk, G, M, 1875, bad, hang);
        CHECK (bad == 0 && hang == 0, "euclid lane balanced (%d hits)", (int) o3.size());
    }
    // everything at once, every lane mode, transport jumping back: balanced, nothing hangs, enough notes
    for (int v = 0; v < 6; ++v)
    {
        GenParams G; G.mode = kGLanes;
        auto& R = G.rhythm;
        for (int l = 0; l < kLanes; ++l) R.mode[(size_t) l] = (l + v) % kNumLaneModes;
        R.events = 1; R.restart = v % 2 ? 5 : 0; R.every = 2; R.everyOp = v % kNumEveryOps; R.offBeats = v % 3 ? 0.5 : 0;
        R.stumbleMs = v == 2 ? 30 : 0; R.spiral = v == 3 ? 0.7 : (v == 4 ? -0.8 : 0); R.swing = v == 1 ? 0.6 : 0; R.microRate = v == 5 ? 1 : 0;
        R.degrade = v == 4 ? 0.3 : 0; R.drums = v % 2 == 0; R.div = 2 + v; R.divUp = 1 + v % 2; R.warp = 0.5 + 0.3 * v; R.density = 1.5;
        MapParams M; M.chanMode = v % 5; int bad = 0, hang = 0;
        const auto ons = runLanes (sk, G, M, 3000, bad, hang, v % 2 == 1);
        CHECK (ons.size() > 100 && bad == 0 && hang == 0, "lanes variant %d: %d notes, bad %d hanging %d", v, (int) ons.size(), bad, hang);
    }
    // the gravitational particle: moves, stays in its box, bounces
    {
        Lanes ln; ln.src = { kLnParticleX, kLnParticleY, kLnOff, kLnOff }; EventQueue q;
        double lo = 1, hi = 0; bool inBox = true;
        for (int b = 0; b < 2000; ++b)
        {
            Clock c; c.s0 = b * 512; c.n = 512; c.sr = 48000; c.data0 = 5000 + b * 512 / 48000.0;
            ln.process (sk, c, 0, q);
            inBox &= ln.px >= 0 && ln.px <= 1 && ln.py >= 0 && ln.py <= 1;
            lo = std::min (lo, ln.px); hi = std::max (hi, ln.px);
        }
        int ccs = 0; q.popUntil (INT64_MAX, [&] (const Ev& e) { ccs += (e.status & 0xF0) == 0xB0; });
        CHECK (inBox && hi - lo > 0.3 && ccs > 50, "particle range %.2f..%.2f, %d CCs", lo, hi, ccs);
    }
}

static void doppler()
{
    Mapper m; MapParams P; P.doppler = 1.0;
    m.P = P;
    Plane::At a {}; a.radial = -100;   // approaching at 100 m/s: f' = f * 343 / 243 -> +597 cents
    const double c = m.dopplerCents (a);
    CHECK (std::abs (c - 1200 * std::log2 (343.0 / 243.0)) < 0.01, "doppler cents %.2f", c);
    a.radial = 100;
    CHECK (m.dopplerCents (a) < 0, "receding is flat");
}


// the phase tools (K-Devices DRIV / ESQ / MOOR, Mark Fell's Multistability), each read from the sky
static void phaseTools()
{
    RhythmParams R; std::array<float, kSteps> rate; rate.fill (1); std::array<double, kSteps + 1> pos {};
    CHECK (std::abs (warpPhase (1.0, 0.9, 0.3) - 1.0) < 1e-12 && std::abs (warpPhase (0.0, 0.9, 0.3)) < 1e-12, "warped phase keeps the cycle's ends");
    // warp 0.6 centred mid-cycle: steps bunch in the middle, spread at the ends, still in order, still one cycle
    R.pdWarp = 0.6; stepPositions (R, rate, pos, 0.5, 1, nullptr);
    bool mono = true; for (int i = 0; i < kSteps; ++i) mono &= pos[(size_t) i + 1] > pos[(size_t) i];
    CHECK (mono && pos[0] == 0 && std::abs (pos[kSteps] - 1) < 1e-12 && (pos[9] - pos[8]) < 0.5 * (pos[1] - pos[0]),
           "warp rushes at its centre: middle step %.4f, first %.4f", pos[9] - pos[8], pos[1] - pos[0]);
    // the centre follows the aircraft: centred at the start instead, the first steps are the short ones
    stepPositions (R, rate, pos, 0.0, 1, nullptr);
    CHECK ((pos[1] - pos[0]) < 0.5 * (pos[9] - pos[8]), "warp centred on north rushes at the cycle's start");
    R.pdWarp = -0.6; stepPositions (R, rate, pos, 0.5, 1, nullptr);
    CHECK ((pos[9] - pos[8]) > 2 * (pos[1] - pos[0]), "negative warp drags at its centre");
    // squeeze 2 in a full sky: everything in the first half; in an empty sky nothing changes
    R.pdWarp = 0; R.squeeze = 2; stepPositions (R, rate, pos, 0, 1, nullptr);
    CHECK (std::abs (pos[kSteps] - 0.5) < 1e-12 && std::abs (pos[8] - 0.25) < 1e-12, "squeeze x2 in a crowded sky: steps end at %.3f", pos[kSteps]);
    stepPositions (R, rate, pos, 0, 0, nullptr);
    CHECK (std::abs (pos[kSteps] - 1) < 1e-12, "squeeze does nothing in an empty sky");
    // durations: one step 400 %, the rest 100 %: four times as long, and the cycle still sums to one (Length Lock)
    R.squeeze = 1; R.durs = 1; std::array<int, kSteps> d; d.fill (3); d[2] = 6;
    stepPositions (R, rate, pos, 0, 1, &d);
    CHECK (std::abs ((pos[3] - pos[2]) / (pos[2] - pos[1]) - 4) < 1e-9 && std::abs (pos[kSteps] - 1) < 1e-12, "durations 400 %% with the length locked");
    // the sky's side: the same traffic gives the same durations; the warp centre is the nearest aircraft's bearing
    Sky sk = makeSky (20, 9);
    SkyMatrix a, b; a.build (sk, 5000, 60000, 1); b.build (sk, 5003, 60000, 1);
    bool same = true; for (int i = 0; i < kSteps; ++i) same &= a.dur[(size_t) i] == b.dur[(size_t) i];
    int spread = 0; for (int i = 1; i < kSteps; ++i) spread += a.dur[(size_t) i] != a.dur[0];
    const double nb = geo::wrap360 (sk.planes.front().at (5000).bearing) / 360.0;
    CHECK (same && spread > 4 && std::abs (a.warpAt - nb) < 1e-12 && a.crowd > 0 && a.crowd < 1,
           "durations from the aircraft (%d differ), warp at %.3f, crowd %.2f", spread, a.warpAt, a.crowd);
    Sky other = sk; std::swap (other.planes[0], other.planes[5]);
    SkyMatrix c; c.build (other, 5000, 60000, 1);
    CHECK (c.dur[0] == a.dur[5] && c.dur[5] == a.dur[0], "a step's duration belongs to its aircraft");
    // the lanes engine with all three: in time, balanced, nothing hangs; squeezed, the end of each cycle is silent
    GenParams G; G.mode = kGLanes; auto& RR = G.rhythm;
    RR.mode.fill (kLmOff); RR.mode[0] = kLmGrid; RR.len[0] = 1; RR.events = 0;
    RR.pdWarp = 0.7; RR.durs = 1; RR.squeeze = 4;
    MapParams M; int bad = 0, hang = 0;
    const auto ons = runLanes (sk, G, M, 3000, bad, hang);
    SkyMatrix m; m.build (sk, 5000, 60000, 1);
    stepPositions (RR, m, pos);
    const double cyc = 4 * 24000.0;   // 16 steps of a sixteenth at 120 bpm
    int late = 0; for (auto t : ons) late += std::fmod ((double) t, cyc) > pos[kSteps] * cyc + 2400;   // planes move: a little slack
    CHECK (ons.size() == 128 && bad == 0 && hang == 0 && late == 0 && pos[kSteps] < 0.9,
           "phase tools in the lanes: %d notes, %d after the squeezed end %.2f, bad %d hanging %d", (int) ons.size(), late, pos[kSteps], bad, hang);
    G.rhythm.mode.fill (kLmProb); G.rhythm.events = 1; G.rhythm.pdWarp = -0.9; G.rhythm.squeeze = 2.5;
    runLanes (sk, G, M, 3000, bad, hang, true);
    CHECK (bad == 0 && hang == 0, "phase tools, every lane, host looping: balanced");
}

// memory (TATAT's Liv-Mem): one note per beat, a different note every beat for 32 beats, 1-bar loop
struct MemRun { std::vector<std::pair<double, int>> out; int bad = 0, hang = 0, renewals = 0; };
template <typename Amt, typename Key>
static MemRun runMemory (int blocks, Amt amount, Key key)
{
    Memory mem; mem.reset(); EventQueue q; Emitter em; Balance bal; MemRun r;
    const double bpb = 256 / 48000.0 * 2.0;
    for (int b = 0; b < blocks; ++b)
    {
        Clock c; c.s0 = (int64_t) b * 256; c.n = 256; c.sr = 48000; c.bpm = 120; c.beat0 = b * bpb;
        const double b0 = c.beat0, b1 = c.beatAt (c.s0 + 256);
        for (int64_t k = (int64_t) std::ceil (b0 - 1e-9); (double) k < b1; ++k)
        {
            const uint8_t note = (uint8_t) (40 + (k % 32));
            q.push ({ c.sampleAtBeat ((double) k), 0x90, note, 100 });
            q.push ({ c.sampleAtBeat ((double) k + 0.25), 0x80, note, 0 });
        }
        const double a = amount (b);
        const uint32_t ky = key (b);
        mem.begin (b0, b1, a, 1, true, ky, [&] (double x) { return c.sampleAtBeat (x); }, q);
        q.popUntil (c.s0 + 256, [&] (const Ev& e) {
            if (! mem.pass (e, c.beatAt (e.t), a, ky)) return;
            if ((e.status & 0xF0) == 0x90 && e.d2 > 0) r.out.push_back ({ c.beatAt (e.t), e.d1 });
            em.emit (e, 0, bal);
        });
    }
    q.popUntil (INT64_MAX, [&] (const Ev& e) { em.emit (e, 0, bal); });
    r.bad = bal.bad; r.hang = bal.hanging(); r.renewals = mem.renewals.load();
    return r;
}
static void memory()
{
    const int W = 375;   // blocks per bar (4 beats at 120 bpm, 256-sample blocks at 48 kHz)
    // memory 0: everything live
    { auto r = runMemory (6 * W, [] (int) { return 0.0; }, [] (int) { return 1u; });
      CHECK (r.out.size() == 24 && r.bad == 0 && r.hang == 0, "memory 0 lets everything through (%d)", (int) r.out.size()); }
    // record bars 0-2, then 100 %: bar 2's notes (48..51) loop exactly, no live notes, balanced
    auto notesIn = [] (const MemRun& r, int bar) { std::vector<int> v; for (auto& o : r.out) if (o.first >= bar * 4 - 1e-6 && o.first < bar * 4 + 4 - 1e-6) v.push_back (o.second); return v; };
    {
        auto r = runMemory (8 * W, [&] (int b) { return b < 3 * W ? 0.0 : 1.0; }, [] (int) { return 1u; });
        const std::vector<int> want { 48, 49, 50, 51 };
        bool loops = true; for (int bar = 3; bar < 8; ++bar) loops &= notesIn (r, bar) == want;
        bool onBeat = true; for (auto& o : r.out) onBeat &= std::abs (o.first - std::round (o.first)) < 1e-3;
        CHECK (loops && onBeat && r.bad == 0 && r.hang == 0, "memory 100 %% loops the last whole bar (bar 5: %d notes, first %d)",
               (int) notesIn (r, 5).size(), notesIn (r, 5).empty() ? -1 : notesIn (r, 5)[0]);
    }
    // the sky renews it: a new nearest aircraft in bar 6 -> bar 7 (68..71) is recorded live, then loops from bar 8
    {
        auto r = runMemory (11 * W, [&] (int b) { return b < 3 * W ? 0.0 : 1.0; }, [&] (int b) { return b < 6 * W + 10 ? 1u : 2u; });
        const std::vector<int> old { 48, 49, 50, 51 }, fresh { 68, 69, 70, 71 };
        CHECK (r.renewals == 1 && notesIn (r, 5) == old && notesIn (r, 7) == fresh && notesIn (r, 8) == fresh && notesIn (r, 10) == fresh
               && r.bad == 0 && r.hang == 0, "memory renews when the nearest aircraft changes (%d renewals)", r.renewals);
    }
    // half and half, for a while: live and loop mixed, nothing hangs
    {
        auto r = runMemory (20 * W, [&] (int b) { return b < 2 * W ? 0.0 : 0.5; }, [&] (int b) { return 1u + (uint32_t) (b / (5 * W)); });
        int live = 0, loop = 0; for (auto& o : r.out) if (o.first >= 8) (o.second >= 44 && o.second <= 47 ? loop : live) += 1;
        CHECK (live > 5 && r.bad == 0 && r.hang == 0, "memory 50 %%: %d live, %d from loops, balanced", live, loop);
    }
}
int main()
{
    const auto t0 = std::chrono::steady_clock::now();
    geodesy(); kalman(); phases(); learning(); scales(); generator(); lotse(); emitter(); lanes(); rhythm(); phaseTools(); memory(); doppler();
    const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("CoreCheck: %d checks, %d failed (%.1f s)\n", checks, fails, s);
    return fails ? 1 : 0;
}
