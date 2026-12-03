// CoreCheck: the parts that decide what is played, without JUCE. Geodesy against known values, the Kalman filters
// on noisy simulated flights, the phase model on a whole flight profile, the flow learner and the Markov model,
// scales, the generator's timing, Lotse's chain, and the emitter's note bookkeeping under random abuse.
#include "flight/Sky.h"
#include "midi/Lanes.h"
#include <chrono>
#include <cstdio>
#include <random>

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

int main()
{
    const auto t0 = std::chrono::steady_clock::now();
    geodesy(); kalman(); phases(); learning(); scales(); generator(); lotse(); emitter(); lanes(); doppler();
    const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("CoreCheck: %d checks, %d failed (%.1f s)\n", checks, fails, s);
    return fails ? 1 : 0;
}
