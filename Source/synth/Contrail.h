// Contrail: Luftlinie's built-in voice, so the instrument sounds on its own (the MIDI goes out regardless).
// Two-operator FM (ratio 1:2, index from velocity, decaying) over band-passed noise (the "air" of a passing jet,
// louder for heavier aircraft), an ADSR, constant-power pan from the aircraft's bearing and a per-voice pitch bend
// that carries the Doppler shift. 16 voices, oldest stolen; the output passes a soft limiter, so it cannot clip.
// Channel 10 plays FM percussion instead, the recipes from Mesker's Autechre thesis (ch. 5): kick = harmonicity 3,
// index 1.7 with a falling pitch; snare = 500 Hz, harmonicity 1.97, index ramp 10 -> 0, plus noise; hats = 2500 Hz,
// harmonicity 3.96, index 10 -> 5, plus high noise; rim = an impulse click; cymbal = long inharmonic FM + noise.
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace ll
{
class Contrail
{
public:
    void prepare (double sampleRate) { sr = sampleRate; for (auto& v : voices) v = Voice(); }

    void noteOn (int ch, int note, int vel, float pan, float bendSemis, float air)
    {
        Voice* v = nullptr;
        for (auto& x : voices) if (! x.active) { v = &x; break; }
        if (v == nullptr) { v = &voices[0]; for (auto& x : voices) if (x.age > v->age) v = &x; }
        *v = Voice();
        v->active = true; v->ch = ch; v->note = note; v->vel = vel / 127.0f;
        v->pan = std::clamp (pan, -1.0f, 1.0f); v->bend = bendSemis; v->air = std::clamp (air, 0.0f, 1.0f);
        v->gate = true; v->age = 0; v->seed = 0x1234567u + (uint32_t) note * 977u;
        v->drum = ch == 9 ? drumKind (note) : kNone;
    }
    void noteOff (int ch, int note) { for (auto& v : voices) if (v.active && v.gate && v.ch == ch && v.note == note) v.gate = false; }
    void bend (int ch, float semis) { for (auto& v : voices) if (v.active && v.ch == ch) v.bendTarget = semis; }
    void allOff() { for (auto& v : voices) v.gate = false; }

    void render (float* L, float* R, int n, float level)
    {
        for (auto& v : voices)
        {
            if (! v.active) continue;
            if (v.drum != kNone) { renderDrum (v, L, R, n); continue; }
            for (int i = 0; i < n; ++i)
            {
                v.bend += (v.bendTarget - v.bend) * 0.0008f;
                const double f = 440.0 * std::pow (2.0, (v.note + v.bend - 69.0) / 12.0);
                // envelope: 6 ms attack, 350 ms decay to 55 %, 700 ms release
                if (v.gate) { v.env = v.stage == 0 ? v.env + (float) (1.0 / (0.006 * sr)) : v.env + (0.55f - v.env) * (float) (1.0 / (0.35 * sr)); if (v.env >= 1) { v.env = 1; v.stage = 1; } }
                else v.env *= (float) std::exp (-1.0 / (0.7 * sr / 6.9));
                v.idx *= 0.99995f;
                const double inc = f / sr;
                v.pm += inc * 2.0; v.pm -= std::floor (v.pm);
                v.pc += inc; v.pc -= std::floor (v.pc);
                const float mod = (float) std::sin (6.283185307 * v.pm) * (0.6f + 2.4f * v.vel) * v.idx;
                float s = (float) std::sin (6.283185307 * v.pc + mod);
                // air: white noise through a resonant band-pass at 3x the fundamental
                v.seed = v.seed * 1664525u + 1013904223u;
                const float w = (float) ((v.seed >> 9) / 4194304.0 - 1.0);
                const float g = (float) std::min (0.9, 2.0 * std::sin (3.14159265 * std::min (0.45, 3.0 * inc)));
                v.lp += g * v.bp; v.bp += g * (w - v.lp - 0.35f * v.bp);
                s += v.bp * 0.5f * v.air;
                const float a = s * v.env * (0.25f + 0.75f * v.vel) * 0.18f;
                const float pl = std::cos ((v.pan + 1) * 0.785398f), pr = std::sin ((v.pan + 1) * 0.785398f);
                L[i] += a * pl; R[i] += a * pr;
                ++v.age;
            }
            if (! v.gate && v.env < 1e-4f) v.active = false;
        }
        for (int i = 0; i < n; ++i)   // soft limiter: tanh above -6 dBFS, ceiling 0.98
        {
            L[i] = soft (L[i] * level); R[i] = soft (R[i] * level);
        }
    }
    int activeVoices() const { int k = 0; for (auto& v : voices) k += v.active; return k; }

private:
    enum Drum { kNone, kKick, kTom, kSnare, kClap, kHat, kOpenHat, kRim, kCymbal };
    static int drumKind (int note)
    {
        switch (note)
        {
            case 35: case 36: return kKick;
            case 41: case 43: case 45: case 47: case 48: case 50: return kTom;
            case 38: case 40: return kSnare;
            case 39: return kClap;
            case 42: case 44: return kHat;
            case 46: return kOpenHat;
            case 37: return kRim;
            case 49: case 51: case 52: case 55: case 57: return kCymbal;
            default: return kHat;
        }
    }
    struct Voice;
    void renderDrum (Voice& v, float* L, float* R, int n)
    {
        // per kind: carrier Hz, harmonicity, index start -> end, amp decay s, noise level, noise band (x carrier), pitch drop
        struct K { double f, h, i0, i1, dec, noise, band, drop; };
        static const K ks[] = { {}, { 52, 3.0, 1.7, 0.2, 0.42, 0.02, 2, 3.0 }, { 110, 3.0, 1.4, 0.2, 0.32, 0.04, 2, 1.6 },
                                { 500, 1.97, 10, 0, 0.16, 0.55, 6, 0.3 }, { 900, 1.97, 6, 0, 0.12, 0.8, 2.5, 0 },
                                { 2500, 3.96, 10, 5, 0.045, 0.6, 3, 0 }, { 2500, 3.96, 10, 5, 0.38, 0.6, 3, 0 },
                                { 1700, 1.5, 4, 0, 0.012, 0.3, 2, 0 }, { 3150, 1.414, 8, 3, 1.4, 0.45, 2.2, 0 } };
        const auto& k = ks[std::clamp (v.drum, 1, 8)];
        const double ageS0 = v.age / sr;
        for (int i = 0; i < n; ++i)
        {
            const double t = ageS0 + i / sr;
            const double env = std::exp (-t / k.dec) * (t < 0.0015 ? t / 0.0015 : 1.0);
            const double tone = v.drum == kKick || v.drum == kTom ? std::exp2 ((v.note - 36) / 24.0) : 1.0;
            const double f = k.f * tone * (1.0 + k.drop * std::exp (-t / 0.03));
            const double idx = k.i1 + (k.i0 - k.i1) * std::exp (-t / (k.dec * 0.5));
            v.pm += f * k.h / sr; v.pm -= std::floor (v.pm);
            v.pc += f / sr; v.pc -= std::floor (v.pc);
            float s = (float) std::sin (6.283185307 * v.pc + idx * std::sin (6.283185307 * v.pm));
            v.seed = v.seed * 1664525u + 1013904223u;
            const float w = (float) ((v.seed >> 9) / 4194304.0 - 1.0);
            const float g = (float) std::min (0.9, 2.0 * std::sin (3.14159265 * std::min (0.45, k.band * f / sr)));
            v.lp += g * v.bp; v.bp += g * (w - v.lp - 0.5f * v.bp);
            s = s * (float) (1.0 - k.noise) + (v.bp * 1.4f) * (float) k.noise;
            if (v.drum == kRim && v.age + i < 24) s += 0.9f;   // the click
            if (v.drum == kClap) s *= (float) (t < 0.03 ? (std::fmod (t, 0.01) < 0.004 ? 1.0 : 0.3) : 1.0);
            const float a = s * (float) env * (0.3f + 0.7f * v.vel) * 0.32f;
            const float pl = std::cos ((v.pan + 1) * 0.785398f), pr = std::sin ((v.pan + 1) * 0.785398f);
            L[i] += a * pl; R[i] += a * pr;
            if (env < 1e-4 && t > 0.01) { v.active = false; break; }
        }
        v.age += n;
        if (v.age / sr > 6.0) v.active = false;
    }
    static float soft (float x)
    {
        const float a = std::abs (x);
        if (a < 0.5f) return x;
        return std::copysign (0.5f + 0.48f * std::tanh ((a - 0.5f) / 0.48f), x);
    }
    struct Voice
    {
        bool active = false, gate = false;
        int ch = 0, note = 60, stage = 0, drum = 0;
        float vel = 0.8f, pan = 0, bend = 0, bendTarget = 0, env = 0, idx = 1, air = 0.3f;
        double pc = 0, pm = 0;
        float lp = 0, bp = 0;
        uint32_t seed = 1;
        int64_t age = 0;
    };
    std::array<Voice, 16> voices {};
    double sr = 48000;
};
}
