// Lotse ("pilot", as in the air-traffic controller who directs what comes in): transforms incoming MIDI with the sky.
// Every incoming note runs through this chain, each stage with its own amount:
//   gate       drop notes with a probability that follows traffic density (quiet sky = sparse)
//   quantise   snap to the scale (the learned traffic scale by default)
//   transpose  shift by the focus aircraft's altitude (one step per altitude band), or its flow's rank
//   harmonise  add up to 4 notes, one per aircraft near the focus bearing, intervals from their altitude differences
//   radar arp  held notes are not played directly: the sweep plays them as it crosses aircraft (k-th aircraft, k-th note)
//   ratchet    repeat each note by the focus aircraft's current squawk digit (cycling through its four digits)
//   echo       repeats spaced by the time sound would take from the focus aircraft (scaled), one per aircraft in range,
//              each quieter by its distance
//   velocity   scale by the focus aircraft's distance
//   length     fixed lengths from ground speed (fast = short) instead of the played length
//   doppler    pitch bend that follows the focus aircraft's radial velocity
// The focus aircraft is the nearest, the one the beam is on, the highest, the most anomalous, or one picked by hand.
#pragma once
#include "Generator.h"

namespace ll
{
enum Focus { kFNearest, kFBeam, kFHighest, kFAnomalous, kFPicked, kNumFocus };
inline const char* focusName (int f) { static const char* n[] = { "nearest", "beam", "highest", "anomalous", "picked" }; return n[std::clamp (f, 0, kNumFocus - 1)]; }

struct LotseParams
{
    int focus = kFNearest;
    uint32_t picked = 0;
    double gate = 0;            // 0..1 how strongly density gates
    bool quantize = true;
    int transposeRange = 12;    // max semitones
    double bandFt = 3000;       // feet per transpose step
    int harmony = 2;            // added voices 0..4
    double sectorDeg = 60;
    bool arp = false;
    double sweepBeats = 4;
    double ratchet = 0;         // 0..1 share of the squawk digit used
    double echo = 0.5;          // 0..1 level of the first echo
    double echoScale = 0.02;    // sound-travel-time scale (1 = real time; 0.02 = 1/50)
    int echoMax = 4;
    double velAmt = 0.5;
    double lenAmt = 0;
    bool doppler = true;
    bool thru = true;           // the input note itself plays (off = only what the sky adds)
    double events = 0;          // 0..1: each input note becomes an event type chosen from the focus aircraft (Rhythm.h)
    double bounce = 0.9;
    double degrade = 0;         // Tidal degradeBy on the input
    double offBeats = 0;        // Tidal off: a transposed copy later
    int offSemis = 12;
    double stumbleMs = 0;       // Farkmell's stumble: a random delay per note
};

class Lotse
{
public:
    Mapper map;
    HitLog hits;
    std::atomic<double> beamDeg { 0 };
    std::atomic<uint32_t> focusIcao { 0 };
    std::atomic<int> lastIn { -1 }, lastOut { -1 }, transposeNow { 0 }, lastEvent { -1 };

    void reset() { held.fill ({}); heldN = 0; lastBeam = -1; outFor.fill ({}); }

    // input: incoming events of this block (sample offsets within the block), already time-ordered
    template <typename InputIt>
    void process (const Sky& sky, const LotseParams& L, const MapParams& mp, const GenParams& g, const Clock& c,
                  InputIt begin, InputIt end, EventQueue& out)
    {
        map.prepare (mp, sky);
        {
            const double per = std::max (0.25, L.sweepBeats);
            beamDeg.store (geo::wrap360 (c.beat0 / per * 360.0));
        }
        const Plane* F = focus (sky, L, c);
        focusIcao.store (F ? F->icao : 0);
        const Plane::At fa = F ? F->at (c.data0) : Plane::At {};
        double density = 0;   // aircraft within 20 km, saturating
        for (auto& p : sky.planes) if (p.at (c.data0).dist < 20000) density += 1;
        density = 1.0 - std::exp (-density / 6.0);

        for (auto it = begin; it != end; ++it)
        {
            const int64_t t = c.s0 + it->offset;
            const uint8_t st = it->status & 0xF0, ch = it->status & 0x0F;
            if (st == 0x90 && it->d2 > 0)
            {
                lastIn.store (it->d1);
                // gate
                if (L.gate > 0 && hash01 ((uint32_t) t, it->d1) > 1.0 - L.gate * (1.0 - density)) { mark (ch, it->d1, -2); continue; }
                if (L.degrade > 0 && hash01 ((uint32_t) t ^ 0xDE6u, it->d1) < L.degrade) { mark (ch, it->d1, -2); continue; }
                int note = it->d1;
                // transpose
                int tr = 0;
                if (F && L.transposeRange > 0 && has (F->altFt))
                    tr = std::clamp ((int) std::floor (F->altFt / std::max (100.0, L.bandFt)), 0, L.transposeRange);
                transposeNow.store (tr);
                note += tr;
                if (L.quantize) note = map.scale.quantize (note);
                note = std::clamp (note, 0, 127);
                int vel = it->d2;
                if (F && L.velAmt > 0)
                {
                    const double near = 1.0 - std::sqrt (std::clamp (fa.slant / map.radius, 0.0, 1.0));
                    vel = std::clamp ((int) std::lround (vel * (1.0 - L.velAmt + L.velAmt * (0.35 + 0.9 * near))), 1, 127);
                }
                const float bend = (F && L.doppler) ? map.bendValue (map.dopplerCents (fa)) : 0.0f;
                if (L.arp)
                {
                    if (heldN < 32) held[(size_t) heldN++] = { ch, (uint8_t) it->d1, (uint8_t) note, (uint8_t) vel };
                    mark (ch, it->d1, -3);
                    continue;
                }
                auto& slot = outFor[(size_t) (ch * 128 + it->d1)];
                slot.n = 0; slot.lastOn = t;
                const bool fixedLen = L.lenAmt > 0 && F != nullptr;
                const int64_t fixedSamples = fixedLen ? (int64_t) (c.samplesPerBeat() * std::clamp (1.5 - F->gsKt / 400.0, 0.1, 1.5) * (0.25 + L.lenAmt)) : 0;
                if (L.doppler && F) out.push ({ t, (uint8_t) (0xE0 | ch), 0, 0, F->icao, 0, bend });
                const int64_t ts = L.stumbleMs > 0 ? t + (int64_t) (hash01 ((uint32_t) t, 0x57u) * L.stumbleMs * 0.001 * c.sr) : t;
                if (L.thru) emitNote (ts, ch, note, vel, F, fixedLen, fixedSamples, out, slot);
                // event types (Mesker / x3-geneventtype): the focus aircraft's phase picks rolls, retriggers,
                // constrictions or bounces; the first sub-hit is the note itself, the rest are added
                if (F && L.events > 0)
                {
                    const int type = chooseEvent (eventWeights (*F), L.events, hash01 ((uint32_t) t, 0xE1u + it->d1), hash01 ((uint32_t) t, 0xE2u + it->d1));
                    lastEvent.store (type);
                    const double stepS = c.samplesPerBeat() * rateBeats (g.rate);
                    const int k = expandEvent (type, stepS, c.samplesPerBeat(), c.sr, L.bounce, hash01 ((uint32_t) t, 0x77u), subs);
                    for (int j = 1; j < k; ++j)
                    {
                        const double gap = j + 1 < k ? subs[(size_t) j + 1].dt - subs[(size_t) j].dt : stepS;
                        emitNote (ts + (int64_t) subs[(size_t) j].dt, ch, note, std::clamp ((int) std::lround (vel * subs[(size_t) j].vel), 1, 127), F, true,
                                  std::max<int64_t> (16, (int64_t) (gap * 0.85)), out, slot);
                    }
                }
                if (L.offBeats > 0)   // Tidal's off: the note again, later and transposed
                {
                    int on = note + L.offSemis;
                    if (L.quantize) on = map.scale.quantize (on);
                    emitNote (ts + (int64_t) (L.offBeats * c.samplesPerBeat()), ch, std::clamp (on, 0, 127), std::max (1, vel * 7 / 10), F, true,
                              (int64_t) (c.samplesPerBeat() * std::min (L.offBeats, rateBeats (g.rate))), out, slot);
                }
                // harmonise: aircraft near the focus bearing, intervals from altitude difference (one degree / 2000 ft)
                if (F && L.harmony > 0)
                {
                    int added = 0;
                    for (const auto& p : sky.planes)
                    {
                        if (&p == F || added >= L.harmony) continue;
                        const auto a = p.at (c.data0);
                        if (std::abs (geo::wrap180 (a.bearing - fa.bearing)) > L.sectorDeg * 0.5) continue;
                        const double dAlt = (has (p.altFt) ? p.altFt : 0) - (has (F->altFt) ? F->altFt : 0);
                        int steps = (int) std::lround (dAlt / 2000.0);
                        if (steps == 0) steps = (added % 2 == 0) ? 2 : -2;
                        steps = std::clamp (steps, -9, 9);
                        const int hn = std::clamp (map.scale.degreeToNote (map.scale.noteToDegree (note) + steps), 0, 127);
                        const int hv = std::clamp ((int) (vel * (0.55 + 0.35 * (1.0 - std::clamp (a.dist / map.radius, 0.0, 1.0)))), 1, 127);
                        emitNote (t, ch, hn, hv, &p, fixedLen, fixedSamples, out, slot);
                        ++added;
                    }
                }
                const int64_t spb = (int64_t) c.samplesPerBeat();
                // ratchet: squawk digit (cycling) repeats within a 1/8
                if (F && L.ratchet > 0 && F->squawkStr.size() == 4)
                {
                    const int digit = F->squawkStr[(size_t) (ratchetIdx++ % 4)] - '0';
                    const int reps = (int) std::lround (std::clamp (digit, 0, 7) * L.ratchet);
                    for (int r = 1; r <= reps; ++r)
                    {
                        const int64_t rt = t + (int64_t) (spb / 2 * r / (reps + 1));
                        emitNote (rt, ch, note, std::max (1, vel - 6 * r), F, true, spb / 2 / (reps + 1), out, slot);
                    }
                }
                // echo: sound travel time from the focus aircraft, scaled; one repeat per aircraft within the radius
                if (F && L.echo > 0)
                {
                    const double delay = std::clamp (fa.slant / geo::kSound * L.echoScale, 0.03, 4.0);
                    int n = 0;
                    for (const auto& p : sky.planes) { if (p.at (c.data0).dist < map.radius) ++n; }
                    n = std::min (n, L.echoMax);
                    double lvl = L.echo;
                    for (int r = 1; r <= n; ++r)
                    {
                        const int64_t et = t + (int64_t) (delay * r * c.sr);
                        // spherical spreading: -6 dB per doubling of distance, normalised to the focus distance
                        const int ev = std::clamp ((int) std::lround (vel * lvl), 1, 127);
                        emitNote (et, ch, note, ev, F, true, std::max<int64_t> (64, (int64_t) (delay * c.sr * 0.8)), out, slot);
                        lvl *= 0.5 + 0.3 * (1.0 - L.echo);
                    }
                }
                lastOut.store (note);
            }
            else if (st == 0x80 || (st == 0x90 && it->d2 == 0))
            {
                if (L.arp)
                {
                    for (int i = 0; i < heldN; ++i)
                        if (held[(size_t) i].ch == ch && held[(size_t) i].in == it->d1)
                        {
                            held[(size_t) i] = held[(size_t) (heldN - 1)]; --heldN; break;
                        }
                }
                auto& slot = outFor[(size_t) (ch * 128 + it->d1)];
                // a stumbled note may still be ahead of its release: the off never precedes its on
                const int64_t toff = std::max (t, slot.lastOn + 16);
                for (int k = 0; k < slot.n; ++k)
                    out.push ({ toff, (uint8_t) (0x80 | slot.ch[k]), slot.note[k], 0 });
                slot.n = 0;
            }
            else
            {
                // controllers, pitch bend (unless the Doppler owns it), aftertouch, program changes: through
                if (st == 0xE0 && L.doppler && F) continue;
                out.push ({ t, it->status, it->d1, it->d2 });
            }
        }

        // the radar arpeggio: held notes played as the beam crosses aircraft
        if (L.arp && heldN > 0)
        {
            const double per = std::max (0.25, L.sweepBeats);
            const double b0 = c.beat0, b1 = c.beatAt (c.s0 + c.n);
            const double a0 = b0 / per * 360.0, a1 = b1 / per * 360.0;
            int k = 0;
            for (const auto& p : sky.planes)
            {
                const auto at = p.at (c.data0);
                const double kk = std::ceil ((a0 - at.bearing) / 360.0);
                const double hitA = at.bearing + 360.0 * kk;
                if (hitA <= a0 || hitA > a1) { ++k; continue; }
                const int64_t t = std::clamp (c.sampleAtBeat (hitA / 360.0 * per), c.s0, c.s0 + c.n - 1);
                const auto& h = held[(size_t) (k % heldN)];
                int note = h.out;
                if (has (p.altFt)) note = std::clamp (note + 12 * (int) std::floor (p.altFt / 20000.0), 0, 127);
                const NoteOut no = map.note (p, at);
                const int vel = std::clamp ((h.vel + no.vel) / 2, 1, 127);
                Slot dummy;
                emitNote (t, h.ch, note, vel, &p, true, (int64_t) (c.samplesPerBeat() * rateBeats (g.rate)), out, dummy);
                ++k;
            }
        }
        else if (! L.arp) heldN = 0;
    }

    // ends everything that is waiting for a note-off (bypass, mode changes)
    void flush (int64_t t, EventQueue& out)
    {
        for (auto& s : outFor)
        {
            for (int k = 0; k < s.n; ++k) out.push ({ std::max (t, s.lastOn + 16), (uint8_t) (0x80 | s.ch[k]), s.note[k], 0 });
            s.n = 0;
        }
        heldN = 0;
    }

private:
    struct Held { uint8_t ch = 0, in = 0, out = 0, vel = 0; };
    std::array<Held, 32> held {};
    int heldN = 0;
    double lastBeam = -1;
    uint32_t ratchetIdx = 0;
    struct Slot { int n = 0; uint8_t ch[12] {}, note[12] {}; int64_t lastOn = 0; };
    std::array<SubHit, 48> subs {};
    std::array<Slot, 16 * 128> outFor {};

    static void mark (int, int, int) {}

    void emitNote (int64_t t, int ch, int note, int vel, const Plane* p, bool fixed, int64_t len, EventQueue& out, Slot& slot)
    {
        if (out.size() + 2 >= out.q.capacity()) return;   // never a note-on whose note-off could not be queued
        out.push ({ t, (uint8_t) (0x90 | ch), (uint8_t) note, (uint8_t) vel, p ? p->icao : 0 });
        hits.push ({ 0, p ? p->icao : 0, note, vel, ch, 0 });
        if (fixed) out.push ({ t + std::max<int64_t> (16, len), (uint8_t) (0x80 | ch), (uint8_t) note, 0 });
        else if (slot.n < 12) { slot.ch[slot.n] = (uint8_t) ch; slot.note[slot.n] = (uint8_t) note; ++slot.n; slot.lastOn = std::max (slot.lastOn, t); }
        else out.push ({ t + 4800, (uint8_t) (0x80 | ch), (uint8_t) note, 0 });
    }

    const Plane* focus (const Sky& sky, const LotseParams& L, const Clock& c) const
    {
        if (sky.planes.empty()) return nullptr;
        switch (L.focus)
        {
            case kFPicked:
            {
                const int i = sky.findIcao (L.picked);
                if (i >= 0) return &sky.planes[(size_t) i];
                return &sky.planes.front();
            }
            case kFHighest:
            {
                const Plane* b = nullptr;
                for (auto& p : sky.planes) if (has (p.altFt) && (! b || p.altFt > b->altFt)) b = &p;
                return b ? b : &sky.planes.front();
            }
            case kFAnomalous:
            {
                const Plane* b = &sky.planes.front();
                for (auto& p : sky.planes) if (p.anomaly > b->anomaly) b = &p;
                return b;
            }
            case kFBeam:
            {
                const double beam = beamDeg.load();
                const Plane* b = &sky.planes.front(); double bd = 1e9;
                for (auto& p : sky.planes)
                {
                    const double d = std::abs (geo::wrap180 (p.at (c.data0).bearing - beam));
                    if (d < bd) { bd = d; b = &p; }
                }
                return b;
            }
            default: return &sky.planes.front();
        }
    }
};

struct InEv { int offset; uint8_t status, d1, d2; };
}
