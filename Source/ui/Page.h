// A page of the carousel. Each frame the editor hands it the latest picture of the sky; the page draws, and the
// measuring overlay follows whatever the page says is under the pointer.
#pragma once
#include "Controls.h"
#include "../Plugin.h"
#include "../flight/Airlines.h"

namespace ll::ui
{
class Page : public juce::Component
{
public:
    explicit Page (Processor& p) : proc (p) { setWantsKeyboardFocus (false); }
    virtual juce::String title() const = 0;
    virtual juce::Colour background() const { return col::grey; }

    void frame (SkyPtr s, double t)
    {
        sky = std::move (s); now = t;
        dataNow = sky ? sky->now() : 0;
        tick();
        repaint();
    }
    virtual void tick() {}

    void paint (juce::Graphics& g) override
    {
        g.fillAll (background());
        hoverWant = {}; hoverTag = {};
        if (sky) draw (g);
        // the overlay glides to its target
        if (! hoverWant.isEmpty())
        {
            const auto r = hoverGlide.to (hoverWant, 0.35f);
            measure (g, r, hoverTag);
        }
        else hoverGlide.init = false;
        if (mouseIn && showCrosshair) crosshair (g, getLocalBounds(), mouse, col::on (background()).withAlpha (0.22f));
    }
    virtual void draw (juce::Graphics& g) = 0;

    void mouseMove (const juce::MouseEvent& e) override { mouse = e.getPosition(); mouseIn = true; }
    void mouseEnter (const juce::MouseEvent& e) override { mouse = e.getPosition(); mouseIn = true; }
    void mouseExit (const juce::MouseEvent&) override { mouseIn = false; }
    void mouseDrag (const juce::MouseEvent& e) override { mouse = e.getPosition(); }

    // the page tells the overlay what is under the pointer while drawing
    void want (juce::Rectangle<float> r, const juce::String& tagText)
    {
        if (mouseIn && r.expanded (3).contains (mouse.toFloat())) { hoverWant = r; hoverTag = tagText; }
    }
    void wantAlways (juce::Rectangle<float> r, const juce::String& tagText) { hoverWant = r; hoverTag = tagText; }

    const Plane* focusPlane() const
    {
        if (! sky || sky->planes.empty()) return nullptr;
        const int i = sky->findIcao (proc.picked.load());
        return i >= 0 ? &sky->planes[(size_t) i] : &sky->planes.front();
    }

protected:
    Processor& proc;
    SkyPtr sky;
    double now = 0, dataNow = 0;
    juce::Point<int> mouse;
    bool mouseIn = false, showCrosshair = true;
    juce::Rectangle<float> hoverWant;
    juce::String hoverTag;
    RectGlide hoverGlide;
    Scramble scr;
};

// the ENU plane on screen: centre + metres -> pixels
struct Projection
{
    juce::Point<float> c; float pxPerM = 0.005f;
    juce::Point<float> to (double x, double y) const { return { c.x + (float) (x * pxPerM), c.y - (float) (y * pxPerM) }; }
    juce::Point<double> from (juce::Point<float> p) const { return { (p.x - c.x) / pxPerM, (c.y - p.y) / pxPerM }; }
};

// the coast, the lakes and the runways around the reference point, cached as an image per view
class LandLayer
{
public:
    void draw (juce::Graphics& g, const Sky& sky, const Projection& pr, juce::Rectangle<int> area, juce::Colour bg, juce::Colour line, bool hatch)
    {
        const auto key = juce::String (sky.ref.lat, 4) + "," + juce::String (sky.ref.lon, 4) + "," + juce::String (pr.pxPerM, 7) + ","
                       + juce::String (pr.c.x, 1) + "," + juce::String (pr.c.y, 1) + "," + area.toString() + (hatch ? "h" : "") + juce::String (line.getARGB());
        const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
        if (key != cacheKey || img.isNull())
        {
            cacheKey = key;
            img = juce::Image (juce::Image::ARGB, std::max (1, (int) (area.getWidth() * scale)), std::max (1, (int) (area.getHeight() * scale)), true);
            juce::Graphics ig (img);
            ig.addTransform (juce::AffineTransform::scale (scale).translated (0, 0));
            ig.addTransform (juce::AffineTransform::translation ((float) -area.getX(), (float) -area.getY()));
            render (ig, sky, pr, area, bg, line, hatch);
        }
        g.drawImage (img, area.toFloat());
    }
private:
    juce::Image img;
    juce::String cacheKey;

    static void render (juce::Graphics& g, const Sky& sky, const Projection& pr, juce::Rectangle<int> area, juce::Colour bg, juce::Colour line, bool hatch)
    {
        const auto& G = *geography();
        geo::Enu enu ({ sky.ref.lat, sky.ref.lon, 0 });
        // view extent in degrees (generous)
        const auto tl = pr.from (area.getTopLeft().toFloat()), br = pr.from (area.getBottomRight().toFloat());
        const double halfM = std::max (std::abs (tl.x - br.x), std::abs (tl.y - br.y)) * 0.75 + 20000;
        const double dLat = halfM / 110000.0, dLon = halfM / (110000.0 * std::max (0.05, std::cos (geo::rad (sky.ref.lat))));
        juce::Path land, lakes;
        for (const auto& ring : G.rings())
        {
            if (ring.maxLat < sky.ref.lat - dLat || ring.minLat > sky.ref.lat + dLat) continue;
            if (ring.maxLon < sky.ref.lon - dLon || ring.minLon > sky.ref.lon + dLon)
                if (! (ring.maxLon - ring.minLon > 300)) continue;
            auto& path = ring.lake ? lakes : land;
            bool first = true;
            for (size_t i = 0; i < ring.lon.size(); ++i)
            {
                // points far away are clamped into a box so huge continent rings still close correctly
                double la = std::clamp ((double) ring.lat[i], sky.ref.lat - dLat * 2, sky.ref.lat + dLat * 2);
                double lo = std::clamp ((double) ring.lon[i], sky.ref.lon - dLon * 2, sky.ref.lon + dLon * 2);
                const auto v = enu.fwd ({ la, lo, 0 });
                const auto p = pr.to (v.x, v.y);
                if (first) { path.startNewSubPath (p); first = false; } else path.lineTo (p);
            }
            path.closeSubPath();
        }
        land.setUsingNonZeroWinding (false);
        if (hatch)
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (land);
            g.setColour (line.withMultipliedAlpha (0.32f));
            const auto b = area.toFloat();
            for (float k = -b.getHeight(); k < b.getWidth(); k += 6.0f)   // 45 degree hatching, 6 px apart
                g.drawLine (b.getX() + k, b.getBottom(), b.getX() + k + b.getHeight(), b.getY(), 0.8f);
        }
        g.setColour (line);
        g.strokePath (land, juce::PathStrokeType (1.0f));
        if (! lakes.isEmpty())
        {
            g.setColour (bg); g.fillPath (lakes);
            g.setColour (line.withMultipliedAlpha (0.8f)); g.strokePath (lakes, juce::PathStrokeType (0.8f));
        }
        // runways at true length and width (minimum 2 px)
        for (const auto& rw : G.runways())
        {
            const auto& a = G.airports()[(size_t) rw.airport];
            if (std::abs (a.lat - sky.ref.lat) > dLat || std::abs (a.lon - sky.ref.lon) > dLon) continue;
            const auto p1 = enu.fwd ({ rw.laLe, rw.loLe, 0 }), p2 = enu.fwd ({ rw.laHe, rw.loHe, 0 });
            const float w = std::max (2.0f, (float) (rw.widthFt * geo::kFt * pr.pxPerM));
            g.setColour (line);
            g.drawLine (juce::Line<float> (pr.to (p1.x, p1.y), pr.to (p2.x, p2.y)), w);
        }
    }
};
}
