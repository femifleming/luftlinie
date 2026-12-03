// Continuous controllers from the sky: four lanes, each a measured quantity -> CC number, smoothed, sent on change.
// Plus the emitter that turns queued events into MIDI while keeping every note-on matched by exactly one note-off.
#pragma once
#include "Lotse.h"

namespace ll
{
enum LaneSrc { kLnOff, kLnCount, kLnMeanAlt, kLnNearDist, kLnNearAlt, kLnNearVrate, kLnNearSpeed, kLnNearRadial,
               kLnBeam, kLnWind, kLnOat, kLnLandings, kLnAnomaly, kLnEntropy, kLnDensity, kLnParticleX, kLnParticleY, kNumLaneSrc };
inline const char* laneSrcName (int i)
{
    static const char* n[] = { "off", "aircraft count", "mean altitude", "nearest distance", "nearest altitude", "nearest climb",
                               "nearest speed", "nearest radial v", "beam bearing", "wind speed", "outside air temp", "landings / hour",
                               "max anomaly", "sequence entropy", "density < 20 km",
                               "particle x", "particle y" };
    return n[std::clamp (i, 0, kNumLaneSrc - 1)];
}

struct Lanes
{
    std::array<int, 4> src { kLnNearDist, kLnMeanAlt, kLnNearRadial, kLnDensity };
    std::array<int, 4> cc { 20, 21, 22, 23 };
    int channel = 1;
    std::array<double, 4> smooth {}, value {};
    std::array<int, 4> sent { -1, -1, -1, -1 };
    double sinceSend = 1;
    // Mesker's gravitational particle controller: a ball in a unit box, pulled toward the nearest aircraft (its
    // position on the radar), harder the denser the sky, bouncing off the walls; its x and y are two CC sources
    double px = 0.08, py = 0.9, pvx = 0.31, pvy = 0.0;   // starts in a corner, so it has somewhere to fall
    void particle (const Sky& sky, double t, double dt)
    {
        double gx = 0.5, gy = 0.15;   // no traffic: plain gravity toward the floor
        double k = 0.6;
        if (! sky.planes.empty())
        {
            const auto a = sky.planes.front().at (t);
            const double r = std::max (1000.0, sky.radiusM);
            gx = std::clamp (0.5 + a.x / (2 * r), 0.0, 1.0); gy = std::clamp (0.5 + a.y / (2 * r), 0.0, 1.0);
            int n = 0; for (auto& p : sky.planes) n += p.at (t).dist < 20000;
            k = 0.6 + 2.4 * (1.0 - std::exp (-n / 6.0));
        }
        const int sub = std::max (1, (int) std::ceil (dt / 0.002));
        const double h = dt / sub;
        for (int i = 0; i < sub; ++i)
        {
            // constant-strength gravity toward the attractor: the ball falls through it, swings out, bounces back
            const double dx = gx - px, dy = gy - py;
            const double d = std::max (0.02, std::sqrt (dx * dx + dy * dy));
            pvx += k * dx / d * h; pvy += k * dy / d * h;
            const double sp = std::sqrt (pvx * pvx + pvy * pvy);
            if (sp > 3) { pvx *= 3 / sp; pvy *= 3 / sp; }
            px += pvx * h; py += pvy * h;
            if (px < 0) { px = -px; pvx = -pvx * 0.92; } else if (px > 1) { px = 2 - px; pvx = -pvx * 0.92; }
            if (py < 0) { py = -py; pvy = -pvy * 0.92; } else if (py > 1) { py = 2 - py; pvy = -pvy * 0.92; }
            px = std::clamp (px, 0.0, 1.0); py = std::clamp (py, 0.0, 1.0);
        }
    }

    static double measure (int s, const Sky& sky, double t, double beam)
    {
        const Plane* n = sky.planes.empty() ? nullptr : &sky.planes.front();
        const auto a = n ? n->at (t) : Plane::At {};
        switch (s)
        {
            case kLnCount:      return std::clamp (sky.planes.size() / 120.0, 0.0, 1.0);
            case kLnMeanAlt:    return std::clamp (sky.meanAltFt / 40000.0, 0.0, 1.0);
            case kLnNearDist:   return n ? std::clamp (a.dist / std::max (1000.0, sky.radiusM), 0.0, 1.0) : 1.0;
            case kLnNearAlt:    return n && has (n->altFt) ? std::clamp (n->altFt / 40000.0, 0.0, 1.0) : 0.0;
            case kLnNearVrate:  return n ? std::clamp (0.5 + n->vrateFpm / 8000.0, 0.0, 1.0) : 0.5;
            case kLnNearSpeed:  return n ? std::clamp (n->gsKt / 560.0, 0.0, 1.0) : 0.0;
            case kLnNearRadial: return n ? std::clamp (0.5 + a.radial / 500.0, 0.0, 1.0) : 0.5;
            case kLnBeam:       return beam / 360.0;
            case kLnWind:       return std::clamp (sky.meanWindKt / 150.0, 0.0, 1.0);
            case kLnOat:        return has (sky.meanOat) ? std::clamp ((sky.meanOat + 70.0) / 100.0, 0.0, 1.0) : 0.5;
            case kLnLandings:   return std::clamp (sky.landingsPerHour / 50.0, 0.0, 1.0);
            case kLnAnomaly:    { double m = 0; for (auto& p : sky.planes) m = std::max (m, p.anomaly); return std::clamp (m / 4.0, 0.0, 1.0); }
            case kLnEntropy:    return std::clamp (sky.fleet.entropy (kFlows, kFlows) / std::log2 ((double) Fleet::S), 0.0, 1.0);
            case kLnDensity:    { int k = 0; for (auto& p : sky.planes) k += p.at (t).dist < 20000; return 1.0 - std::exp (-k / 6.0); }
            default: return 0;
        }
    }

    // once per block: smooth (time constant 300 ms) and emit when the 7-bit value changes (at most every 10 ms)
    void process (const Sky& sky, const Clock& c, double beam, EventQueue& out)
    {
        const double dt = c.n / c.sr;
        const double a = 1.0 - std::exp (-dt / 0.3);
        sinceSend += dt;
        const bool may = sinceSend >= 0.01;
        bool wantParticle = false;
        for (int s : src) wantParticle |= (s == kLnParticleX || s == kLnParticleY);
        if (wantParticle) particle (sky, c.data0, dt);
        for (int i = 0; i < 4; ++i)
        {
            if (src[(size_t) i] == kLnOff) continue;
            const int sr = src[(size_t) i];
            value[(size_t) i] = sr == kLnParticleX ? px : sr == kLnParticleY ? py : measure (sr, sky, c.data0, beam);
            // the particle is already smooth, and its bounces should stay sharp
            if (sr == kLnParticleX || sr == kLnParticleY) smooth[(size_t) i] = value[(size_t) i];
            else smooth[(size_t) i] += a * (value[(size_t) i] - smooth[(size_t) i]);
            const int v = std::clamp ((int) std::lround (smooth[(size_t) i] * 127), 0, 127);
            if (may && v != sent[(size_t) i])
            {
                out.push ({ c.s0, (uint8_t) (0xB0 | ((channel - 1) & 15)), (uint8_t) (cc[(size_t) i] & 127), (uint8_t) v });
                sent[(size_t) i] = v;
            }
        }
        if (may) sinceSend = 0;
    }
};

// emits queued events into a block, resolving overlaps: a note-on for a sounding (channel, note) re-strikes it
// (off + on) and a note-off only goes out when its last owner releases it, so no note can hang or be cut early
struct Emitter
{
    NoteLedger led;
    template <typename Sink>
    void emit (const Ev& e, int offset, Sink&& sink)
    {
        const uint8_t st = e.status & 0xF0, ch = e.status & 0x0F;
        if (st == 0x90 && e.d2 > 0)
        {
            auto& c = led.at (ch, e.d1);
            if (c > 0) sink (offset, (uint8_t) (0x80 | ch), e.d1, (uint8_t) 0, e);
            sink (offset, e.status, e.d1, e.d2, e);
            if (c < 255) ++c;
        }
        else if (st == 0x80 || st == 0x90)
        {
            auto& c = led.at (ch, e.d1);
            if (c == 0) return;
            if (--c == 0) sink (offset, (uint8_t) (0x80 | ch), e.d1, (uint8_t) 0, e);
        }
        else sink (offset, e.status, e.d1, e.d2, e);
    }
    // all notes off for every sounding note
    template <typename Sink>
    void panic (int offset, Sink&& sink)
    {
        for (int ch = 0; ch < 16; ++ch)
            for (int n = 0; n < 128; ++n)
                if (led.at (ch, n) > 0) { sink (offset, (uint8_t) (0x80 | ch), (uint8_t) n, (uint8_t) 0, Ev {}); led.at (ch, n) = 0; }
    }
};
}
