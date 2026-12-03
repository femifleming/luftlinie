// 3 flight: one aircraft in full. Left, the nested headline blocks (paper, grey, ink, orange), typed in when the
// focus changes; right, the flight-card table, every value measured or derived, flapping when it changes.
#pragma once
#include "Page.h"

namespace ll::ui
{
class FlightPage : public Page
{
public:
    using Page::Page;
    juce::String title() const override { return "flight"; }
    juce::Colour background() const override { return col::paper; }

    void draw (juce::Graphics& g) override
    {
        const Plane* p = focusPlane();
        const float W = (float) getWidth(), H = (float) getHeight();
        const float split = std::round (W * 0.46f);
        if (p == nullptr)
        {
            g.setColour (col::ink); g.setFont (sans (40));
            g.drawText (sky->error.empty() ? "no aircraft in range" : juce::String (sky->error), getLocalBounds().reduced (30), juce::Justification::centredLeft, true);
            return;
        }
        if (p->icao != shownIcao) { shownIcao = p->icao; t0 = now; }
        const auto* al = airlineFor (p->callsign);
        const auto* ti = p->info;
        const juce::String lines[] = {
            al ? juce::String (al->name) : juce::String (p->desc.empty() ? (p->reg.empty() ? "unknown operator" : p->reg) : p->desc),
            p->from.empty() ? juce::String (geo::compass8 (p->track)) + "-bound" : juce::String (p->fromCity) + " " + juce::String::fromUTF8 ("\xe2\x86\x92") + " " + juce::String (p->toCity),
            ti ? juce::String (ti->name) : (p->type.empty() ? juce::String ("type unknown") : juce::String (p->type)),
            juce::String (flightNumber (p->callsign)).isEmpty() ? juce::String (p->label()) : juce::String (flightNumber (p->callsign)) };
        const juce::Colour bgs[] = { col::paper, col::grey, col::night, col::orange };
        const float bh = std::min (H / 4.6f, 92.0f);
        for (int i = 0; i < 4; ++i)
        {
            const float inset = i * std::round (bh * 0.35f);
            juce::Rectangle<float> r (inset, i * bh, split - inset, i == 3 ? H - 3 * bh : bh);
            g.setColour (bgs[i]); g.fillRect (r);
            tws[i].set (lines[i], t0 + i * 0.35);
            const auto shown = tws[i].shown (now);
            const auto f = sans (std::min (bh * 0.62f, fitHeight (lines[i], r.getWidth() - 24, bh * 0.62f)), i == 3);
            g.setColour (col::on (bgs[i]));
            g.setFont (f);
            g.drawSingleLineText (shown, (int) r.getX() + 12, (int) (r.getY() + bh * 0.72f));
            if (tws[i].cursor (now) && now >= tws[i].t0)
            {
                const float x = r.getX() + 12 + width (f, shown) + 3;
                g.setColour (col::on (bgs[i]));
                g.fillRect (x, r.getY() + bh * 0.18f, f.getHeight() * 0.5f, bh * 0.66f);
            }
            want (r, juce::String ((int) r.getWidth()) + " px");
        }
        // under the blocks, in the orange field: the big altitude
        {
            juce::Rectangle<float> r (3 * std::round (bh * 0.35f), 4 * bh, split - 3 * std::round (bh * 0.35f), H - 4 * bh);
            const auto alt = p->onGround ? juce::String ("on the ground") : (has (p->altFt) ? spaced (std::round (p->altFt / 25) * 25) + " ft" : juce::String ("-"));
            g.setColour (col::onOrange); g.setFont (sans (std::min (r.getHeight() * 0.3f, 64.0f)));
            g.drawText (scr.get ("bigalt", alt, now), r.reduced (12), juce::Justification::topLeft, false);
            g.setFont (mono (16));
            const auto phase = juce::String (phaseName (p->phase)) + "  " + fx (p->phaseConf * 100, 0) + "%";
            g.drawText (scr.get ("bigphase", phase, now), r.reduced (12).withTrimmedTop (r.getHeight() * 0.32f), juce::Justification::topLeft, false);
            // the phase posterior as a bar code of eight cells
            const float cw = (r.getWidth() - 24) / 8.0f;
            for (int k = 0; k < 8; ++k)
            {
                juce::Rectangle<float> cell (r.getX() + 12 + k * cw, r.getBottom() - 46, cw - 3, 26);
                g.setColour (col::onOrange); g.drawRect (cell, 1.0f);
                if (k == p->phase) g.fillRect (cell.reduced (3));
                g.setFont (mono (9)); g.drawText (phaseShort (k), cell.translated (0, 27).withHeight (11), juce::Justification::centredLeft, false);
            }
        }

        // the table, on the grey field
        g.setColour (col::grey); g.fillRect (juce::Rectangle<float> (split, 0, W - split, H));
        const auto a = p->at (dataNow);
        auto num = [] (double v, int d = 0) { return has (v) ? fx (v, d) : juce::String ("-"); };
        std::vector<std::pair<juce::String, juce::String>> rows = {
            { al ? juce::String (al->name) : juce::String ("Callsign"), juce::String (flightNumber (p->callsign)) },
            { "From", p->from.empty() ? juce::String ("-") : juce::String (p->from) },
            { "To", p->to.empty() ? juce::String ("-") : juce::String (p->to) },
            { "Route flown", p->routeFrac >= 0 ? juce::String (p->routeFrac * 100, 1) + " %" : juce::String ("-") },
            { "Aircraft", p->type.empty() ? juce::String ("-") : juce::String (p->type) },
            { "Length, m", ti ? juce::String (ti->length, 2) : juce::String ("-") },
            { "Wingspan, m", ti ? juce::String (ti->span, 2) : juce::String ("-") },
            { "Seats", ti && ti->seats > 0 ? juce::String (ti->seats) : juce::String ("-") },
            { "Registration", p->reg.empty() ? juce::String ("-") : juce::String (p->reg) },
            { "ICAO address", juce::String (hexOf (p->icao)).toUpperCase() },
            { "Squawk", p->squawkStr.empty() ? juce::String ("-") : juce::String (p->squawkStr) + (p->emergency.empty() ? "" : " " + juce::String (p->emergency)) },
            { "Selected alt, ft", num (p->navAlt) },
            { "Ground speed, kt", num (p->gsKt) },
            { "Mach", num (p->mach, 3) },
            { "Vertical, ft/min", num (std::round (p->vrateFpm / 10) * 10) },
            { "Track", deg (p->track, 1) },
            { "Turn, deg/s", num (p->turnRate, 2) },
            { "Wind", has (p->windKt) ? deg (p->windDir) + " " + fx (p->windKt, 0) + " kt" : juce::String ("-") },
            { "Outside air, C", num (p->oat) },
            { "Distance, km", juce::String (a.dist / 1000.0, 2) },
            { "Bearing", deg (a.bearing, 1) },
            { "Elevation", deg (a.elev, 2) },
            { "Radial, m/s", (a.radial >= 0 ? "+" : "") + juce::String (a.radial, 1) },
            { "Flow", sky->fleet.flowName (p->flow) },
            { "Anomaly", juce::String (p->anomaly, 2) + juce::String::fromUTF8 (" \xcf\x83") },
            { "Position error, m", juce::String (p->posSigma, 1) },
            { "Last report, s", juce::String (std::max (0.0, dataNow - (p->t0)), 1) },
        };
        const float rowH = std::max (18.0f, std::min (30.0f, (H - 16) / (float) rows.size()));
        const auto f = mono (rowH * 0.78f);
        float y = 8;
        for (size_t i = 0; i < rows.size(); ++i)
        {
            juce::Rectangle<float> r (split + 16, y, W - split - 28, rowH);
            const bool hover = r.contains (mouse.toFloat()) && mouseIn;
            if (hover) { g.setColour (col::orange); g.fillRect (r); }
            g.setFont (f);
            g.setColour (hover ? col::onOrange : (i == 0 ? col::ink : col::ink.withAlpha (0.86f)));
            g.drawText (rows[i].first, r.reduced (4, 0), juce::Justification::centredLeft, false);
            g.drawText (scr.get ("r" + juce::String ((int) i), rows[i].second, now), r.reduced (4, 0), juce::Justification::centredRight, false);
            if (hover) want (r.withTrimmedLeft (r.getWidth() - width (f, rows[i].second) - 10).reduced (0, 1), juce::String ((int) width (f, rows[i].second)) + " px");
            y += rowH;
        }
    }

private:
    uint32_t shownIcao = 0;
    double t0 = 0;
    Typewriter tws[4];
    static float fitHeight (const juce::String& s, float w, float h)
    {
        const float sw = width (sans (h), s);
        return sw <= w ? h : h * w / sw;
    }
};
}
