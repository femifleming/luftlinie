// 8 lanes: the rhythm. Luftlinie: the sky as Autechre's probability grid (8 altitude bands x 16 bearing sectors), the
// columns as wide as the swing / spiral / distance rates make each step, the playhead, each lane's mode and length,
// the last hit's event type, Farkmell's repeat table along the bottom. Both: the nine event types, as the focus
// aircraft weights them, each drawn as its sub-hits on a timeline.
#pragma once
#include "Page.h"

namespace ll::ui
{
class LanesPage : public Page
{
public:
    explicit LanesPage (Processor& p) : Page (p)
    {
        showCrosshair = false;
        auto& s = p.apvts;
        if (! Processor::isLotse)
            for (auto id : { "mode", "div", "divUp", "warp", "stumble", "swing", "spiral", "micro", "pdWarp", "squeeze", "durs",
                             "restart", "every", "everyOp", "degrade", "offT", "offSemis", "events", "bounce", "drums", "density",
                             "memory", "memBars", "memRenew" })
                addParam (s, id);
        else
            for (auto id : { "events", "bounce", "rate", "degrade", "offT", "offSemis", "stumble", "focus", "memory", "memBars", "memRenew" })
                addParam (s, id);
    }
    juce::String title() const override { return "lanes"; }
    juce::Colour background() const override { return col::night; }

    void resized() override
    {
        const int rh = juce::jlimit (18, 28, (getHeight() - 40) / 25);
        int y = 14;
        for (auto& r : rows) { r->setBounds (getWidth() - colW() - 16, y, colW(), rh); r->textH = rh * 0.6f; y += rh + 2; }
    }

    void draw (juce::Graphics& g) override
    {
        const float W = (float) getWidth() - colW() - 30, H = (float) getHeight();
        const float evH = std::min (190.0f, H * 0.28f);
        if (! Processor::isLotse) { grid (g, { 20, 14, W - 20, H - evH - 64 }); memoryStrip (g, { 20, H - evH - 54, W - 20, 30 }); }
        else
        {
            // the last event, large, flapping in like the board
            const int e = proc.lotse.lastEvent.load();
            const float y = 14 + 9 * 40.0f + 40, h = std::min (96.0f, (H - y) * 0.45f);
            g.setColour (col::ink); g.setFont (mono (h));
            g.drawText (scr.get ("ev", e < 0 ? juce::String ("-") : juce::String (eventTypeName (e)), now), juce::Rectangle<float> (20, y, W - 20, h * 1.2f), juce::Justification::centredLeft, false);
            g.setColour (col::dimInk); g.setFont (mono (12));
            g.drawText ("last input note  " + (proc.lotse.lastIn.load() >= 0 ? juce::String (noteName (proc.lotse.lastIn.load())) : juce::String ("-"))
                        + "   out  " + (proc.lotse.lastOut.load() >= 0 ? juce::String (noteName (proc.lotse.lastOut.load())) : juce::String ("-")),
                        juce::Rectangle<float> (20, y + h * 1.25f, W - 20, 16), juce::Justification::centredLeft, false);
            memoryStrip (g, { 20, std::min (H - 40, y + h * 1.25f + 30), W - 20, 30 });
        }
        events (g, Processor::isLotse ? juce::Rectangle<float> (20, 14, W - 20, std::min (H - 28, 14 + 9 * 40.0f)) : juce::Rectangle<float> (20, H - evH - 10, W - 20, evH));
    }

    // a lane's label: click = next mode (shift / right = previous), wheel = length
    void mouseUp (const juce::MouseEvent& e) override
    {
        const int l = laneAt (e.position);
        if (l < 0) return;
        const bool back = e.mods.isShiftDown() || e.mods.isPopupMenu();
        auto* prm = proc.apvts.getParameter ("ln" + juce::String (l + 1) + "mode");
        const int m = ((int) P (("ln" + juce::String (l + 1) + "mode").toRawUTF8()) + (back ? kNumLaneModes - 1 : 1)) % kNumLaneModes;
        prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 ((float) m)); prm->endChangeGesture();
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const int l = laneAt (e.position);
        if (l < 0 || w.deltaY == 0) return;
        const auto id = "ln" + juce::String (l + 1) + "len";
        auto* prm = proc.apvts.getParameter (id);
        const int v = juce::jlimit (1, 16, (int) P (id.toRawUTF8()) + (w.deltaY > 0 ? 1 : -1));
        prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 ((float) v)); prm->endChangeGesture();
    }

private:
    std::vector<std::unique_ptr<ParamRow>> rows;
    std::array<juce::Rectangle<float>, kLanes> labelRects {};
    int colW() const { return juce::jlimit (240, 340, getWidth() / 4); }
    float P (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }
    void addParam (juce::AudioProcessorValueTreeState& s, const juce::String& id)
    {
        if (s.getParameter (id) == nullptr) return;
        rows.push_back (std::make_unique<ParamRow> (s, id, juce::String()));
        addAndMakeVisible (*rows.back());
    }
    int laneAt (juce::Point<float> p) const { for (int l = 0; l < kLanes; ++l) if (labelRects[(size_t) l].contains (p)) return l; return -1; }

    std::array<Glide, kLanes> flash {};
    std::array<Glide, kSteps + 1> xg {};
    SkyMatrix mtx;
    Glide head;

    void grid (juce::Graphics& g, juce::Rectangle<float> r)
    {
        auto& v = proc.gen.view;
        const bool on = (int) P ("mode") == kGLanes;
        // the matrix from the sky as it is now (the generator reads the same once per cycle)
        Mapper mp; mp.prepare (proc.mapParams(), *sky);
        mtx.build (*sky, dataNow, mp.radius, P ("density"));
        RhythmParams R; R.swing = P ("swing"); R.spiral = P ("spiral"); R.microRate = P ("micro");
        R.pdWarp = P ("pdWarp"); R.squeeze = P ("squeeze"); R.durs = P ("durs");
        std::array<double, kSteps + 1> pos {};
        stepPositions (R, mtx, pos);
        const float labelW = std::min (250.0f, r.getWidth() * 0.24f);
        const float gx = r.getX() + labelW, gw = r.getWidth() - labelW;
        const float rowH = (r.getHeight() - 70) / kLanes;
        const float fT = juce::jlimit (10.0f, 15.0f, rowH * 0.34f);
        // column edges from the cycle's step positions
        std::array<float, kSteps + 1> xs {};
        for (int i = 0; i <= kSteps; ++i) xs[(size_t) i] = xg[(size_t) i].to (gx + gw * (float) pos[(size_t) i], 0.2f);
        // header: bearing sectors
        g.setFont (mono (10)); g.setColour (col::dimInk);
        for (int s = 0; s < kSteps; s += 2)
            g.drawText (deg (s * 360.0 / kSteps), juce::Rectangle<float> (xs[(size_t) s] + 2, r.getY(), 40, 14), juce::Justification::centredLeft, false);
        g.drawText (on ? "lanes  " + juce::String (P ("div"), 0) + "/" + juce::String (P ("divUp"), 0) + " per beat" : "mode is not lanes",
                    juce::Rectangle<float> (r.getX(), r.getY(), labelW, 14), juce::Justification::centredLeft, false);
        const int step = v.step.load();
        const double beat = proc.beatNow.load();
        const float top = r.getY() + 18;
        for (int l = kLanes - 1; l >= 0; --l)   // high cruise on top, the apron at the bottom
        {
            const float y = top + (kLanes - 1 - l) * rowH;
            labelRects[(size_t) l] = { r.getX(), y, labelW - 6, rowH };
            const auto si = juce::String (l + 1);
            const int mode = (int) P (("ln" + si + "mode").toRawUTF8());
            const int len = (int) P (("ln" + si + "len").toRawUTF8());
            g.setColour (col::ink); g.setFont (mono (fT));
            g.drawText (si + " " + juce::String (bandName (l)), juce::Rectangle<float> (r.getX(), y, labelW, rowH * 0.5f), juce::Justification::bottomLeft, false);
            g.setColour (col::dimInk); g.setFont (mono (fT * 0.78f));
            juce::String sub = laneModeName (mode);
            if (mode == kLmGrid) sub << " /" << juce::String (std::max (1, (int) std::lround (len * P ("warp"))));
            if (mode == kLmEuclid) sub << " " << len;
            if (P ("drums") > 0.5f) sub << "  " << juce::MidiMessage::getRhythmInstrumentName (drumNote (l));
            g.drawText (sub, juce::Rectangle<float> (r.getX(), y + rowH * 0.5f, labelW - 8, rowH * 0.45f), juce::Justification::topLeft, false);
            for (int s = 0; s < kSteps; ++s)
            {
                const float p = mtx.prob[(size_t) l][(size_t) s];
                const juce::Rectangle<float> c (xs[(size_t) s] + 1, y + 2, xs[(size_t) s + 1] - xs[(size_t) s] - 2, rowH - 4);
                g.setColour (col::paper); g.fillRect (c);
                if (mode == kLmProb && p > 0.004f)
                {
                    const float h = c.getHeight() * p;
                    g.setColour (col::ink.withAlpha (0.25f + 0.6f * p));
                    g.fillRect (c.withTop (c.getBottom() - h));
                }
                if (mode == kLmTable && mtx.table[(size_t) s] == l) { g.setColour (col::ink); g.fillRect (c.reduced (c.getWidth() * 0.3f, c.getHeight() * 0.3f)); }
                if (mode == kLmEuclid)
                {
                    const int n = std::clamp (len, 1, kSteps);
                    if (s < n) { g.setColour (col::dim); g.drawRect (c.reduced (2), 1.0f); }
                    if (euclid (std::min (mtx.count[(size_t) l], n), n, s % n, v.restartStart.load())) { g.setColour (col::ink); g.fillRect (c.reduced (c.getWidth() * 0.3f, c.getHeight() * 0.3f)); }
                }
                want (c, si + "/" + juce::String (s + 1) + "  p " + juce::String (p, 2));
            }
            // the last hit: flashes orange, with its event type
            const double ago = beat - v.firedAt[(size_t) l].load();
            const float fl = flash[(size_t) l].to (ago >= 0 && ago < 0.25 ? 1.0f : 0.0f, ago >= 0 && ago < 0.25 ? 1.0f : 0.12f);
            const int fs = v.firedStep[(size_t) l].load();
            if (fl > 0.02f && fs >= 0 && fs < kSteps)
            {
                const juce::Rectangle<float> c (xs[(size_t) fs] + 1, y + 2, xs[(size_t) fs + 1] - xs[(size_t) fs] - 2, rowH - 4);
                g.setColour (col::orange.withAlpha (fl)); g.fillRect (c);
                if (fl > 0.5f) { g.setColour (col::onOrange); g.setFont (monoMed (std::min (fT, c.getWidth() * 0.5f))); g.drawText (eventTypeGlyph (v.firedType[(size_t) l].load()), c, juce::Justification::centred, false); }
            }
        }
        // the playhead
        if (step >= 0 && step < kSteps && on)
        {
            const float x = head.to (xs[(size_t) step], 0.5f);
            g.setColour (col::orange);
            g.fillRect (x, top - 4, 2.0f, rowH * kLanes + 4);
            tag (g, juce::String (step + 1), x + 3, top - 16, col::orange, col::onOrange, 12);
        }
        // restart marker
        if ((int) P ("restart") > 0)
        {
            const int rs = v.restartStart.load();
            g.setColour (col::ink); g.setFont (mono (10));
            g.setColour (col::orange);
            g.fillRect (xs[(size_t) rs], top + rowH * kLanes, 2.0f, 6.0f);
            g.drawText ("restart", juce::Rectangle<float> (xs[(size_t) rs] + 4, top + rowH * kLanes, 60, 10), juce::Justification::centredLeft, false);
        }
        // warp: where the playhead rushes (or drags), at the nearest aircraft's bearing
        const double k = std::max (1e-6, pos[kSteps]);   // squeezed: the steps end at pos[kSteps], then silence
        if (std::abs (P ("pdWarp")) > 0.004f && on)
        {
            const float x = gx + gw * (float) (mtx.warpAt * k);
            g.setColour (col::orange.withAlpha (0.55f));
            for (float yy = top; yy < top + rowH * kLanes; yy += 6) g.fillRect (x, yy, 1.0f, 3.0f);
            const juce::String who = sky->planes.empty() ? juce::String ("-") : juce::String (sky->planes.front().label());
            tag (g, (P ("pdWarp") > 0 ? "rush " : "drag ") + who, x + 3, top + rowH * kLanes - 14, col::orange, col::onOrange, 10);
        }
        if (k < 0.999 && on)
        {
            const float x0 = xs[kSteps], x1 = gx + gw;
            g.setColour (col::dim);
            for (float xx = x0 + 4; xx < x1; xx += 7) g.fillRect (xx, top, 1.0f, rowH * kLanes);
            g.setColour (col::dimInk); g.setFont (mono (10));
            g.drawText ("silence  crowd " + juce::String (juce::roundToInt (mtx.crowd * 100)) + "%", juce::Rectangle<float> (x0 + 6, top + 2, x1 - x0 - 8, 12),
                        juce::Justification::centredLeft, false);
            want (juce::Rectangle<float> (x0, top, x1 - x0, rowH * kLanes), "squeezed  1/" + juce::String (1.0 / k, 2) + " of the cycle");
        }
        // the repeat table
        const float ty = top + rowH * kLanes + 16;
        g.setFont (mono (10)); g.setColour (col::dimInk);
        g.drawText ("table", juce::Rectangle<float> (r.getX(), ty, labelW, 12), juce::Justification::centredLeft, false);
        for (int s = 0; s < kSteps; ++s)
        {
            const int t = mtx.table[(size_t) s];
            g.setColour (t < 0 ? col::dim : col::ink);
            g.drawText (t < 0 ? "-" : juce::String (t + 1), juce::Rectangle<float> (xs[(size_t) s], ty, xs[(size_t) s + 1] - xs[(size_t) s], 12), juce::Justification::centred, false);
        }
        // durations: each step's 25..400 %, picked by the n-th nearest aircraft
        if (P ("durs") > 0.004f)
        {
            g.setColour (col::dimInk);
            g.drawText ("dur x step", juce::Rectangle<float> (r.getX(), ty + 14, labelW, 12), juce::Justification::centredLeft, false);
            for (int s = 0; s < kSteps; ++s)
            {
                const int d = mtx.dur[(size_t) s];
                g.setColour (d == 3 ? col::dim : (d > 3 ? col::ink : col::dimInk));
                const juce::Rectangle<float> c (xs[(size_t) s], ty + 14, xs[(size_t) s + 1] - xs[(size_t) s], 12);
                g.drawText (juce::CharPointer_UTF8 (durationName (d)), c, juce::Justification::centred, false);
                if (s < (int) sky->planes.size()) want (c, juce::String (juce::roundToInt (durationOf (d) * 100)) + " %  " + juce::String (sky->planes[(size_t) s].label()));
            }
        }
    }

    // memory (TATAT's Liv-Mem): the loop, where it is, whose it is
    void memoryStrip (juce::Graphics& g, juce::Rectangle<float> r)
    {
        auto& m = proc.memory;
        const float amt = P ("memory");
        const int st = m.state.load(), n = m.notes.load();
        const int oi = sky->findIcao (m.owner.load());
        juce::String head = "memory  ";
        if (amt <= 0.004f) head << "off  recording " << n << " notes";
        else if (st == 1) head << juce::roundToInt (amt * 100) << "% loop  " << n << " notes" << (oi >= 0 ? "  held for " + juce::String (sky->planes[(size_t) oi].label()) : juce::String());
        else if (st == 2) head << "renewing: new traffic, recording";
        else head << "recording the first loop";
        if (m.renewals.load() > 0) head << "  renewed " << m.renewals.load();
        g.setColour (amt > 0.004f ? col::ink : col::dimInk); g.setFont (mono (10));
        g.drawText (scr.get ("mem", head, now), r.removeFromTop (13), juce::Justification::centredLeft, false);
        const auto bar = r.reduced (0, 3);
        g.setColour (col::paper); g.fillRect (bar);
        g.setColour (amt > 0.004f ? col::ink : col::dimInk);
        for (auto& mk : m.marks)
        {
            const float f = mk.load();
            if (f < 0) break;
            g.fillRect (bar.getX() + bar.getWidth() * f, bar.getY() + 2, 1.5f, bar.getHeight() - 4);
        }
        g.setColour (st == 1 && amt > 0.004f ? col::orange : col::dimInk);
        g.fillRect (bar.getX() + bar.getWidth() * (float) m.phase.load(), bar.getY() - 1, 2.0f, bar.getHeight() + 2);
        want (bar, juce::String (m.windowBeats.load() / 4, 0) + " bar loop");
    }

    void events (juce::Graphics& g, juce::Rectangle<float> r)
    {
        const Plane* F = focusPlane();
        if (Processor::isLotse)   // Lotse's own focus (nearest, beam, highest...) rather than the picked aircraft
        {
            const int fi = sky->findIcao (proc.lotse.focusIcao.load());
            if (fi >= 0) F = &sky->planes[(size_t) fi];
        }
        const auto w = F ? eventWeights (*F) : std::array<double, kNumEventTypes> { 1, 0, 0, 0, 0, 0, 0, 0, 0 };
        double sum = 0; for (double x : w) sum += x;
        const int last = Processor::isLotse ? proc.lotse.lastEvent.load() : -1;
        g.setColour (col::dimInk); g.setFont (mono (10));
        g.drawText ("event types" + (F ? juce::String ("  ") + juce::String (F->label()) + "  " + phaseName (F->phase) : juce::String()),
                    r.removeFromTop (14), juce::Justification::centredLeft, false);
        const float rowH = r.getHeight() / (float) kNumEventTypes;
        const float nameW = 110, pctW = 50;
        const double sr = 48000, spb = sr / 2, stepS = spb / 4;
        std::array<SubHit, 48> sub {};
        for (int e = 0; e < kNumEventTypes; ++e)
        {
            const float y = r.getY() + e * rowH;
            const double pr = w[(size_t) e] / sum;
            g.setColour (e == last ? col::orange : col::ink); g.setFont (mono (juce::jlimit (9.0f, 13.0f, rowH * 0.6f)));
            g.drawText (eventTypeName (e), juce::Rectangle<float> (r.getX(), y, nameW, rowH), juce::Justification::centredLeft, false);
            g.drawText (juce::String (juce::roundToInt (pr * 100)) + "%", juce::Rectangle<float> (r.getX() + nameW, y, pctW, rowH), juce::Justification::centredRight, false);
            // the sub-hits over one beat
            const float tx = r.getX() + nameW + pctW + 14, tw = r.getRight() - tx;
            g.setColour (col::dim); g.fillRect (tx, y + rowH * 0.5f, tw, 1.0f);
            const int k = expandEvent (e, stepS, spb, sr, P ("bounce"), 0.5, sub);
            for (int j = 0; j < k; ++j)
            {
                const float x = tx + (float) (sub[(size_t) j].dt / spb) * tw;
                if (x > r.getRight()) break;
                const float h = (rowH - 4) * sub[(size_t) j].vel;
                g.setColour (col::ink.withAlpha (0.35f + 0.65f * (float) pr * 2));
                g.fillRect (x, y + rowH * 0.5f - h * 0.5f, 1.5f, h);
            }
            g.setColour (col::orange.withAlpha (0.8f));
            g.fillRect (tx, y + rowH - 3, tw * (float) pr, 2.0f);
            want (juce::Rectangle<float> (r.getX(), y, r.getWidth(), rowH), juce::String (eventTypeName (e)) + "  " + juce::String (k) + " hits");
        }
    }
};
}
