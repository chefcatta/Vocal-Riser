#include "PluginEditor.h"
#include "BinaryData.h"

// L'interfaccia si disegna in coordinate "logiche" e viene ingrandita del 25%
static constexpr float uiScale  = 1.25f;
static constexpr int   logicalW = 560, logicalH = 528;

namespace
{
    using namespace juce;
    constexpr float pi = MathConstants<float>::pi, twoPi = MathConstants<float>::twoPi;

    struct Fonts                               // Barlow Semi Condensed (licenza SIL OFL)
    {
        Typeface::Ptr medium = Typeface::createSystemTypefaceFor (BinaryData::BarlowSemiCondensedMedium_ttf,   (size_t) BinaryData::BarlowSemiCondensedMedium_ttfSize);
        Typeface::Ptr semi   = Typeface::createSystemTypefaceFor (BinaryData::BarlowSemiCondensedSemiBold_ttf, (size_t) BinaryData::BarlowSemiCondensedSemiBold_ttfSize);
        static Fonts& get() { static Fonts f; return f; }
    };
    Font medium (float h)                 { return Font (FontOptions (Fonts::get().medium).withHeight (h)); }
    Font semi   (float h, float k = 0.0f) { return Font (FontOptions (Fonts::get().semi).withHeight (h)).withExtraKerningFactor (k); }
    Font label  (float h = 13.5f)         { return semi (h, 0.05f); }       // serigrafia sul pannello
    float widthOf (const Font& f, const String& t) { return GlyphArrangement::getStringWidth (f, t); }

    void text (Graphics& g, const Font& f, const String& t, Rectangle<float> r, Justification j, Colour c)
    {
        g.setColour (c);
        g.setFont (f);
        g.drawText (t, r, j, false);
    }

    PathStrokeType pen (float w) { return PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded); }
    Rectangle<float> circle (Point<float> c, float r) { return Rectangle<float> (r * 2, r * 2).withCentre (c); }

    //==========================================================================
    void icon (Graphics& g, const String& name, Rectangle<float> r, Colour c)
    {
        const auto o = r.getCentre();
        const float s = r.getWidth();
        Path p;
        g.setColour (c);
        if (name == "loop")
        {
            const float w = s * 0.5f, h = s * 0.30f;
            p.startNewSubPath (o.x - w, o.y + 0.6f); p.lineTo (o.x - w, o.y - h + 2.0f); p.quadraticTo (o.x - w, o.y - h, o.x - w + 2.0f, o.y - h); p.lineTo (o.x + w - 0.6f, o.y - h);
            p.startNewSubPath (o.x + w, o.y - 0.6f); p.lineTo (o.x + w, o.y + h - 2.0f); p.quadraticTo (o.x + w, o.y + h, o.x + w - 2.0f, o.y + h); p.lineTo (o.x - w + 0.6f, o.y + h);
            p.startNewSubPath (o.x + w - 3.2f, o.y - h - 2.8f); p.lineTo (o.x + w - 0.4f, o.y - h); p.lineTo (o.x + w - 3.2f, o.y - h + 2.8f);
            p.startNewSubPath (o.x - w + 3.2f, o.y + h - 2.8f); p.lineTo (o.x - w + 0.4f, o.y + h); p.lineTo (o.x - w + 3.2f, o.y + h + 2.8f);
            g.strokePath (p, pen (1.4f));
        }
        else if (name == "down" || name == "left" || name == "right")
        {
            p.startNewSubPath (-2.8f, -1.4f); p.lineTo (0.0f, 1.4f); p.lineTo (2.8f, -1.4f);
            g.strokePath (p, pen (1.5f), AffineTransform::rotation (name == "down" ? 0.0f : name == "left" ? pi * 0.5f : -pi * 0.5f).translated (o));
        }
        else if (name == "sun")
        {
            g.drawEllipse (circle (o, s * 0.2f), 1.4f);
            for (int i = 0; i < 8; ++i)
            {
                const float a = twoPi * (float) i / 8.0f;
                p.startNewSubPath (o.getPointOnCircumference (s * 0.34f, a)); p.lineTo (o.getPointOnCircumference (s * 0.47f, a));
            }
            g.strokePath (p, pen (1.4f));
        }
        else if (name == "moon")
        {
            const float R = s * 0.40f;
            p.addCentredArc (o.x, o.y, R, R, 0.0f, 0.35f, 0.35f + pi * 1.42f, true);
            const auto e = o.getPointOnCircumference (R, 0.35f);
            p.cubicTo (o.x - R * 0.35f, o.y + R * 0.75f, o.x + R * 0.95f, o.y + R * 0.30f, e.x, e.y);
            p.closeSubPath();
            g.strokePath (p, pen (1.4f));
        }
    }

    // il cappello di CHEF CATTA, ridotto a marchio
    void mark (Graphics& g, Rectangle<float> r, Colour c)
    {
        const auto P = [&] (float x, float y) { return Point<float> (r.getX() + x * r.getWidth(), r.getY() + y * r.getHeight()); };
        Path hat;
        hat.startNewSubPath (P (0.21f, 0.70f));
        hat.lineTo (P (0.21f, 0.53f));
        hat.cubicTo (P (-0.05f, 0.50f), P (0.00f, 0.14f), P (0.27f, 0.21f));
        hat.cubicTo (P (0.32f, -0.03f), P (0.68f, -0.03f), P (0.73f, 0.21f));
        hat.cubicTo (P (1.00f, 0.14f), P (1.05f, 0.50f), P (0.79f, 0.53f));
        hat.lineTo (P (0.79f, 0.70f));
        hat.closeSubPath();
        g.setColour (c);
        g.fillPath (hat);
        g.fillRect (Rectangle<float> (P (0.21f, 0.78f), P (0.79f, 0.93f)));
    }

    // uno spicchio con i lati paralleli al taglio (la fessura e larga uguale dappertutto)
    Path slice (Point<float> c, float r0, float r1, float a0, float a1, float gap)
    {
        Path p;
        const float i0 = std::asin (gap / r0), i1 = std::asin (gap / r1);
        p.addCentredArc (c.x, c.y, r1, r1, 0.0f, a0 + i1, a1 - i1, true);
        p.addCentredArc (c.x, c.y, r0, r0, 0.0f, a1 - i0, a0 + i0, false);
        p.closeSubPath();
        return p;
    }

    // vano incassato nel pannello: ombra in alto, filo di luce in basso
    void recess (Graphics& g, Rectangle<float> r, float corner, const Theme& t, Colour fill)
    {
        g.setColour (Colours::white.withAlpha (t.dark ? 0.07f : 0.75f));
        g.drawRoundedRectangle (r.translated (0.0f, 1.0f), corner, 1.0f);
        g.setColour (fill);
        g.fillRoundedRectangle (r, corner);
        {
            Graphics::ScopedSaveState ss (g);
            Path clip; clip.addRoundedRectangle (r, corner);
            g.reduceClipRegion (clip);
            const float a = t.dark ? 0.45f : 0.14f;
            g.setGradientFill (ColourGradient (Colours::black.withAlpha (a), 0.0f, r.getY(), Colours::black.withAlpha (0.0f), 0.0f, r.getY() + jmin (9.0f, r.getHeight() * 0.4f), false));
            g.fillRect (r);
        }
        g.setColour (t.windowEdge);
        g.drawRoundedRectangle (r, corner, 1.0f);
    }

    // tasto in rilievo
    void keycap (Graphics& g, Rectangle<float> r, float corner, const Theme& t, bool pressed, bool over)
    {
        Path p; p.addRoundedRectangle (r, corner);
        if (! pressed) DropShadow (Colours::black.withAlpha (t.dark ? 0.5f : 0.24f), 5, { 0, 2 }).drawForPath (g, p);
        auto a = t.capTop, b = t.capBottom;
        if (over)    { a = a.brighter (0.06f); b = b.brighter (0.06f); }
        if (pressed) std::swap (a, b);
        g.setGradientFill (ColourGradient (a, 0.0f, r.getY(), b, 0.0f, r.getBottom(), false));
        g.fillPath (p);
        g.setColour (Colours::white.withAlpha (t.dark ? 0.10f : 0.85f));
        g.drawRoundedRectangle (r.reduced (1.0f), corner - 1.0f, 1.0f);
        g.setColour (t.capEdge);
        g.drawRoundedRectangle (r, corner, 1.0f);
    }

    // spia a led
    void led (Graphics& g, Point<float> c, bool on, const Theme& t)
    {
        g.setColour (on ? t.accent : (t.dark ? Colour (0xff131415) : Colour (0xffa9abad)));
        g.fillEllipse (circle (c, 3.4f));
        if (on)
        {
            g.setGradientFill (ColourGradient (t.accent.withAlpha (0.45f), c.x, c.y, t.accent.withAlpha (0.0f), c.x + 9.0f, c.y, true));
            g.fillEllipse (circle (c, 9.0f));
        }
        g.setColour (Colours::black.withAlpha (0.35f));
        g.drawEllipse (circle (c, 3.4f), 0.8f);
        g.setColour (Colours::white.withAlpha (on ? 0.7f : 0.25f));
        g.fillEllipse (circle (c.translated (-1.0f, -1.2f), 0.9f));
    }
}

//==============================================================================
Theme Theme::make (bool dark)
{
    Theme t;
    t.dark = dark;
    t.accent = Colour (0xffe0452a);                     // pomodoro: solo per cio che e acceso
    if (dark)
    {
        t.panelTop = Colour (0xff3a3c3e); t.panelBottom = Colour (0xff27292b);
        t.ink = Colour (0xffe9e8e4);      t.ink2 = Colour (0xffa3a5a6);   t.line = Colour (0xff1b1c1d);
        t.window = Colour (0xff17181a);   t.windowEdge = Colour (0xff101112);
        t.wave = Colour (0xffe6e6e2);
        t.capTop = Colour (0xff505356);   t.capBottom = Colour (0xff3b3d40); t.capEdge = Colour (0xff18191a);
        t.glass = Colour (0xffe8ecee);
    }
    else
    {
        t.panelTop = Colour (0xffe6e7e7); t.panelBottom = Colour (0xffcfd1d2);
        t.ink = Colour (0xff232527);      t.ink2 = Colour (0xff606467);   t.line = Colour (0xffb2b5b7);
        t.window = Colour (0xffc3c7c9);   t.windowEdge = Colour (0xff9da1a3);
        t.wave = Colour (0xff26292c);
        t.capTop = Colour (0xfffafafa);   t.capBottom = Colour (0xffdddfe0); t.capEdge = Colour (0xff9fa2a4);
        t.glass = Colours::white;
    }
    return t;
}

static PropertiesFile::Options themeFileOptions()
{
    PropertiesFile::Options o;
    o.applicationName = "Chef Riser";
    o.filenameSuffix = ".settings";
    o.folderName = "Chef Catta";
    o.osxLibrarySubFolder = "Application Support";
    return o;
}
bool Theme::loadDark()          { return PropertiesFile (themeFileOptions()).getBoolValue ("dark", false); }
void Theme::saveDark (bool d)   { PropertiesFile f (themeFileOptions()); f.setValue ("dark", d); f.save(); }

//==============================================================================
Rectangle<int> RiserLookAndFeel::getTooltipBounds (const String& t, Point<int> pos, Rectangle<int> area)
{
    const int w = roundToInt (widthOf (medium (16.0f), t)) + 20, h = 26;
    return Rectangle<int> (pos.x > area.getCentreX() ? pos.x - (w + 12) : pos.x + 18, pos.y + 18, w, h).constrainedWithin (area);
}

void RiserLookAndFeel::drawTooltip (Graphics& g, const String& t, int w, int h)
{
    g.fillAll (Colour (0xff232527));
    text (g, medium (16.0f), t, Rectangle<int> (w, h).toFloat(), Justification::centred, Colour (0xfff2f2f0));
}

//==============================================================================
// Corpo della manopola: alluminio tornito. I riflessi a ventaglio dipendono dall'angolo,
// quindi si calcolano pixel per pixel una volta sola.
static Image makeKnobBody (float R, float scale, bool dark)
{
    const float side = R * 2.0f + 44.0f;
    const int   px = jmax (1, roundToInt (side * scale));
    Image img (Image::ARGB, px, px, true);
    const Point<float> c (side * 0.5f, side * 0.5f);
    {
        Graphics g (img);
        g.addTransform (AffineTransform::scale (scale));
        Path disc; disc.addEllipse (circle (c, R));
        DropShadow (Colours::black.withAlpha (dark ? 0.65f : 0.42f), 16, { 0, 9 }).drawForPath (g, disc);
        DropShadow (Colours::black.withAlpha (dark ? 0.5f : 0.30f), 4, { 0, 2 }).drawForPath (g, disc);
        // fianco smussato
        g.setGradientFill (dark ? ColourGradient (Colour (0xff7d8184), c.x, c.y - R, Colour (0xff17181a), c.x, c.y + R, false)
                                : ColourGradient (Colours::white, c.x, c.y - R, Colour (0xff75797c), c.x, c.y + R, false));
        g.fillPath (disc);
    }
    const float Rf = R - 5.5f;
    Random rng (5);
    std::vector<float> ring ((size_t) (Rf * scale * 2.0f) + 4);
    for (auto& v : ring) v = rng.nextFloat() - 0.5f;               // righe concentriche della tornitura
    Image::BitmapData d (img, Image::BitmapData::readWrite);
    for (int y = 0; y < px; ++y)
        for (int x = 0; x < px; ++x)
        {
            const float dx = ((float) x + 0.5f) / scale - c.x, dy = ((float) y + 0.5f) / scale - c.y;
            const float r = std::sqrt (dx * dx + dy * dy);
            const float cover = jlimit (0.0f, 1.0f, (Rf - r) * scale + 0.5f);
            if (cover <= 0.0f) continue;
            const float a = std::atan2 (dx, -dy);
            // due lame di luce opposte, piu una secondaria
            const float l1 = std::pow (0.5f + 0.5f * std::cos (2.0f * (a - 0.62f)), 5.0f);
            const float l2 = std::pow (0.5f + 0.5f * std::cos (2.0f * (a - 0.62f - pi * 0.5f)), 9.0f);
            float v = dark ? 0.215f + 0.24f * l1 + 0.05f * l2 : 0.735f + 0.245f * l1 + 0.06f * l2;
            v += ring[(size_t) (r * scale * 2.0f)] * (dark ? 0.020f : 0.026f);
            v -= 0.05f * std::pow (r / Rf, 6.0f);
            const auto u = (uint8) jlimit (0, 255, roundToInt (v * 255.0f));
            const auto col = Colour (u, (uint8) jmin (255, u + 1), (uint8) jmin (255, u + 3));
            const auto under = d.getPixelColour (x, y);
            d.setPixelColour (x, y, under.interpolatedWith (col, cover));
        }
    return img;
}

void RiserLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float, float, Slider& s)
{
    const auto  area = Rectangle<int> (x, y, w, h).toFloat();
    const auto  c = area.getCentre();
    const float outer = area.getWidth() * 0.5f - 3.0f, r1 = outer - 5.0f, r0 = outer * 0.735f, R = outer * 0.68f;
    const float step = twoPi / 8.0f;
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();

    // sede circolare incassata
    g.setColour (Colours::white.withAlpha (theme.dark ? 0.08f : 0.85f));
    g.fillEllipse (circle (c.translated (0.0f, 1.2f), outer));
    g.setGradientFill (theme.dark ? ColourGradient (Colour (0xff0e0f10), c.x, c.y - outer, Colour (0xff222426), c.x, c.y + outer, false)
                                  : ColourGradient (Colour (0xff8d9194), c.x, c.y - outer, Colour (0xffc2c5c7), c.x, c.y + outer, false));
    g.fillEllipse (circle (c, outer));

    // otto spicchi di vetro, retroilluminati uno dopo l'altro
    for (int i = 0; i < 8; ++i)
    {
        const float a = step * (float) i, fill = jlimit (0.0f, 1.0f, pos * 8.0f - (float) i);
        const auto  p = slice (c, r0, r1, a, a + step, 1.5f);
        const auto  mid = c.getPointOnCircumference ((r0 + r1) * 0.5f, a + step * 0.5f);
        g.setGradientFill (ColourGradient (theme.glass.withAlpha (theme.dark ? 0.16f : 0.62f), c.x, c.y - r1,
                                           theme.glass.withAlpha (theme.dark ? 0.08f : 0.40f), c.x, c.y + r1, false));
        g.fillPath (p);
        if (fill > 0.0f)
        {
            Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (p);
            Path lit; lit.addPieSegment (area, a, a + step * fill, 0.0f);
            // luce che attraversa il vetro: piu chiara al centro dello spicchio
            g.setColour (theme.accent.withAlpha (0.86f));
            g.fillPath (lit);
            ColourGradient core (Colour (0xffffb08a).withAlpha (0.75f), mid.x, mid.y, theme.accent.withAlpha (0.0f), mid.x + (r1 - r0) * 1.15f, mid.y, true);
            g.setGradientFill (core);
            g.fillPath (lit);
        }
        // riflesso sul bordo esterno e spessore del vetro
        Path shine; shine.addCentredArc (c.x, c.y, r1 - 1.6f, r1 - 1.6f, 0.0f, a + 0.05f, a + step - 0.05f, true);
        g.setColour (Colours::white.withAlpha ((theme.dark ? 0.22f : 0.75f) * (0.45f + 0.55f * std::cos (a + step * 0.5f) * 0.5f + 0.27f)));
        g.strokePath (shine, PathStrokeType (1.1f));
        g.setColour (Colours::black.withAlpha (theme.dark ? 0.35f : 0.16f));
        g.strokePath (p, PathStrokeType (0.7f));
    }

    // corpo in metallo
    if (knobCache.isNull() || std::abs (knobCacheR - R) > 0.5f || std::abs (knobCacheScale - scale) > 0.01f)
    {
        knobCacheR = R; knobCacheScale = scale;
        knobCache = makeKnobBody (R, scale, theme.dark);
    }
    const float side = R * 2.0f + 44.0f;
    g.setOpacity (1.0f);
    g.drawImage (knobCache, Rectangle<float> (side, side).withCentre (c));

    // indice fresato
    const float ang = twoPi * pos;
    Path idx; idx.addRoundedRectangle (-1.8f, -R + 9.0f, 3.6f, R * 0.30f, 1.8f);
    const auto t = AffineTransform::rotation (ang).translated (c);
    g.setColour (Colours::white.withAlpha (theme.dark ? 0.0f : 0.8f));
    g.fillPath (idx, t.translated (0.0f, 1.0f));
    g.setColour (theme.dark ? Colour (0xfff4f3ef) : Colour (0xff232527));
    g.fillPath (idx, t);

    if (s.isMouseOverOrDragging())
        text (g, semi (30.0f), String (roundToInt (pos * 100.0f)), circle (c, 30.0f), Justification::centred, theme.dark ? Colour (0xfff4f3ef) : Colour (0xff232527));
}

void RiserLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down)
{
    const auto style = b.getProperties()["style"].toString();
    const auto r = b.getLocalBounds().toFloat();
    if (style == "key")
        keycap (g, r.reduced (4.0f), 6.0f, theme, down || b.getToggleState(), over);
    else if ((style == "text" || style == "value" || style == "theme") && over && b.isEnabled())
    {
        g.setColour (theme.ink.withAlpha (down ? 0.12f : 0.07f));
        g.fillRoundedRectangle (r, 5.0f);
    }
}

void RiserLookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool, bool)
{
    const auto style = b.getProperties()["style"].toString();
    const auto r = b.getLocalBounds().toFloat();
    const auto t = b.getButtonText();
    const bool on = b.getToggleState();

    if (style == "key")
    {
        const auto f = label (14.5f);
        const auto ic = b.getProperties()["icon"].toString();
        const float iw = 13.0f, gap = 9.0f, tw = widthOf (f, t), x = r.getCentreX() - (iw + gap + tw) * 0.5f;
        icon (g, ic, { x, r.getCentreY() - iw * 0.5f, iw, iw }, on ? theme.accent : theme.ink);
        text (g, f, t, { x + iw + gap, r.getY(), tw + 6.0f, r.getHeight() }, Justification::centredLeft, theme.ink);
    }
    else if (style == "theme")
        icon (g, theme.dark ? "sun" : "moon", r.withSizeKeepingCentre (17.0f, 17.0f), theme.ink);
    else if (style == "text")
        text (g, label(), t, r, Justification::centred, theme.ink.withAlpha (b.isEnabled() ? 1.0f : 0.35f));
    else if (style == "value")
    {
        const auto f = medium (15.0f);
        const float tw = widthOf (f, t), x = r.getX() + 6.0f;
        text (g, f, t, { x, r.getY(), tw + 4.0f, r.getHeight() }, Justification::centredLeft, theme.ink2);
        icon (g, "down", { x + tw + 5.0f, r.getCentreY() - 5.0f, 10.0f, 10.0f }, theme.ink2);
    }
    else // "switch": levetta a scorrimento con la spia
    {
        const auto slot = Rectangle<float> (38.0f, 18.0f).withCentre ({ r.getRight() - 20.0f, r.getCentreY() });
        led (g, { r.getX() + 10.0f, r.getCentreY() }, on, theme);
        text (g, label(), t, r.withTrimmedLeft (22.0f), Justification::centredLeft, theme.ink);
        recess (g, slot, 9.0f, theme, theme.dark ? Colour (0xff17181a) : Colour (0xffadb1b3));
        keycap (g, Rectangle<float> (18.0f, 14.0f).withCentre ({ on ? slot.getRight() - 11.0f : slot.getX() + 11.0f, slot.getCentreY() }), 7.0f, theme, false, false);
    }
}

void RiserLookAndFeel::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float, float, float, Slider::SliderStyle, Slider& s)
{
    const float cy = (float) y + (float) h * 0.5f, x0 = (float) x + 9.0f, x1 = (float) (x + w) - 9.0f;
    const float px = x0 + (x1 - x0) * (float) s.valueToProportionOfLength (s.getValue());
    recess (g, { x0 - 2.0f, cy - 3.0f, x1 - x0 + 4.0f, 6.0f }, 3.0f, theme, theme.dark ? Colour (0xff17181a) : Colour (0xffadb1b3));
    g.setColour (theme.accent.withAlpha (0.85f));
    g.fillRoundedRectangle (x0 - 1.0f, cy - 2.0f, px - x0 + 2.0f, 4.0f, 2.0f);
    keycap (g, Rectangle<float> (12.0f, 18.0f).withCentre ({ px, cy }), 3.5f, theme, false, s.isMouseOverOrDragging());
    g.setColour (theme.ink.withAlpha (0.7f));
    g.fillRect (px - 0.6f, cy - 4.5f, 1.2f, 9.0f);
}

//==============================================================================
SegmentSelector::SegmentSelector (RangedAudioParameter& param, StringArray v, RiserLookAndFeel& l)
    : lnf (l), values (std::move (v)),
      attachment (param, [this] (float value) { index = jlimit (0, values.size() - 1, roundToInt (value)); repaint(); })
{
    setMouseCursor (MouseCursor::PointingHandCursor);
    attachment.sendInitialUpdate();
}

void SegmentSelector::mouseMove (const MouseEvent& e)
{
    const int k = indexAt (e.x);
    if (k != hover) { hover = k; repaint(); }
}

void SegmentSelector::mouseDown (const MouseEvent& e)
{
    const int k = indexAt (e.x);
    if (k == index) return;
    index = k;
    attachment.setValueAsCompleteGesture ((float) index);
    repaint();
}

void SegmentSelector::paint (Graphics& g)
{
    const auto& t = lnf.theme;
    const auto r = getLocalBounds().toFloat().reduced (1.0f, 1.5f);
    const float sw = r.getWidth() / (float) values.size();
    recess (g, r, 7.0f, t, t.dark ? Colour (0xff1c1d1f) : Colour (0xffb9bdbf));
    for (int i = 0; i < values.size(); ++i)
    {
        const auto c = Rectangle<float> (r.getX() + sw * (float) i, r.getY(), sw, r.getHeight());
        const bool on = i == index;
        if (on) keycap (g, c.reduced (2.5f), 5.0f, t, false, false);
        text (g, semi (15.5f), values[i], c, Justification::centred, on ? t.ink : t.ink.withAlpha (i == hover ? 0.95f : 0.62f));
    }
}

//==============================================================================
StutterPopup::StutterPopup (VocalRiserAudioProcessor& p, RiserLookAndFeel& l)
    : lnf (l), timing (*p.apvts.getParameter ("stutRate"), { "1/4", "1/8", "1/16", "1/32" }, l)
{
    addAndMakeVisible (timing);

    depth.setSliderStyle (Slider::LinearHorizontal);
    depth.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    depth.setDoubleClickReturnValue (true, 0.5);
    depth.onValueChange = [this] { repaint(); };
    addAndMakeVisible (depth);
    depthAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, "stutDepth", depth);

    pingPong.setClickingTogglesState (true);
    pingPong.setMouseCursor (MouseCursor::PointingHandCursor);
    addAndMakeVisible (pingPong);
    ppAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "pingPong", pingPong);

    setSize (width, height);
}

void StutterPopup::paint (Graphics& g)
{
    const auto& t = lnf.theme;
    const auto box = getLocalBounds().reduced (margin).withTrimmedBottom (arrowH).toFloat();
    Path p;
    p.addBubble (box, getLocalBounds().toFloat(), { arrowX, box.getBottom() + (float) arrowH }, 8.0f, 14.0f);
    DropShadow (Colours::black.withAlpha (0.42f), 10, { 0, 4 }).drawForPath (g, p);
    g.setGradientFill (ColourGradient (t.dark ? Colour (0xff45484a) : Colour (0xfff4f5f5), 0.0f, box.getY(), t.dark ? Colour (0xff36383a) : Colour (0xffe1e3e4), 0.0f, box.getBottom(), false));
    g.fillPath (p);
    g.setColour (t.capEdge);
    g.strokePath (p, PathStrokeType (1.0f));

    const auto d = depth.getBounds().toFloat();
    const auto line = Rectangle<float> (box.getX() + 14.0f, d.getY() - 19.0f, box.getWidth() - 28.0f, 18.0f);
    text (g, label(), CharPointer_UTF8 ("QUANTIT\xc3\x80"), line, Justification::centredLeft, t.ink);
    text (g, medium (15.0f), String (roundToInt (depth.getValue() * 100.0)) + "%", line, Justification::centredRight, t.ink2);
}

void StutterPopup::resized()
{
    auto r = getLocalBounds().reduced (margin).withTrimmedBottom (arrowH).reduced (14, 11);
    timing.setBounds (r.removeFromTop (31));
    r.removeFromTop (25);
    depth.setBounds (r.removeFromTop (20).expanded (14, 0));
    pingPong.setBounds (r.removeFromBottom (22));
}

//==============================================================================
void RiserWaveView::rebuildLayers (float scale)
{
    layerScale = scale;
    layerGen   = proc.getRenderGeneration();
    for (auto* img : { &idleImg, &litImg })
        *img = Image (Image::ARGB, jmax (1, roundToInt ((float) getWidth() * scale)), jmax (1, roundToInt ((float) getHeight() * scale)), true);

    const auto peaks = proc.getPeaks();
    if (peaks == nullptr || peaks->empty()) return;

    // la forma d'onda riempie sempre la finestra, qualunque sia il livello
    const auto r = plot();
    const int  n = (int) peaks->size();
    float mx = 1.0e-6f;
    for (auto v : *peaks) mx = jmax (mx, v);

    // tre strati: il profilo, sempre piu morbido e ampio verso l'esterno
    auto shape = [&] (int smooth, float gain)
    {
        std::vector<float> v (*peaks);
        for (int pass = 0; pass < (smooth > 0 ? 3 : 0); ++pass)
        {
            std::vector<float> s ((size_t) n);
            double acc = 0; int cnt = 0;
            for (int i = -smooth; i < n; ++i)
            {
                if (i + smooth < n)      { acc += v[(size_t) (i + smooth)]; ++cnt; }
                if (i - smooth - 1 >= 0) { acc -= v[(size_t) (i - smooth - 1)]; --cnt; }
                if (i >= 0) s[(size_t) i] = (float) (acc / jmax (1, cnt));
            }
            v.swap (s);
        }
        const float k = r.getHeight() * 0.5f / mx * gain, dx = r.getWidth() / (float) (n - 1), cy = r.getCentreY();
        Path p;
        for (int i = 0; i < n; ++i)  { const float y = cy - jlimit (0.6f, r.getHeight() * 0.5f, v[(size_t) i] * k); if (i == 0) p.startNewSubPath (r.getX(), y); else p.lineTo (r.getX() + dx * (float) i, y); }
        for (int i = n; --i >= 0;)     p.lineTo (r.getX() + dx * (float) i, cy + jlimit (0.6f, r.getHeight() * 0.5f, v[(size_t) i] * k));
        p.closeSubPath();
        return p;
    };
    const Path soft = shape (26, 1.45f), mid = shape (6, 1.05f), core = shape (0, 0.80f);
    auto layers = [&] (Image& img, Colour c, float a)
    {
        Graphics lg (img);
        lg.addTransform (AffineTransform::scale (scale));
        lg.setColour (c.withAlpha (0.16f * a)); lg.fillPath (soft);
        lg.setColour (c.withAlpha (0.28f * a)); lg.fillPath (mid);
        lg.setColour (c.withAlpha (0.62f * a)); lg.fillPath (core);
    };
    layers (idleImg, lnf.theme.wave, 1.0f);
    layers (litImg,  lnf.theme.accent, 1.35f);
}

void RiserWaveView::paint (Graphics& g)
{
    const auto& t = lnf.theme;
    const auto b = getLocalBounds().toFloat(), r = plot();

    // griglia: un tratto per quarto, contati dalla fine (dove attacca la voce)
    const double beats = jmax (0.25, proc.hasRender() ? proc.getRenderedBeats() : 4.0), step = beats > 12.0 ? 4.0 : 1.0;
    g.setColour (t.wave.withAlpha (0.10f));
    for (double k = step; k < beats - 1.0e-3; k += step)
        g.fillRect (r.getRight() - (float) (k / beats) * r.getWidth() - 0.5f, b.getY() + 1.0f, 1.0f, b.getHeight() - 2.0f);

    if (! proc.hasRender())
    {
        const bool rec = proc.getCaptureState() == VocalRiserAudioProcessor::stateRecording;
        g.setColour (rec ? t.accent : t.wave.withAlpha (0.35f));
        g.fillRect (r.getX(), r.getCentreY() - 0.75f, r.getWidth(), 1.5f);
        const auto f = medium (17.0f);
        const String s = rec ? "Sto ascoltando la voce" : "Metti play sulla voce";
        const auto tr = Rectangle<float> (widthOf (f, s) + 28.0f, 26.0f).withCentre (r.getCentre());
        g.setColour (t.window); g.fillRect (tr);
        text (g, f, s, tr, Justification::centred, t.wave);
        return;
    }

    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (idleImg.isNull() || layerGen != proc.getRenderGeneration() || std::abs (layerScale - scale) > 0.01f)
        rebuildLayers (scale);

    if (! proc.isPreviewPlaying())
    {
        g.setOpacity (1.0f);
        g.drawImage (idleImg, b);
        return;
    }
    const float px = r.getX() + r.getWidth() * proc.previewProgress.load();
    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (b.withLeft (px).getSmallestIntegerContainer());
        g.setOpacity (0.45f);
        g.drawImage (idleImg, b);
    }
    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (b.withRight (px).getSmallestIntegerContainer());
        g.setOpacity (1.0f);
        g.drawImage (litImg, b);
    }
    g.setColour (t.wave);
    g.fillRect (px - 0.6f, b.getY() + 1.0f, 1.2f, b.getHeight() - 2.0f);
}

void RiserWaveView::mouseMove (const MouseEvent&)
{
    setMouseCursor (proc.hasRender() ? MouseCursor::DraggingHandCursor : MouseCursor::NormalCursor);
}

void RiserWaveView::mouseDrag (const MouseEvent& e)
{
    if (dragStarted || e.getDistanceFromDragStart() < 6 || ! proc.hasRender()) return;
    dragStarted = true;
    const auto file = proc.writeRiserFile();
    if (file.existsAsFile())
        DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
}

//==============================================================================
int PhraseStrip::syllableAt (float x) const
{
    const auto ph = proc.getPhrase();
    const auto l = lane();
    if (ph == nullptr) return -1;
    if (x < l.getX() - 4.0f)     return -2;
    if (x > l.getRight() + 4.0f) return -3;
    const float p = (x - l.getX()) / l.getWidth();
    int best = -1; float dist = 0.03f;
    for (int i = 0; i < (int) ph->syllables.size(); ++i)
    {
        const auto s = ph->syllables[(size_t) i];
        const float d = p < s.first ? s.first - p : p > s.second ? p - s.second : 0.0f;
        if (d < dist) { dist = d; best = i; if (d == 0.0f) break; }
    }
    return best;
}

void PhraseStrip::mouseMove (const MouseEvent& e)
{
    const int k = syllableAt ((float) e.x);
    if (k == hover) return;
    hover = k;
    setMouseCursor (k == -1 ? MouseCursor::NormalCursor : MouseCursor::PointingHandCursor);
    repaint();
}

void PhraseStrip::mouseDown (const MouseEvent& e)
{
    const auto ph = proc.getPhrase();
    if (ph == nullptr) return;
    const int k = syllableAt ((float) e.x), n = (int) ph->syllables.size(), cur = jlimit (0, n - 1, proc.getSyllable());
    if (k == -1) return;
    proc.setSyllable (jlimit (0, n - 1, k == -2 ? cur - 1 : k == -3 ? cur + 1 : k));
    repaint();
}

void PhraseStrip::paint (Graphics& g)
{
    const auto& t = lnf.theme;
    const auto ph = proc.getPhrase();
    if (ph == nullptr || ph->peaks.empty()) return;

    const auto l = lane();
    const int  n = (int) ph->syllables.size(), sel = jlimit (0, n - 1, proc.getSyllable());
    float mx = 1.0e-6f;
    for (auto v : ph->peaks) mx = jmax (mx, v);

    for (int i = 0; i < n; ++i)
    {
        const auto s = ph->syllables[(size_t) i];
        const auto b = Rectangle<float> (l.getX() + s.first * l.getWidth(), 3.0f, (s.second - s.first) * l.getWidth() - 1.5f, l.getHeight() - 6.0f);
        g.setColour (i == sel ? t.accent.withAlpha (0.22f) : t.wave.withAlpha (i == hover ? 0.16f : 0.07f));
        g.fillRoundedRectangle (b, 3.0f);
    }
    Path p, hot;
    const float dx = l.getWidth() / (float) ph->peaks.size(), cy = l.getCentreY();
    const auto  ss = ph->syllables[(size_t) sel];
    for (int i = 0; i < (int) ph->peaks.size(); i += 2)
    {
        const float hh = jmax (0.5f, jmax (ph->peaks[(size_t) i], ph->peaks[(size_t) jmin (i + 1, (int) ph->peaks.size() - 1)]) / mx * (l.getHeight() * 0.5f - 5.0f));
        const float u = ((float) i + 1.0f) / (float) ph->peaks.size();
        (u >= ss.first && u <= ss.second ? hot : p).addRectangle (l.getX() + dx * (float) i, cy - hh, dx * 1.3f, hh * 2.0f);
    }
    g.setColour (t.wave.withAlpha (0.55f)); g.fillPath (p);
    g.setColour (t.accent);                 g.fillPath (hot);

    icon (g, "left",  Rectangle<float> (12.0f, 12.0f).withCentre ({ 16.0f, cy }), t.wave.withAlpha (sel == 0 ? 0.25f : hover == -2 ? 1.0f : 0.7f));
    icon (g, "right", Rectangle<float> (12.0f, 12.0f).withCentre ({ (float) getWidth() - 16.0f, cy }), t.wave.withAlpha (sel == n - 1 ? 0.25f : hover == -3 ? 1.0f : 0.7f));
}

//==============================================================================
VocalRiserAudioProcessorEditor::VocalRiserAudioProcessorEditor (VocalRiserAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), wave (p, lnf), strip (p, lnf),
      lengthSel (*p.apvts.getParameter ("length"), { "1/4", "1/2", "1", "2" }, lnf),
      stutPopup (p, lnf)
{
    lnf.setTheme (Theme::loadDark());
    setLookAndFeel (&lnf);
    setOpaque (true);
    auto& apvts = proc.apvts;

    addAndMakeVisible (wave);
    wave.setTooltip ("Trascina il riser sulla traccia");
    addAndMakeVisible (strip);
    strip.setTooltip ("Scegli la sillaba");

    amountKnob.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    amountKnob.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    amountKnob.setDoubleClickReturnValue (true, 0.6);
    amountKnob.setRotaryParameters (0.0f, twoPi, true);
    addAndMakeVisible (amountKnob);
    amountAtt = std::make_unique<SliderAtt> (apvts, "amount", amountKnob);

    lengthSel.setTooltip ("Durata in battute");
    addAndMakeVisible (lengthSel);

    newBtn.getProperties().set ("style", "text");
    newBtn.setTooltip ("Dimentica questa voce e ascolta la prossima");
    newBtn.onClick = [this] { proc.clearCapture(); timerCallback(); };

    themeBtn.getProperties().set ("style", "theme");
    themeBtn.setTooltip ("Chiaro o scuro");
    themeBtn.onClick = [this] { setDark (! lnf.theme.dark); Theme::saveDark (lnf.theme.dark); };

    loopBtn.getProperties().set ("style", "key");
    loopBtn.getProperties().set ("icon", "loop");
    loopBtn.setTooltip ("Suona in loop a DAW ferma");
    loopBtn.setClickingTogglesState (true);
    loopBtn.setToggleState (proc.getPreviewLoop(), dontSendNotification);
    loopBtn.onClick = [this] { proc.setPreviewLoop (loopBtn.getToggleState()); };

    filterBtn.setTooltip ("Il suono si apre fino alla voce");
    stutBtn.setTooltip ("Taglia il riser a tempo");
    filterBtn.setClickingTogglesState (true);
    stutBtn.setClickingTogglesState (true);

    stutMenuBtn.getProperties().set ("style", "value");
    stutMenuBtn.setTooltip ("Opzioni dello stutter");
    stutMenuBtn.onClick = [this] { showStutterMenu (! stutPopup.isVisible()); };

    for (auto* b : { &newBtn, &themeBtn, &loopBtn, &filterBtn, &stutBtn, &stutMenuBtn })
    {
        b->setMouseCursor (MouseCursor::PointingHandCursor);
        addAndMakeVisible (*b);
    }
    buttonAtts.push_back (std::make_unique<ButtonAtt> (apvts, "filterOn", filterBtn));
    buttonAtts.push_back (std::make_unique<ButtonAtt> (apvts, "stutOn", stutBtn));

    addChildComponent (stutPopup);
    addMouseListener (this, true);          // per chiudere il menu con un clic fuori

    setSize (roundToInt (logicalW * uiScale), roundToInt (logicalH * uiScale));
    proc.setEditorOpen (true);
    timerCallback();
    startTimerHz (30);
}

VocalRiserAudioProcessorEditor::~VocalRiserAudioProcessorEditor()
{
    stopTimer();
    proc.setEditorOpen (false);
    removeMouseListener (this);
    setLookAndFeel (nullptr);
}

void VocalRiserAudioProcessorEditor::setDark (bool dark)
{
    lnf.setTheme (dark);
    bgCache = {};
    wave.themeChanged();
    repaint();
}

//==============================================================================
void VocalRiserAudioProcessorEditor::paint (Graphics& g)
{
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (bgCache.isNull() || std::abs (bgScale - scale) > 0.01f)
    {
        bgScale = scale;
        bgCache = Image (Image::RGB, jmax (1, roundToInt ((float) getWidth() * scale)), jmax (1, roundToInt ((float) getHeight() * scale)), true);
        Graphics bg (bgCache);
        paintStatic (bg, scale);
    }
    g.setOpacity (1.0f);
    g.drawImage (bgCache, getLocalBounds().toFloat());
}

void VocalRiserAudioProcessorEditor::paintStatic (Graphics& g, float scale)
{
    const auto& t = lnf.theme;
    const float W = (float) logicalW, H = (float) logicalH;

    // metallo satinato: grana sottile a righe orizzontali
    {
        Image::BitmapData d (bgCache, Image::BitmapData::readWrite);
        Random rng (3);
        const float amp = t.dark ? 0.016f : 0.020f;
        for (int y = 0; y < d.height; ++y)
        {
            const auto base = t.panelTop.interpolatedWith (t.panelBottom, (float) y / (float) d.height);
            float streak = 0.0f;
            for (int x = 0; x < d.width; ++x)
            {
                streak += 0.055f * ((rng.nextFloat() - 0.5f) * 5.0f - streak);
                const float v = amp * (streak + 0.55f * (rng.nextFloat() - 0.5f));
                auto q = [v] (float c) { return (uint8) jlimit (0, 255, roundToInt ((c + v) * 255.0f)); };
                d.setPixelColour (x, y, Colour (q (base.getFloatRed()), q (base.getFloatGreen()), q (base.getFloatBlue())));
            }
        }
    }
    g.addTransform (AffineTransform::scale (scale * uiScale));
    g.setColour (Colours::white.withAlpha (t.dark ? 0.10f : 0.8f));
    g.fillRect (0.0f, 0.0f, W, 1.0f);

    // intestazione
    text (g, semi (21.0f, 0.03f), "CHEF RISER", { 22.0f, 0.0f, 200.0f, 50.0f }, Justification::centredLeft, t.ink);

    // finestra con riser e frase
    const auto win = wave.getBounds().getUnion (strip.getBounds()).toFloat();
    recess (g, win, 8.0f, t, t.window);
    g.setColour (t.wave.withAlpha (0.14f));
    g.fillRect (win.getX() + 1.0f, (float) strip.getY(), win.getWidth() - 2.0f, 1.0f);

    // serigrafie
    const auto k = amountKnob.getBounds().toFloat(), ls = lengthSel.getBounds().toFloat();
    text (g, label(), CharPointer_UTF8 ("INTENSIT\xc3\x80"), { k.getX(), k.getBottom() + 3.0f, k.getWidth(), 18.0f }, Justification::centred, t.ink);
    text (g, label(), "DURATA", { ls.getX() + 1.0f, ls.getY() - 22.0f, 80.0f, 18.0f }, Justification::centredLeft, t.ink);
    text (g, medium (14.5f), "battute", { ls.getX(), ls.getY() - 22.0f, ls.getWidth() - 1.0f, 18.0f }, Justification::centredRight, t.ink2);

    // firma
    const auto f = semi (13.0f, 0.10f), f2 = medium (13.5f);
    const float tw = widthOf (f, "CHEF CATTA"), dw = widthOf (f2, "dsp"), y = H - 38.0f, h = 22.0f;
    float x = (W - (15.0f + 8.0f + tw + 5.0f + dw)) * 0.5f;
    mark (g, { x, y + 3.5f, 15.0f, 15.0f }, t.ink2);
    x += 23.0f;
    text (g, f, "CHEF CATTA", { x, y, tw + 4.0f, h }, Justification::centredLeft, t.ink2);
    text (g, f2, "dsp", { x + tw + 5.0f, y, dw + 4.0f, h }, Justification::centredLeft, t.ink2);
}

void VocalRiserAudioProcessorEditor::resized()
{
    bgCache = {};
    const int W = logicalW, m = 22;

    themeBtn.setBounds (W - m - 26, 11, 30, 28);
    newBtn.setBounds   (W - m - 126, 11, 92, 28);

    wave.setBounds  (m, 50, W - 2 * m, 138);
    strip.setBounds (m, 188, W - 2 * m, 36);

    // la manopola al centro, due gruppi piccoli ai lati
    const int col = 138, mid = 346;
    amountKnob.setBounds (W / 2 - 106, mid - 106, 212, 212);
    lengthSel.setBounds  (m, mid - 32, col, 33);
    loopBtn.setBounds    (m - 4, mid + 16, col + 8, 44);
    filterBtn.setBounds  (W - m - col - 2, mid - 32, col + 2, 30);
    stutBtn.setBounds    (W - m - col - 2, mid + 10, col + 2, 30);
    stutMenuBtn.setBounds (W - m - col + 14, mid + 40, 56, 24);

    // tutti i controlli vengono ingranditi insieme al disegno
    for (auto* c : getChildren())
        if (dynamic_cast<TooltipWindow*> (c) == nullptr)
            c->setTransform (AffineTransform::scale (uiScale));

    if (stutPopup.isVisible()) showStutterMenu (true);
}

void VocalRiserAudioProcessorEditor::showStutterMenu (bool show)
{
    if (show)
    {
        const auto b = stutMenuBtn.getBounds();
        const int x = jlimit (4, logicalW - StutterPopup::width - 4, b.getCentreX() - StutterPopup::width / 2);
        stutPopup.setTopLeftPosition (x, b.getY() - StutterPopup::height + StutterPopup::margin - 2);
        stutPopup.setArrowX ((float) (b.getCentreX() - x));
        stutPopup.toFront (false);
    }
    stutPopup.setVisible (show);
}

void VocalRiserAudioProcessorEditor::mouseDown (const MouseEvent& e)
{
    if (! stutPopup.isVisible()) return;
    const auto pos = e.getEventRelativeTo (this).getPosition();
    if (! stutPopup.getBoundsInParent().contains (pos) && ! stutMenuBtn.getBoundsInParent().contains (pos)
         && ! stutBtn.getBoundsInParent().contains (pos))
        showStutterMenu (false);
}

void VocalRiserAudioProcessorEditor::timerCallback()
{
    proc.requestRenderIfNeeded();   // il calcolo avviene su un altro thread

    const int gen = proc.getRenderGeneration(), state = proc.getCaptureState();
    const bool playingPreview = proc.isPreviewPlaying();
    if (gen != lastGeneration || state != lastState || playingPreview || playingPreview != lastPreviewPlaying)
        wave.repaint();
    if (gen != lastGeneration)
        strip.repaint();
    lastGeneration = gen;
    lastState = state;
    lastPreviewPlaying = playingPreview;

    newBtn.setEnabled (proc.hasCapture());

    const auto rate = proc.apvts.getParameter ("stutRate")->getCurrentValueAsText();
    if (stutMenuBtn.getButtonText() != rate) stutMenuBtn.setButtonText (rate);
}
