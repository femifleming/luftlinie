// 7 type: the focus aircraft as a poster. Three huge lines typed in with a block cursor (callsign, where it is
// going, its level), the changing digit measured in orange; below, the phases counted like the specimen's
// weight list (Lux 3 / Vivid 5 ...), the busiest number in an orange box.
#pragma once
#include "Page.h"

namespace ll::ui
{
class TypePage : public Page
{
public:
    using Page::Page;
    juce::String title() const override { return "type"; }
    juce::Colour background() const override { return col::night; }

    void draw (juce::Graphics& g) override
    {
        const auto& s = *sky;
        const Plane* p = focusPlane();
        const float W = (float) getWidth(), H = (float) getHeight();
        const float split = W * 0.58f;
        juce::String l1 = "no traffic", l2 = juce::String (s.refName), l3 = "-";
        if (p)
        {
            l1 = juce::String (flightNumber (p->callsign).empty() ? p->label() : flightNumber (p->callsign));
            l2 = p->toCity.empty() ? juce::String (geo::compass8 (p->track)) + "-bound" : juce::String (p->toCity);
            l3 = p->onGround ? juce::String ("ground") : (has (p->altFt) ? (p->altFt >= 18000 ? "FL" + juce::String ((int) std::round (p->altFt / 100)) : juce::String ((int) std::round (p->altFt / 10) * 10) + " ft") : juce::String ("-"));
        }
        if (p && p->icao != shown) { shown = p->icao; t0 = now; }
        const juce::String lines[] = { l1, l2, l3 };
        float h = std::min (H / 4.2f, split / 5.2f);
        for (int i = 0; i < 3; ++i)
        {
            const float fit = fitH (lines[i], split - 40, h);
            const auto f = sans (fit, true);
            tws[i].set (lines[i], std::max (t0 + i * 0.4, now));   // the level (line 3) flaps instead of retyping
            juce::String shownText = i == 2 ? scr.get ("lvl", lines[i], now) : tws[i].shown (now);
            const float y = 24 + i * h * 1.04f;
            g.setColour (col::ink); g.setFont (f);
            g.drawSingleLineText (shownText, 24, (int) (y + fit * 0.8f));
            if (i < 2 && tws[i].cursor (now))
            {
                const float x = 24 + width (f, shownText) + 6;
                g.fillRect (x, y + fit * 0.08f, fit * 0.42f, fit * 0.82f);
            }
            const juce::Rectangle<float> box (24, y, width (f, shownText), fit * 0.95f);
            if (i == 2 && ! scr.settled ("lvl", now)) measure (g, box.expanded (4), juce::String (lastLvl));
            want (box, juce::String ((int) box.getWidth()) + " px");
            if (i == 2 && scr.settled ("lvl", now)) lastLvl = lines[i];
        }
        // the phase list
        const char* names[] = { "Ground", "Take-off", "Climb", "Cruise", "Descent", "Approach", "Landing", "Holding" };
        int best = 0; for (int k = 1; k < kNumPhases; ++k) if (s.phaseCount[k] > s.phaseCount[best]) best = k;
        const float rh = std::min ((H - 40) / 8.0f, 64.0f);
        const auto f = sans (rh * 0.7f);
        for (int k = 0; k < kNumPhases; ++k)
        {
            juce::Rectangle<float> r (split + 30, 20 + k * rh, W - split - 50, rh);
            g.setColour (col::ink); g.setFont (f);
            g.drawText (names[k], r, juce::Justification::centredLeft, false);
            const auto num = juce::String (s.phaseCount[k]);
            const float nw = width (f, num) + 12;
            juce::Rectangle<float> nr (r.getRight() - nw, r.getY() + rh * 0.12f, nw, rh * 0.76f);
            if (k == best && s.phaseCount[k] > 0) { g.setColour (col::orange); g.fillRect (nr); g.setColour (col::onOrange); }
            g.drawText (scr.get ("ph" + juce::String (k), num, now), nr, juce::Justification::centred, false);
            g.setColour (col::ink.withAlpha (0.18f)); g.fillRect (r.getX(), r.getBottom() - 1, r.getWidth(), 1.0f);
            want (r, fx (s.planes.empty() ? 0.0 : 100.0 * s.phaseCount[k] / (double) s.planes.size(), 0) + " %");
        }
    }

private:
    uint32_t shown = 0;
    double t0 = 0;
    Typewriter tws[3];
    juce::String lastLvl;
    static float fitH (const juce::String& s, float w, float h)
    {
        const float sw = width (sans (h, true), s);
        return sw <= w ? h : h * w / sw;
    }
};
}
