// An immutable picture of the sky, published by the flight engine a few times a second and read (lock-free,
// by shared pointer) by the audio thread and the UI. Positions are filter states at time t0; predict() carries
// them forward to any instant, so motion is continuous between polls.
#pragma once
#include "Geo.h"
#include "Report.h"
#include "Tracker.h"
#include "Types.h"
#include "../learn/Fleet.h"
#include <memory>
#include <string>
#include <vector>

namespace ll
{
struct Plane
{
    uint32_t icao = 0;
    std::string callsign, reg, type, desc, category, route, from, to, fromCity, toCity;
    const TypeInfo* info = nullptr;
    double t0 = 0;
    double x = 0, y = 0, z = 0, vx = 0, vy = 0, vz = 0;   // ENU m, m/s
    double ax = 0, ay = 0;                                  // horizontal acceleration from the turn rate (centripetal)
    double lat = 0, lon = 0;
    double altFt = kNaN, gsKt = 0, track = 0, vrateFpm = 0, turnRate = 0;
    double mach = kNaN, ias = kNaN, tas = kNaN, windDir = kNaN, windKt = kNaN, oat = kNaN, navAlt = kNaN, roll = kNaN;
    double rssi = kNaN, posSigma = 0, nis = 0, aglFt = kNaN;
    double routeFrac = -1;                                  // 0..1 along origin -> destination
    int squawk = -1;                                        // as written (octal digits read as decimal)
    std::string squawkStr, emergency;
    int phase = kCruise; double phaseConf = 0; double phaseSince = 0;
    int flow = -1; double anomaly = 0;
    int category7 = 7;
    bool onGround = false, mlat = false;
    double firstSeen = 0, age = 0;                          // age = now - last report
    std::vector<Crumb> trail;

    struct At { double x, y, z, dist, bearing, elev, radial, slant; };
    // state at time t (seconds): constant-turn extrapolation for up to 60 s, then straight
    At at (double t) const
    {
        const double dt = std::clamp (t - t0, -5.0, 60.0);
        At a;
        a.x = x + vx * dt + 0.5 * ax * dt * dt;
        a.y = y + vy * dt + 0.5 * ay * dt * dt;
        a.z = onGround ? z : z + vz * dt;
        a.dist = std::sqrt (a.x * a.x + a.y * a.y);
        a.slant = std::sqrt (a.dist * a.dist + a.z * a.z);
        a.bearing = geo::wrap360 (geo::deg (std::atan2 (a.x, a.y)));
        a.elev = geo::deg (std::atan2 (a.z, std::max (1.0, a.dist)));
        const double cvx = vx + ax * dt, cvy = vy + ay * dt;
        a.radial = a.slant > 1 ? (a.x * cvx + a.y * cvy + a.z * vz) / a.slant : 0;   // + receding, m/s
        return a;
    }
    std::string label() const { return callsign.empty() ? (reg.empty() ? hexOf (icao) : reg) : callsign; }
};

struct RunwayUse { std::string airport, runway; bool arrivals = true; int votes = 0; double heading = 0; };

struct Sky
{
    double t0 = 0;                     // data time (unix s) of the picture
    double clockOffset = 0;            // data time - local clock (replay maps recorded time onto now)
    double now() const;                // data time now (Engine.cpp)
    geo::LLA ref;
    std::string refName, refCode;
    double radiusM = 60000;
    std::vector<Plane> planes;         // sorted by distance at t0
    Fleet fleet;
    PhaseModel phaseModel;             // the HMM's emission model as learned so far
    uint16_t scaleMask = 0b000010110101;   // learned traffic scale (pitch classes)
    std::vector<RunwayUse> runways;
    std::vector<int> sweepFlows;       // last sweep sequence (bearing order)
    double takeoffsPerHour = 0, landingsPerHour = 0, landingInterval = 0;
    double meanAltFt = 0, meanGsKt = 0, meanWindKt = 0, meanWindDir = 0, meanOat = kNaN;
    int phaseCount[kNumPhases] {};
    // feed status
    Source source = Source::AdsbLol;
    std::string status, error;
    double lastFetch = 0;              // unix s of the last good fetch
    int fetchMs = 0, fetches = 0, failures = 0;
    bool recording = false;
    uint64_t serial = 0;

    int nearest() const { return planes.empty() ? -1 : 0; }
    int findIcao (uint32_t icao) const
    {
        for (int i = 0; i < (int) planes.size(); ++i) if (planes[(size_t) i].icao == icao) return i;
        return -1;
    }
};
using SkyPtr = std::shared_ptr<const Sky>;
}
