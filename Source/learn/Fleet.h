// What Luftlinie learns from the sky, online, while it plays:
//  - flows: online k-means (K = 8) over [east, north, sin track, cos track, altitude] with per-cluster diagonal
//    variances. Converges onto the real structure of the airspace (approach streams, departure routes, airways);
//    each aircraft's Mahalanobis distance to its flow is its anomaly score.
//  - harmony: a decaying histogram of traffic direction in 12 sectors of 30 degrees; sectors become pitch classes
//    around the circle of fifths, so the dominant directions of traffic define the "traffic scale".
//  - sequence: a variable-order (0..2) Markov model over flow ids, fed with each picture in radar-sweep order
//    (aircraft sorted by bearing), so it learns which flows follow which around the compass.
//  - rhythm: event times of take-offs and landings -> movements per hour and the mean interval.
// Everything decays (half-life about an hour) so it follows the day: runway changes, waves of arrivals.
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <random>
#include <string>
#include <vector>
#include <algorithm>

namespace ll
{
constexpr int kFlows = 8;
constexpr int kFlowDims = 5;

struct Flow
{
    std::array<double, kFlowDims> m {}, var {};
    double n = 0;                   // effective count (decaying)
    double lastWin = 0;
    double occupancy = 0;           // aircraft currently assigned
    int phaseVotes[8] {};
    bool alive = false;
};

struct Fleet
{
    std::array<Flow, kFlows> flows;
    std::array<double, 12> sector {};         // decaying direction histogram
    // Markov counts: order 0 [s], order 1 [a][s], order 2 [a][b][s]; symbol kFlows = "none"
    static constexpr int S = kFlows + 1;
    double c0[S] {}, c1[S][S] {}, c2[S][S][S] {};
    std::deque<double> takeoffs, landings;    // event times
    double observations = 0;
    uint64_t seed = 0x9e3779b97f4a7c15ull;

    static std::array<double, kFlowDims> feature (double x, double y, double trackDeg, double altFt)
    {
        const double tr = trackDeg * 3.14159265358979 / 180.0;
        return { x / 40000.0, y / 40000.0, std::sin (tr), std::cos (tr), altFt / 12000.0 };
    }

    double dist2 (const Flow& f, const std::array<double, kFlowDims>& v, bool mahal) const
    {
        double d = 0;
        for (int i = 0; i < kFlowDims; ++i)
        {
            const double e = v[(size_t) i] - f.m[(size_t) i];
            d += mahal ? e * e / std::max (0.004, f.var[(size_t) i]) : e * e;
        }
        return d;
    }

    // assign (and learn from) one aircraft observation; returns flow id, writes anomaly
    int observe (const std::array<double, kFlowDims>& v, int phase, double now, double& anomaly, bool learn = true)
    {
        int best = -1; double bd = 1e300;
        int deadSlot = -1;
        for (int k = 0; k < kFlows; ++k)
        {
            if (! flows[(size_t) k].alive) { if (deadSlot < 0) deadSlot = k; continue; }
            const double d = dist2 (flows[(size_t) k], v, false);
            if (d < bd) { bd = d; best = k; }
        }
        // grow: a new flow when nothing fits (squared distance > 0.6) and a slot is free
        if (learn && (best < 0 || (bd > 0.6 && deadSlot >= 0)))
        {
            const int k = deadSlot >= 0 ? deadSlot : best;
            auto& f = flows[(size_t) k];
            f = Flow();
            f.m = v; f.var.fill (0.05); f.n = 1; f.alive = true; f.lastWin = now;
            best = k; bd = 0;
        }
        if (best < 0) { anomaly = 0; return -1; }
        auto& f = flows[(size_t) best];
        anomaly = std::sqrt (dist2 (f, v, true) / kFlowDims);
        if (learn)
        {
            f.n = std::min (f.n + 1, 4000.0);
            const double a = std::max (0.002, 1.0 / f.n);
            for (int i = 0; i < kFlowDims; ++i)
            {
                const double e = v[(size_t) i] - f.m[(size_t) i];
                f.m[(size_t) i] += a * e;
                f.var[(size_t) i] += a * (e * e - f.var[(size_t) i]);
            }
            f.lastWin = now;
            if (phase >= 0 && phase < 8) f.phaseVotes[phase]++;
            observations += 1;
            // direction histogram
            const double tr = std::atan2 (v[2], v[3]) * 180.0 / 3.14159265358979;
            const int sec = ((int) std::floor ((tr < 0 ? tr + 360 : tr) / 30.0)) % 12;
            for (auto& s : sector) s *= 0.9995;
            sector[(size_t) sec] += 1;
        }
        return best;
    }

    // retire flows unused for 40 minutes (the airspace changed: runway change, re-routes)
    void prune (double now)
    {
        for (auto& f : flows)
            if (f.alive && now - f.lastWin > 2400) f.alive = false;
    }

    // feed one radar sweep (flow ids in bearing order) to the Markov model
    void learnSequence (const std::vector<int>& ids)
    {
        const double decay = 0.998;
        for (auto& v : c0) v *= decay;
        for (auto& r : c1) for (auto& v : r) v *= decay;
        for (auto& p : c2) for (auto& r : p) for (auto& v : r) v *= decay;
        int a = kFlows, b = kFlows;
        for (int id : ids)
        {
            const int s = (id >= 0 && id < kFlows) ? id : kFlows;
            c0[s] += 1; c1[b][s] += 1; c2[a][b][s] += 1;
            a = b; b = s;
        }
    }

    // probability of s after (a, b): interpolated orders 2/1/0 (Witten-Bell-like weights by context counts)
    double prob (int a, int b, int s) const
    {
        double n2 = 0, n1 = 0, n0 = 0;
        for (int k = 0; k < S; ++k) { n2 += c2[a][b][k]; n1 += c1[b][k]; n0 += c0[k]; }
        const double p0 = n0 > 0 ? (c0[s] + 0.1) / (n0 + 0.1 * S) : 1.0 / S;
        const double p1 = n1 > 0 ? c1[b][s] / n1 : p0;
        const double p2 = n2 > 0 ? c2[a][b][s] / n2 : p1;
        const double w2 = n2 / (n2 + 4), w1 = n1 / (n1 + 4);
        return w2 * p2 + (1 - w2) * (w1 * p1 + (1 - w1) * p0);
    }
    int sample (int a, int b, double u) const
    {
        double acc = 0;
        for (int s = 0; s < S; ++s)
        {
            acc += prob (a, b, s);
            if (u <= acc) return s;
        }
        return kFlows;
    }
    double entropy (int a, int b) const
    {
        double h = 0;
        for (int s = 0; s < S; ++s) { const double p = prob (a, b, s); if (p > 1e-9) h -= p * std::log2 (p); }
        return h;
    }

    void movement (bool landing, double now)
    {
        auto& q = landing ? landings : takeoffs;
        q.push_back (now);
        while (! q.empty() && now - q.front() > 3600) q.pop_front();
    }
    static double perHour (const std::deque<double>& q, double now)
    {
        int n = 0;
        for (double t : q) if (now - t <= 3600) ++n;
        return n;
    }
    static double meanInterval (const std::deque<double>& q)
    {
        if (q.size() < 2) return 0;
        return (q.back() - q.front()) / (double) (q.size() - 1);
    }

    // the traffic scale: pitch classes (0..11 relative to the root) from the strongest direction sectors,
    // sector k -> (7 k) mod 12 (circle of fifths). Between 3 and 7 classes; bit mask returned.
    uint16_t trafficScale (int minNotes = 3, int maxNotes = 7) const
    {
        std::array<int, 12> idx;
        for (int i = 0; i < 12; ++i) idx[(size_t) i] = i;
        std::sort (idx.begin(), idx.end(), [&] (int a, int b) { return sector[(size_t) a] > sector[(size_t) b]; });
        double total = 0;
        for (double s : sector) total += s;
        uint16_t mask = 1;   // the root is always in
        int count = 1;
        double acc = 0;
        for (int i = 0; i < 12 && count < maxNotes; ++i)
        {
            const int pc = (idx[(size_t) i] * 7) % 12;
            if (count >= minNotes && (total <= 0 || acc / total > 0.85)) break;
            if (total > 0 && sector[(size_t) idx[(size_t) i]] <= 0 && count >= minNotes) break;
            if (! (mask & (1 << pc))) { mask |= (uint16_t) (1 << pc); ++count; }
            acc += sector[(size_t) idx[(size_t) i]];
        }
        if (count < minNotes) mask |= (1 << 7) | (1 << 4);   // fall back on a fifth and a third
        return mask;
    }

    std::string flowName (int k) const
    {
        if (k < 0 || k >= kFlows || ! flows[(size_t) k].alive) return "-";
        const auto& f = flows[(size_t) k];
        double tr = std::atan2 (f.m[2], f.m[3]) * 180.0 / 3.14159265358979;
        if (tr < 0) tr += 360;
        static const char* c[] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
        const int alt = (int) std::lround (f.m[4] * 120.0);   // flight level (hundreds of feet)
        char b[48];
        std::snprintf (b, sizeof b, "%s-bound FL%03d", c[(int) std::floor ((tr + 22.5) / 45.0) % 8], std::max (0, alt));
        return b;
    }
    int flowPhase (int k) const
    {
        int best = 0;
        for (int p = 1; p < 8; ++p) if (flows[(size_t) k].phaseVotes[p] > flows[(size_t) k].phaseVotes[best]) best = p;
        return best;
    }
    double flowTrack (int k) const
    {
        double tr = std::atan2 (flows[(size_t) k].m[2], flows[(size_t) k].m[3]) * 180.0 / 3.14159265358979;
        return tr < 0 ? tr + 360 : tr;
    }
    double flowAltFt (int k) const { return flows[(size_t) k].m[4] * 12000.0; }
    int aliveCount() const { int n = 0; for (auto& f : flows) n += f.alive; return n; }

    // flows ordered by mean altitude -> rank (used to give each flow a scale degree)
    std::array<int, kFlows> altitudeRank() const
    {
        std::array<int, kFlows> order, rank;
        for (int i = 0; i < kFlows; ++i) order[(size_t) i] = i;
        std::sort (order.begin(), order.end(), [&] (int a, int b) {
            const double fa = flows[(size_t) a].alive ? flows[(size_t) a].m[4] : 1e9;
            const double fb = flows[(size_t) b].alive ? flows[(size_t) b].m[4] : 1e9;
            return fa < fb; });
        for (int i = 0; i < kFlows; ++i) rank[(size_t) order[(size_t) i]] = i;
        return rank;
    }
};
}
