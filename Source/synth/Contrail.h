// Contrail: Luftlinie's built-in voice, so the instrument sounds on its own (the MIDI goes out regardless).
// Two-operator FM (ratio 1:2, index from velocity, decaying) over band-passed noise (the "air" of a passing jet,
// louder for heavier aircraft), an ADSR, constant-power pan from the aircraft's bearing and a per-voice pitch bend
// that carries the Doppler shift. 16 voices, oldest stolen; the output passes a soft limiter, so it cannot clip.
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
    }
    void noteOff (int ch, int note) { for (auto& v : voices) if (v.active && v.gate && v.ch == ch && v.note == note) v.gate = false; }
    void bend (int ch, float semis) { for (auto& v : voices) if (v.active && v.ch == ch) v.bendTarget = semis; }
    void allOff() { for (auto& v : voices) v.gate = false; }

    void render (float* L, float* R, int n, float level)
    {
        for (auto& v : voices)
        {
            if (! v.active) continue;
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
    static float soft (float x)
    {
        const float a = std::abs (x);
        if (a < 0.5f) return x;
        return std::copysign (0.5f + 0.48f * std::tanh ((a - 0.5f) / 0.48f), x);
    }
    struct Voice
    {
        bool active = false, gate = false;
        int ch = 0, note = 60, stage = 0;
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
