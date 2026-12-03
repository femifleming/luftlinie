// 5 flows: what has been learned, set like the specimen's table of minerals. Left: the flows (number, symbol,
// formula with subscripts, name on the right). Middle: the Markov transitions between flows. Right: the traffic
// compass that became the scale, and the phase model's learned means.
#pragma once
#include "Page.h"

namespace ll::ui
{
class FlowsPage : public Page
{
public:
    using Page::Page;
    juce::String title() const override { return "flows"; }
    juce::Colour background() const override { return col::paper; }

    void draw (juce::Graphics& g) override
    {
        const auto& s = *sky;
        const auto& F = s.fleet;
        const float W = (float) getWidth(), H = (float) getHeight();
        const float colW = W * 0.5f;
        const float rowH = std::min (34.0f, (H - 40) / 12.0f);
        const auto f = mono (rowH * 0.62f);
        // who is playing now: the flows of the most recent hits
        std::array<int, kFlows> lit {};
        auto& log = Processor::isLotse ? proc.lotse.hits : proc.gen.hits;
        log.recent (6, [&] (const Hit& h) { const int i = s.findIcao (h.icao); if (i >= 0 && s.planes[(size_t) i].flow >= 0) lit[(size_t) s.planes[(size_t) i].flow]++; });
        std::array<int, kFlows> members {};
        for (auto& p : s.planes) if (p.flow >= 0) members[(size_t) p.flow]++;
        const auto rank = F.altitudeRank();
        Mapper map; map.prepare (proc.mapParams(), s);

        g.setColour (col::dimInk); g.setFont (mono (11));
        g.drawSingleLineText ("learned flows  " + juce::String ((int) F.observations) + " observations", 16, 18);
        float y = 28;
        for (int k = 0; k < kFlows; ++k)
        {
            juce::Rectangle<float> r (8, y, colW - 16, rowH);
            y += rowH;
            const auto& fl = F.flows[(size_t) k];
            if (! fl.alive) { g.setColour (col::dim); g.setFont (f); g.drawText (juce::String (k + 1).paddedLeft (' ', 2) + "  --", r, juce::Justification::centredLeft, false); continue; }
            const double trk = F.flowTrack (k), alt = F.flowAltFt (k);
            const juce::String sym = juce::String (geo::compass8 (trk)) + juce::String ((int) std::round (std::max (0.0, alt) / 1000.0));
            const auto formula = "FL_" + juce::String ((int) std::round (std::max (0.0, alt) / 100.0)) + " T_" + juce::String ((int) std::round (trk)) + " n_" + juce::String (members[(size_t) k]);
            const bool on = lit[(size_t) k] > 0;
            const bool hover = r.contains (mouse.toFloat()) && mouseIn;
            g.setFont (f);
            g.setColour (col::ink);
            g.drawText (juce::String (k + 1).paddedLeft (' ', 2), r.withWidth (30), juce::Justification::centredLeft, false);
            juce::Rectangle<float> symR (r.getX() + 34, r.getY() + 2, width (f, sym) + 8, rowH - 4);
            if (on || hover) { g.setColour (on ? col::orange : col::ink); g.fillRect (symR); }
            g.setColour (on ? col::onOrange : (hover ? col::night : col::ink));
            g.drawText (sym, symR, juce::Justification::centred, false);
            drawSub (g, formula, r.getX() + 120, r.getCentreY() + f.getHeight() * 0.32f, f, col::ink);
            g.setColour (col::ink);
            const int deg = map.scale.noteToDegree (map.scale.map01 (rank[(size_t) k] / (double) (kFlows - 1), map.P.low, map.P.high));
            g.drawText (juce::String (phaseName (F.flowPhase (k))) + "  " + noteName (map.scale.degreeToNote (deg)), r, juce::Justification::centredRight, false);
            if (hover) want (symR, juce::String (std::sqrt (fl.var[0] + fl.var[1]) * 40, 1) + " km");
        }

        // Markov transitions (rows: from, columns: to), cell darkness = probability; the current context outlined
        const float gx = 16, gy = y + 26, cell = std::min ((colW - 40) / (Fleet::S + 1), (H - gy - 30) / (Fleet::S + 1));
        g.setColour (col::dimInk); g.setFont (mono (11));
        g.drawSingleLineText ("sequence model  p(next | previous) in sweep order    H = " + juce::String (F.entropy (kFlows, kFlows), 2) + " bit", 16, (int) gy - 8);
        for (int a = 0; a < Fleet::S; ++a)
            for (int b = 0; b < Fleet::S; ++b)
            {
                const double pr = F.prob (kFlows, a, b);
                juce::Rectangle<float> c (gx + (b + 1) * cell, gy + a * cell, cell - 2, cell - 2);
                g.setColour (col::ink.withAlpha ((float) std::clamp (pr * 1.4, 0.04, 1.0)));
                g.fillRect (c);
                if (c.contains (mouse.toFloat())) want (c, juce::String (pr, 3));
            }
        g.setFont (mono (std::max (8.0f, cell * 0.45f))); g.setColour (col::ink);
        for (int a = 0; a < Fleet::S; ++a)
            g.drawText (a < kFlows ? juce::String (a + 1) : juce::String ("-"), juce::Rectangle<float> (gx, gy + a * cell, cell, cell), juce::Justification::centred, false);

        // right column: the traffic compass -> pitch classes
        const float cx = colW + colW * 0.5f, cy = H * 0.34f, R = std::min (colW * 0.36f, H * 0.27f);
        double mx = 1e-9; for (double v : F.sector) mx = std::max (mx, v);
        static const char* pcs[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const uint16_t mask = scaleMask (kScTraffic, s.scaleMask);
        const int root = (int) proc.apvts.getRawParameterValue ("root")->load();
        g.setColour (col::dimInk); g.setFont (mono (11));
        g.drawSingleLineText ("traffic direction -> traffic scale (circle of fifths)", (int) (colW + 16), 18);
        for (int k = 0; k < 12; ++k)
        {
            const float a0 = (float) geo::rad (k * 30.0), a1 = (float) geo::rad (k * 30.0 + 30);
            const float len = (float) (F.sector[(size_t) k] / mx);
            const int pc = (k * 7) % 12;
            const bool in = mask & (1 << pc);
            juce::Path wedge;
            wedge.addPieSegment (cx - R * len, cy - R * len, 2 * R * len, 2 * R * len, a0 + 0.03f, a1 - 0.03f, 0.18f);
            g.setColour (in ? col::orange : col::ink.withAlpha (0.25f)); g.fillPath (wedge);
            juce::Path outline; outline.addPieSegment (cx - R, cy - R, 2 * R, 2 * R, a0 + 0.03f, a1 - 0.03f, 0.18f);
            g.setColour (col::ink); g.strokePath (outline, juce::PathStrokeType (0.6f));
            const float am = (a0 + a1) / 2;
            g.setFont (mono (13));
            g.drawText (pcs[(pc + root) % 12], juce::Rectangle<float> (cx + std::sin (am) * (R + 18) - 14, cy - std::cos (am) * (R + 18) - 8, 28, 16), juce::Justification::centred, false);
            if (wedge.contains (mouse.toFloat())) want (wedge.getBounds(), juce::String (k * 30) + "-" + juce::String (k * 30 + 30) + juce::String::fromUTF8 ("\xc2\xb0"));
        }
        // phase model: learned means vs priors
        float py = cy + R + 44;
        g.setColour (col::dimInk); g.setFont (mono (11));
        g.drawSingleLineText ("phase model (learned)     gs kt    agl ft    vs ft/min    now", (int) (colW + 16), (int) py);
        py += 6;
        const float ph = std::min (24.0f, (H - py - 10) / 8.0f);
        for (int k = 0; k < kNumPhases; ++k)
        {
            const auto row = juce::String (phaseName (k)).paddedRight (' ', 10)
                           + fx (std::pow (10.0, modelMean (k, 0)), 0).paddedLeft (' ', 10)
                           + fx (modelMean (k, 1) * 1000, 0).paddedLeft (' ', 10)
                           + fx (modelMean (k, 2) * 1000, 0).paddedLeft (' ', 12)
                           + juce::String (s.phaseCount[k]).paddedLeft (' ', 7);
            juce::Rectangle<float> r (colW + 8, py + k * ph, colW - 16, ph);
            const bool busiest = s.phaseCount[k] > 0 && k == busiestPhase (s);
            if (busiest) { g.setColour (col::orange); g.fillRect (r); }
            g.setColour (busiest ? col::onOrange : col::ink); g.setFont (mono (ph * 0.62f));
            g.drawText (row, r.reduced (8, 0), juce::Justification::centredLeft, false);
        }
    }

private:
    double modelMean (int k, int d) const { return sky->phaseModel.g[(size_t) k].m[d]; }
    static int busiestPhase (const Sky& s) { int b = 0; for (int k = 1; k < kNumPhases; ++k) if (s.phaseCount[k] > s.phaseCount[b]) b = k; return b; }
};
}
