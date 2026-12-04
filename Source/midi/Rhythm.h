// Rhythm: the "lanes" mode and the event types, after three sources.
//
// Mesker, "Analysis and Recreation of Key Features in Selected Autechre Tracks from 1998-2005" (MA thesis, Macquarie
// University, 2007), chapter 5:
//   * x3-perc-gen: a probability per voice per step (0..10). Here the sky IS that multislider: 8 lanes are 8 altitude
//     bands, 16 steps are 16 bearing sectors (north first), and each cell's probability grows with the aircraft in it.
//   * x3-geneventtype: each hit is an event TYPE drawn from a distribution: single, 2-5 note rolls, a variable-speed
//     retrigger (V-Proc's 20-80 ms process map), a 1/32-bar delay (Pro Radii's half-velocity echo), a linear
//     time-grain constriction (Gantz Graf: ~3/s squeezed toward audio rate) and a recursive division (the bouncing
//     ball: 500 ms x 0.9 x 0.9 ...). The sky picks the distribution: climbing aircraft constrict, descending ones
//     bounce, holding ones roll, anomalous ones do everything.
//   * pattern restarting (Booth on Confield: a second sequencer choosing which step the first plays from): every R
//     steps the pattern jumps to the step the sky points at (the nearest aircraft's sector).
//   * lookup tables that sway the playhead (swing) and the outward-spiralling tempo of Fold 4, Wrap 5 (spiral).
// Farkmell (the user's own M4L sequencer, after Mark Fell and Gabor Lazar):
//   * 8 lanes, each off / grid / table: grid fires when counter % (length x warp) == 0, so lanes of different lengths
//     drift against each other (Fell's Multistability); table = a 16-step table choosing which lane plays (here filled
//     from the 16 nearest aircraft's squawk codes); Div / Div^ = steps per beat; Stumble = random ms per step.
//   * a per-step rate table (Lazar): step durations follow the distances of the 16 nearest aircraft, so near traffic
//     plays tight and far traffic loose, always summing to the cycle so it stays in time with the host.
// K-Devices' OOG series (ESQ, MOOR, Twistor) and DRIV, which drive a sequence with a phase ramp and distort that phase
// the way a synth distorts an oscillator's; heard together with Mark Fell's Multistability (2010), whose pulses surge
// and slacken inside the bar (1-A, 2-B), cram into bursts and gaps (6-B) and loop uneven step lengths (3, 6-A):
//   * warp (DRIV's phase distortion): the playhead runs fast at one point of the cycle and slow opposite it, so the
//     steps bunch there; the point is the nearest aircraft's bearing (north = the cycle's start), so the surge moves
//     around the bar as it flies. Negative warp slows down at that point instead.
//   * squeeze (ESQ's Compress: phase x k, clipped at 1): all 16 steps in the first 1/k of the cycle, then silence;
//     k goes as far as the knob in a crowded sky (aircraft within 20 km), and stays near 1 in an empty one.
//   * durations (MOOR's and Twistor's per-step durations of 25..400 %, with Length Lock so they always sum to the
//     cycle): each step's duration is picked by the identity of the n-th nearest aircraft, so the uneven cycle repeats
//     while the same aircraft are nearest and changes when the traffic does.
// Kindohm (Mike Hodnick, TidalCycles): euclid lanes (k hits over n, k from the aircraft in that band),
// every N cycles: rev / fast 2 / iter 4 / shuffle, degradeBy, and off (a shifted, transposed copy).
#pragma once
#include "../flight/Sky.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace ll
{
enum EventType { kEvSingle, kEvRoll2, kEvRoll3, kEvRoll4, kEvRoll5, kEvRetrig, kEvDelay32, kEvConstrict, kEvBounce, kNumEventTypes };
inline const char* eventTypeName (int e)
{
    static const char* n[] = { "single", "roll 2", "roll 3", "roll 4", "roll 5", "retrigger", "1/32 delay", "constrict", "bounce" };
    return n[std::clamp (e, 0, kNumEventTypes - 1)];
}
inline const char* eventTypeGlyph (int e) { static const char* n[] = { "1", "x2", "x3", "x4", "x5", "rt", "d", "<", "b" }; return n[std::clamp (e, 0, kNumEventTypes - 1)]; }

enum LaneMode { kLmOff, kLmGrid, kLmTable, kLmProb, kLmEuclid, kNumLaneModes };
inline const char* laneModeName (int m) { static const char* n[] = { "off", "grid", "table", "sky", "euclid" }; return n[std::clamp (m, 0, kNumLaneModes - 1)]; }

enum EveryOp { kEoRev, kEoFast, kEoIter, kEoShuffle, kNumEveryOps };
inline const char* everyOpName (int o) { static const char* n[] = { "rev", "fast 2", "iter 4", "shuffle" }; return n[std::clamp (o, 0, kNumEveryOps - 1)]; }

constexpr int kLanes = 8, kSteps = 16;
// the altitude bands, ground up: lane 1 is the apron, lane 8 the high cruise
inline int bandOf (const Plane& p)
{
    if (p.onGround || ! has (p.altFt)) return 0;
    static const double top[] = { 1000, 3000, 6000, 10000, 18000, 28000, 36000 };
    for (int i = 0; i < 7; ++i) if (p.altFt < top[i]) return i;
    return 7;
}
inline const char* bandName (int b) { static const char* n[] = { "< 1000 ft", "1-3k", "3-6k", "6-10k", "10-18k", "FL180-280", "FL280-360", "> FL360" }; return n[std::clamp (b, 0, 7)]; }
// General MIDI drums, low lanes low: kick, low tom, snare, clap, closed hat, open hat, rim click, cymbal
inline int drumNote (int lane) { static const int n[] = { 36, 45, 38, 39, 42, 46, 37, 49 }; return n[std::clamp (lane, 0, 7)]; }

// a cheap stateless hash in 0..1
inline double rhash (uint32_t a, uint32_t b)
{
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
    h ^= h >> 16; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
    return (h >> 8) / 16777216.0;
}

// Bjorklund / euclid: is step i (0..n-1) one of the k hits spread over n, rotated by rot
inline bool euclid (int k, int n, int i, int rot = 0)
{
    if (n <= 0 || k <= 0) return false;
    if (k >= n) return true;
    const int s = (((i + rot) % n) + n) % n;
    return ((s * k) % n) < k;   // the "bresenham" form: same set as Bjorklund up to rotation
}

struct RhythmParams
{
    std::array<int, kLanes> mode { kLmProb, kLmProb, kLmProb, kLmProb, kLmProb, kLmProb, kLmProb, kLmProb };
    std::array<int, kLanes> len { 3, 4, 5, 7, 8, 11, 13, 16 };
    double warp = 1;           // grid period = round(len x warp)
    int div = 4, divUp = 1;    // Farkmell: steps per beat = div / div^
    double stumbleMs = 0;      // random delay per step
    double swing = 0;          // 0..0.9: even steps longer, odd shorter
    double spiral = 0;         // -1..1: + accelerando across the cycle, - ritardando (Fold 4, Wrap 5)
    double microRate = 0;      // 0..1: step durations from the 16 nearest aircraft's distances (Lazar)
    int restart = 0;           // restart the pattern every N steps at the sky's step (0 = never)
    int every = 0;             // every N cycles apply everyOp (0 = never)
    int everyOp = kEoRev;
    double degrade = 0;        // 0..1 drop hits (Tidal degradeBy)
    double offBeats = 0;       // Tidal off: a copy this many beats later (0 = none)
    int offSemis = 12;
    double events = 0.5;       // 0 = every hit single, 1 = the sky's event-type distribution in full
    double bounce = 0.9;       // the bouncing ball's ratio
    bool drums = true;         // lanes play GM drums on channel 10 (else each lane plays its aircraft's mapped note)
    double density = 1;        // scales the sky's probabilities
    double pdWarp = 0;         // -0.9..0.9: phase distortion, centred on the nearest aircraft's bearing (K-Devices DRIV)
    double squeeze = 1;        // 1..4: the steps crammed into the first 1/k of the cycle, k scaled by the crowd (ESQ)
    double durs = 0;           // 0..1: per-step durations 25..400 % from the nearest aircraft's identities (MOOR)
};

// MOOR / Twistor duration values, as a fraction of a step
inline double durationOf (int i) { static const double d[] = { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 4.0 }; return d[std::clamp (i, 0, 6)]; }
inline const char* durationName (int i) { static const char* n[] = { "\u00bc", "\u00bd", "\u00be", "1", "1\u00bd", "2", "4" }; return n[std::clamp (i, 0, 6)]; }

// the sky as a probability matrix: [lane = altitude band][step = bearing sector]; plus which aircraft is in each cell
struct SkyMatrix
{
    std::array<std::array<float, kSteps>, kLanes> prob {};
    std::array<std::array<int, kSteps>, kLanes> plane {};    // nearest aircraft in the cell, -1 if none
    std::array<int, kLanes> count {};                         // aircraft per band
    std::array<int, kSteps> table {};                         // the repeat table: lane per step, -1 = rest
    std::array<float, kSteps> rate {};                        // Lazar: relative step weights from distances
    std::array<int, kSteps> dur {};                           // MOOR: duration index per step (durationOf), 3 = 100 %
    double warpAt = 0;                                        // the nearest aircraft's bearing, 0..1 of the cycle
    double crowd = 0;                                         // 0..1: aircraft within 20 km (1 - e^(-n/6))

    void build (const Sky& sky, double t, double radiusM, double density)
    {
        std::array<std::array<float, kSteps>, kLanes> w {};
        std::array<std::array<double, kSteps>, kLanes> best {};
        for (auto& r : plane) r.fill (-1);
        for (auto& r : best) r.fill (1e30);
        count.fill (0);
        for (int i = 0; i < (int) sky.planes.size(); ++i)
        {
            const auto& p = sky.planes[(size_t) i];
            const auto a = p.at (t);
            if (a.dist > radiusM) continue;
            const int b = bandOf (p), s = std::clamp ((int) std::floor (geo::wrap360 (a.bearing) / (360.0 / kSteps)), 0, kSteps - 1);
            w[(size_t) b][(size_t) s] += (float) (1.0 - 0.7 * a.dist / std::max (1.0, radiusM));
            ++count[(size_t) b];
            if (a.dist < best[(size_t) b][(size_t) s]) { best[(size_t) b][(size_t) s] = a.dist; plane[(size_t) b][(size_t) s] = i; }
        }
        for (int b = 0; b < kLanes; ++b)
            for (int s = 0; s < kSteps; ++s)
                prob[(size_t) b][(size_t) s] = (float) std::clamp ((1.0 - std::exp (-w[(size_t) b][(size_t) s] / 0.9)) * density, 0.0, 1.0);
        // planes are sorted nearest first (Engine): the 16 nearest fill the table and the rate table
        for (int s = 0; s < kSteps; ++s)
        {
            if (s < (int) sky.planes.size())
            {
                const auto& p = sky.planes[(size_t) s];
                const int sq = p.squawk > 0 ? p.squawk : (int) (p.icao & 0x7fff);
                table[(size_t) s] = (sq % 9) == 8 ? -1 : sq % 8;   // the eighth digit-class rests
                rate[(size_t) s] = (float) std::clamp (0.35 + 1.3 * p.at (t).dist / std::max (1.0, radiusM), 0.35, 1.65);
            }
            else { table[(size_t) s] = -1; rate[(size_t) s] = 1; }
            // the n-th nearest aircraft's identity picks the n-th step's duration (fixed for as long as it is n-th)
            dur[(size_t) s] = s < (int) sky.planes.size() ? (int) (rhash (sky.planes[(size_t) s].icao, 0xD0u) * 7.0) : 3;
        }
        int near = 0;
        for (const auto& p : sky.planes) near += p.at (t).dist < 20000;
        crowd = 1.0 - std::exp (-near / 6.0);
        warpAt = sky.planes.empty() ? 0.0 : geo::wrap360 (sky.planes.front().at (t).bearing) / 360.0;
    }
};

// the sky's event-type distribution for one aircraft
inline std::array<double, kNumEventTypes> eventWeights (const Plane& p)
{
    std::array<double, kNumEventTypes> w {};
    w[kEvSingle] = 1;
    switch (p.phase)
    {
        case kTakeoff:  w[kEvRetrig] += 0.8; w[kEvConstrict] += 0.9; break;
        case kClimb:    w[kEvConstrict] += 1.2; w[kEvRoll2] += 0.4; w[kEvRetrig] += 0.4; break;
        case kCruise:   w[kEvSingle] += 0.6; w[kEvDelay32] += 0.5; w[kEvRoll2] += 0.3; break;
        case kDescent:  w[kEvBounce] += 1.0; w[kEvDelay32] += 0.4; break;
        case kApproach: w[kEvBounce] += 1.2; w[kEvRoll2] += 0.3; w[kEvDelay32] += 0.3; break;
        case kLanding:  w[kEvBounce] += 1.6; break;
        case kHolding:  w[kEvRoll3] += 0.9; w[kEvRoll4] += 0.9; w[kEvRoll5] += 0.5; break;
        default:        w[kEvSingle] += 1.0; w[kEvDelay32] += 0.3; break;   // ground
    }
    if (std::abs (p.turnRate) > 1.5) w[kEvRoll3] += 0.6;
    const double an = std::clamp (p.anomaly / 3.0, 0.0, 1.0);
    w[kEvRoll5] += an * 0.6; w[kEvRetrig] += an * 0.6; w[kEvBounce] += an * 0.3;
    return w;
}
inline int chooseEvent (const std::array<double, kNumEventTypes>& w, double amount, double u1, double u2)
{
    if (u1 >= amount) return kEvSingle;
    double sum = 0; for (double x : w) sum += x;
    double acc = 0;
    for (int e = 0; e < kNumEventTypes; ++e) { acc += w[(size_t) e] / sum; if (u2 < acc) return e; }
    return kEvSingle;
}

// one event expanded into its sub-hits: offsets in samples from the hit, velocity scales
struct SubHit { double dt = 0; float vel = 1; };
inline int expandEvent (int type, double stepS, double beatS, double sr, double ratio, double u, std::array<SubHit, 48>& o)
{
    int n = 0;
    auto add = [&] (double dt, float v) { if (n < 48) o[(size_t) n++] = { dt, std::clamp (v, 0.05f, 1.0f) }; };
    switch (type)
    {
        case kEvRoll2: case kEvRoll3: case kEvRoll4: case kEvRoll5:
        {
            const int k = 2 + (type - kEvRoll2);
            for (int i = 0; i < k; ++i) add (stepS * i / k, 1.0f - 0.1f * (float) i);
            break;
        }
        case kEvRetrig:   // V-Proc: retrigger times from a 20-80 ms map, as many as fit the step (at least 2)
        {
            const double iv = (0.020 + 0.060 * u) * sr;
            const int k = std::clamp ((int) (stepS / iv), 2, 16);
            for (int i = 0; i < k; ++i) add (iv * i, 1.0f - 0.04f * (float) i);
            break;
        }
        case kEvDelay32:  // the hit, and an echo 1/32 bar (an eighth of a beat) later at half velocity
            add (0, 1); add (beatS / 8.0, 0.5f); break;
        case kEvConstrict:   // Gantz Graf: intervals shrink linearly from half a step toward 2 ms
        {
            const double i0 = std::max (stepS * 0.5, 0.004 * sr), i1 = 0.002 * sr;
            double t = 0;
            const int k = 24;
            for (int i = 0; i < k; ++i) { add (t, 1.0f - 0.4f * (float) i / k); t += i0 + (i1 - i0) * i / (k - 2); }
            break;
        }
        case kEvBounce:      // the bouncing ball: each interval the last x ratio, each hit a little quieter
        {
            const double r = std::clamp (ratio, 0.5, 0.97);
            double iv = std::max (stepS * 0.75, 0.01 * sr), t = 0; float v = 1;
            while (n < 40 && iv > 0.006 * sr) { add (t, v); t += iv; iv *= r; v *= 0.94f; }
            break;
        }
        default: add (0, 1); break;
    }
    return n;
}

// the playhead's phase under warp w centred at c: phi(0) = 0, phi(1) = 1, phi' = 1 + w cos 2pi(t - c), so for |w| < 1
// it only ever moves forward, fastest at c (w > 0) or slowest there (w < 0)
inline double warpPhase (double t, double w, double c)
{
    constexpr double tau = 6.283185307179586;
    return t + w * (std::sin (tau * (t - c)) + std::sin (tau * c)) / tau;
}
// the time at which the warped playhead reaches phase p (bisection: phi is monotone)
inline double warpTime (double p, double w, double c)
{
    double lo = 0, hi = 1;
    for (int i = 0; i < 40; ++i) { const double m = 0.5 * (lo + hi); (warpPhase (m, w, c) < p ? lo : hi) = m; }
    return 0.5 * (lo + hi);
}

// the cycle's step positions (0..1 of the cycle) from swing, spiral, the sky's rate table and durations, then the
// phase: squeezed into the first 1/k of the cycle, then warped. pos[kSteps] is where the last step ends (1 unless
// squeezed: the rest of the cycle is silence)
inline void stepPositions (const RhythmParams& r, const std::array<float, kSteps>& rate, std::array<double, kSteps + 1>& pos,
                           double warpAt = 0, double crowd = 1, const std::array<int, kSteps>* dur = nullptr)
{
    std::array<double, kSteps> w {};
    double sum = 0;
    const double da = std::clamp (r.durs, 0.0, 1.0);
    for (int i = 0; i < kSteps; ++i)
    {
        double x = std::pow (4.0, -std::clamp (r.spiral, -1.0, 1.0) * i / (kSteps - 1.0));
        const double sw = std::clamp (r.swing, 0.0, 0.9) * 0.5;
        x *= (i % 2 == 0) ? 1.0 + sw : 1.0 - sw;
        x *= 1.0 + std::clamp (r.microRate, 0.0, 1.0) * ((double) rate[(size_t) i] - 1.0);
        if (dur != nullptr && da > 0) x *= std::pow (durationOf ((*dur)[(size_t) i]), da);   // Length Lock: normalised below
        w[(size_t) i] = std::max (0.02, x); sum += w[(size_t) i];
    }
    pos[0] = 0;
    for (int i = 0; i < kSteps; ++i) pos[(size_t) i + 1] = pos[(size_t) i] + w[(size_t) i] / sum;
    pos[kSteps] = 1.0;
    // ESQ's Compress: the phase runs k times as fast and stops at the end
    const double k = 1.0 + (std::clamp (r.squeeze, 1.0, 4.0) - 1.0) * std::clamp (crowd, 0.0, 1.0);
    const double wp = std::clamp (r.pdWarp, -0.9, 0.9);
    for (int i = 0; i <= kSteps; ++i)
    {
        double t = pos[(size_t) i];
        if (wp != 0 && i > 0 && i < kSteps) t = warpTime (t, wp, warpAt);
        pos[(size_t) i] = t / k;
    }
}
inline void stepPositions (const RhythmParams& r, const SkyMatrix& m, std::array<double, kSteps + 1>& pos)
{
    stepPositions (r, m.rate, pos, m.warpAt, m.crowd, &m.dur);
}

// which pattern step plays at absolute step `counter` in cycle `cycle` (restart + every-N transforms)
inline int patternStep (const RhythmParams& r, int64_t counter, int64_t cycle, int restartStart, int64_t restartAt, uint32_t seed)
{
    int s = (int) (((counter % kSteps) + kSteps) % kSteps);
    if (r.restart > 0) s = (int) (((restartStart + (counter - restartAt)) % kSteps + kSteps) % kSteps);
    if (r.every > 0 && (cycle % r.every) == r.every - 1)
        switch (r.everyOp)
        {
            case kEoRev:     s = kSteps - 1 - s; break;
            case kEoFast:    s = (s * 2) % kSteps; break;
            case kEoIter:    s = (s + 4 * (int) ((cycle / r.every) % 4)) % kSteps; break;
            case kEoShuffle: { // a permutation of the 4 quarters, fixed per cycle
                const int q = s / 4, perm[4][4] = { { 2, 0, 3, 1 }, { 1, 3, 0, 2 }, { 3, 2, 1, 0 }, { 0, 2, 1, 3 } };
                s = perm[(seed + (uint32_t) cycle) % 4][q] * 4 + s % 4; break; }
            default: break;
        }
    return s;
}

// does lane `l` fire at absolute step `counter` (pattern step `ps`)?
inline bool laneFires (const RhythmParams& r, const SkyMatrix& m, int l, int64_t counter, int ps, int restartStart)
{
    switch (r.mode[(size_t) l])
    {
        case kLmGrid:   { const int per = std::max (1, (int) std::lround (r.len[(size_t) l] * r.warp)); return (counter % per) == 0; }
        case kLmTable:  return m.table[(size_t) ps] == l;
        case kLmProb:   return rhash ((uint32_t) counter, 0xA5u + (uint32_t) l) < m.prob[(size_t) l][(size_t) ps];
        case kLmEuclid: { const int n = std::clamp (r.len[(size_t) l], 1, kSteps); return euclid (std::min (m.count[(size_t) l], n), n, ps % n, restartStart); }
        default: return false;
    }
}
}
