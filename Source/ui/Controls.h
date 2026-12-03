// Table rows as controls, in the specimen's manner: a label on the left, the value on the right, an orange fill
// under the pointer, ink while dragging. Drag (or the wheel) changes the value; choices step on click
// (right-click steps back); double-click types a value; alt/option-click resets.
#pragma once
#include "Theme.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>

namespace ll::ui
{
class Row : public juce::Component, public juce::SettableTooltipClient
{
public:
    juce::String label;
    juce::Colour bg = col::grey;
    float textH = 17;
    bool monoLabel = false;
    bool highlight = false;          // drawn orange regardless of hover (e.g. "active")
    std::function<juce::String()> valueText;

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        const bool hot = isMouseOverOrDragging() || highlight;
        juce::Colour fill = bg, fg = col::on (bg);
        if (dragging) { fill = col::ink; fg = col::paper; }
        else if (hot) { fill = col::orange; fg = col::ink; }
        if (fill != bg) { g.setColour (fill); g.fillRect (r); }
        g.setColour (fg.withAlpha (enabled() ? 1.0f : 0.45f));
        g.setFont (monoLabel ? mono (textH) : sans (textH));
        g.drawText (label, r.reduced (6, 0), juce::Justification::centredLeft, true);
        g.setFont (mono (textH));
        const auto v = scr.get ("v", valueText ? valueText() : juce::String(), nowS());
        g.drawText (v, r.reduced (6, 0), juce::Justification::centredRight, true);
        if (! dragging && isMouseOver())   // tiny measurement tag on hover (like "617 px")
        {
            const auto t = juce::String (getWidth()) + " px";
            const auto f = monoMed (8.5f);
            g.setColour (col::ink); g.setFont (f);
            g.drawText (t, r.withTrimmedLeft (r.getWidth() * 0.5f).withHeight (10).translated (-6, 0), juce::Justification::topRight, false);
        }
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    virtual bool enabled() const { return true; }

protected:
    bool dragging = false;
    Scramble scr;
};

class ParamRow : public Row, private juce::AudioProcessorParameter::Listener, private juce::AsyncUpdater
{
public:
    ParamRow (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& lbl = {})
        : param (s.getParameter (id))
    {
        jassert (param != nullptr);
        label = lbl.isNotEmpty() ? lbl : (param ? param->getName (64) : id);
        valueText = [this] { return param ? param->getCurrentValueAsText() + suffix : juce::String(); };
        if (param) param->addListener (this);
        setTooltip (param ? param->getName (100) : id);
    }
    ~ParamRow() override { if (param) param->removeListener (this); }
    juce::String suffix;

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! param) return;
        if (e.mods.isAltDown()) { set (param->getDefaultValue()); return; }
        start = param->getValue(); moved = false; dragging = true; downY = e.y;
        param->beginChangeGesture();
        repaint();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! param) return;
        const int steps = param->getNumSteps();
        const float dy = (float) (downY - e.y);
        if (std::abs (dy) > 3) moved = true;
        if (! moved) return;
        if (steps > 1 && steps < 200)
        {
            const int k = (int) std::round (dy / 12.0f);
            set (juce::jlimit (0.0f, 1.0f, start + (float) k / (float) (steps - 1)), false);
        }
        else set (juce::jlimit (0.0f, 1.0f, start + dy / (e.mods.isShiftDown() ? 1200.0f : 240.0f)), false);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! param) return;
        if (! moved && ! e.mods.isAltDown())
        {
            const int steps = param->getNumSteps();
            if (steps > 1 && steps < 200)   // click steps a choice / toggles a switch
            {
                int idx = (int) std::round (param->getValue() * (steps - 1));
                idx = (idx + (e.mods.isPopupMenu() ? steps - 1 : 1)) % steps;
                set ((float) idx / (float) (steps - 1), false);
            }
        }
        param->endChangeGesture();
        dragging = false; repaint();
    }
    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        if (! param || (param->getNumSteps() > 1 && param->getNumSteps() < 200)) return;
        auto* ed = new juce::TextEditor();
        ed->setFont (mono (textH));
        ed->setColour (juce::TextEditor::backgroundColourId, col::ink);
        ed->setColour (juce::TextEditor::textColourId, col::paper);
        ed->setColour (juce::TextEditor::outlineColourId, col::orange);
        ed->setText (param->getCurrentValueAsText(), false);
        ed->setJustification (juce::Justification::centredRight);
        ed->setBounds (getLocalBounds().withTrimmedLeft (getWidth() / 2));
        ed->onReturnKey = [this, ed] { set (param->getValueForText (ed->getText())); ed->setVisible (false); juce::MessageManager::callAsync ([ed] { delete ed; }); };
        ed->onEscapeKey = [ed] { ed->setVisible (false); juce::MessageManager::callAsync ([ed] { delete ed; }); };
        ed->onFocusLost = ed->onEscapeKey;
        addAndMakeVisible (ed);
        ed->grabKeyboardFocus();
        ed->selectAll();
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        if (! param) return;
        const int steps = param->getNumSteps();
        const float d = (w.deltaY != 0 ? w.deltaY : w.deltaX) * (w.isReversed ? -1.0f : 1.0f);
        if (steps > 1 && steps < 200)
        {
            if (std::abs (d) < 0.01f) return;
            set (juce::jlimit (0.0f, 1.0f, param->getValue() + (d > 0 ? 1.0f : -1.0f) / (float) (steps - 1)));
        }
        else set (juce::jlimit (0.0f, 1.0f, param->getValue() + d * 0.05f));
    }
    juce::RangedAudioParameter* param = nullptr;

private:
    float start = 0; bool moved = false; int downY = 0;
    void set (float v, bool gesture = true)
    {
        if (gesture) param->beginChangeGesture();
        param->setValueNotifyingHost (v);
        if (gesture) param->endChangeGesture();
    }
    void parameterValueChanged (int, float) override { triggerAsyncUpdate(); }
    void parameterGestureChanged (int, bool) override {}
    void handleAsyncUpdate() override { repaint(); }
};

// a row that runs an action or cycles a setting that is not a plug-in parameter (source, routes, record...)
class ActionRow : public Row
{
public:
    std::function<void (bool back)> onClick;
    std::function<bool()> isEnabled;
    void mouseDown (const juce::MouseEvent&) override { dragging = true; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        dragging = false; repaint();
        if (onClick && getLocalBounds().contains (e.getPosition()) && enabled()) onClick (e.mods.isPopupMenu());
    }
    bool enabled() const override { return isEnabled ? isEnabled() : true; }
};
}
