// Scales, quantisation, note names, and the sample-accurate event queue both plug-ins write into.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace ll
{
enum ScaleId { kScTraffic, kScMajor, kScMinor, kScDorian, kScPhrygian, kScLydian, kScMixolydian, kScHarmMinor,
               kScPentMaj, kScPentMin, kScWhole, kScChromatic, kNumScales };
inline const char* scaleName (int s)
{
    static const char* n[] = { "traffic", "major", "minor", "dorian", "phrygian", "lydian", "mixolydian", "harm. minor",
                               "penta major", "penta minor", "whole tone", "chromatic" };
    return (s >= 0 && s < kNumScales) ? n[s] : "?";
}
inline uint16_t scaleMask (int s, uint16_t traffic)
{
    auto m = [] (std::initializer_list<int> pcs) { uint16_t v = 0; for (int p : pcs) v |= (uint16_t) (1 << p); return v; };
    switch (s)
    {
        case kScTraffic:    return traffic ? traffic : m ({ 0, 2, 4, 7, 9 });
        case kScMajor:      return m ({ 0, 2, 4, 5, 7, 9, 11 });
        case kScMinor:      return m ({ 0, 2, 3, 5, 7, 8, 10 });
        case kScDorian:     return m ({ 0, 2, 3, 5, 7, 9, 10 });
        case kScPhrygian:   return m ({ 0, 1, 3, 5, 7, 8, 10 });
        case kScLydian:     return m ({ 0, 2, 4, 6, 7, 9, 11 });
        case kScMixolydian: return m ({ 0, 2, 4, 5, 7, 9, 10 });
        case kScHarmMinor:  return m ({ 0, 2, 3, 5, 7, 8, 11 });
        case kScPentMaj:    return m ({ 0, 2, 4, 7, 9 });
        case kScPentMin:    return m ({ 0, 3, 5, 7, 10 });
        case kScWhole:      return m ({ 0, 2, 4, 6, 8, 10 });
        default:            return 0xfff;
    }
}

struct Scale
{
    uint16_t mask = 0xfff;
    int root = 0;
    std::array<int, 12> pcs {}; int count = 0;

    void set (uint16_t m, int r)
    {
        mask = m ? m : 1; root = ((r % 12) + 12) % 12; count = 0;
        for (int i = 0; i < 12; ++i) if (mask & (1 << i)) pcs[(size_t) count++] = i;
    }
    bool contains (int note) const { return mask & (1 << ((((note - root) % 12) + 12) % 12)); }
    // nearest note in the scale (ties go down)
    int quantize (int note) const
    {
        for (int d = 0; d < 12; ++d)
        {
            if (contains (note - d)) return note - d;
            if (contains (note + d)) return note + d;
        }
        return note;
    }
    // degree index (can be negative / beyond count) -> MIDI note, degree 0 = root of octave 0 (note 'root')
    int degreeToNote (int degree) const
    {
        const int oct = (int) std::floor ((double) degree / count);
        const int idx = degree - oct * count;
        return root + 12 * oct + pcs[(size_t) idx];
    }
    int noteToDegree (int note) const   // nearest degree at or below
    {
        const int q = quantize (note);
        const int rel = q - root;
        const int oct = (int) std::floor (rel / 12.0);
        const int pc = rel - oct * 12;
        int idx = 0;
        for (int i = 0; i < count; ++i) if (pcs[(size_t) i] == pc) idx = i;
        return oct * count + idx;
    }
    // map 0..1 onto the scale notes between lo and hi
    int map01 (double u, int lo, int hi) const
    {
        const int dl = noteToDegree (lo), dh = std::max (dl, noteToDegree (hi));
        const int d = dl + (int) std::lround (std::clamp (u, 0.0, 1.0) * (dh - dl));
        return std::clamp (degreeToNote (d), 0, 127);
    }
};

inline std::string noteName (int n)
{
    static const char* nm[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    if (n < 0 || n > 127) return "-";
    return std::string (nm[n % 12]) + std::to_string (n / 12 - 1);
}
inline double noteHz (double n) { return 440.0 * std::pow (2.0, (n - 69.0) / 12.0); }

// a MIDI event at an absolute sample time
struct Ev
{
    int64_t t = 0;
    uint8_t status = 0, d1 = 0, d2 = 0;
    uint32_t icao = 0;   // which aircraft caused it (UI, internal synth)
    float pan = 0, bend = 0;
    uint8_t mem = 0;     // played from Memory's loop (neither recorded again nor held back)
};

// fixed-capacity time-ordered queue (no allocation on the audio thread after construction)
class EventQueue
{
public:
    EventQueue() { q.reserve (8192); }
    bool push (const Ev& e)
    {
        if (q.size() >= q.capacity()) return false;
        auto it = std::upper_bound (q.begin(), q.end(), e.t, [] (int64_t t, const Ev& x) { return t < x.t; });
        q.insert (it, e);
        return true;
    }
    template <typename F> void popUntil (int64_t tEnd, F&& f)
    {
        size_t n = 0;
        while (n < q.size() && q[n].t < tEnd) { f (q[n]); ++n; }
        if (n) q.erase (q.begin(), q.begin() + (long) n);
    }
    template <typename F> void forEach (F&& f) { for (auto& e : q) f (e); }
    void removeIf (bool (*pred) (const Ev&)) { q.erase (std::remove_if (q.begin(), q.end(), pred), q.end()); }
    void clear() { q.clear(); }
    size_t size() const { return q.size(); }
    std::vector<Ev> q;
};

// reference counts for every sounding (channel, note), so overlapping sources never cut each other off
struct NoteLedger
{
    std::array<uint8_t, 16 * 128> count {};
    uint8_t& at (int ch, int n) { return count[(size_t) ((ch & 15) * 128 + (n & 127))]; }
    void clear() { count.fill (0); }
    int sounding() const { int s = 0; for (auto c : count) s += c > 0; return s; }
};

inline uint32_t hash32 (uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352d; x ^= x >> 15; x *= 0x846ca68b; x ^= x >> 16;
    return x;
}
inline double hash01 (uint32_t a, uint32_t b) { return (hash32 (a * 0x9e3779b9u ^ hash32 (b)) & 0xffffff) / 16777216.0; }
}
