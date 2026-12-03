// 2 board: the departures board. One row per aircraft in the generator's order; changed values flap; the row being
// played is inverted with its step cells; aircraft on the ground are grey, like closed gates.
#pragma once
#include "Page.h"

namespace ll::ui
{
class BoardPage : public Page
{
public:
    using Page::Page;
    juce::String title() const override { return "board"; }
    juce::Colour background() const override { return col::paper; }

    void draw (juce::Graphics& g) override
    {
        const auto& s = *sky;
        const float W = (float) getWidth();
        const float rowH = juce::jlimit (22.0f, 34.0f, W / 44.0f);
        const auto f = mono (rowH * 0.8f);
        const float cw = width (f, "M");
        // order like the generator's board mode
        std::vector<int> idx;
        for (int i = 0; i < (int) s.planes.size(); ++i) idx.push_back (i);
        const int sortBy = Processor::isLotse ? 0 : (int) proc.apvts.getRawParameterValue ("sortBy")->load();
        std::sort (idx.begin(), idx.end(), [&] (int a, int b) {
            const auto& A = s.planes[(size_t) a]; const auto& B = s.planes[(size_t) b];
            if (A.onGround != B.onGround) return B.onGround;   // the flying first, the apron below
            const auto aa = A.at (dataNow), bb = B.at (dataNow);
            switch (sortBy)
            {
                case kSortBearing: return aa.bearing < bb.bearing;
                case kSortAltitude: return (has (A.altFt) ? A.altFt : 0) < (has (B.altFt) ? B.altFt : 0);
                case kSortCallsign: return A.label() < B.label();
                default: return aa.dist < bb.dist;
            }
        });
        const int playing = Processor::isLotse ? -1 : proc.gen.boardRow.load();
        const uint32_t playingIcao = (playing >= 0 && playing < (int) s.planes.size()) ? s.planes[(size_t) playing].icao : 0;
        const uint32_t picked = proc.picked.load();

        // header
        g.setColour (col::dimInk); g.setFont (mono (11));
        float x0 = 14;
        const float cols[] = { 0, 9, 14, 18, 22, 37, 43, 48, 53 };   // in characters
        const char* heads[] = { "flight", "type", "from", "to", "destination", "level", "kt", "phase", "note" };
        for (int c = 0; c < 9; ++c)
            g.drawSingleLineText (heads[c], (int) (x0 + cols[c] * cw), 16);
        float y = 24 - scroll;
        hoverRow = 0;
        auto& log = Processor::isLotse ? proc.lotse.hits : proc.gen.hits;
        std::unordered_map<uint32_t, int> lastNote;
        log.recent (64, [&] (const Hit& h) { if (h.icao && ! lastNote.count (h.icao)) lastNote[h.icao] = h.note; });

        for (int i : idx)
        {
            const auto& p = s.planes[(size_t) i];
            juce::Rectangle<float> r (0, y, W, rowH);
            y += rowH;
            if (r.getBottom() < 20 || r.getY() > getHeight()) continue;
            const bool isPlaying = p.icao == playingIcao;
            const bool hover = r.contains (mouse.toFloat()) && mouseIn;
            juce::Colour fg = p.onGround ? col::dim : col::ink;
            if (isPlaying) { g.setColour (col::ink); g.fillRect (r); fg = col::night; }
            else if (hover || p.icao == picked) { g.setColour (hover ? col::orange : col::grey); g.fillRect (r); fg = hover ? col::onOrange : col::ink; }
            if (hover) hoverRow = p.icao;
            const auto key = juce::String::toHexString ((int) p.icao);
            const auto alt = p.onGround ? juce::String ("GND") : (has (p.altFt) ? (p.altFt >= 18000 ? "FL" + juce::String ((int) std::round (p.altFt / 100)).paddedLeft ('0', 3) : juce::String ((int) std::round (p.altFt / 100) * 100)) : juce::String ("-"));
            const juce::String fields[] = {
                juce::String (p.label()).substring (0, 8),
                juce::String (p.type).substring (0, 4),
                juce::String (p.from).substring (0, 3), juce::String (p.to).substring (0, 3),
                juce::String (p.toCity.empty() ? (p.route.empty() ? std::string ("-") : p.route) : p.toCity).substring (0, 14),
                alt, juce::String ((int) std::round (p.gsKt)), phaseShort (p.phase),
                lastNote.count (p.icao) ? juce::String (noteName (lastNote[p.icao])) : juce::String() };
            g.setFont (f);
            for (int c = 0; c < 9; ++c)
            {
                const auto v = scr.get (key + juce::String (c), fields[c], now);
                g.setColour (c == 4 ? fg : fg);
                if (c == 4)   // destination right-aligned within its column, like the reel's city column
                    g.drawText (v, juce::Rectangle<float> (x0 + cols[4] * cw, r.getY(), 14 * cw, rowH), juce::Justification::centredRight, false);
                else
                    g.drawText (v, juce::Rectangle<float> (x0 + cols[c] * cw, r.getY(), 12 * cw, rowH), juce::Justification::centredLeft, false);
            }
            if (isPlaying)   // step cells: hollow squares, the current one filled
            {
                const float cx = x0 + 58 * cw, sz = rowH * 0.45f;
                for (int k = 0; k < 4; ++k)
                {
                    juce::Rectangle<float> cell (cx + k * (sz * 1.6f), r.getCentreY() - sz / 2, sz * 1.3f, sz);
                    g.setColour (col::night);
                    if (k == (int) std::fmod (proc.beatNow.load() * 4, 4.0)) g.fillRect (cell); else g.drawRect (cell, 1.0f);
                }
            }
            if (hover) want (r.withTrimmedLeft (x0 + cols[4] * cw).withWidth (14 * cw).reduced (0, 2),
                             p.from.empty() ? juce::String ("no route") : juce::String (p.fromCity) + " " + fx (p.routeFrac * 100, 0) + "%");
        }
        contentH = y + scroll;
        if (s.planes.empty())
        {
            g.setColour (col::dim); g.setFont (mono (rowH * 0.8f));
            g.drawText (s.error.empty() ? "waiting for traffic" : juce::String (s.error), getLocalBounds().toFloat(), juce::Justification::centred, false);
        }
    }

    void mouseUp (const juce::MouseEvent&) override { if (hoverRow) proc.picked.store (hoverRow); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        scroll = juce::jlimit (0.0f, std::max (0.0f, contentH - (float) getHeight() + 30), scroll - w.deltaY * 200);
    }

private:
    float scroll = 0, contentH = 0;
    uint32_t hoverRow = 0;
};
}
