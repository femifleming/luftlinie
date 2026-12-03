// Per-aircraft state estimation.
//  - horizontal: 4-state Kalman filter (x, vx, y, vy) in local ENU metres, white-acceleration process noise
//    (q = 0.6 m/s^2 cruise, raised while the aircraft turns), position and ground-velocity measurements with
//    their NACp / NACv uncertainties; predicted to any instant so 5-second polls become continuous motion.
//  - vertical: 2-state Kalman (z, vz) on barometric altitude (25 ft quantum) and vertical rate.
//  - flight phase: an 8-state hidden Markov model filtered forward every update; its emission means adapt
//    to the local traffic (responsibility-weighted running means, held near their priors).
//  - turn bookkeeping for holding-pattern detection (net heading change over a sliding window).
#pragma once
#include "Geo.h"
#include "Report.h"
#include "Types.h"
#include <array>
#include <deque>

namespace ll
{
enum Phase : int { kGround, kTakeoff, kClimb, kCruise, kDescent, kApproach, kLanding, kHolding, kNumPhases };
inline const char* phaseName (int p)
{
    static const char* n[] = { "ground", "takeoff", "climb", "cruise", "descent", "approach", "landing", "holding" };
    return (p >= 0 && p < kNumPhases) ? n[p] : "?";
}
inline const char* phaseShort (int p)
{
    static const char* n[] = { "GND", "TOF", "CLB", "CRZ", "DES", "APP", "LDG", "HLD" };
    return (p >= 0 && p < kNumPhases) ? n[p] : "?";
}

struct Kf4
{
    // state (x, vx, y, vy), covariance P (row-major 4x4)
    std::array<double, 4> s {};
    std::array<double, 16> P {};
    double t = 0;
    bool init = false;

    double& p (int r, int c) { return P[(size_t) (r * 4 + c)]; }
    double pc (int r, int c) const { return P[(size_t) (r * 4 + c)]; }

    void start (double x, double y, double vx, double vy, double sp, double sv, double time)
    {
        s = { x, vx, y, vy };
        P.fill (0);
        p (0, 0) = p (2, 2) = sp * sp;
        p (1, 1) = p (3, 3) = sv * sv;
        t = time; init = true;
    }
    // constant-velocity transition with white-noise acceleration q (m/s^2, 1 sigma)
    void predict (double time, double q)
    {
        const double dt = time - t;
        if (dt <= 0) return;
        t = time;
        s[0] += s[1] * dt; s[2] += s[3] * dt;
        const double q2 = q * q, dt2 = dt * dt, dt3 = dt2 * dt, dt4 = dt3 * dt;
        for (int ax = 0; ax < 2; ++ax)   // the two axes are independent blocks
        {
            const int i = ax * 2;
            const double a = pc (i, i), b = pc (i, i + 1), d = pc (i + 1, i + 1);
            const double na = a + 2 * dt * b + dt2 * d + q2 * dt4 / 4;
            const double nb = b + dt * d + q2 * dt3 / 2;
            const double nd = d + q2 * dt2;
            p (i, i) = na; p (i, i + 1) = p (i + 1, i) = nb; p (i + 1, i + 1) = nd;
        }
    }
    // scalar update of state index k with measurement z, variance r; returns the normalised innovation squared
    double update1 (int k, double z, double r)
    {
        const double S = pc (k, k) + r;
        const double y = z - s[(size_t) k];
        std::array<double, 4> K;
        for (int i = 0; i < 4; ++i) K[(size_t) i] = pc (i, k) / S;
        for (int i = 0; i < 4; ++i) s[(size_t) i] += K[(size_t) i] * y;
        std::array<double, 16> nP = P;
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
                nP[(size_t) (i * 4 + j)] -= K[(size_t) i] * pc (k, j);
        P = nP;
        for (int i = 0; i < 4; ++i)   // keep it symmetric
            for (int j = i + 1; j < 4; ++j)
                p (i, j) = p (j, i) = 0.5 * (pc (i, j) + pc (j, i));
        return y * y / S;
    }
};

struct Kf2
{
    double z = 0, vz = 0, pzz = 0, pzv = 0, pvv = 0, t = 0;
    bool init = false;
    void start (double z0, double v0, double time) { z = z0; vz = v0; pzz = 15 * 15; pzv = 0; pvv = 2 * 2; t = time; init = true; }
    void predict (double time, double q)
    {
        const double dt = time - t;
        if (dt <= 0) return;
        t = time; z += vz * dt;
        const double q2 = q * q;
        const double a = pzz + 2 * dt * pzv + dt * dt * pvv + q2 * dt * dt * dt * dt / 4;
        const double b = pzv + dt * pvv + q2 * dt * dt * dt / 2;
        pvv += q2 * dt * dt; pzz = a; pzv = b;
    }
    void updZ (double m, double r)
    {
        const double S = pzz + r, kz = pzz / S, kv = pzv / S, y = m - z;
        z += kz * y; vz += kv * y;
        const double a = (1 - kz) * pzz, b = (1 - kz) * pzv, c = pvv - kv * pzv;
        pzz = a; pzv = b; pvv = c;
    }
    void updV (double m, double r)
    {
        const double S = pvv + r, kz = pzv / S, kv = pvv / S, y = m - vz;
        z += kz * y; vz += kv * y;
        const double a = pzz - kz * pzv, b = (1 - kv) * pzv, c = (1 - kv) * pvv;
        pzz = a; pzv = b; pvv = c;
    }
};

// the phase HMM's learnable emission model: per phase, Gaussian means/sigmas of
// [log10 groundspeed kt, altitude above the nearest airfield ft/1000, vertical rate fpm/1000]
struct PhaseModel
{
    struct G { double m[3], sd[3]; double n = 0; };
    std::array<G, kNumPhases> g;
    std::array<G, kNumPhases> prior;
    double trans[kNumPhases][kNumPhases];

    PhaseModel()
    {
        //                   log gs  agl kft  vrate kfpm         sd
        prior[kGround]   = { { 1.0,   0.0,   0.0 }, { 0.45, 0.15, 0.25 } };
        prior[kTakeoff]  = { { 2.0,   0.1,   0.4 }, { 0.2,  0.3,  0.9 } };
        prior[kClimb]    = { { 2.45,  12.0,  2.0 }, { 0.12, 9.0,  1.0 } };
        prior[kCruise]   = { { 2.66,  36.0,  0.0 }, { 0.08, 6.0,  0.35 } };
        prior[kDescent]  = { { 2.48,  16.0, -1.8 }, { 0.12, 9.0,  0.8 } };
        prior[kApproach] = { { 2.18,  2.0,  -0.75 }, { 0.10, 1.8,  0.45 } };
        prior[kLanding]  = { { 1.75,  0.05, -0.1 }, { 0.25, 0.15, 0.4 } };
        prior[kHolding]  = { { 2.33,  9.0,   0.0 }, { 0.08, 4.0,  0.6 } };
        g = prior;
        // sticky transitions; phases move forward through a flight, holding can follow descent/approach
        for (auto& r : trans) for (auto& v : r) v = 0.0005;
        auto set = [&] (int a, int b, double p) { trans[a][b] = p; };
        set (kGround, kGround, 0.97);    set (kGround, kTakeoff, 0.03);
        set (kTakeoff, kTakeoff, 0.90);  set (kTakeoff, kClimb, 0.09);  set (kTakeoff, kGround, 0.01);
        set (kClimb, kClimb, 0.96);      set (kClimb, kCruise, 0.03);   set (kClimb, kDescent, 0.008);
        set (kCruise, kCruise, 0.97);    set (kCruise, kDescent, 0.02); set (kCruise, kClimb, 0.008);
        set (kDescent, kDescent, 0.95);  set (kDescent, kApproach, 0.03); set (kDescent, kHolding, 0.01); set (kDescent, kCruise, 0.008);
        set (kApproach, kApproach, 0.95); set (kApproach, kLanding, 0.03); set (kApproach, kClimb, 0.01); set (kApproach, kHolding, 0.008);
        set (kLanding, kLanding, 0.9);   set (kLanding, kGround, 0.09);
        set (kHolding, kHolding, 0.97);  set (kHolding, kDescent, 0.02); set (kHolding, kApproach, 0.008);
        for (auto& r : trans) { double s = 0; for (double v : r) s += v; for (auto& v : r) v /= s; }
    }

    double logLik (int k, const double* x, bool onGround, double turnAbs, double accelKts = 0) const
    {
        double l = 0;
        for (int d = 0; d < 3; ++d)
        {
            const double z = (x[d] - g[(size_t) k].m[d]) / g[(size_t) k].sd[d];
            l += -0.5 * z * z - std::log (g[(size_t) k].sd[d]);
        }
        // the ground flag is near-decisive (ADS-B surface position messages)
        const bool groundPhase = (k == kGround || k == kLanding || k == kTakeoff);
        if (onGround && ! groundPhase) l -= 12;
        // on the ground, speed separates taxiing from the take-off and landing rolls (log10 50 kt = 1.7)
        if (onGround && x[0] > 1.7 && k == kGround) l -= 6;
        if (onGround && x[0] < 1.55 && (k == kTakeoff || k == kLanding)) l -= 3;
        if (! onGround && k == kGround) l -= 6;
        // the rolls: take-off accelerates (+2.5 kt/s), landing decelerates; the sign separates them
        if (k == kTakeoff) { const double z = (accelKts - 2.5) / 2.0; l += -0.5 * z * z; }
        if (k == kLanding) { const double z = (accelKts + 2.5) / 2.0; l += -0.5 * z * z; }
        if (k != kTakeoff && k != kLanding) { const double z = accelKts / 2.0; l += -0.5 * std::min (z * z, 4.0); }
        // holding = sustained turning (net heading change over the last minutes, degrees)
        if (k == kHolding) l += turnAbs > 300 ? 2.5 : (turnAbs > 180 ? 0.0 : -4.0);
        return l;
    }
    // adapt toward the observation, weighted by the posterior; shrink to the prior (pseudo-count 200)
    void learn (int k, const double* x, double w)
    {
        auto& G = g[(size_t) k];
        const auto& Pr = prior[(size_t) k];
        G.n = std::min (G.n + w, 5000.0);
        const double a = w / (G.n + 200.0);
        for (int d = 0; d < 3; ++d)
        {
            G.m[d] += a * (x[d] - G.m[d]);
            G.m[d] += 0.002 * (Pr.m[d] - G.m[d]);
            const double e = std::abs (x[d] - G.m[d]);
            G.sd[d] += a * (1.2533 * e - G.sd[d]);    // mean absolute deviation * sqrt(pi/2) -> sigma
            G.sd[d] = std::clamp (G.sd[d], Pr.sd[d] * 0.5, Pr.sd[d] * 2.0);
        }
    }
};

struct Crumb { double t, x, y, z; };

struct Track
{
    Report last;                    // most recent report
    Kf4 h; Kf2 v;
    double firstSeen = 0, lastUpdate = 0;
    int updates = 0;
    double nis = 0;                 // smoothed normalised innovation (filter consistency, ~2 when healthy)
    std::array<double, kNumPhases> phaseP {};
    int phase = kCruise;
    double phaseSince = 0;
    double turnRate = 0;            // deg/s, from the filter's velocity history
    double accel = 0;               // along-track acceleration, kt/s (smoothed)
    double prevSpeed = kNaN, prevSpeedT = 0;
    double turnWindow = 0;          // net heading change over ~4 min
    std::deque<std::pair<double, double>> headings;   // (t, track) for turn accounting
    std::deque<Crumb> trail;        // filtered positions for the map
    double prevTrack = kNaN;
    int nearestAirport = -1;
    double aglFt = kNaN;            // altitude above the nearest airfield elevation
    std::string route;              // "EGLL-RJTT" (from the route service), empty if unknown
    int flow = -1;                  // learned traffic flow (cluster) id
    double anomaly = 0;             // Mahalanobis distance to its flow
    double lastPlayed = 0;          // for the MIDI side (beam hits etc.)

    double speed() const { return std::sqrt (h.s[1] * h.s[1] + h.s[3] * h.s[3]); }
    double trackDeg() const { return geo::wrap360 (geo::deg (std::atan2 (h.s[1], h.s[3]))); }
    double posSigma() const { return std::sqrt (0.5 * (h.pc (0, 0) + h.pc (2, 2))); }
};

class Tracker
{
public:
    PhaseModel model;

    // integrate one report; elevFt = elevation of the nearest airfield
    void update (Track& tr, const Report& r, const geo::Enu& enu, double elevFt)
    {
        const double t = r.t;
        const double altFt = has (r.altBaro) ? r.altBaro : (r.onGround ? elevFt : (has (r.altGeom) ? r.altGeom : kNaN));
        const double zM = has (altFt) ? altFt * geo::kFt : 0.0;
        const geo::V3 p = enu.fwd ({ r.lat, r.lon, zM });
        double vx = kNaN, vy = kNaN;
        if (has (r.gs) && has (r.track))
        {
            const double sp = r.gs * geo::kKt, tk = geo::rad (r.track);
            vx = sp * std::sin (tk); vy = sp * std::cos (tk);
        }
        const double ps = r.posSigma(), vs = r.velSigma();
        if (! tr.h.init || t - tr.lastUpdate > 120.0)
        {
            tr.h.start (p.x, p.y, has (vx) ? vx : 0, has (vy) ? vy : 0, ps, has (vx) ? vs : 80.0, t);
            tr.v.start (zM, has (r.baroRate) ? r.baroRate * geo::kFpm : 0, t);
            tr.firstSeen = tr.firstSeen > 0 ? tr.firstSeen : t;
            tr.phaseP.fill (1.0 / (double) kNumPhases);
        }
        else if (t > tr.h.t - 1e-6)
        {
            // manoeuvre-adaptive process noise: turning or accelerating aircraft get more slack
            const double q = 0.35 + std::min (3.0, std::abs (tr.turnRate) * 0.6) + (r.onGround ? 1.0 : 0.0);
            tr.h.predict (t, q);
            double nis = tr.h.update1 (0, p.x, ps * ps) + tr.h.update1 (2, p.y, ps * ps);
            if (has (vx)) { tr.h.update1 (1, vx, vs * vs); tr.h.update1 (3, vy, vs * vs); }
            tr.nis += 0.1 * (nis - tr.nis);
            tr.v.predict (t, 0.8);
            if (has (altFt)) tr.v.updZ (zM, std::pow (7.6 + (has (r.altBaro) ? 0 : 20), 2));   // 25 ft quantum ~ 7.6 m
            const double vr = has (r.baroRate) ? r.baroRate : r.geomRate;
            if (has (vr)) tr.v.updV (vr * geo::kFpm, std::pow (64 * geo::kFpm, 2));
        }
        tr.last = r;
        tr.lastUpdate = t;
        ++tr.updates;

        // turn rate from successive filtered tracks (or the reported rate)
        const double tk = tr.trackDeg();
        if (has (r.trackRate)) tr.turnRate = r.trackRate;
        else if (has (tr.prevTrack) && ! tr.headings.empty() && tr.speed() > 15)
        {
            const double dt = std::max (1.0, t - tr.headings.back().first);
            tr.turnRate += 0.5 * (geo::wrap180 (tk - tr.prevTrack) / dt - tr.turnRate);
        }
        if (tr.speed() > 15)
        {
            if (has (tr.prevTrack)) tr.turnWindow += geo::wrap180 (tk - tr.prevTrack);
            tr.headings.push_back ({ t, geo::wrap180 (tk - (has (tr.prevTrack) ? tr.prevTrack : tk)) });
            while (! tr.headings.empty() && t - tr.headings.front().first > 240)
            {
                tr.turnWindow -= tr.headings.front().second;
                tr.headings.pop_front();
            }
            tr.prevTrack = tk;
        }

        {
            const double sp = tr.speed() / geo::kKt;
            if (has (tr.prevSpeed) && t - tr.prevSpeedT > 0.5)
                tr.accel += 0.5 * ((sp - tr.prevSpeed) / (t - tr.prevSpeedT) - tr.accel);
            tr.prevSpeed = sp; tr.prevSpeedT = t;
        }
        tr.trail.push_back ({ t, tr.h.s[0], tr.h.s[2], tr.v.z });
        while (tr.trail.size() > 90) tr.trail.pop_front();

        // phase: forward-filter one step of the HMM
        tr.aglFt = has (altFt) ? std::max (0.0, altFt - elevFt) : kNaN;
        double x[3] = { std::log10 (std::max (1.0, tr.speed() / geo::kKt)),
                        (has (tr.aglFt) ? tr.aglFt : 30000.0) / 1000.0,
                        tr.v.vz / geo::kFpm / 1000.0 };
        std::array<double, kNumPhases> pr {};
        for (int j = 0; j < kNumPhases; ++j)
            for (int i = 0; i < kNumPhases; ++i)
                pr[(size_t) j] += tr.phaseP[(size_t) i] * model.trans[i][j];
        double mx = -1e300;
        std::array<double, kNumPhases> ll {};
        for (int j = 0; j < kNumPhases; ++j)
        {
            ll[(size_t) j] = model.logLik (j, x, r.onGround, std::abs (tr.turnWindow), tr.accel) + std::log (std::max (1e-300, pr[(size_t) j]));
            mx = std::max (mx, ll[(size_t) j]);
        }
        double sum = 0;
        for (int j = 0; j < kNumPhases; ++j) { tr.phaseP[(size_t) j] = std::exp (ll[(size_t) j] - mx); sum += tr.phaseP[(size_t) j]; }
        int best = 0;
        for (int j = 0; j < kNumPhases; ++j)
        {
            tr.phaseP[(size_t) j] /= sum;
            if (tr.phaseP[(size_t) j] > tr.phaseP[(size_t) best]) best = j;
        }
        if (best != tr.phase) { tr.phase = best; tr.phaseSince = t; }
        if (tr.updates > 3)
            for (int j = 0; j < kNumPhases; ++j)
                if (tr.phaseP[(size_t) j] > 0.2) model.learn (j, x, tr.phaseP[(size_t) j]);
    }
};
}
