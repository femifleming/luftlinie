// How an aircraft becomes a note: pitch, velocity, length, channel, pan and Doppler bend. Shared by both plug-ins.
#pragma once
#include "Music.h"
#include "../flight/Sky.h"

namespace ll
{
enum PitchSrc { kPAltitude, kPDistance, kPBearing, kPSpeed, kPVrate, kPFlow, kPHeading, kNumPitchSrc };
enum VelSrc { kVDistance, kVSignal, kVSize, kVAnomaly, kVClosing, kVFixed, kNumVelSrc };
enum ChanMode { kChFixed, kChCategory, kChFlow, kChPhase, kChMpe, kNumChanModes };
enum LenSrc { kLFixed, kLSpeed, kLDistance, kLAltitude, kNumLenSrc };

inline const char* pitchSrcName (int i) { static const char* n[] = { "altitude", "distance", "bearing", "speed", "climb/descent", "flow", "heading" }; return n[std::clamp (i, 0, kNumPitchSrc - 1)]; }
inline const char* velSrcName (int i) { static const char* n[] = { "distance", "signal", "size", "anomaly", "closing", "fixed" }; return n[std::clamp (i, 0, kNumVelSrc - 1)]; }
inline const char* chanModeName (int i) { static const char* n[] = { "fixed", "category", "flow", "phase", "MPE" }; return n[std::clamp (i, 0, kNumChanModes - 1)]; }
inline const char* lenSrcName (int i) { static const char* n[] = { "fixed", "speed", "distance", "altitude" }; return n[std::clamp (i, 0, kNumLenSrc - 1)]; }

struct MapParams
{
    int root = 0, scale = kScTraffic, low = 36, high = 84;
    int pitchSrc = kPAltitude, velSrc = kVDistance, chanMode = kChFixed, channel = 1;
    int velMin = 40, velMax = 120;
    double doppler = 0.25;      // 0..1: share of the real radial velocity used for the Doppler shift
    double bendRange = 48;      // semitones the synth's pitch bend spans (MPE default 48)
    double altTop = 41000;      // feet at the top of the pitch range
};

struct NoteOut { int note = 60, vel = 100, ch = 0; float pan = 0, bend = 0; double cents = 0; };

class Mapper
{
public:
    Scale scale;

    void prepare (const MapParams& p, const Sky& sky)
    {
        P = p;
        scale.set (scaleMask (p.scale, sky.scaleMask), p.root);
        radius = std::max (1000.0, sky.radiusM);
        rank = sky.fleet.altitudeRank();
    }

    double pitch01 (const Plane& pl, const Plane::At& a) const
    {
        switch (P.pitchSrc)
        {
            case kPAltitude: return has (pl.altFt) ? std::sqrt (std::clamp (pl.altFt + pl.vrateFpm * 0.0, 0.0, P.altTop) / P.altTop) : 0.0;  // sqrt: low altitudes get room
            case kPDistance: return 1.0 - std::clamp (a.dist / radius, 0.0, 1.0);
            case kPBearing:  return a.bearing / 360.0;
            case kPSpeed:    return std::clamp ((pl.gsKt - 0) / 560.0, 0.0, 1.0);
            case kPVrate:    return std::clamp (0.5 + pl.vrateFpm / 6000.0, 0.0, 1.0);
            case kPFlow:     return pl.flow < 0 ? 0.0 : rank[(size_t) pl.flow] / (double) (kFlows - 1);
            case kPHeading:  return pl.track / 360.0;
            default: return 0.5;
        }
    }

    // continuous (unquantised) pitch, used for glides and the tuner page
    double pitchExact (const Plane& pl, const Plane::At& a) const
    {
        return P.low + pitch01 (pl, a) * (P.high - P.low);
    }

    int velocity (const Plane& pl, const Plane::At& a) const
    {
        double u = 0.7;
        switch (P.velSrc)
        {
            case kVDistance: u = 1.0 - std::sqrt (std::clamp (a.slant / radius, 0.0, 1.0)); break;
            case kVSignal:   u = has (pl.rssi) ? std::clamp ((pl.rssi + 40.0) / 38.0, 0.0, 1.0) : 1.0 - std::clamp (a.slant / radius, 0.0, 1.0); break;
            case kVSize:     u = pl.info ? std::clamp (pl.info->length / 75.0, 0.0, 1.0) : (pl.category7 == 4 ? 0.9 : 0.5); break;
            case kVAnomaly:  u = std::clamp (pl.anomaly / 3.0, 0.0, 1.0); break;
            case kVClosing:  u = std::clamp (0.5 - a.radial / 300.0, 0.0, 1.0); break;
            default: break;
        }
        return std::clamp ((int) std::lround (P.velMin + u * (P.velMax - P.velMin)), 1, 127);
    }

    int chan (const Plane& pl, int voice) const
    {
        const int base = std::clamp (P.channel, 1, 16) - 1;
        switch (P.chanMode)
        {
            case kChCategory: return (base + pl.category7) % 16;
            case kChFlow:     return (base + std::max (0, pl.flow)) % 16;
            case kChPhase:    return (base + pl.phase) % 16;
            case kChMpe:      return 1 + (voice % 15);   // lower zone: master channel 1, members 2..16
            default:          return base;
        }
    }

    // Doppler: f' = f c / (c + v_r) for a receding source (v_r > 0); the cents are scaled by 'doppler'
    double dopplerCents (const Plane::At& a) const
    {
        const double vr = a.radial * P.doppler;
        const double ratio = geo::kSound / std::max (20.0, geo::kSound + vr);
        return 1200.0 * std::log2 (ratio);
    }
    float bendValue (double cents) const { return (float) std::clamp (cents / (100.0 * P.bendRange), -1.0, 1.0); }
    static float pan (const Plane::At& a) { return (float) std::sin (geo::rad (a.bearing)); }

    NoteOut note (const Plane& pl, const Plane::At& a, int voice = 0) const
    {
        NoteOut n;
        n.note = scale.map01 (pitch01 (pl, a), P.low, P.high);
        n.vel = velocity (pl, a);
        n.ch = chan (pl, voice);
        n.pan = pan (a);
        n.cents = dopplerCents (a);
        n.bend = bendValue (n.cents);
        return n;
    }

    MapParams P;
    double radius = 60000;
    std::array<int, kFlows> rank {};
};
}
