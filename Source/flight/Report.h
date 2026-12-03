// One aircraft as a source reported it: raw readsb / OpenSky / SBS fields in their native units, NaN when absent.
#pragma once
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace ll
{
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
inline bool has (double v) { return ! std::isnan (v); }

enum class Source : uint8_t { AdsbLol, AdsbFi, OpenSky, LocalReadsb, Sbs, Replay, Synthetic };

struct Report
{
    uint32_t icao = 0;              // 24-bit ICAO address (hex); bit 24 set = non-ICAO (TIS-B/anonymous)
    std::string callsign, reg, type, desc, category, squawk, emergency, operatorCode;
    double t = 0;                   // seconds (unix) the position was valid
    double lat = kNaN, lon = kNaN;  // degrees
    double altBaro = kNaN;          // feet (pressure altitude, 1013.25 hPa)
    double altGeom = kNaN;          // feet (GNSS, above WGS84)
    bool onGround = false;
    double gs = kNaN;               // knots
    double track = kNaN;            // degrees true
    double trackRate = kNaN;        // degrees / second
    double roll = kNaN;             // degrees, + right wing down
    double baroRate = kNaN, geomRate = kNaN;   // feet / minute
    double ias = kNaN, tas = kNaN, mach = kNaN;
    double heading = kNaN;          // true heading, degrees
    double navAlt = kNaN;           // selected altitude (MCP/FCU), feet
    double navHeading = kNaN;       // selected heading
    double windDir = kNaN, windSpeed = kNaN;   // degrees from, knots (derived by readsb from heading/TAS vs track/GS)
    double oat = kNaN;              // outside air temperature, C
    double rssi = kNaN;             // dBFS at the receiving station
    int nacP = -1, nacV = -1, nic = -1;
    bool mlat = false;
    uint32_t messages = 0;
    Source source = Source::AdsbLol;

    // 1-sigma horizontal position error (m) from NACp (DO-260B table 2-14 bounds / 2), mlat or the source
    double posSigma() const
    {
        if (mlat) return 120.0;
        switch (nacP)
        {
            case 11: return 1.5;  case 10: return 5.0;  case 9: return 15.0;  case 8: return 46.0;
            case 7: return 93.0;  case 6: return 278.0; case 5: return 463.0; case 4: return 926.0;
            default: break;
        }
        return source == Source::OpenSky ? 80.0 : 60.0;
    }
    // 1-sigma velocity error (m/s) from NACv (bounds 10, 3, 1, 0.3 m/s)
    double velSigma() const
    {
        switch (nacV) { case 4: return 0.15; case 3: return 0.5; case 2: return 1.5; case 1: return 5.0; default: break; }
        return 1.5;
    }
};

struct Batch
{
    std::vector<Report> reports;
    double t = 0;                   // server time of the batch
    Source source = Source::AdsbLol;
    std::string error;              // empty when fine
    int httpMs = 0;                 // round-trip time
};

inline const char* sourceName (Source s)
{
    switch (s)
    {
        case Source::AdsbLol: return "adsb.lol";
        case Source::AdsbFi: return "adsb.fi";
        case Source::OpenSky: return "OpenSky";
        case Source::LocalReadsb: return "local readsb";
        case Source::Sbs: return "SBS-1 :30003";
        case Source::Replay: return "replay";
        case Source::Synthetic: return "simulator";
    }
    return "?";
}

inline std::string hexOf (uint32_t icao)
{
    static const char* h = "0123456789abcdef";
    std::string s (6, '0');
    for (int i = 5; i >= 0; --i) { s[(size_t) i] = h[icao & 15]; icao >>= 4; }
    return s;
}
}
