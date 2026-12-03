#include "Editor.h"

namespace ll
{
using namespace ui;

Editor::Editor (Processor& p) : juce::AudioProcessorEditor (p), proc (p)
{
    pages.push_back (std::make_unique<RadarPage> (p));
    pages.push_back (std::make_unique<BoardPage> (p));
    pages.push_back (std::make_unique<FlightPage> (p));
    pages.push_back (std::make_unique<TunerPage> (p));
    pages.push_back (std::make_unique<FlowsPage> (p));
    pages.push_back (std::make_unique<GlyphsPage> (p));
    pages.push_back (std::make_unique<TypePage> (p));
    pages.push_back (std::make_unique<LanesPage> (p));
    pages.push_back (std::make_unique<MidiPage> (p));
    for (auto& pg : pages) addChildComponent (*pg);
    setWantsKeyboardFocus (true);
    bounds.setSizeLimits (980, 640, 2400, 1500);
    corner = std::make_unique<juce::ResizableCornerComponent> (this, &bounds);
    addAndMakeVisible (*corner);
    setResizable (true, false);
    setResizeLimits (980, 640, 2400, 1500);
    setSize (1240, 800);
    showPage (0, false);
    startTimerHz (60);
}

Editor::~Editor() { stopTimer(); }

juce::Rectangle<int> Editor::pageArea() const { return getLocalBounds().withTrimmedTop (headerH).withTrimmedBottom (footerH); }

juce::Rectangle<float> Editor::tabRect (int i) const
{
    const float x0 = 190;
    float x = x0;
    for (int k = 0; k < i; ++k) x += width (mono (13), pages[(size_t) k]->title()) + 26;
    return { x - 8, 10, width (mono (13), pages[(size_t) i]->title()) + 16, 24 };
}

void Editor::resized()
{
    for (auto& pg : pages) pg->setBounds (pageArea());
    corner->setBounds (getWidth() - 14, getHeight() - 14, 14, 14);
    showPage (current, false);
}

void Editor::showPage (int i, bool animate)
{
    i = (i + (int) pages.size()) % (int) pages.size();
    if (i != current && animate) { previous = current; slideT0 = nowS(); }
    current = i;
    for (int k = 0; k < (int) pages.size(); ++k) pages[(size_t) k]->setVisible (k == current || (animate && k == previous));
    pages[(size_t) current]->toFront (false);
    corner->toFront (false);
    renderFrame();
}

void Editor::renderFrame()
{
    const auto sky = proc.engine.sky();
    const double now = nowS();
    // the carousel: the new page slides in from the side it lies on, 280 ms ease-out
    const auto area = pageArea();
    const double k = juce::jlimit (0.0, 1.0, (now - slideT0) / 0.28);
    const double e = 1 - std::pow (1 - k, 3);
    if (previous >= 0 && k < 1)
    {
        const int dir = (current > previous) ? 1 : -1;
        const int dx = (int) std::round ((1 - e) * area.getWidth() * dir);
        pages[(size_t) current]->setTopLeftPosition (area.getX() + dx, area.getY());
        pages[(size_t) previous]->setTopLeftPosition (area.getX() + dx - dir * area.getWidth(), area.getY());
        pages[(size_t) previous]->frame (sky, now);
    }
    else if (previous >= 0)
    {
        pages[(size_t) previous]->setVisible (false);
        pages[(size_t) current]->setTopLeftPosition (area.getPosition());
        previous = -1;
    }
    pages[(size_t) current]->frame (sky, now);
    repaint (getLocalBounds().removeFromTop (headerH));
    repaint (getLocalBounds().removeFromBottom (footerH));
}

void Editor::paint (juce::Graphics& g)
{
    const auto sky = proc.engine.sky();
    const double now = nowS();
    const float W = (float) getWidth();
    // header on ink
    g.setColour (col::night); g.fillRect (0, 0, getWidth(), headerH);
    g.setColour (col::ink); g.setFont (sans (22, true));
    g.drawSingleLineText (JucePlugin_Name, 16, 30);
    for (int i = 0; i < (int) pages.size(); ++i)
    {
        const auto r = tabRect (i);
        const bool on = i == current, hover = r.contains (mouse.toFloat());
        if (on) { g.setColour (col::orange); g.fillRect (r); }
        else if (hover) { g.setColour (col::ink.withAlpha (0.12f)); g.fillRect (r); }
        g.setColour (on ? col::onOrange : col::ink);
        g.setFont (mono (13));
        g.drawText (pages[(size_t) i]->title(), r, juce::Justification::centred, false);
    }
    // the n/8 pill
    const auto pill = juce::String (current + 1) + "/" + juce::String ((int) pages.size());
    juce::Rectangle<float> pr (W - 64, 12, 44, 20);
    g.setColour (juce::Colour (0xff2e2c29)); g.fillRoundedRectangle (pr, 10);
    g.setColour (col::ink); g.setFont (monoMed (11));
    g.drawText (pill, pr, juce::Justification::centred, false);
    // the feed status
    juce::String st;
    if (sky)
    {
        const double age = sky->lastFetch > 0 ? sky->now() - sky->lastFetch : -1;
        st = juce::String (sourceName (sky->source)) + "  " + juce::String ((int) sky->planes.size()) + " ac  "
           + (age >= 0 ? juce::String (age, 1) + " s" : juce::String ("--"));
        if (! sky->error.empty()) st = juce::String (sky->error).substring (0, 40);
        if (sky->recording) st = "REC  " + st;
    }
    g.setFont (mono (12));
    const float sw = width (mono (12), st);
    const float sx = W - 80 - sw;
    if (sx > tabRect ((int) pages.size() - 1).getRight() + 10)
    {
        g.setColour (sky && ! sky->error.empty() ? col::orange : col::ink.withAlpha (0.75f));
        g.drawSingleLineText (st, (int) sx, 27);
    }

    // footer: place, clock, notes
    auto fr = getLocalBounds().removeFromBottom (footerH).toFloat();
    g.setColour (col::night); g.fillRect (fr);
    g.setColour (col::ink.withAlpha (0.8f)); g.setFont (mono (11));
    juce::String left;
    if (sky) left = juce::String (sky->refCode) + "  " + dms (sky->ref.lat, sky->ref.lon) + "  r " + ui::fx (sky->radiusM / 1000.0, 0) + " km";
    g.drawText (left, fr.reduced (12, 0), juce::Justification::centredLeft, false);
    const double beat = proc.beatNow.load();
    const auto mid = juce::String (proc.bpmNow.load(), 1) + " bpm  " + juce::String ((int) std::floor (beat / 4) + 1) + "." + juce::String ((int) std::floor (std::fmod (beat, 4.0)) + 1)
                   + "  notes " + juce::String (proc.notesOut.load()) + "  sounding " + juce::String (proc.soundingNow.load());
    g.drawText (mid, fr, juce::Justification::centred, false);
    auto m = getMouseXYRelative() - pageArea().getPosition();
    g.drawText (juce::String::formatted ("X %04d  Y %04d", juce::jmax (0, m.x), juce::jmax (0, m.y)), fr.reduced (20, 0), juce::Justification::centredRight, false);
}

void Editor::paintOverChildren (juce::Graphics& g)
{
    // a thin orange progress line under the header shows the carousel position
    const float w = (float) getWidth() / (float) pages.size();
    const float x = pillGlide.to ((float) current * w, 0.25f);
    g.setColour (col::orange);
    g.fillRect (x, (float) headerH - 2, w, 2.0f);
}

bool Editor::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::rightKey) { showPage (current + 1); return true; }
    if (k == juce::KeyPress::leftKey) { showPage (current - 1); return true; }
    const auto c = k.getTextCharacter();
    if (c >= '1' && c <= '9') { showPage (c - '1'); return true; }
    return false;
}

void Editor::mouseMove (const juce::MouseEvent& e) { mouse = e.getPosition(); }

void Editor::mouseUp (const juce::MouseEvent& e)
{
    for (int i = 0; i < (int) pages.size(); ++i)
        if (tabRect (i).contains (e.position)) { showPage (i); return; }
    if (juce::Rectangle<float> ((float) getWidth() - 64, 12, 44, 20).contains (e.position)) showPage (current + 1);
}
}
