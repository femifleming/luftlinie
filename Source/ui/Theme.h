// The look: warm grey, paper, ink and one orange; a grotesk for headlines and a monospace for every number.
// Motion: flap-scrambled values, typewriter headlines with a block cursor, measuring overlays (dotted orange
// frames with handles and tags, crosshair guides with X/Y read-outs) that glide to whatever is under the pointer.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"
#include <unordered_map>

namespace ll::ui
{
namespace col
{
// dark: three dark fields, light type on all of them, dark type only on the orange
inline const juce::Colour grey     { 0xff252321 };   // the main field
inline const juce::Colour paper    { 0xff1a1917 };   // the second field (board, flows, flight)
inline const juce::Colour night    { 0xff0d0d0c };   // the darkest: header, footer, type and glyph pages, editors
inline const juce::Colour ink      { 0xffe9e5dc };   // type on every field
inline const juce::Colour orange   { 0xfff2a71d };
inline const juce::Colour onOrange { 0xff131311 };   // type on orange
inline const juce::Colour dim      { 0xff716c66 };   // secondary (aircraft on the ground)
inline const juce::Colour dimInk   { 0xff8e8982 };   // column heads and labels
inline const juce::Colour dimPaper { 0xff8e8982 };
inline juce::Colour on (juce::Colour bg) { return bg == orange ? onOrange : ink; }
}

struct Fonts
{
    juce::Typeface::Ptr sans, sansMed, mono, monoLight, monoMed;
    Fonts()
    {
        sans = juce::Typeface::createSystemTypefaceFor (BinaryData::InterRegular_ttf, BinaryData::InterRegular_ttfSize);
        sansMed = juce::Typeface::createSystemTypefaceFor (BinaryData::InterMedium_ttf, BinaryData::InterMedium_ttfSize);
        mono = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoRegular_ttf, BinaryData::IBMPlexMonoRegular_ttfSize);
        monoLight = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoLight_ttf, BinaryData::IBMPlexMonoLight_ttfSize);
        monoMed = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoMedium_ttf, BinaryData::IBMPlexMonoMedium_ttfSize);
    }
    static Fonts& get() { static Fonts f; return f; }
};
inline juce::Font sans (float h, bool med = false) { return juce::Font (juce::FontOptions (med ? Fonts::get().sansMed : Fonts::get().sans).withHeight (h)); }
inline juce::Font mono (float h, bool light = false) { return juce::Font (juce::FontOptions (light ? Fonts::get().monoLight : Fonts::get().mono).withHeight (h)); }
inline juce::Font monoMed (float h) { return juce::Font (juce::FontOptions (Fonts::get().monoMed).withHeight (h)); }
inline float width (const juce::Font& f, const juce::String& s) { return juce::GlyphArrangement::getStringWidth (f, s); }

inline double nowS() { return juce::Time::getMillisecondCounterHiRes() / 1000.0; }

// text with chemical-formula style subscripts: digits after '_' are drawn small and lowered ("FL_370")
inline float drawSub (juce::Graphics& g, const juce::String& s, float x, float baseline, const juce::Font& f, juce::Colour c)
{
    g.setColour (c);
    const juce::Font small = f.withHeight (f.getHeight() * 0.62f);
    bool sub = false;
    juce::String run;
    auto flush = [&] {
        if (run.isEmpty()) return;
        const auto& ft = sub ? small : f;
        g.setFont (ft);
        g.drawSingleLineText (run, (int) x, (int) (baseline + (sub ? f.getHeight() * 0.18f : 0)));
        x += width (ft, run);
        run.clear();
    };
    for (auto ch : s)
    {
        if (ch == '_') { flush(); sub = true; continue; }
        if (sub && ! juce::CharacterFunctions::isDigit (ch) && ch != '.') { flush(); sub = false; }
        run += ch;
    }
    flush();
    return x;
}

// flap-board scramble: a changed value cycles through glyphs, settling left to right
class Scramble
{
public:
    juce::String get (const juce::String& key, const juce::String& target, double now)
    {
        auto& e = m[key];
        if (e.target != target)
        {
            const bool live = now - e.changed < 0.8;   // changing all the time (a live read-out): no flap
            e.from = e.shown.isEmpty() ? juce::String() : e.shown;
            e.target = target; e.t0 = live ? now - 10 : now;
            e.changed = now;
            if (e.first) { e.first = false; e.t0 = now - 0.15; }
        }
        const double age = now - e.t0;
        if (age > 0.12 + 0.025 * target.length() + 0.1) { e.shown = target; return target; }
        static const char* pool = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789#%&*+-/";
        juce::String out;
        const int len = std::max (target.length(), e.from.length());
        for (int i = 0; i < len; ++i)
        {
            const double settle = 0.12 + 0.025 * i;
            const juce::juce_wchar tc = i < target.length() ? target[i] : ' ';
            if (age >= settle || tc == ' ') out += tc;
            else
            {
                const int k = (int) (juce::Random::getSystemRandom().nextInt (43));
                out += (juce::juce_wchar) pool[k];
            }
        }
        e.shown = out.trimEnd();
        return out;
    }
    bool settled (const juce::String& key, double now) const
    {
        auto it = m.find (key);
        return it == m.end() || now - it->second.t0 > 0.12 + 0.025 * it->second.target.length() + 0.1;
    }
    void prune (size_t max) { if (m.size() > max) m.clear(); }
private:
    struct E { juce::String target, from, shown; double t0 = 0, changed = -100; bool first = true; };
    std::unordered_map<juce::String, E> m;
};

// typewriter: reveals a headline at ~28 chars/s with a block cursor, which blinks for a while after
class Typewriter
{
public:
    void set (const juce::String& s, double now) { if (s != text) { text = s; t0 = now; } }
    juce::String shown (double now) const { return text.substring (0, (int) std::min<double> (text.length(), (now - t0) * 28.0)); }
    bool cursor (double now) const
    {
        const double done = t0 + text.length() / 28.0;
        if (now < done) return true;
        return now - done < 1.6 && std::fmod (now - done, 0.5) < 0.25;
    }
    juce::String text; double t0 = -100;
};

// a value that glides
struct Glide
{
    float v = 0; bool init = false;
    float to (float target, float k) { if (! init) { v = target; init = true; } v += (target - v) * k; return v; }
};
struct RectGlide
{
    juce::Rectangle<float> r; bool init = false;
    juce::Rectangle<float> to (juce::Rectangle<float> t, float k)
    {
        if (! init || r.isEmpty()) { r = t; init = true; return r; }
        r = { r.getX() + (t.getX() - r.getX()) * k, r.getY() + (t.getY() - r.getY()) * k,
              r.getWidth() + (t.getWidth() - r.getWidth()) * k, r.getHeight() + (t.getHeight() - r.getHeight()) * k };
        return r;
    }
};

inline void dottedRect (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, float dash = 2.0f)
{
    g.setColour (c);
    const float d[] = { dash, dash };
    juce::Path p; p.addRectangle (r);
    juce::Path out;
    juce::PathStrokeType (1.0f).createDashedStroke (out, p, d, 2);
    g.fillPath (out);
}
inline void dashedLine (juce::Graphics& g, juce::Line<float> l, juce::Colour c, float on = 3, float off = 3, float w = 1)
{
    g.setColour (c);
    const float d[] = { on, off };
    g.drawDashedLine (l, d, 2, w);
}
inline void handle (juce::Graphics& g, float x, float y, juce::Colour c, float s = 5)
{
    g.setColour (col::paper); g.fillRect (x - s / 2, y - s / 2, s, s);
    g.setColour (c); g.drawRect (x - s / 2, y - s / 2, s, s, 1.0f);
}
// small filled tag with mono text ("78 km", "C#4"); anchor = left-middle
inline juce::Rectangle<float> tag (juce::Graphics& g, const juce::String& s, float x, float y, juce::Colour bg, juce::Colour fg, float h = 13)
{
    const auto f = monoMed (h * 0.72f);
    const float w = width (f, s) + h * 0.6f;
    juce::Rectangle<float> r (x, y - h / 2, w, h);
    g.setColour (bg); g.fillRect (r);
    g.setColour (fg); g.setFont (f);
    g.drawText (s, r, juce::Justification::centred, false);
    return r;
}

// the measuring overlay of the specimen reel: dotted frame, eight handles, a tag at the right
inline void measure (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& label, juce::Colour c = col::orange)
{
    if (r.isEmpty()) return;
    dottedRect (g, r, c);
    for (float fx : { 0.0f, 0.5f, 1.0f })
        for (float fy : { 0.0f, 0.5f, 1.0f })
            if (! (fx == 0.5f && fy == 0.5f))
                handle (g, r.getX() + r.getWidth() * fx, r.getY() + r.getHeight() * fy, c, 4.5f);
    if (label.isNotEmpty()) tag (g, label, r.getRight() + 5, r.getCentreY(), c, col::on (c));
}

// crosshair guides through the pointer with the X/Y read-out box at the top
inline void crosshair (juce::Graphics& g, juce::Rectangle<int> area, juce::Point<int> p, juce::Colour line)
{
    if (! area.contains (p)) return;
    g.setColour (line);
    g.drawVerticalLine (p.x, (float) area.getY(), (float) area.getBottom());
    g.drawHorizontalLine (p.y, (float) area.getX(), (float) area.getRight());
    const auto s = juce::String::formatted ("X %04d  Y %04d", p.x - area.getX(), p.y - area.getY());
    const auto f = monoMed (8.5f);
    const float w = width (f, s) + 8;
    juce::Rectangle<float> r ((float) p.x - w / 2, (float) area.getY() + 4, w, 12);
    r = r.withX (juce::jlimit ((float) area.getX() + 2, (float) area.getRight() - w - 2, r.getX()));
    g.setColour (col::ink); g.fillRect (r);
    g.setColour (col::night); g.setFont (f);
    g.drawText (s, r, juce::Justification::centred, false);
}

// juce::String (x, 0) prints every digit: round instead when no decimals are wanted
inline juce::String fx (double v, int d) { return d <= 0 ? juce::String ((juce::int64) std::llround (v)) : juce::String (v, d); }

// 51 deg 28'N  0 deg 27'W
inline juce::String dms (double lat, double lon)
{
    auto one = [] (double v, char pos, char neg) {
        const char h = v >= 0 ? pos : neg; v = std::abs (v);
        const int d = (int) v; const int m = (int) std::round ((v - d) * 60);
        return juce::String (d) + juce::String::fromUTF8 ("\xc2\xb0") + juce::String (m).paddedLeft ('0', 2) + "'" + juce::String::charToString (h);
    };
    return one (lat, 'N', 'S') + " " + one (lon, 'E', 'W');
}
inline juce::String deg (double v, int dec = 0) { return fx (v, dec) + juce::String::fromUTF8 ("\xc2\xb0"); }
inline juce::String thousands (double v)   // 9614 -> "9,614"
{
    const auto s = juce::String ((juce::int64) std::llround (std::abs (v)));
    juce::String o;
    for (int i = 0; i < s.length(); ++i) { if (i && (s.length() - i) % 3 == 0) o += ","; o += s[i]; }
    return (v < 0 ? "-" : "") + o;
}
inline juce::String spaced (double v)      // 165625 -> "165 625" (the specimen's thin-space grouping)
{
    return thousands (v).replace (",", " ");
}
}
