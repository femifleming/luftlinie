#pragma once
#include "Plugin.h"
#include "ui/RadarPage.h"
#include "ui/BoardPage.h"
#include "ui/FlightPage.h"
#include "ui/TunerPage.h"
#include "ui/FlowsPage.h"
#include "ui/GlyphsPage.h"
#include "ui/TypePage.h"
#include "ui/LanesPage.h"
#include "ui/MidiPage.h"

namespace ll
{
// the window: a header (name, pages, the n/8 pill, the feed), the page carousel, and a footer of read-outs.
// Pages slide sideways like the reel's carousel; arrow keys, 1-9, or a click on a page name move between them.
class Editor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Editor (Processor& p);
    ~Editor() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

    void showPage (int i, bool animate = true);
    int pageCount() const { return (int) pages.size(); }
    int currentPage() const { return current; }
    ui::Page& page (int i) { return *pages[(size_t) i]; }
    void renderFrame();   // one animation frame (also used by the tests)

private:
    void timerCallback() override { renderFrame(); }
    juce::Rectangle<int> pageArea() const;
    juce::Rectangle<float> tabRect (int i) const;

    Processor& proc;
    std::vector<std::unique_ptr<ui::Page>> pages;
    int current = 0, previous = -1;
    double slideT0 = -10;
    ui::Glide pillGlide;
    juce::Point<int> mouse;
    std::unique_ptr<juce::ResizableCornerComponent> corner;
    juce::ComponentBoundsConstrainer bounds;
    ui::Scramble scr;
    static constexpr int headerH = 44, footerH = 24;
};
}
