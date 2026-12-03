// 6 glyphs: every note scatters the letters of the aircraft that played it (callsign, then its flight level)
// from where the aircraft is. The letters are swept around the field by the beam's rotation, turn as they go,
// stay orange while fresh, then go grey and fade. Push them with the pointer.
#pragma once
#include "Page.h"

namespace ll::ui
{
class GlyphsPage : public Page
{
public:
    explicit GlyphsPage (Processor& p) : Page (p) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); showCrosshair = false; }
    juce::String title() const override { return "glyphs"; }
    juce::Colour background() const override { return col::ink; }

    void tick() override
    {
        if (! sky) return;
        const auto c = getLocalBounds().getCentre().toFloat();
        const float scale = (float) (std::min (getWidth(), getHeight()) * 0.48 / std::max (1000.0, sky->radiusM));
        auto& log = Processor::isLotse ? proc.lotse.hits : proc.gen.hits;
        const uint32_t total = log.count();
        if (total != lastCount)
        {
            const int k = (int) std::min<uint32_t> (24, total - lastCount);
            lastCount = total;
            log.recent (k, [&] (const Hit& h) {
                const int i = sky->findIcao (h.icao);
                juce::Point<float> at = c;
                juce::String text = noteName (h.note);
                if (i >= 0)
                {
                    const auto& p = sky->planes[(size_t) i];
                    const auto a = p.at (dataNow);
                    at = c + juce::Point<float> ((float) a.x, (float) -a.y) * scale;
                    text = juce::String (p.label()) + (has (p.altFt) && ! p.onGround ? juce::String ((int) std::round (p.altFt / 100)) : juce::String());
                }
                spawn (text, at, h.vel);
            });
        }
        const float dt = 1.0f / 60.0f;
        const float beamRate = (float) (2 * juce::MathConstants<double>::pi / std::max (0.5, sweepSeconds()));
        for (auto& q : parts)
        {
            const auto d = q.p - c;
            const float r = std::max (20.0f, d.getDistanceFromOrigin());
            // swirl: tangential pull at the beam's angular speed, a slow outward drift, damping
            const juce::Point<float> tang (-d.y / r, d.x / r);
            q.v += tang * (beamRate * r - (q.v.x * tang.x + q.v.y * tang.y)) * 0.6f * dt;
            q.v += d / r * 6.0f * dt;
            if (mouseIn)
            {
                const auto m = q.p - mouse.toFloat();
                const float md = m.getDistanceFromOrigin();
                if (md < 110 && md > 0.1f) q.v += m / md * (110 - md) * 9.0f * dt;
            }
            q.v *= 0.985f;
            q.p += q.v * dt;
            q.rot += q.spin * dt;
            q.age += dt;
        }
        parts.erase (std::remove_if (parts.begin(), parts.end(), [&] (const P& q) {
            return q.age > q.life || ! getLocalBounds().toFloat().expanded (120).contains (q.p); }), parts.end());
    }

    void draw (juce::Graphics& g) override
    {
        const auto& s = *sky;
        const auto c = getLocalBounds().getCentre().toFloat();
        const float scale = (float) (std::min (getWidth(), getHeight()) * 0.48 / std::max (1000.0, s.radiusM));
        // the quiet field: every aircraft as a faint callsign where it is
        g.setFont (mono (11));
        for (const auto& p : s.planes)
        {
            const auto a = p.at (dataNow);
            const auto pt = c + juce::Point<float> ((float) a.x, (float) -a.y) * scale;
            g.setColour (col::dimPaper.withAlpha (0.35f));
            g.drawSingleLineText (p.label(), (int) pt.x, (int) pt.y);
        }
        // the letters
        for (const auto& q : parts)
        {
            const float fresh = std::clamp (1.0f - q.age / 0.9f, 0.0f, 1.0f);
            const float fade = std::clamp ((q.life - q.age) / 2.0f, 0.0f, 1.0f);
            const juce::Colour colr = fresh > 0 ? col::orange.interpolatedWith (col::paper, 1 - fresh) : col::paper.interpolatedWith (col::dimPaper, std::min (1.0f, q.age / 6.0f));
            g.setColour (colr.withAlpha (fade));
            juce::Graphics::ScopedSaveState ss (g);
            g.addTransform (juce::AffineTransform::rotation (q.rot).translated (q.p));
            g.setFont (sans (q.size, true));
            g.drawSingleLineText (juce::String::charToString (q.ch), (int) (-q.size * 0.3f), (int) (q.size * 0.35f));
        }
        g.setColour (col::paper); g.setFont (mono (11));
        g.drawSingleLineText (juce::String ((int) parts.size()) + " glyphs", 16, getHeight() - 14);
    }

private:
    struct P { juce::Point<float> p, v; float rot, spin, size, age, life; juce::juce_wchar ch; };
    std::vector<P> parts;
    uint32_t lastCount = 0;
    juce::Random rng;

    double sweepSeconds() const
    {
        static const double sweeps[] = { 1, 2, 4, 8, 16, 32, 64 };
        const double beats = sweeps[std::clamp ((int) proc.apvts.getRawParameterValue ("sweep")->load(), 0, 6)];
        return beats * 60.0 / std::max (20.0, proc.bpmNow.load());
    }

    void spawn (const juce::String& text, juce::Point<float> at, int vel)
    {
        const float sz = 14.0f + vel / 127.0f * 30.0f;
        for (int i = 0; i < text.length(); ++i)
        {
            if (parts.size() > 1600) parts.erase (parts.begin());
            P q;
            q.p = at + juce::Point<float> (i * sz * 0.55f, 0);
            const float ang = rng.nextFloat() * 6.2832f;
            const float sp = 40 + rng.nextFloat() * 160;
            q.v = { std::cos (ang) * sp, std::sin (ang) * sp };
            q.rot = (rng.nextFloat() - 0.5f) * 0.6f;
            q.spin = (rng.nextFloat() - 0.5f) * 2.4f;
            q.size = sz * (0.8f + rng.nextFloat() * 0.5f);
            q.age = 0; q.life = 7 + rng.nextFloat() * 7;
            q.ch = text[i];
            parts.push_back (q);
        }
    }
};
}
