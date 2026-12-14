// 9 midi: everything you set. Three columns of rows: the sky (source, place, radius, learning, recording), the
// notes (the generator's mode or Lotse's chain) and the mapping (scale, ranges, channels, Doppler, CC lanes).
#pragma once
#include "Page.h"

namespace ll::ui
{
// a place: type an airport code, a city or "lat, lon"; suggestions from the bundled airport list
class PlaceRow : public Row, private juce::TextEditor::Listener
{
public:
    explicit PlaceRow (Processor& p) : proc (p)
    {
        label = "Place";
        valueText = [this] { const auto s = proc.engineSettings(); return juce::String (s.refCode) + "  " + juce::String (s.refName).substring (0, 26); };
        ed.setFont (mono (15));
        ed.setColour (juce::TextEditor::backgroundColourId, col::night);
        ed.setColour (juce::TextEditor::textColourId, col::ink);
        ed.setColour (juce::TextEditor::highlightColourId, col::orange);
        ed.setColour (juce::TextEditor::outlineColourId, col::dim);
        ed.setColour (juce::TextEditor::focusedOutlineColourId, col::orange);
        ed.setColour (juce::CaretComponent::caretColourId, col::ink);
        ed.setTextToShowWhenEmpty ("EGLL, HND, Reykjavik, 40.64, -73.78", col::dimPaper);
        ed.addListener (this);
        addChildComponent (ed);
    }
    std::function<void (std::vector<int>)> onSuggest;

    void mouseUp (const juce::MouseEvent&) override
    {
        ed.setBounds (getLocalBounds());
        ed.setText ({}, false);
        ed.setVisible (true);
        ed.grabKeyboardFocus();
    }
    void resized() override { ed.setBounds (getLocalBounds()); }
    void choose (int ai)
    {
        if (ai < 0) return;
        const auto& a = geography()->airports()[(size_t) ai];
        auto s = proc.engineSettings();
        s.lat = a.lat; s.lon = a.lon; s.elevFt = a.elevFt; s.refName = a.name; s.refCode = a.icao;
        proc.setEngineSettings (s);
        close();
    }
    void close() { ed.setVisible (false); if (onSuggest) onSuggest ({}); repaint(); }

private:
    Processor& proc;
    juce::TextEditor ed;
    std::vector<int> found;
    void textEditorTextChanged (juce::TextEditor&) override
    {
        found = geography()->search (ed.getText(), 6);
        if (onSuggest) onSuggest (found);
    }
    void textEditorReturnKeyPressed (juce::TextEditor&) override
    {
        const auto t = ed.getText().trim();
        juce::StringArray parts; parts.addTokens (t, ", ", "");
        parts.removeEmptyStrings();
        if (parts.size() == 2 && parts[0].containsOnly ("-0123456789.") && parts[1].containsOnly ("-0123456789."))
        {
            auto s = proc.engineSettings();
            s.lat = juce::jlimit (-89.0, 89.0, parts[0].getDoubleValue()); s.lon = juce::jlimit (-180.0, 180.0, parts[1].getDoubleValue());
            const auto near = geography()->airportsNear (s.lat, s.lon, 30000);
            s.elevFt = near.empty() ? 0 : geography()->airports()[(size_t) near.front()].elevFt;
            s.refName = juce::String (s.lat, 3).toStdString() + ", " + juce::String (s.lon, 3).toStdString();
            s.refCode = "P" + juce::String::toHexString ((int) (juce::String (s.refName).hashCode() & 0xffff)).toUpperCase().toStdString();
            proc.setEngineSettings (s);
            close();
            return;
        }
        if (! found.empty()) choose (found.front());
    }
    void textEditorEscapeKeyPressed (juce::TextEditor&) override { close(); }
    void textEditorFocusLost (juce::TextEditor&) override { juce::Timer::callAfterDelay (200, [sp = juce::Component::SafePointer<PlaceRow> (this)] { if (sp) sp->close(); }); }
};

class MidiPage : public Page
{
public:
    explicit MidiPage (Processor& p) : Page (p), place (p)
    {
        showCrosshair = false;
        auto& s = p.apvts;
        // ---- the sky
        addAction (skyRows, "Source", [this] { return juce::String (sourceName (proc.engineSettings().source)); },
                   [this] (bool back) { auto s = proc.engineSettings(); int k = ((int) s.source + (back ? 6 : 1)) % 7; s.source = (Source) k; proc.setEngineSettings (s); });
        skyRows.push_back (&place);
        addAndMakeVisible (place);
        place.onSuggest = [this] (std::vector<int> v) { suggestions = std::move (v); repaint(); };
        addAction (skyRows, "Radius", [this] { return fx (proc.engineSettings().radiusKm, 0) + " km"; },
                   [this] (bool back) { cycle (back, { 10, 20, 40, 60, 100, 150, 250, 400 }, [] (EngineSettings& s) -> double& { return s.radiusKm; }); });
        addAction (skyRows, "Poll every", [this] { return fx (proc.engineSettings().pollSec, 0) + " s"; },
                   [this] (bool back) { cycle (back, { 1, 2, 3, 5, 10, 20, 30, 60 }, [] (EngineSettings& s) -> double& { return s.pollSec; }); });
        addToggle (skyRows, "Fail over", [] (EngineSettings& s) -> bool& { return s.failover; });
        addToggle (skyRows, "Routes (hexdb.io)", [] (EngineSettings& s) -> bool& { return s.routes; });
        addToggle (skyRows, "Learning", [] (EngineSettings& s) -> bool& { return s.learn; });
        addAction (skyRows, "Forget what was learned", [] { return juce::String ("reset"); }, [this] (bool) { proc.engine.resetLearning(); });
        addToggle (skyRows, "Record", [] (EngineSettings& s) -> bool& { return s.record; });
        addAction (skyRows, "Replay", [this] { const auto f = proc.engineSettings().replayFile; return f.empty() ? juce::String ("choose") : juce::File (f).getFileNameWithoutExtension().substring (0, 24); },
                   [this] (bool) { chooseReplay(); });
        addText (skyRows, "Receiver URL", [] (EngineSettings& s) -> std::string& { return s.localUrl; });
        addText (skyRows, "SBS host", [] (EngineSettings& s) -> std::string& { return s.sbsHost; });
        addAction (skyRows, "MIDI out port", [this] { return proc.virtualPortName().isEmpty() ? juce::String (Processor::isLotse || proc.wrapperType != juce::AudioProcessor::wrapperType_Standalone ? "host" : "settings") : proc.virtualPortName(); },
                   [] (bool) {});

        // ---- the notes
        if (! Processor::isLotse)
        {
            for (auto id : { "mode", "rate", "sweep", "length", "lenSrc", "prob", "poly", "levelFt", "ringKm", "sortBy", "maxStep", "minKm", "maxKm", "phaseEv", "qCross" })
                addParam (notes, s, id);
#if LL_CONTRAIL && ! LL_LOTSE
            for (auto id : { "level", "air" }) addParam (notes, s, id);
#endif
        }
        else
            for (auto id : { "focus", "gate", "quant", "trRange", "bandFt", "harmony", "sector", "arp", "sweep", "rate", "ratchet", "echo", "echoScale", "echoMax", "velAmt", "lenAmt", "dopplerOn", "thru" })
                addParam (notes, s, id);
        // ---- the mapping
        for (auto id : { "root", "scale", "low", "high", "pitchSrc", "velSrc", "velMin", "velMax", "chanMode", "channel", "doppler", "bendRange", "sync", "bpm" })
            addParam (mapping, s, id);
        for (int i = 1; i <= 4; ++i)
        {
            addParam (lanes, s, "lane" + juce::String (i) + "src", "CC " + juce::String (i));
            addParam (lanes, s, "lane" + juce::String (i) + "cc", "  number");
        }
        addParam (lanes, s, "laneCh", "CC channel");
    }
    juce::String title() const override { return "midi"; }

    void resized() override
    {
        const float W = (float) getWidth();
        const float colW = (W - 48) / 3.0f;
        const int rh = juce::jlimit (20, 30, (getHeight() - 96) / 24);
        auto place1 = [&] (std::vector<Row*>& rows, float x, int y0) {
            int y = y0;
            for (auto* r : rows) { r->setBounds ((int) x, y, (int) colW, rh); r->textH = rh * 0.6f; y += rh + 2; }
            return y;
        };
        place1 (skyRows, 12, 36);
        place1 (notes, 24 + colW, 36);
        const int y = place1 (mapping, 36 + 2 * colW, 36);
        place1 (lanes, 36 + 2 * colW, y + 26);
        lanesTop = y + 4;
    }

    void draw (juce::Graphics& g) override
    {
        const float W = (float) getWidth();
        const float colW = (W - 48) / 3.0f;
        g.setColour (col::ink); g.setFont (sans (20));
        g.drawSingleLineText ("Sky", 18, 26);
        g.drawSingleLineText (Processor::isLotse ? "Chain" : "Notes", (int) (30 + colW), 26);
        g.drawSingleLineText ("Mapping", (int) (42 + 2 * colW), 26);
        g.drawSingleLineText ("CC lanes", (int) (42 + 2 * colW), lanesTop + 16);
        // the live lane values as bars under each lane source row
        for (int i = 0; i < 4; ++i)
        {
            auto* r = lanes[(size_t) (i * 2)];
            const float v = (float) proc.lanes.smooth[(size_t) i];
            g.setColour (col::ink.withAlpha (0.18f));
            g.fillRect ((float) r->getX(), (float) r->getBottom() - 3, r->getWidth() * v, 3.0f);
        }
        // the status of the feed
        const auto& s = *sky;
        g.setFont (mono (12)); g.setColour (col::ink);
        juce::String st = juce::String (sourceName (s.source)) + "   " + juce::String (s.fetches) + " fetches   " + juce::String (s.fetchMs) + " ms   ";
        st += s.error.empty() ? juce::String ("ok") : juce::String (s.error);
        g.drawSingleLineText (st, 18, getHeight() - 14);
        // place suggestions under the place row
        if (! suggestions.empty())
        {
            auto r = place.getBounds().toFloat().translated (0, (float) place.getHeight() + 2);
            r.setHeight (24.0f * (float) suggestions.size());
            g.setColour (col::night); g.fillRect (r);
            for (size_t i = 0; i < suggestions.size(); ++i)
            {
                const auto& a = geography()->airports()[(size_t) suggestions[i]];
                juce::Rectangle<float> rr (r.getX(), r.getY() + 24.0f * i, r.getWidth(), 24);
                if (rr.contains (mouse.toFloat())) { g.setColour (col::orange); g.fillRect (rr); g.setColour (col::onOrange); }
                else g.setColour (col::ink);
                g.setFont (mono (13));
                g.drawText (juce::String (a.iata.empty() ? a.icao : a.iata) + "  " + juce::String (a.name), rr.reduced (6, 0), juce::Justification::centredLeft, true);
            }
        }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (suggestions.empty()) return;
        auto r = place.getBounds().toFloat().translated (0, (float) place.getHeight() + 2);
        for (size_t i = 0; i < suggestions.size(); ++i)
            if (juce::Rectangle<float> (r.getX(), r.getY() + 24.0f * i, r.getWidth(), 24).contains (e.position)) { place.choose (suggestions[i]); return; }
    }

private:
    PlaceRow place;
    std::vector<Row*> skyRows, notes, mapping, lanes;
    std::vector<std::unique_ptr<Row>> owned;
    std::vector<int> suggestions;
    int lanesTop = 0;
    std::unique_ptr<juce::FileChooser> chooser;

    void addParam (std::vector<Row*>& col, juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& label = {})
    {
        if (s.getParameter (id) == nullptr) return;
        auto r = std::make_unique<ParamRow> (s, id, label);
        addAndMakeVisible (*r);
        col.push_back (r.get());
        owned.push_back (std::move (r));
    }
    void addAction (std::vector<Row*>& col, const juce::String& label, std::function<juce::String()> value, std::function<void (bool)> click)
    {
        auto r = std::make_unique<ActionRow>();
        r->label = label; r->valueText = std::move (value); r->onClick = std::move (click);
        addAndMakeVisible (*r);
        col.push_back (r.get());
        owned.push_back (std::move (r));
    }
    void addToggle (std::vector<Row*>& col, const juce::String& label, bool& (*field) (EngineSettings&))
    {
        addAction (col, label, [this, field] { auto s = proc.engineSettings(); return juce::String (field (s) ? "on" : "off"); },
                   [this, field] (bool) { auto s = proc.engineSettings(); field (s) = ! field (s); proc.setEngineSettings (s); });
    }
    void addText (std::vector<Row*>& col, const juce::String& label, std::string& (*field) (EngineSettings&))
    {
        addAction (col, label, [this, field] { auto s = proc.engineSettings(); return juce::String (field (s)).fromLastOccurrenceOf ("//", false, false).substring (0, 26); },
                   [this, field, label] (bool) {
                       auto* w = new juce::AlertWindow (label, {}, juce::MessageBoxIconType::NoIcon);
                       auto s = proc.engineSettings();
                       w->addTextEditor ("t", juce::String (field (s)));
                       w->addButton ("OK", 1); w->addButton ("Cancel", 0);
                       w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, field] (int r) {
                           if (r == 1) { auto s2 = proc.engineSettings(); field (s2) = w->getTextEditorContents ("t").toStdString(); proc.setEngineSettings (s2); }
                       }), true);
                   });
    }
    void cycle (bool back, std::initializer_list<double> values, double& (*field) (EngineSettings&))
    {
        auto s = proc.engineSettings();
        std::vector<double> v (values);
        size_t i = 0;
        for (; i < v.size(); ++i) if (v[i] >= field (s) - 1e-9) break;
        if (i >= v.size()) i = v.size() - 1;
        i = back ? (i + v.size() - 1) % v.size() : (v[i] > field (s) + 1e-9 ? i : (i + 1) % v.size());
        field (s) = v[i];
        proc.setEngineSettings (s);
    }
    void chooseReplay()
    {
        chooser = std::make_unique<juce::FileChooser> ("Replay a recorded session", proc.engine.recordingsDir(), "*.llrec");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc) {
            const auto f = fc.getResult();
            if (! f.existsAsFile()) return;
            auto s = proc.engineSettings();
            s.replayFile = f.getFullPathName().toStdString(); s.source = Source::Replay;
            proc.setEngineSettings (s);
        });
    }
};
}
