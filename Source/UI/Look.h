#pragma once
// 99Hertz family look (from AutoGroove / AutoEQ): brushed panel, knurled dials, lit hardware keys, LED screens.
// AutoDrums accent: signal green #5CE65C (no other 99Hertz plugin uses this hue).
#include <JuceHeader.h>
#include "BinaryData.h"
#include <map>

namespace Pal
{
    static const juce::Colour panelTop  { 0xff202124 };
    static const juce::Colour panelBot  { 0xff141517 };
    static const juce::Colour screen    { 0xff060707 };
    static const juce::Colour silk      { 0xffe4e5e7 };
    static const juce::Colour silkMid   { 0xffb4b7bc };
    static const juce::Colour silkLo    { 0xff7d8086 };
    static const juce::Colour lampOff   { 0xff3a3b3f };
    static const juce::Colour accent    { 0xff5ce65c };   // AutoDrums signal green
    static const juce::Colour warn      { 0xffff9a2e };
    static const juce::Colour cell      { 0xff26272b };
    static const juce::Colour cellBeat  { 0xff2f3035 };
}
// Lane colours (Sam, 28 Nov: "can all AutoDrums lanes have different colours?"). Kick family warm, hats cool,
// percussion greens / purples; every one bright enough to read on the near-black panel in a phone-sized video crop.
// The plugin accent stays for global controls.
namespace LaneCol
{
    inline juce::Colour forLane (int lane)   // DrumLane order
    {
        switch (lane)
        {
            case 0:  return juce::Colour (0xffff5a4e);   // kick: red
            case 1:  return juce::Colour (0xffff9f43);   // clap: orange
            case 2:  return juce::Colour (0xffffcf4d);   // snare: amber
            case 3:  return juce::Colour (0xff5b9dff);   // open hat: blue
            case 4:  return juce::Colour (0xff4fd8ff);   // closed hat: cyan
            case 5:  return juce::Colour (0xffa9bccc);   // crash / ride: steel
            case 6:  return juce::Colour (0xff9be55c);   // perc: lime
            case 11: return juce::Colour (0xffb98cff);   // rim: violet
            case 12: return juce::Colour (0xff4fe3a3);   // shaker: mint
            case 13: return juce::Colour (0xffe56bff);   // tom: magenta
            default: return juce::Colour (0xffc4c8ce);   // extras: light grey
        }
    }
    inline juce::Colour forCategory (int cat)   // df::Cat order -> the lane that browses it
    {
        static const int laneOf[] { 0, 2, 1, 4, 3, 11, 6, 13, 5, 12 };
        return cat >= 0 && cat < 10 ? forLane (laneOf[cat]) : juce::Colour (0xff5ce65c);
    }
}

// ── Fonts (embedded, OFL: Barlow Condensed + Share Tech Mono) ────────────────
namespace Fonts
{
    inline juce::Typeface::Ptr load (const char* data, int size) { return juce::Typeface::createSystemTypefaceFor (data, (size_t) size); }
    inline juce::Typeface::Ptr bold()  { static auto t = load (BinaryData::BarlowCondensedBold_ttf,     BinaryData::BarlowCondensedBold_ttfSize);     return t; }
    inline juce::Typeface::Ptr semi()  { static auto t = load (BinaryData::BarlowCondensedSemiBold_ttf, BinaryData::BarlowCondensedSemiBold_ttfSize); return t; }
    inline juce::Typeface::Ptr med()   { static auto t = load (BinaryData::BarlowCondensedMedium_ttf,   BinaryData::BarlowCondensedMedium_ttfSize);   return t; }
    inline juce::Typeface::Ptr mono()  { static auto t = load (BinaryData::ShareTechMonoRegular_ttf,    BinaryData::ShareTechMonoRegular_ttfSize);    return t; }
    inline juce::Font make (juce::Typeface::Ptr t, float size, float spacing = 0.0f)
    {
        return juce::Font (juce::FontOptions (t).withPointHeight (size).withKerningFactor (spacing));
    }
    inline juce::Font silkBold (float s, float sp = 0.2f)  { return make (bold(), s, sp); }
    inline juce::Font silkSemi (float s, float sp = 0.16f) { return make (semi(), s, sp); }
    inline juce::Font silkMed  (float s, float sp = 0.14f) { return make (med(), s, sp); }
    inline juce::Font led      (float s, float sp = 0.06f) { return make (mono(), s, sp); }
}

inline float textWidth (const juce::Font& f, const juce::String& t)
{
    juce::GlyphArrangement ga; ga.addLineOfText (f, t, 0, 0);
    return ga.getBoundingBox (0, -1, true).getWidth();
}

inline void glowText (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, juce::Justification j, juce::Colour c)
{
    g.setColour (c.withAlpha (0.18f));
    for (auto d : { juce::Point<float> (-1.0f, 0.0f), { 1.0f, 0.0f }, { 0.0f, -1.0f }, { 0.0f, 1.0f } })
        g.drawText (t, r.translated (d.x, d.y), j, false);
    g.setColour (c);
    g.drawText (t, r, j, false);
}

inline void drawScreen (juce::Graphics& g, juce::Rectangle<float> r, float rad = 5.0f)
{
    g.setColour (juce::Colours::white.withAlpha (0.09f));
    g.fillRoundedRectangle (r.translated (0, 1.0f), rad);
    g.setColour (Pal::screen);
    g.fillRoundedRectangle (r, rad);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black, 0, r.getY(), juce::Colours::transparentBlack, 0, r.getY() + 10.0f, false));
    g.fillRoundedRectangle (r, rad);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (r, rad, 1.0f);
}

inline void drawScrew (juce::Graphics& g, juce::Point<float> c, float angle)
{
    const float R = 7.0f;
    juce::ColourGradient gr (juce::Colour (0xff7a7c81), c.x - 1.5f, c.y - 2.5f, juce::Colour (0xff1c1d1f), c.x + R, c.y + R, true);
    gr.addColour (0.6, juce::Colour (0xff3b3c40));
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.fillEllipse (c.x - R, c.y - R + 1.0f, 2 * R, 2 * R);
    g.setGradientFill (gr);
    g.fillEllipse (c.x - R, c.y - R, 2 * R, 2 * R);
    juce::Path slot;
    slot.addRoundedRectangle (-5.0f, -1.0f, 10.0f, 2.0f, 1.0f);
    g.setColour (juce::Colour (0xff101012));
    g.fillPath (slot, juce::AffineTransform::rotation (angle).translated (c));
}

inline void padlock (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, bool open = false)
{
    auto body = r.removeFromBottom (r.getHeight() * 0.58f);
    juce::Path shackle;   // open = the shackle lifted and swung right
    shackle.addCentredArc (body.getCentreX() + (open ? body.getWidth() * 0.32f : 0.0f), body.getY() - (open ? 2.5f : 0.0f),
                           body.getWidth() * 0.3f, r.getHeight() * 0.85f, 0,
                           -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
    g.setColour (c);
    g.strokePath (shackle, juce::PathStrokeType (1.4f));
    g.fillRoundedRectangle (body, 1.5f);
}


class HardwareLookAndFeel : public juce::LookAndFeel_V4
{
public:
    HardwareLookAndFeel() { setColourScheme (juce::LookAndFeel_V4::getDarkColourScheme()); }

    const juce::Image& knobBody (int D)
    {
        auto& img = bodies[D];
        if (img.isValid()) return img;
        const float sc = 2.0f;
        img = juce::Image (juce::Image::ARGB, (int) (D * sc), (int) (D * sc) + (int) (D * 0.2f * sc), true, juce::SoftwareImageType());   // CPU-drawn (Direct2D artefacts on Windows)
        juce::Graphics g (img);
        g.addTransform (juce::AffineTransform::scale (sc));
        const float R = D * 0.5f;
        const juce::Point<float> c (R, R);
        const float rs = R * 0.705f, rc = R * 0.564f;
        for (int i = 0; i < 6; ++i)
        {
            g.setColour (juce::Colours::black.withAlpha (0.10f));
            const float e = rs + i * 1.2f;
            g.fillEllipse (c.x - e, c.y - e + R * 0.14f, 2 * e, 2 * e);
        }
        juce::Path skirt; skirt.addEllipse (c.x - rs, c.y - rs, 2 * rs, 2 * rs);
        g.setColour (juce::Colour (0xff0d0d0f)); g.fillPath (skirt);
        g.setColour (juce::Colour (0xff303135));
        for (int k = 0; k < 60; ++k)
        {
            juce::Path w;
            const float a0 = k * juce::MathConstants<float>::twoPi / 60.0f, a1 = a0 + juce::MathConstants<float>::twoPi / 120.0f;
            w.addPieSegment (c.x - rs, c.y - rs, 2 * rs, 2 * rs, a0, a1, 0.0f);
            g.fillPath (w);
        }
        g.setColour (juce::Colour (0xff050506)); g.drawEllipse (c.x - rs, c.y - rs, 2 * rs, 2 * rs, 1.0f);
        juce::ColourGradient sh (juce::Colours::white.withAlpha (0.16f), 0, c.y - rs, juce::Colours::black.withAlpha (0.42f), 0, c.y + rs, false);
        sh.addColour (0.38, juce::Colours::transparentWhite);
        g.setGradientFill (sh); g.fillPath (skirt);
        juce::ColourGradient cg (juce::Colour (0xff404145), c.x, c.y - rc * 0.48f, juce::Colour (0xff17181a), c.x, c.y + rc * 1.1f, true);
        cg.addColour (0.52, juce::Colour (0xff26272a));
        g.setGradientFill (cg);
        g.fillEllipse (c.x - rc, c.y - rc, 2 * rc, 2 * rc);
        g.setColour (juce::Colours::white.withAlpha (0.2f));
        g.drawEllipse (c.x - rc + 0.5f, c.y - rc + 0.5f, 2 * rc - 1.0f, 2 * rc - 1.0f, 0.6f);
        g.setColour (juce::Colour (0xff08080a));
        g.drawEllipse (c.x - rc, c.y - rc, 2 * rc, 2 * rc, 1.0f);
        return img;
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        const int D = juce::jmin (w, h);
        const float R = D * 0.5f;
        const juce::Point<float> c ((float) x + w * 0.5f, (float) y + R);
        const auto& props = s.getProperties();
        if (props.contains ("displayPos")) pos = (float) props["displayPos"];
        const int steps = (int) props.getWithDefault ("steps", 0);
        const bool locked = (bool) props.getWithDefault ("locked", false);
        const float angle = startAngle + juce::jlimit (0.0f, 1.0f, pos) * (endAngle - startAngle);
        if (locked) g.beginTransparencyLayer (0.55f);

        const int ticks = steps > 1 ? steps - 1 : 10;
        const bool customTicks = (bool) props.getWithDefault ("customTicks", false);
        for (int k = 0; k <= (customTicks ? -1 : ticks); ++k)
        {
            const float a = startAngle + k * (endAngle - startAngle) / ticks;
            const float sx = std::sin (a), sy = -std::cos (a);
            const bool strong = steps > 1 || k == 0 || k == ticks;
            g.setColour (juce::Colour (0xffd4d6da).withAlpha (strong ? 0.9f : 0.55f));
            g.drawLine (c.x + sx * R * 0.86f, c.y + sy * R * 0.86f, c.x + sx * R * 0.99f, c.y + sy * R * 0.99f, steps > 1 ? 1.6f : 1.3f);
        }
        {
            juce::Path arc;
            arc.addCentredArc (c.x, c.y, R * 0.79f, R * 0.79f, 0, startAngle, angle, true);
            g.setColour (Pal::accent.withAlpha (0.25f));
            g.strokePath (arc, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (Pal::accent);
            g.strokePath (arc, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        const auto& body = knobBody (D);
        g.drawImage (body, juce::Rectangle<float> (c.x - R, c.y - R, (float) D, (float) body.getHeight() / 2.0f));

        const float rc = R * 0.564f;
        const float sx = std::sin (angle), sy = -std::cos (angle);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawLine (c.x + sx * rc * 0.2f, c.y + sy * rc * 0.2f + 1.0f, c.x + sx * rc * 0.88f, c.y + sy * rc * 0.88f + 1.0f, D * 0.045f);
        g.setColour (juce::Colour (0xfff4f4f1));
        g.drawLine (c.x + sx * rc * 0.2f, c.y + sy * rc * 0.2f, c.x + sx * rc * 0.88f, c.y + sy * rc * 0.88f, D * 0.045f);
        if (locked)
        {
            g.endTransparencyLayer();
            // padlock badge on the cap
            auto badge = juce::Rectangle<float> (c.x - 9.0f, c.y - 10.0f, 18.0f, 20.0f);
            g.setColour (juce::Colour (0xff17181a).withAlpha (0.85f));
            g.fillEllipse (c.x - 11.0f, c.y - 11.0f, 22.0f, 22.0f);
            padlock (g, badge.reduced (3.5f, 3.0f), Pal::silk);
        }
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        if (b.getProperties().contains ("pill"))
        {
            auto r = b.getLocalBounds().toFloat().reduced (0.5f);
            const bool warnCol = (bool) b.getProperties()["warn"];
            const auto c = warnCol ? Pal::warn : Pal::accent;
            g.setColour (c.withAlpha (over ? 0.22f : 0.12f));
            g.fillRoundedRectangle (r, r.getHeight() / 2);
            g.setColour (c.withAlpha (0.7f));
            g.drawRoundedRectangle (r, r.getHeight() / 2, 1.0f);
            return;
        }
        auto r = b.getLocalBounds().toFloat().reduced (1.0f).withTrimmedBottom (3.0f);
        const bool on = b.getToggleState() || down;
        if (on) r.translate (0.0f, 2.0f);
        const float rad = 6.0f;
        g.setColour (juce::Colours::black);
        g.fillRoundedRectangle (r.translated (0.0f, on ? 1.0f : 3.0f), rad);
        g.setGradientFill (juce::ColourGradient (juce::Colour (over ? 0xff34353a : 0xff2e2f33), 0, r.getY(),
                                                 juce::Colour (0xff1c1d20), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, rad);
        g.setColour (juce::Colours::white.withAlpha (0.13f));
        g.drawLine (r.getX() + rad, r.getY() + 1.0f, r.getRight() - rad, r.getY() + 1.0f, 1.0f);
        g.setColour (juce::Colour (0xff050506));
        g.drawRoundedRectangle (r, rad, 1.0f);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down) override
    {
        if (b.getProperties().contains ("pill"))
        {
            const bool warnCol = (bool) b.getProperties()["warn"];
            g.setFont (Fonts::led (11.5f, 0.1f));
            g.setColour (warnCol ? Pal::warn : Pal::accent);
            g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
            return;
        }
        const bool locked = (bool) b.getProperties().getWithDefault ("locked", false);
        const bool on  = b.getToggleState() && ! locked;
        const bool lit = b.getProperties().contains ("lampState") ? ((bool) b.getProperties()["lampState"] && ! locked)
                                                                   : (on || ((bool) b.getProperties().getWithDefault ("lit", false) && ! locked));
        auto r = b.getLocalBounds().toFloat().reduced (1.0f).withTrimmedBottom (3.0f);
        if (on || down) r.translate (0.0f, 2.0f);
        if (r.getHeight() < 26.0f || r.getWidth() < 44.0f)
        {   // too short or too narrow for a lamp (its glow spilled out of the box: 1 2 4 8, < >): lit = green text
            g.setFont (Fonts::silkSemi (r.getHeight() < 26.0f ? 12.0f : 15.0f, 0.12f));
            g.setColour (lit ? Pal::accent : Pal::silkMid.withAlpha (b.isEnabled() ? 1.0f : 0.5f));
            g.drawText (b.getButtonText(), r, juce::Justification::centred);
            return;
        }
        const bool small = r.getHeight() < 34.0f;

        const float lw = small ? 20.0f : 30.0f, lh = small ? 3.0f : 4.0f;
        auto lamp = juce::Rectangle<float> (r.getCentreX() - lw / 2, r.getY() + (small ? 6.0f : 9.0f), lw, lh);
        const auto lampCol = b.getProperties().contains ("lampColour") ? juce::Colour ((juce::uint32) (juce::int64) b.getProperties()["lampColour"]) : Pal::accent;
        if (lit)
        {
            g.setColour (lampCol.withAlpha (0.25f));
            g.fillRoundedRectangle (lamp.expanded (3.0f, 2.5f), 3.0f);
            g.setColour (lampCol);
        }
        else g.setColour (Pal::lampOff);
        g.fillRoundedRectangle (lamp, lh / 2);

        if (locked)
            padlock (g, { r.getRight() - 17.0f, r.getY() + 6.0f, 9.0f, 11.0f }, Pal::silkLo);
        g.setFont (b.getProperties().contains ("big") ? Fonts::silkBold (34.0f, 0.0f) : Fonts::silkSemi (small ? 12.0f : 14.5f, 0.14f));
        g.setColour (on ? juce::Colour (0xfff2f2ef) : Pal::silkMid.withAlpha (b.isEnabled() ? 1.0f : 0.5f));
        g.drawText (b.getButtonText(), r.withTrimmedTop (lamp.getBottom() - r.getY()), juce::Justification::centred);
    }

    // ── tooltips: the same dark panel ──
    void drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h) override
    {
        g.fillAll (Pal::panelBot);
        g.setColour (Pal::lampOff);
        g.drawRect (0, 0, w, h, 1);
        g.setColour (Pal::silk);
        g.setFont (Fonts::silkMed (14.0f, 0.03f));
        g.drawFittedText (text, juce::Rectangle<int> (0, 0, w, h).reduced (10, 6), juce::Justification::centredLeft, 4, 0.9f);
    }
    juce::Rectangle<int> getTooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> parent) override
    {
        const int w = juce::jmin (380, (int) juce::GlyphArrangement::getStringWidth (Fonts::silkMed (14.0f, 0.03f), text) + 24);
        const int lines = juce::jmax (1, (int) std::ceil (juce::GlyphArrangement::getStringWidth (Fonts::silkMed (14.0f, 0.03f), text) / 356.0f));
        const int h = 14 + lines * 18;
        return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 12, pos.y + 18, w, h).constrainedWithin (parent);
    }

    // ── menus (HISTORY, FILLS, lane, folder, presets): the plugin's dark panel, condensed type, green accent ──
    juce::Font getPopupMenuFont() override { return Fonts::silkSemi (16.0f, 0.06f); }
    int getPopupMenuBorderSize() override { return 6; }
    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
    {
        g.fillAll (Pal::panelBot);
        g.setColour (Pal::lampOff);
        g.drawRect (0, 0, w, h, 1);
    }
    void getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int, int& idealW, int& idealH) override
    {
        if (isSeparator) { idealW = 50; idealH = 9; return; }
        idealH = 28;
        idealW = (int) std::ceil (juce::GlyphArrangement::getStringWidth (getPopupMenuFont(), text)) + 60;
    }
    void drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& name) override
    {
        g.setFont (Fonts::silkBold (12.5f, 0.22f));
        g.setColour (Pal::silkLo);
        g.drawFittedText (name.toUpperCase(), area.withTrimmedLeft (14).withTrimmedBottom (3), juce::Justification::bottomLeft, 1);
    }
    void drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive, bool isHighlighted,
                            bool isTicked, bool hasSubMenu, const juce::String& text, const juce::String& shortcut,
                            const juce::Drawable*, const juce::Colour* textColour) override
    {
        if (isSeparator)
        {
            g.setColour (Pal::lampOff);
            g.fillRect (area.reduced (10, 0).withHeight (1).withCentre (area.getCentre()));
            return;
        }
        auto r = area.toFloat().reduced (4.0f, 1.0f);
        const bool hot = isHighlighted && isActive;
        if (hot)
        {
            g.setColour (Pal::accent.withAlpha (0.13f));
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (Pal::accent.withAlpha (0.8f));
            g.fillRoundedRectangle (r.withWidth (3.0f), 1.5f);
        }
        if (isTicked)   // the current one: a lit lamp
        {
            const auto c = juce::Point<float> (r.getX() + 13.0f, r.getCentreY());
            g.setColour (Pal::accent.withAlpha (0.3f)); g.fillEllipse (c.x - 5.0f, c.y - 5.0f, 10.0f, 10.0f);
            g.setColour (Pal::accent);                  g.fillEllipse (c.x - 3.0f, c.y - 3.0f, 6.0f, 6.0f);
        }
        juce::Colour col = ! isActive ? Pal::silkLo.withAlpha (0.55f)
                         : hot ? Pal::silk
                         : isTicked ? Pal::accent
                         : (textColour != nullptr ? *textColour : Pal::silkMid);
        g.setColour (col);
        g.setFont (getPopupMenuFont());
        auto t = r.withTrimmedLeft (26.0f).withTrimmedRight (hasSubMenu ? 22.0f : 10.0f);
        g.drawFittedText (text, t.toNearestInt(), juce::Justification::centredLeft, 1, 0.85f);
        if (shortcut.isNotEmpty())
        {
            g.setColour (Pal::silkLo);
            g.drawText (shortcut, t, juce::Justification::centredRight);
        }
        if (hasSubMenu)
        {
            const float x = r.getRight() - 14.0f, y = r.getCentreY();
            juce::Path chev;
            chev.startNewSubPath (x - 2.5f, y - 4.5f); chev.lineTo (x + 2.0f, y); chev.lineTo (x - 2.5f, y + 4.5f);
            g.setColour (hot ? Pal::accent : Pal::silkLo);
            g.strokePath (chev, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

private:
    std::map<int, juce::Image> bodies;
};
