// ProVoc - 1960s skeuomorphic look: walnut cheeks, cream enamel panels, bakelite
// chicken-head knobs, chrome bat switches, amber dial-glass displays and VU needles.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace provoc::ui
{
namespace col
{
const juce::Colour cream     { 0xffefe5cb };
const juce::Colour creamDark { 0xffd9ccaa };
const juce::Colour ink       { 0xff33261b };
const juce::Colour inkSoft   { 0xff6b5640 };
const juce::Colour walnut    { 0xff5b3620 };
const juce::Colour walnutDk  { 0xff3a2213 };
const juce::Colour tangerine { 0xffdd6a2c };
const juce::Colour mustard   { 0xffd9a634 };
const juce::Colour teal      { 0xff2f7d78 };
const juce::Colour avocado   { 0xff8c9a3c };
const juce::Colour cherry    { 0xffb5302b };
const juce::Colour sky       { 0xff6aa3b8 };
const juce::Colour plum      { 0xff7d4d6e };
const juce::Colour amber     { 0xffffb54a };
const juce::Colour amberDim  { 0xff8a5a1e };
const juce::Colour glass     { 0xff1e140c };
const juce::Colour chrome    { 0xffc9ccd0 };
const juce::Colour bakelite  { 0xff1b1714 };

inline juce::Colour module (int m)
{
    static const juce::Colour c[] = { col::cream, col::tangerine, col::cherry, col::mustard, col::plum, col::sky, col::teal, col::avocado, col::walnut, col::tangerine, col::teal };
    return c[juce::jlimit (0, 10, m)];
}
}

inline juce::Font labelFont (float h, bool bold = true) { return juce::Font (juce::FontOptions ("Helvetica Neue", h, bold ? juce::Font::bold : juce::Font::plain)); }
inline juce::Font scriptFont (float h) { return juce::Font (juce::FontOptions ("Georgia", h, juce::Font::bold | juce::Font::italic)); }
inline juce::Font displayFont (float h) { return juce::Font (juce::FontOptions ("Courier New", h, juce::Font::bold)); }

// ----------------------------------------------------------------------------------
struct Paint
{
    static void wood (juce::Graphics& g, juce::Rectangle<float> r, int seed = 7)
    {
        g.setGradientFill (juce::ColourGradient (col::walnut.brighter (0.15f), r.getX(), r.getY(), col::walnutDk, r.getRight(), r.getBottom(), false));
        g.fillRect (r);
        juce::Random rnd (seed);
        for (int i = 0; i < 70; ++i)
        {
            const float x = r.getX() + rnd.nextFloat() * r.getWidth();
            const float w = 0.5f + rnd.nextFloat() * 2.2f;
            g.setColour ((rnd.nextBool() ? juce::Colours::black : juce::Colour (0xffc08a5a)).withAlpha (0.05f + rnd.nextFloat() * 0.1f));
            juce::Path p; p.startNewSubPath (x, r.getY());
            float cx = x;
            for (float y = r.getY(); y < r.getBottom(); y += 20) { cx += (rnd.nextFloat() - 0.5f) * 3.0f; p.lineTo (cx, y); }
            g.strokePath (p, juce::PathStrokeType (w));
        }
        g.setColour (juce::Colours::black.withAlpha (0.35f)); g.drawRect (r, 1.0f);
    }

    static void brushed (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour base = juce::Colour (0xffb9b7b0))
    {
        g.setGradientFill (juce::ColourGradient (base.brighter (0.25f), r.getX(), r.getY(), base.darker (0.25f), r.getX(), r.getBottom(), false));
        g.fillRect (r);
        juce::Random rnd (3);
        for (float y = r.getY(); y < r.getBottom(); y += 1.5f)
        {
            g.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (0.02f + rnd.nextFloat() * 0.04f));
            g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
        }
    }

    static void enamel (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c = col::cream, float corner = 10)
    {
        juce::DropShadow (juce::Colours::black.withAlpha (0.45f), 10, { 0, 3 }).drawForRectangle (g, r.toNearestInt());
        g.setGradientFill (juce::ColourGradient (c.brighter (0.08f), r.getX(), r.getY(), c.darker (0.08f), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, corner);
        g.setColour (juce::Colours::white.withAlpha (0.45f)); g.drawRoundedRectangle (r.reduced (1.5f), corner - 1, 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.35f)); g.drawRoundedRectangle (r, corner, 1.2f);
    }

    static void screw (juce::Graphics& g, juce::Point<float> c, float rad = 5.0f)
    {
        g.setGradientFill (juce::ColourGradient (juce::Colours::white, c.x - rad, c.y - rad, juce::Colour (0xff6d6d6d), c.x + rad, c.y + rad, true));
        g.fillEllipse (c.x - rad, c.y - rad, rad * 2, rad * 2);
        g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawEllipse (c.x - rad, c.y - rad, rad * 2, rad * 2, 0.8f);
        g.drawLine (c.x - rad * 0.7f, c.y + rad * 0.3f, c.x + rad * 0.7f, c.y - rad * 0.3f, 1.2f);
    }

    static void engraved (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, juce::Font f, juce::Justification j = juce::Justification::centred, juce::Colour c = col::ink)
    {
        g.setFont (f);
        g.setColour (juce::Colours::white.withAlpha (0.5f)); g.drawText (t, r.translated (0, 1), j);
        g.setColour (c); g.drawText (t, r, j);
    }

    static void lamp (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, bool on)
    {
        const auto ctr = r.getCentre(); const float rad = r.getWidth() * 0.5f;
        g.setColour (juce::Colour (0xff8a8a8a)); g.fillEllipse (r.expanded (2));
        g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawEllipse (r.expanded (2), 1);
        if (on)
        {
            g.setGradientFill (juce::ColourGradient (c.withAlpha (0.55f), ctr.x, ctr.y, c.withAlpha (0.0f), ctr.x + rad * 2.6f, ctr.y, true));
            g.fillEllipse (r.expanded (rad * 1.6f));
        }
        g.setGradientFill (juce::ColourGradient (on ? c.brighter (0.9f) : c.darker (1.6f), ctr.x - rad * 0.3f, ctr.y - rad * 0.4f, on ? c : c.darker (2.4f), ctr.x + rad, ctr.y + rad, true));
        g.fillEllipse (r);
        // facets
        g.setColour (juce::Colours::white.withAlpha (on ? 0.6f : 0.25f));
        g.fillEllipse (ctr.x - rad * 0.45f, ctr.y - rad * 0.55f, rad * 0.5f, rad * 0.35f);
    }

    static void glassPanel (juce::Graphics& g, juce::Rectangle<float> r, float corner = 8)
    {
        g.setColour (juce::Colour (0xff111111)); g.fillRoundedRectangle (r.expanded (4), corner + 3);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd2d2d0), r.getX(), r.getY() - 4, juce::Colour (0xff707070), r.getX(), r.getBottom() + 4, false));
        g.drawRoundedRectangle (r.expanded (3), corner + 2, 2.5f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2b1c10), r.getCentreX(), r.getY(), col::glass, r.getCentreX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, corner);
        // amber back-light bloom
        g.setGradientFill (juce::ColourGradient (col::amber.withAlpha (0.10f), r.getCentreX(), r.getCentreY(), col::amber.withAlpha (0.0f), r.getRight(), r.getBottom(), true));
        g.fillRoundedRectangle (r, corner);
    }
    static void glassReflection (juce::Graphics& g, juce::Rectangle<float> r, float corner = 8)
    {
        juce::Path p; p.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight() * 0.42f, corner, corner, true, true, false, false);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.10f), r.getX(), r.getY(), juce::Colours::white.withAlpha (0.0f), r.getX(), r.getY() + r.getHeight() * 0.42f, false));
        g.fillPath (p);
    }
    static void glowText (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, juce::Font f, juce::Justification j = juce::Justification::centredLeft, juce::Colour c = col::amber)
    {
        g.setFont (f);
        g.setColour (c.withAlpha (0.18f));
        for (auto d : { juce::Point<float> (-1.2f, 0), { 1.2f, 0 }, { 0, -1.2f }, { 0, 1.2f } }) g.drawText (t, r.translated (d.x, d.y), j);
        g.setColour (c); g.drawText (t, r, j);
    }
};

// ----------------------------------------------------------------------------------
class Look : public juce::LookAndFeel_V4
{
public:
    Look()
    {
        setColour (juce::PopupMenu::backgroundColourId, col::cream);
        setColour (juce::PopupMenu::textColourId, col::ink);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, col::tangerine);
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour (juce::ComboBox::backgroundColourId, col::glass);
        setColour (juce::ComboBox::textColourId, col::amber);
        setColour (juce::ComboBox::arrowColourId, col::amber);
        setColour (juce::ComboBox::outlineColourId, juce::Colours::black);
        setColour (juce::TextEditor::backgroundColourId, col::glass);
        setColour (juce::TextEditor::textColourId, col::amber);
        setColour (juce::TextEditor::highlightColourId, col::amberDim);
        setColour (juce::TextEditor::outlineColourId, juce::Colours::black);
        setColour (juce::Label::textColourId, col::ink);
        setColour (juce::ListBox::backgroundColourId, col::glass);
        setColour (juce::ScrollBar::thumbColourId, col::amberDim);
        setColour (juce::AlertWindow::backgroundColourId, col::cream);
        setColour (juce::AlertWindow::textColourId, col::ink);
        setColour (juce::TextButton::buttonColourId, col::cream);
        setColour (juce::TextButton::textColourOffId, col::ink);
        setColour (juce::TooltipWindow::backgroundColourId, col::cream);
        setColour (juce::TooltipWindow::textColourId, col::ink);
    }

    juce::Font getPopupMenuFont() override { return labelFont (15, false); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return displayFont (15); }
    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return labelFont (juce::jmin (14.0f, h * 0.45f)); }
    juce::Font getLabelFont (juce::Label& l) override { return l.getFont(); }

    // ---- chicken-head / skirted bakelite knob ----
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4);
        const float rad = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
        const auto c = r.getCentre();
        const float ang = a0 + pos * (a1 - a0);
        const bool stepped = s.getInterval() > 0.0 && (s.getMaximum() - s.getMinimum()) / s.getInterval() < 20.0;
        const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
        // scale ticks
        g.setColour (col::ink.withAlpha (0.75f));
        const int ticks = stepped ? (int) std::round ((s.getMaximum() - s.getMinimum()) / s.getInterval()) + 1 : 11;
        for (int i = 0; i < ticks; ++i)
        {
            const float t = a0 + (a1 - a0) * (float) i / (float) juce::jmax (1, ticks - 1);
            const auto p1 = c.getPointOnCircumference (rad * 0.98f, t), p2 = c.getPointOnCircumference (rad * (i % 5 == 0 || stepped ? 0.80f : 0.87f), t);
            g.drawLine ({ p1, p2 }, i % 5 == 0 || stepped ? 1.6f : 1.0f);
        }
        // value arc (subtle, enamel paint)
        {
            juce::Path arc; arc.addCentredArc (c.x, c.y, rad * 0.9f, rad * 0.9f, 0, a0, ang, true);
            g.setColour (accent.withAlpha (0.85f)); g.strokePath (arc, juce::PathStrokeType (2.5f));
        }
        const float kr = rad * 0.72f;
        // shadow
        g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillEllipse (c.x - kr + 2, c.y - kr + 4, kr * 2, kr * 2);
        // chrome skirt
        g.setGradientFill (juce::ColourGradient (juce::Colours::white, c.x - kr, c.y - kr, juce::Colour (0xff6f7072), c.x + kr, c.y + kr, false));
        g.fillEllipse (c.x - kr, c.y - kr, kr * 2, kr * 2);
        // skirt knurls
        g.setColour (juce::Colours::black.withAlpha (0.18f));
        for (int i = 0; i < 36; ++i) { const float t = ang + i * juce::MathConstants<float>::twoPi / 36; g.drawLine ({ c.getPointOnCircumference (kr * 0.8f, t), c.getPointOnCircumference (kr, t) }, 1); }
        // bakelite body
        const float br = kr * 0.74f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a403a), c.x - br * 0.4f, c.y - br * 0.6f, col::bakelite, c.x + br * 0.5f, c.y + br, true));
        g.fillEllipse (c.x - br, c.y - br, br * 2, br * 2);
        // chicken-head pointer
        juce::Path ptr;
        ptr.startNewSubPath (0, -kr * 1.05f);
        ptr.lineTo (br * 0.42f, -br * 0.15f); ptr.quadraticTo (br * 0.5f, br * 0.55f, 0, br * 0.62f);
        ptr.quadraticTo (-br * 0.5f, br * 0.55f, -br * 0.42f, -br * 0.15f); ptr.closeSubPath();
        ptr.applyTransform (juce::AffineTransform::rotation (ang).translated (c));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a332e), c.x, c.y - kr, juce::Colour (0xff0f0c0a), c.x, c.y + kr, false));
        g.fillPath (ptr);
        g.setColour (juce::Colours::white.withAlpha (0.12f)); g.strokePath (ptr, juce::PathStrokeType (1));
        // pointer inlay line
        g.setColour (col::cream);
        g.drawLine ({ c.getPointOnCircumference (kr * 0.25f, ang), c.getPointOnCircumference (kr * 0.98f, ang) }, 2.4f);
        // highlight
        g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillEllipse (c.x - br * 0.6f, c.y - br * 0.8f, br * 0.9f, br * 0.6f);
    }

    // ---- console fader ----
    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle st, juce::Slider& s) override
    {
        if (st != juce::Slider::LinearVertical) { LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, 0, 0, st, s); return; }
        const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        const float cx = r.getCentreX();
        // slot
        g.setColour (juce::Colours::black.withAlpha (0.8f)); g.fillRoundedRectangle (cx - 3, r.getY(), 6, r.getHeight(), 3);
        // scale
        g.setColour (col::ink.withAlpha (0.7f));
        for (int i = 0; i <= 10; ++i) { const float yy = r.getY() + r.getHeight() * i / 10.0f; g.drawLine (cx - 16, yy, cx - (i % 5 == 0 ? 8 : 11), yy, 1); g.drawLine (cx + (i % 5 == 0 ? 8 : 11), yy, cx + 16, yy, 1); }
        // cap
        const auto cap = juce::Rectangle<float> (cx - 15, pos - 11, 30, 22);
        g.setColour (juce::Colours::black.withAlpha (0.4f)); g.fillRoundedRectangle (cap.translated (1, 3), 3);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white, cap.getX(), cap.getY(), juce::Colour (0xff77797c), cap.getX(), cap.getBottom(), false));
        g.fillRoundedRectangle (cap, 3);
        g.setColour (s.findColour (juce::Slider::thumbColourId)); g.fillRect (cap.getX() + 2, cap.getCentreY() - 1.5f, cap.getWidth() - 4, 3.0f);
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.drawRoundedRectangle (cap, 3, 1);
    }
    int getSliderThumbRadius (juce::Slider&) override { return 11; }

    // ---- bat-handle toggle ----
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool hl, bool) override
    {
        auto r = b.getLocalBounds().toFloat();
        const bool on = b.getToggleState();
        auto sw = r.removeFromTop (juce::jmin (r.getHeight() - 14, 40.0f));
        const float plateW = juce::jmin (22.0f, sw.getWidth() * 0.5f);
        auto plate = juce::Rectangle<float> (plateW, sw.getHeight()).withCentre (sw.getCentre());
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffe9e9e9), plate.getX(), plate.getY(), juce::Colour (0xff8a8a8a), plate.getRight(), plate.getBottom(), false));
        g.fillRoundedRectangle (plate, 4);
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.drawRoundedRectangle (plate, 4, 1);
        const auto c = plate.getCentre();
        g.setColour (juce::Colour (0xff3d3d3d)); g.fillEllipse (c.x - 6, c.y - 6, 12, 12);
        // bat handle
        const float len = plate.getHeight() * 0.48f;
        const float dir = on ? -1.0f : 1.0f;
        juce::Path bat; bat.startNewSubPath (c.x - 2.5f, c.y); bat.lineTo (c.x - 4.0f, c.y + dir * len); bat.lineTo (c.x + 4.0f, c.y + dir * len); bat.lineTo (c.x + 2.5f, c.y); bat.closeSubPath();
        g.setGradientFill (juce::ColourGradient (juce::Colours::white, c.x - 4, c.y, juce::Colour (0xff5d5f62), c.x + 4, c.y, false));
        g.fillPath (bat);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white, c.x - 5, c.y + dir * len - 4, juce::Colour (0xff6d6f72), c.x + 5, c.y + dir * len + 4, true));
        g.fillEllipse (c.x - 5, c.y + dir * len - 5, 10, 10);
        if (hl) { g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRoundedRectangle (plate, 4); }
        // tiny lamp
        Paint::lamp (g, { plate.getRight() + 4, plate.getY() + 2, 7, 7 }, b.findColour (juce::ToggleButton::tickColourId), on);
        g.setFont (labelFont (11));
        g.setColour (col::ink);
        g.drawFittedText (b.getButtonText(), r.toNearestInt(), juce::Justification::centred, 2);
    }

    // ---- ivory / chrome push keys ----
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg, bool hl, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (1.5f);
        const bool on = b.getToggleState();
        const float depth = down ? 1.0f : (on ? 2.0f : 4.0f);
        g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillRoundedRectangle (r.translated (0, 2), 5);
        auto face = r.withTrimmedBottom (depth);
        if (down || on) face = face.translated (0, depth * 0.5f);
        const juce::Colour base = on ? bg.brighter (0.15f) : bg;
        g.setGradientFill (juce::ColourGradient (base.brighter (0.35f), face.getX(), face.getY(), base.darker (0.12f), face.getX(), face.getBottom(), false));
        g.fillRoundedRectangle (face, 5);
        // side edge
        g.setColour (base.darker (0.5f)); g.fillRoundedRectangle (face.withY (face.getBottom() - 3).withHeight (depth + 3), 4);
        g.setGradientFill (juce::ColourGradient (base.brighter (0.35f), face.getX(), face.getY(), base.darker (0.12f), face.getX(), face.getBottom(), false));
        g.fillRoundedRectangle (face.withTrimmedBottom (2), 5);
        g.setColour (juce::Colours::white.withAlpha (hl ? 0.6f : 0.35f)); g.drawRoundedRectangle (face.reduced (1), 4, 1);
        if (on) { g.setColour (col::amber.withAlpha (0.35f)); g.drawRoundedRectangle (face.reduced (0.5f), 5, 2); }
    }
    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down) override
    {
        auto r = b.getLocalBounds().reduced (3).toFloat();
        if (down || b.getToggleState()) r = r.translated (0, 1.5f);
        const auto base = b.findColour (juce::TextButton::buttonColourId);
        const auto txt = base.getPerceivedBrightness() > 0.55f ? col::ink : juce::Colours::white.withAlpha (0.95f);
        g.setFont (getTextButtonFont (b, b.getHeight()));
        g.setColour (txt);
        g.drawFittedText (b.getButtonText(), r.toNearestInt(), juce::Justification::centred, 2);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
        g.setColour (juce::Colour (0xff0d0906)); g.fillRoundedRectangle (r, 4);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2c1d11), 0, 0, col::glass, 0, (float) h, false));
        g.fillRoundedRectangle (r.reduced (2), 3);
        g.setColour (juce::Colour (0xff9d9d9d)); g.drawRoundedRectangle (r.reduced (0.5f), 4, 1);
        juce::Path tri; const float cx = (float) w - 12, cy = (float) h * 0.5f;
        tri.addTriangle (cx - 4, cy - 2, cx + 4, cy - 2, cx, cy + 3);
        g.setColour (col::amber); g.fillPath (tri);
    }
    void positionComboBoxText (juce::ComboBox& b, juce::Label& l) override { l.setBounds (4, 1, b.getWidth() - 22, b.getHeight() - 2); l.setFont (displayFont (juce::jmin (16.0f, b.getHeight() * 0.62f))); }

    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
    {
        g.fillAll (col::cream);
        g.setColour (col::walnut); g.drawRect (0, 0, w, h, 2);
    }
};
} // namespace provoc::ui
