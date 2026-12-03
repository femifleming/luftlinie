// 4 tuner: the Doppler. For the nearest aircraft: the note it maps to, how sharp or flat its motion makes it
// (approaching = sharp), the shifted frequency, and a ruler with the needle where the pitch really is.
#pragma once
#include "Page.h"

namespace ll::ui
{
class TunerPage : public Page
{
public:
    using Page::Page;
    juce::String title() const override { return "tuner"; }

    void draw (juce::Graphics& g) override
    {
        const auto& s = *sky;
        Mapper map;
        map.prepare (proc.mapParams(), s);
        const float W = (float) getWidth(), H = (float) getHeight();
        const int n = std::min<int> ((int) s.planes.size(), 7);
        if (n == 0) { g.setColour (col::ink); g.setFont (mono (28)); g.drawText ("Tuned  0.00  -", getLocalBounds().reduced (24), juce::Justification::topLeft, false); return; }
        const float rowH = (H - 20) / 7.0f;
        const float textH = std::min (rowH * 0.42f, W / 26.0f);
        const auto f = mono (textH);
        for (int i = 0; i < n; ++i)
        {
            const auto& p = s.planes[(size_t) i];
            const auto a = p.at (dataNow);
            const auto no = map.note (p, a);
            const double cents = no.cents;
            const double hz = noteHz (no.note + cents / 100.0);
            const float y = 10 + i * rowH;
            const juce::String word = std::abs (cents) < 0.5 ? "Tuned" : (cents > 0 ? "Sharp" : "Flat ");
            const auto line = word + " " + juce::String (std::abs (cents), 2).paddedLeft (' ', 6) + " " + juce::String (hz, 2).paddedLeft (' ', 8) + " Hz";
            juce::Rectangle<float> tr (20, y, W - 40, textH * 1.25f);
            g.setColour (col::ink); g.setFont (f);
            g.drawText (scr.get ("t" + juce::String (i), line, now), tr, juce::Justification::centredLeft, false);
            g.setFont (mono (textH * 0.42f)); g.setColour (col::dimInk);
            g.drawText (juce::String (p.label()) + "  " + juce::String (noteName (no.note)) + "  " + (a.radial >= 0 ? "+" : "") + juce::String (a.radial, 1) + " m/s",
                        tr, juce::Justification::centredRight, false);
            // the ruler: +-100 cents across, minor every 5, mid every 25, major at 0
            const float ry = y + textH * 1.45f, rw = W - 40;
            g.setColour (col::ink);
            g.fillRect (20.0f, ry + 14, rw, 1.0f);
            for (int c = -100; c <= 100; c += 5)
            {
                const float x = 20 + (c + 100) / 200.0f * rw;
                const float h = c == 0 ? 14.0f : (c % 25 == 0 ? 9.0f : 5.0f);
                g.fillRect (x, ry + 14 - h, 1.0f, h);
            }
            auto& gl = needles[(size_t) i];
            const float target = 20 + (float) (std::clamp (cents, -100.0, 100.0) + 100) / 200.0f * rw;
            const float x = gl.to (target, 0.18f);
            g.fillRect (x - 1, ry - 10, 2.0f, 26.0f);
            if (std::abs (cents) > 100) tag (g, cents > 0 ? ">100" : "<-100", cents > 0 ? 20 + rw - 40 : 22, ry - 4, col::orange, col::onOrange, 12);
            want (juce::Rectangle<float> (x - 5, ry - 12, 10, 30), juce::String (cents, 2) + " ct");
            want (tr, juce::String (no.note) + "  " + juce::String (noteHz (no.note), 2) + " Hz");
        }
    }

private:
    std::array<Glide, 8> needles {};
};
}
