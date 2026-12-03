// Geodesy on the WGS84 ellipsoid: geodetic <-> ECEF <-> local east-north-up, great-circle distance and bearing.
// Everything the tracker and the MIDI mappings measure (ranges, bearings, radial velocity) goes through here.
#pragma once
#include <cmath>
#include <algorithm>

namespace ll::geo
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kA = 6378137.0;                 // WGS84 semi-major axis, m
constexpr double kF = 1.0 / 298.257223563;       // flattening
constexpr double kE2 = kF * (2.0 - kF);          // first eccentricity squared
constexpr double kMeanR = 6371008.8;             // IUGG mean radius, m (haversine)
constexpr double kFt = 0.3048;                   // metres per foot
constexpr double kKt = 1852.0 / 3600.0;          // metres per second per knot
constexpr double kNm = 1852.0;                   // metres per nautical mile
constexpr double kFpm = kFt / 60.0;              // metres per second per foot-per-minute
constexpr double kSound = 343.0;                 // speed of sound at 20 C, m/s (Doppler + echo times)

inline double rad (double d) { return d * kPi / 180.0; }
inline double deg (double r) { return r * 180.0 / kPi; }
inline double wrap360 (double d) { d = std::fmod (d, 360.0); return d < 0 ? d + 360.0 : d; }
inline double wrap180 (double d) { d = wrap360 (d); return d > 180.0 ? d - 360.0 : d; }

struct LLA { double lat = 0, lon = 0, alt = 0; };   // degrees, degrees, metres above the ellipsoid
struct V3 { double x = 0, y = 0, z = 0; };

inline V3 toEcef (const LLA& p)
{
    const double la = rad (p.lat), lo = rad (p.lon);
    const double s = std::sin (la), c = std::cos (la);
    const double N = kA / std::sqrt (1.0 - kE2 * s * s);
    return { (N + p.alt) * c * std::cos (lo), (N + p.alt) * c * std::sin (lo), (N * (1.0 - kE2) + p.alt) * s };
}

inline LLA fromEcef (const V3& e)   // Bowring's method, one refinement: sub-millimetre for aircraft altitudes
{
    const double b = kA * (1.0 - kF);
    const double ep2 = (kA * kA - b * b) / (b * b);
    const double p = std::sqrt (e.x * e.x + e.y * e.y);
    double th = std::atan2 (e.z * kA, p * b);
    double lat = std::atan2 (e.z + ep2 * b * std::pow (std::sin (th), 3), p - kE2 * kA * std::pow (std::cos (th), 3));
    const double lon = std::atan2 (e.y, e.x);
    const double s = std::sin (lat);
    const double N = kA / std::sqrt (1.0 - kE2 * s * s);
    const double alt = p / std::cos (lat) - N;
    return { deg (lat), deg (lon), alt };
}

// a local tangent plane at a reference point: x east, y north, z up (metres)
struct Enu
{
    LLA ref;
    V3 refE;
    double sla = 0, cla = 1, slo = 0, clo = 1;

    Enu() { set ({ 51.47075, -0.45991, 25.0 }); }
    explicit Enu (const LLA& r) { set (r); }

    void set (const LLA& r)
    {
        ref = r; refE = toEcef (r);
        sla = std::sin (rad (r.lat)); cla = std::cos (rad (r.lat));
        slo = std::sin (rad (r.lon)); clo = std::cos (rad (r.lon));
    }
    V3 fwd (const LLA& p) const
    {
        const V3 e = toEcef (p);
        const double dx = e.x - refE.x, dy = e.y - refE.y, dz = e.z - refE.z;
        return { -slo * dx + clo * dy,
                 -sla * clo * dx - sla * slo * dy + cla * dz,
                  cla * clo * dx + cla * slo * dy + sla * dz };
    }
    LLA inv (const V3& v) const
    {
        const double dx = -slo * v.x - sla * clo * v.y + cla * clo * v.z;
        const double dy =  clo * v.x - sla * slo * v.y + cla * slo * v.z;
        const double dz =  cla * v.y + sla * v.z;
        return fromEcef ({ refE.x + dx, refE.y + dy, refE.z + dz });
    }
};

// great circle on the mean sphere: haversine distance (m) and initial bearing (deg true)
inline double distance (double la1, double lo1, double la2, double lo2)
{
    const double p1 = rad (la1), p2 = rad (la2), dp = rad (la2 - la1), dl = rad (lo2 - lo1);
    const double a = std::sin (dp / 2) * std::sin (dp / 2) + std::cos (p1) * std::cos (p2) * std::sin (dl / 2) * std::sin (dl / 2);
    return 2.0 * kMeanR * std::atan2 (std::sqrt (a), std::sqrt (std::max (0.0, 1.0 - a)));
}
inline double bearing (double la1, double lo1, double la2, double lo2)
{
    const double p1 = rad (la1), p2 = rad (la2), dl = rad (lo2 - lo1);
    return wrap360 (deg (std::atan2 (std::sin (dl) * std::cos (p2), std::cos (p1) * std::sin (p2) - std::sin (p1) * std::cos (p2) * std::cos (dl))));
}
// the point reached after d metres on initial bearing b
inline void destination (double la, double lo, double b, double d, double& outLa, double& outLo)
{
    const double p1 = rad (la), l1 = rad (lo), br = rad (b), dr = d / kMeanR;
    const double p2 = std::asin (std::sin (p1) * std::cos (dr) + std::cos (p1) * std::sin (dr) * std::cos (br));
    const double l2 = l1 + std::atan2 (std::sin (br) * std::sin (dr) * std::cos (p1), std::cos (dr) - std::sin (p1) * std::sin (p2));
    outLa = deg (p2); outLo = wrap180 (deg (l2));
}
// fraction (0..1) of the great circle a->b that point p has covered, by along-track distance
inline double alongFraction (double laA, double loA, double laB, double loB, double laP, double loP)
{
    const double dAB = distance (laA, loA, laB, loB);
    if (dAB < 1.0) return 0.0;
    const double d13 = distance (laA, loA, laP, loP) / kMeanR;
    const double t13 = rad (bearing (laA, loA, laP, loP)), t12 = rad (bearing (laA, loA, laB, loB));
    const double xt = std::asin (std::clamp (std::sin (d13) * std::sin (t13 - t12), -1.0, 1.0));
    const double at = std::acos (std::clamp (std::cos (d13) / std::max (1e-12, std::cos (xt)), -1.0, 1.0)) * kMeanR;
    return std::clamp (at / dAB, 0.0, 1.0);
}

inline const char* compass8 (double b)
{
    static const char* n[] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
    return n[(int) std::floor (wrap360 (b + 22.5) / 45.0) % 8];
}
}
