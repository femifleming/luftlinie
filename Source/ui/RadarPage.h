// 1 radar: the hatched coast, the runways at true size, range rings, the turning beam, every aircraft at its
// filtered position (predicted to this instant), its 60-second projection, its trail; notes flash orange where
// they were played. Top left, in the specimen's list style: the airfield and its runways in use.
#pragma once
#include "Page.h"

namespace ll::ui
{
class RadarPage : public Page
{
public:
    using Page::Page;
    juce::String title() const override { return "radar"; }

    void draw (juce::Graphics& g) override
    {
        const auto& s = *sky;
        auto area = getLocalBounds();
        const float viewM = (float) (s.radiusM * zoom);
        pr.c = area.getCentre().toFloat() + pan;
        pr.pxPerM = (float) (std::min (area.getWidth(), area.getHeight()) * 0.5 / viewM);
        land.draw (g, s, pr, area, col::grey, col::ink, true);

        // range rings, labelled
        const double ringStep = niceStep (viewM / 3.0);
        for (double r = ringStep; r <= viewM * 1.5; r += ringStep)
        {
            const float rp = (float) (r * pr.pxPerM);
            juce::Path ring; ring.addEllipse (pr.c.x - rp, pr.c.y - rp, rp * 2, rp * 2);
            juce::Path d; const float dash[] = { 1.5f, 4.0f };
            juce::PathStrokeType (1.0f).createDashedStroke (d, ring, dash, 2);
            g.setColour (col::ink.withAlpha (0.45f)); g.fillPath (d);
            tag (g, juce::String ((int) std::round (r / 1000.0)) + " km", pr.c.x + rp + 2, pr.c.y, col::ink, col::night, 11);
        }
        g.setColour (col::ink.withAlpha (0.4f));
        g.drawLine (pr.c.x - 8, pr.c.y, pr.c.x + 8, pr.c.y, 1); g.drawLine (pr.c.x, pr.c.y - 8, pr.c.x, pr.c.y + 8, 1);

        // airports in view
        for (int ai : geography()->airportsNear (s.ref.lat, s.ref.lon, viewM * 1.5))
        {
            const auto& a = geography()->airports()[(size_t) ai];
            if (a.size == 'S') continue;
            geo::Enu enu ({ s.ref.lat, s.ref.lon, 0 });
            const auto v = enu.fwd ({ a.lat, a.lon, 0 });
            const auto p = pr.to (v.x, v.y);
            g.setColour (col::ink); g.setFont (monoMed (10));
            g.drawText (a.iata.empty() ? a.icao : a.iata, juce::Rectangle<float> (p.x + 6, p.y + 4, 60, 12), juce::Justification::topLeft, false);
        }

        // the beam
        const double beam = Processor::isLotse ? proc.lotse.beamDeg.load() : proc.gen.beamDeg.load();
        const int mode = Processor::isLotse ? -1 : (int) proc.apvts.getRawParameterValue ("mode")->load();
        if (Processor::isLotse || mode == kGSweep)
        {
            const float R = (float) (viewM * 1.6 * pr.pxPerM);
            const auto tip = pr.c + juce::Point<float> (std::sin ((float) geo::rad (beam)), -std::cos ((float) geo::rad (beam))) * R;
            g.setColour (col::ink); g.drawLine ({ pr.c, tip }, 1.2f);
            const float rr = (float) (viewM * pr.pxPerM) * 0.98f;
            const auto at = pr.c + juce::Point<float> (std::sin ((float) geo::rad (beam)), -std::cos ((float) geo::rad (beam))) * rr;
            g.setColour (col::orange); g.fillRect (at.x - 3, at.y - 3, 6.0f, 6.0f);
            tag (g, "B " + fx (beam, 0).paddedLeft ('0', 3), at.x + 6, at.y, col::orange, col::onOrange, 12);
        }

        auto& log = Processor::isLotse ? proc.lotse.hits : proc.gen.hits;
        const uint32_t total = log.count();
        // detect new hits by count
        if (total != lastCount)
        {
            int k = (int) std::min<uint32_t> (64, total - lastCount);
            log.recent (k, [&] (const Hit& h) { if (h.icao) { auto& f = flash[h.icao]; f.t = now; f.note = h.note; } });
            lastCount = total;
        }

        const uint32_t picked = proc.picked.load();
        const Plane* hoverPlane = nullptr; float hoverD = 14;
        for (const auto& p : s.planes)
        {
            const auto a = p.at (dataNow);
            const auto pt = pr.to (a.x, a.y);
            if (! area.toFloat().expanded (40).contains (pt)) continue;
            // trail
            g.setColour (col::ink.withAlpha (0.55f));
            for (size_t i = 0; i < p.trail.size(); i += 2)
            {
                const auto q = pr.to (p.trail[i].x, p.trail[i].y);
                g.fillRect (q.x - 0.6f, q.y - 0.6f, 1.2f, 1.2f);
            }
            // 60 s projection
            const auto f = p.at (dataNow + 60);
            dashedLine (g, { pt, pr.to (f.x, f.y) }, col::ink.withAlpha (0.8f), 2, 2, 1);
            const auto fl = flash.find (p.icao);
            const double since = fl != flash.end() ? now - fl->second.t : 99;
            const bool hot = since < 0.9;
            const float sz = p.onGround ? 4.0f : (p.category7 == 4 ? 7.0f : 5.5f);
            if (hot)
            {
                const float grow = (float) (1.0 - since / 0.9);
                g.setColour (col::orange); g.fillRect (pt.x - sz / 2 - 3 * grow, pt.y - sz / 2 - 3 * grow, sz + 6 * grow, sz + 6 * grow);
                tag (g, noteName (fl->second.note), pt.x + 8, pt.y - 12, col::orange, col::onOrange, 13);
            }
            g.setColour (col::ink);
            if (p.onGround) g.drawRect (pt.x - sz / 2, pt.y - sz / 2, sz, sz, 1.0f);
            else g.fillRect (pt.x - sz / 2, pt.y - sz / 2, sz, sz);
            if (! p.emergency.empty()) tag (g, "SQK " + juce::String (p.squawkStr), pt.x + 8, pt.y + 14, col::night, col::orange, 12);
            // label
            if ((! p.onGround || zoom < 0.3) && (zoom < 1.6 || std::hypot (a.x, a.y) < viewM * 0.6))
            {
                g.setFont (mono (11)); g.setColour (col::ink);
                g.drawSingleLineText (p.label(), (int) pt.x + 7, (int) pt.y + 4);
                g.setFont (mono (9.5f)); g.setColour (col::dimInk);
                g.drawSingleLineText (p.onGround ? "GND" : juce::String ((int) std::round ((has (p.altFt) ? p.altFt : 0) / 100.0)).paddedLeft ('0', 3) + " " + phaseShort (p.phase),
                                      (int) pt.x + 7, (int) pt.y + 14);
            }
            if (p.icao == picked)
                measure (g, juce::Rectangle<float> (pt.x - 9, pt.y - 9, 18, 18), dms (p.lat, p.lon));
            const float d = pt.getDistanceFrom (mouse.toFloat());
            if (d < hoverD) { hoverD = d; hoverPlane = &p; }
        }
        if (hoverPlane)
        {
            const auto a = hoverPlane->at (dataNow);
            const auto pt = pr.to (a.x, a.y);
            want (juce::Rectangle<float> (pt.x - 8, pt.y - 8, 16, 16).expanded (2),
                  juce::String (a.dist / 1000.0, 1) + " km  " + deg (a.bearing));
            hovered = hoverPlane->icao;
        }
        else hovered = 0;

        drawList (g, s);
    }

    void drawList (juce::Graphics& g, const Sky& s)
    {
        // the airfield, its runways in use, the counts: big grotesk rows, orange for the busiest
        float y = 14;
        g.setColour (col::ink.withAlpha (0.55f)); g.setFont (sans (30));
        tw.set (juce::String (s.refName), now);
        auto title = tw.shown (now);
        g.drawSingleLineText (title, 16, (int) y + 26);
        if (tw.cursor (now))
        {
            const float x = 16 + width (sans (30), title) + 2;
            g.setColour (col::ink); g.fillRect (x, y + 2, 16.0f, 30.0f);
        }
        y += 44;
        int shown = 0;
        for (const auto& u : s.runways)
        {
            if (shown >= 4) break;
            const auto line = juce::String (u.airport) + " " + juce::String (u.runway) + (u.arrivals ? "  arr" : "  dep");
            juce::Rectangle<float> r (10, y, 330, 34);
            if (shown == 0) { g.setColour (col::orange); g.fillRect (r); }
            g.setColour (shown == 0 ? col::onOrange : col::ink); g.setFont (sans (26));
            g.drawText (line, r.reduced (6, 0), juce::Justification::centredLeft, false);
            g.setFont (mono (22));
            g.drawText (juce::String (u.votes), r.reduced (6, 0), juce::Justification::centredRight, false);
            want (r, juce::String (deg (u.heading)));
            y += 38; ++shown;
        }
        const auto rows = { std::pair<juce::String, juce::String> { "aircraft", juce::String ((int) s.planes.size()) },
                            { "landings / h", juce::String ((int) s.landingsPerHour) },
                            { "take-offs / h", juce::String ((int) s.takeoffsPerHour) } };
        for (auto& [k, v] : rows)
        {
            juce::Rectangle<float> r (10, y, 330, 30);
            g.setColour (col::ink); g.setFont (sans (22));
            g.drawText (k, r.reduced (6, 0), juce::Justification::centredLeft, false);
            g.setFont (mono (20));
            g.drawText (scr.get ("l" + k, v, now), r.reduced (6, 0), juce::Justification::centredRight, false);
            want (r, k == "aircraft" ? fx (s.radiusM / 1000.0, 0) + " km" : "1 h");
            y += 32;
        }
        // scale bar bottom left
        const double bar = niceStep (s.radiusM * zoom / 3.0);
        const float bp = (float) (bar * pr.pxPerM);
        const float by = (float) getHeight() - 22;
        g.setColour (col::ink); g.fillRect (16.0f, by, bp, 2.0f);
        g.fillRect (16.0f, by - 4, 1.0f, 6.0f); g.fillRect (16.0f + bp, by - 4, 1.0f, 6.0f);
        g.setFont (mono (10)); g.drawSingleLineText (fx (bar / 1000.0, 0) + " km", 20 + (int) bp, (int) by + 4);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mouseWasDraggedSinceMouseDown()) return;
        if (hovered) proc.picked.store (hovered);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        Page::mouseDrag (e);
        pan += (e.position - lastDrag);
        lastDrag = e.position;
    }
    void mouseDown (const juce::MouseEvent& e) override { lastDrag = e.position; }
    void mouseDoubleClick (const juce::MouseEvent&) override { zoom = 1; pan = {}; }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        zoom = juce::jlimit (0.08, 3.0, zoom * std::pow (0.85, (double) w.deltaY * 6.0));
    }

private:
    Projection pr;
    LandLayer land;
    double zoom = 1.0;
    juce::Point<float> pan, lastDrag;
    uint32_t hovered = 0;
    struct Flash { double t = -100; int note = 0; };
    std::unordered_map<uint32_t, Flash> flash;
    uint32_t lastCount = 0;
    Typewriter tw;

    static double niceStep (double m)
    {
        const double steps[] = { 1000, 2000, 5000, 10000, 20000, 25000, 50000, 100000, 200000 };
        for (double s : steps) if (s >= m) return s;
        return 200000;
    }
};
}
