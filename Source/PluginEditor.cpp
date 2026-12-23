#include "PluginEditor.h"
#include "BinaryData.h"

// L'interfaccia si disegna in coordinate "logiche" 460 x 652 e viene ingrandita del 25%
static constexpr float uiScale  = 1.25f;
static constexpr int   logicalW = 460, logicalH = 652;

//==============================================================================
namespace Ink
{
    const juce::Colour ink      { 0xff2b1a17 };   // contorni e testi
    const juce::Colour cream    { 0xfffff4dc };
    const juce::Colour paper    { 0xfff8e6c4 };
    const juce::Colour teal     { 0xff1d6a6c };   // piastrelle del muro
    const juce::Colour tomato   { 0xffe2402a };
    const juce::Colour basil    { 0xff4d8b3a };
    const juce::Colour mustard  { 0xfff4b22f };
    const juce::Colour orange   { 0xfff27a1f };
    const juce::Colour brick    { 0xffc65a3a };
    const juce::Colour stone    { 0xffcdbba0 };
    const juce::Colour dark     { 0xff2a1210 };   // dentro il forno
    const juce::Colour wood     { 0xffdba468 };
    const juce::Colour woodDark { 0xffa8703a };
    const juce::Colour crust    { 0xffe7a552 };
    const juce::Colour cheese   { 0xffffeebb };
}

namespace
{
    using namespace juce;
    constexpr float pi = MathConstants<float>::pi, twoPi = MathConstants<float>::twoPi;

    //==========================================================================
    // Font (licenza SIL OFL): Caprasimo per insegne e pulsanti, Patrick Hand per le note
    struct Fonts
    {
        Typeface::Ptr hand  = Typeface::createSystemTypefaceFor (BinaryData::PatrickHandRegular_ttf, (size_t) BinaryData::PatrickHandRegular_ttfSize);
        Typeface::Ptr title = Typeface::createSystemTypefaceFor (BinaryData::CaprasimoRegular_ttf,   (size_t) BinaryData::CaprasimoRegular_ttfSize);
        static Fonts& get() { static Fonts f; return f; }
    };
    Font hand (float h, float kern = 0.05f) { return Font (FontOptions (Fonts::get().hand).withHeight (h)).withExtraKerningFactor (kern); }
    Font sign (float h, float kern = 0.0f)  { return Font (FontOptions (Fonts::get().title).withHeight (h)).withExtraKerningFactor (kern); }
    float widthOf (const Font& f, const String& t) { return GlyphArrangement::getStringWidth (f, t); }

    void text (Graphics& g, const String& t, Rectangle<float> r, Justification j, Colour c = Ink::ink)
    {
        g.setColour (c);
        g.drawText (t, r, j, false);
    }

    //==========================================================================
    // Tratto a mano: il contorno viene ricampionato e spostato con un'onda morbida
    Path wobble (const Path& src, float amount, int seed, bool closed = true, float step = 5.0f)
    {
        const float len = src.getLength();
        if (len <= 0.0f) return src;
        Path out;
        const int n = jmax (6, (int) (len / step));
        for (int i = 0; i <= n; ++i)
        {
            if (closed && i == n) break;
            const float d = len * (float) i / (float) n;
            const auto  p = src.getPointAlongPath (d), t = src.getPointAlongPath (jmin (len, d + 1.0f)) - p;
            const float tl = std::sqrt (t.x * t.x + t.y * t.y);
            const float a = (float) i, s = (float) seed;
            const float off = amount * (0.6f * std::sin (a * 0.83f + s * 1.3f) + 0.4f * std::sin (a * 0.29f + s * 2.7f));
            const auto  q = tl > 0.0f ? p + Point<float> (-t.y / tl, t.x / tl) * off : p;
            if (i == 0) out.startNewSubPath (q); else out.lineTo (q);
        }
        if (closed) out.closeSubPath();
        return out;
    }

    PathStrokeType pen (float w) { return PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded); }

    void outline (Graphics& g, const Path& p, int seed, float w = 2.2f, Colour c = Ink::ink, bool closed = true)
    {
        g.setColour (c);
        g.strokePath (wobble (p, 0.7f, seed, closed), pen (w));
    }

    // forma stampata "fuori registro": ombra piatta, colore leggermente spostato, contorno a inchiostro
    void shape (Graphics& g, const Path& p, Colour fill, int seed, float w = 2.2f, float shadow = 0.0f)
    {
        const auto q = wobble (p, 0.7f, seed);
        if (shadow > 0.0f)
        {
            g.setColour (Ink::ink);
            g.fillPath (q, AffineTransform::translation (shadow * 0.6f, shadow));
        }
        g.setColour (fill);
        g.fillPath (q);
        if (w > 0.0f)
        {
            // un filo di luce in alto a sinistra
            Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (q);
            g.setColour (Colours::white.withAlpha (0.28f));
            g.strokePath (q, pen (w * 1.1f), AffineTransform::translation (w * 0.9f, w * 0.9f));
        }
        if (w > 0.0f) { g.setColour (Ink::ink); g.strokePath (q, pen (w)); }
    }
    Path roundRect (Rectangle<float> r, float c) { Path p; p.addRoundedRectangle (r, c); return p; }
    Path ellipse (Point<float> c, float rx, float ry) { Path p; p.addEllipse (c.x - rx, c.y - ry, rx * 2, ry * 2); return p; }

    //==========================================================================
    void chefHat (Graphics& g, Rectangle<float> r, int seed, Colour fill = Ink::cream)
    {
        const auto P = [&] (float x, float y) { return Point<float> (r.getX() + x * r.getWidth(), r.getY() + y * r.getHeight()); };
        Path hat;
        hat.startNewSubPath (P (0.22f, 0.72f));
        hat.lineTo (P (0.20f, 0.54f));
        hat.cubicTo (P (-0.06f, 0.50f), P (0.00f, 0.14f), P (0.27f, 0.22f));
        hat.cubicTo (P (0.30f, -0.05f), P (0.70f, -0.05f), P (0.73f, 0.22f));
        hat.cubicTo (P (1.00f, 0.14f), P (1.06f, 0.50f), P (0.80f, 0.54f));
        hat.lineTo (P (0.78f, 0.72f));
        hat.closeSubPath();
        const float w = jmax (1.3f, r.getWidth() * 0.055f);
        shape (g, hat, fill, seed, w);
        shape (g, roundRect ({ P (0.19f, 0.70f), P (0.81f, 0.95f) }, r.getHeight() * 0.05f), fill, seed + 3, w);
        Path fold;
        fold.startNewSubPath (P (0.42f, 0.42f)); fold.lineTo (P (0.43f, 0.62f));
        fold.startNewSubPath (P (0.60f, 0.40f)); fold.lineTo (P (0.58f, 0.62f));
        g.setColour (Ink::ink);
        g.strokePath (fold, pen (w * 0.7f));
    }

    void chilli (Graphics& g, Point<float> c, float angle, float len, bool lit)
    {
        // corpo ricurvo con picciolo, puntato verso l'esterno
        Path b;
        b.startNewSubPath (-len * 0.17f, len * 0.36f);
        b.cubicTo (-len * 0.30f, 0.0f, -len * 0.10f, -len * 0.30f, len * 0.16f, -len * 0.52f);
        b.cubicTo (len * 0.10f, -len * 0.20f, len * 0.22f, len * 0.05f, len * 0.19f, len * 0.36f);
        b.closeSubPath();
        Path stem;
        stem.startNewSubPath (0.0f, len * 0.36f); stem.quadraticTo (0.0f, len * 0.52f, -len * 0.10f, len * 0.58f);
        const auto t = AffineTransform::rotation (angle).translated (c);
        if (lit)
        {
            g.setColour (Ink::tomato);  g.fillPath (b, t);
            Path hi; hi.startNewSubPath (-len * 0.08f, len * 0.22f); hi.quadraticTo (-len * 0.10f, -len * 0.02f, 0.0f, -len * 0.2f);
            g.setColour (Colours::white.withAlpha (0.7f)); g.strokePath (hi, pen (1.3f), t);
            g.setColour (Ink::ink);     g.strokePath (b, pen (1.6f), t);
            g.setColour (Ink::ink);     g.strokePath (stem, pen (3.6f), t);
            g.setColour (Ink::basil);   g.strokePath (stem, pen (1.8f), t);
        }
        else
        {
            g.setColour (Ink::ink.withAlpha (0.16f)); g.fillPath (b, t);
            g.setColour (Ink::ink.withAlpha (0.5f));  g.strokePath (b, pen (1.2f), t); g.strokePath (stem, pen (1.4f), t);
        }
    }

    //==========================================================================
    void icon (Graphics& g, const String& name, Rectangle<float> r, Colour c)
    {
        const auto ctr = r.getCentre();
        Path p;
        g.setColour (c);
        if (name == "rec")
        {
            g.setColour (Ink::tomato);
            g.fillEllipse (r.reduced (1.0f));
            g.setColour (Ink::ink);
            g.drawEllipse (r.reduced (1.0f), 1.6f);
        }
        else if (name == "ear")                         // in ascolto: tre onde
        {
            for (int i = 0; i < 3; ++i)
            {
                const float h = r.getHeight() * (i == 1 ? 0.48f : 0.26f);
                const float x = ctr.x + (float) (i - 1) * r.getWidth() * 0.32f;
                p.startNewSubPath (x, ctr.y - h); p.lineTo (x, ctr.y + h);
            }
            g.strokePath (p, pen (2.4f));
        }
        else if (name == "loop" || name == "reset")
        {
            const float rad = r.getWidth() * 0.42f, dir = name == "loop" ? 1.0f : -1.0f;
            p.addCentredArc (ctr.x, ctr.y, rad, rad, 0.0f, 0.75f * dir, (twoPi - 0.35f) * dir, true);
            g.strokePath (p, pen (2.2f));
            const auto tip = ctr.getPointOnCircumference (rad, 0.75f * dir);
            Path head;
            head.addTriangle (-4.2f, 1.0f, 3.6f, 1.6f, -0.6f, -4.6f);
            g.fillPath (head, AffineTransform::rotation ((name == "loop" ? -0.9f : 0.9f)).translated (tip));
        }
        else if (name == "save")
        {
            p.startNewSubPath (ctr.x, r.getY());             p.lineTo (ctr.x, r.getBottom() - 4.0f);
            p.startNewSubPath (ctr.x - 4.0f, r.getBottom() - 8.0f); p.lineTo (ctr.x, r.getBottom() - 4.0f); p.lineTo (ctr.x + 4.0f, r.getBottom() - 8.0f);
            p.startNewSubPath (r.getX(), r.getBottom());     p.lineTo (r.getRight(), r.getBottom());
            g.strokePath (p, pen (2.2f));
        }
        else if (name == "gear")                        // opzioni: tre cursori
        {
            for (int i = 0; i < 3; ++i)
            {
                const float y = r.getY() + r.getHeight() * (0.2f + 0.3f * (float) i);
                p.startNewSubPath (r.getX(), y); p.lineTo (r.getRight(), y);
            }
            g.strokePath (p, pen (1.6f));
            const float kx[] = { 0.7f, 0.3f, 0.6f };
            for (int i = 0; i < 3; ++i)
                g.fillEllipse (r.getX() + r.getWidth() * kx[i] - 2.3f, r.getY() + r.getHeight() * (0.2f + 0.3f * (float) i) - 2.3f, 4.6f, 4.6f);
        }
    }

    //==========================================================================
    // Illustrazioni degli effetti (riquadro logico 100 x 56, centrato)
    void drawColander (Graphics& g, Point<float> c, bool on)
    {
        // FILTRO: scolapasta con gli spaghetti
        const auto t = AffineTransform::translation (c);
        Path past;
        for (int i = 0; i < 7; ++i)
        {
            const float x = -21.0f + 7.0f * (float) i;
            past.startNewSubPath (x, -6.0f);
            past.cubicTo (x - 7.0f, -22.0f - 3.0f * (float) (i % 3), x + 9.0f, -24.0f + 2.0f * (float) (i % 2), x + 5.0f, -6.0f);
        }
        past.applyTransform (t);
        g.setColour (Ink::ink); g.strokePath (past, pen (5.0f));
        g.setColour (Ink::cheese.interpolatedWith (Ink::mustard, 0.35f)); g.strokePath (past, pen (2.4f));
        Path h;
        h.addRoundedRectangle (-41.0f, -8.0f, 82.0f, 7.0f, 3.5f); h.applyTransform (t);
        Path bowl;
        bowl.startNewSubPath (-31.0f, -4.0f); bowl.cubicTo (-29.0f, 20.0f, -14.0f, 22.0f, 0.0f, 22.0f);
        bowl.cubicTo (14.0f, 22.0f, 29.0f, 20.0f, 31.0f, -4.0f); bowl.closeSubPath(); bowl.applyTransform (t);
        shape (g, bowl, on ? Ink::tomato : Colour (0xffd9cdb8), 5, 2.0f);
        shape (g, h, on ? Ink::tomato.brighter (0.15f) : Colour (0xffe7dcc8), 6, 2.0f);
        g.setColour (Ink::ink);
        for (int row = 0; row < 2; ++row)
            for (int i = 0; i < 5 - row; ++i)
                g.fillEllipse (c.x + (-18.0f + 4.5f * (float) row) + 9.0f * (float) i - 1.7f, c.y + 4.0f + 7.0f * (float) row, 3.4f, 3.4f);
    }

    void drawChopping (Graphics& g, Point<float> c, bool on)
    {
        // STUTTER: la carota affettata a tempo
        const auto col = on ? Ink::orange : Colour (0xffd9cdb8);
        for (int i = 0; i < 4; ++i)                      // fette
        {
            const float x = c.x - 37.0f + 11.0f * (float) i, ry = 7.0f + 1.3f * (float) i;
            shape (g, ellipse ({ x, c.y + 11.0f }, 4.2f, ry), col.brighter (0.25f), 11 + i, 1.7f);
            g.setColour (Ink::ink.withAlpha (0.5f)); g.drawEllipse (x - 1.4f, c.y + 11.0f - ry * 0.4f, 2.8f, ry * 0.8f, 1.0f);
        }
        Path body;
        body.startNewSubPath (c.x + 8.0f, c.y - 1.0f); body.quadraticTo (c.x + 26.0f, c.y - 5.0f, c.x + 31.0f, c.y + 6.0f);
        body.quadraticTo (c.x + 33.0f, c.y + 19.0f, c.x + 8.0f, c.y + 23.0f); body.closeSubPath();
        Path leaves;
        for (int i = -1; i <= 1; ++i) { leaves.startNewSubPath (c.x + 30.0f, c.y + 9.0f); leaves.quadraticTo (c.x + 38.0f, c.y + 6.0f + 6.0f * (float) i, c.x + 43.0f, c.y + 6.0f + 11.0f * (float) i); }
        g.setColour (Ink::ink); g.strokePath (leaves, pen (5.4f));
        g.setColour (on ? Ink::basil : Colour (0xffb9b19d)); g.strokePath (leaves, pen (2.6f));
        shape (g, body, col, 19, 1.9f);
        // coltello
        Path blade;
        blade.startNewSubPath (-2.0f, -21.0f); blade.lineTo (13.0f, -21.0f); blade.lineTo (13.0f, 10.0f); blade.quadraticTo (-1.0f, 6.0f, -2.0f, -21.0f); blade.closeSubPath();
        Path handle; handle.addRoundedRectangle (1.0f, -38.0f, 9.0f, 18.0f, 3.5f);
        const auto t = AffineTransform::rotation (0.20f).translated (c.x - 2.0f, c.y + 9.0f);
        blade.applyTransform (t); handle.applyTransform (t);
        shape (g, blade, Colour (0xffeef1ee), 23, 1.9f);
        shape (g, handle, on ? Ink::brick : Ink::woodDark.withSaturation (0.2f), 24, 1.9f);
    }

    void drawBanana (Graphics& g, Point<float> c, bool on)
    {
        // PHONE: la banana-telefono
        Path b;
        b.startNewSubPath (-30.0f, -13.0f);
        b.cubicTo (-28.0f, 26.0f, 26.0f, 28.0f, 31.0f, -11.0f);
        b.lineTo (24.0f, -14.0f);
        b.cubicTo (17.0f, 6.0f, -12.0f, 8.0f, -21.0f, -15.0f);
        b.closeSubPath();
        const auto t = AffineTransform::rotation (-0.12f).translated (c.x, c.y + 6.0f);
        b.applyTransform (t);
        shape (g, b, on ? Ink::mustard : Colour (0xffe0d5bd), 31, 2.0f);
        Path tip, tip2, ridge;
        tip.addRoundedRectangle (-31.0f, -20.0f, 11.0f, 8.0f, 2.5f);
        tip2.addRoundedRectangle (23.0f, -18.0f, 9.0f, 7.0f, 2.5f);
        ridge.startNewSubPath (-23.0f, -6.0f); ridge.cubicTo (-14.0f, 16.0f, 16.0f, 15.0f, 26.0f, -7.0f);
        for (auto* q : { &tip, &tip2, &ridge }) q->applyTransform (t);
        shape (g, tip, Ink::woodDark, 32, 1.7f); shape (g, tip2, Ink::woodDark, 33, 1.7f);
        g.setColour (Ink::ink.withAlpha (0.55f)); g.strokePath (ridge, pen (1.4f));
        // squilla
        Path w;
        for (int s = -1; s <= 1; s += 2)
            for (int i = 0; i < 2; ++i)
            {
                const float rr = 6.0f + 6.0f * (float) i;
                const auto o = Point<float> (c.x + (float) s * 27.0f + (float) s * 3.0f, c.y - 12.0f);
                w.addCentredArc (o.x, o.y, rr, rr, 0.0f, (float) s * 0.55f, (float) s * 1.75f, true);
            }
        g.setColour (Ink::ink.withAlpha (on ? 1.0f : 0.35f)); g.strokePath (w, pen (2.0f));
    }

    void drawEgg (Graphics& g, Point<float> c, float s, int seed)
    {
        Path w;
        const int n = 26;
        for (int i = 0; i < n; ++i)
        {
            const float a = twoPi * (float) i / (float) n;
            const float r = s * (1.0f + 0.11f * std::sin (a * 3.0f + (float) seed) + 0.06f * std::sin (a * 5.0f + (float) seed * 2.0f));
            const auto q = c.getPointOnCircumference (r, r * 0.86f, a);
            if (i == 0) w.startNewSubPath (q); else w.lineTo (q);
        }
        w.closeSubPath();
        shape (g, w, Colours::white, seed, 1.7f);
        g.setColour (Ink::mustard);                    g.fillEllipse (Rectangle<float> (s * 0.92f, s * 0.92f).withCentre (c));
        g.setColour (Ink::ink);                        g.drawEllipse (Rectangle<float> (s * 0.92f, s * 0.92f).withCentre (c), 1.5f);
        g.setColour (Colours::white.withAlpha (0.8f)); g.fillEllipse (c.x - s * 0.27f, c.y - s * 0.28f, s * 0.24f, s * 0.18f);
    }

    // porzioni di pizza per la DURATA: 1/4, 1/2, 1, 2
    void drawPortion (Graphics& g, Point<float> c, float R, int which, bool on)
    {
        auto pie = [&] (Point<float> o, float rad, float from, float to)
        {
            const float a0 = twoPi * from, a1 = twoPi * to;
            Path crustP, inner;
            if (to - from >= 0.999f) { crustP = ellipse (o, rad, rad); inner = ellipse (o, rad * 0.76f, rad * 0.76f); }
            else
            {
                crustP.addPieSegment (o.x - rad, o.y - rad, rad * 2, rad * 2, a0, a1, 0.0f);
                inner.addPieSegment (o.x - rad * 0.76f, o.y - rad * 0.76f, rad * 1.52f, rad * 1.52f, a0, a1, 0.0f);
            }
            g.setColour (on ? Ink::crust : Colour (0xffe0cfae)); g.fillPath (crustP);
            g.setColour (on ? Ink::tomato : Colour (0xffcdb591)); g.fillPath (inner);
            g.setColour (on ? Ink::cheese : Colour (0xfff0e4ca));
            const int dots = jmax (1, roundToInt ((to - from) * 5.0f));
            for (int i = 0; i < dots; ++i)
            {
                const auto q = o.getPointOnCircumference (rad * 0.45f, a0 + (a1 - a0) * ((float) i + 0.5f) / (float) dots);
                g.fillEllipse (Rectangle<float> (rad * 0.36f, rad * 0.32f).withCentre (q));
            }
            g.setColour (Ink::ink); g.strokePath (crustP, pen (1.7f));
        };
        if (which == 0)      pie (c.translated (-R * 0.42f, R * 0.42f), R * 1.05f, 0.0f, 0.25f);
        else if (which == 1) pie (c.translated (-R * 0.36f, 0.0f), R * 0.92f, 0.0f, 0.5f);
        else if (which == 2) pie (c, R * 0.88f, 0.0f, 1.0f);
        else { pie (c.translated (-R * 0.36f, -R * 0.22f), R * 0.68f, 0.0f, 1.0f); pie (c.translated (R * 0.36f, R * 0.22f), R * 0.68f, 0.0f, 1.0f); }
    }

    //==========================================================================
    // La pizza grande: lo spicchio mancante in alto e l'indicatore
    void drawPizza (Graphics& g, Point<float> c, float R)
    {
        const float gap = 0.25f;
        Path pie;
        pie.addPieSegment (c.x - R, c.y - R, R * 2, R * 2, gap, twoPi - gap, 0.0f);
        const auto edge = wobble (pie, 1.3f, 31, true, 4.0f);
        {
            Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (edge);
            Random rng (7);

            // cornicione con le bolle bruciacchiate del forno a legna
            g.setGradientFill (ColourGradient (Ink::crust.brighter (0.35f), c.x, c.y - R * 0.75f, Ink::crust.darker (0.12f), c.x, c.y - R * 1.02f, true));
            g.fillEllipse (c.x - R - 2, c.y - R - 2, R * 2 + 4, R * 2 + 4);
            for (int i = 0; i < 34; ++i)
            {
                const auto q = c.getPointOnCircumference (R * (0.88f + 0.09f * rng.nextFloat()), rng.nextFloat() * twoPi);
                const float s = 2.0f + 6.0f * rng.nextFloat();
                g.setColour ((i % 4 == 0 ? Colour (0xff6b3b1c) : Colour (0xffbe7631)).withAlpha (0.55f));
                g.fillEllipse (Rectangle<float> (s * 1.3f, s).withCentre (q));
            }
            // pomodoro
            const float Rs = R * 0.80f;
            const auto sauce = wobble (ellipse (c, Rs, Rs), 2.6f, 44, true, 6.0f);
            g.setColour (Ink::tomato); g.fillPath (sauce);
            for (int i = 0; i < 60; ++i)
            {
                const auto q = c.getPointOnCircumference (Rs * std::sqrt (rng.nextFloat()) * 0.95f, rng.nextFloat() * twoPi);
                g.setColour ((i & 1 ? Ink::orange : Colour (0xffb02a18)).withAlpha (0.45f));
                g.fillEllipse (Rectangle<float> (4.0f, 2.6f).withCentre (q));
            }
            g.setColour (Ink::ink.withAlpha (0.65f)); g.strokePath (sauce, pen (1.3f));

            // mozzarella filante
            for (int i = 0; i < 10; ++i)
            {
                const float a = (float) i / 10.0f * twoPi + 0.35f + rng.nextFloat() * 0.3f;
                const auto q = c.getPointOnCircumference (Rs * (i % 3 == 0 ? 0.26f : 0.66f), a);
                const float s = R * (0.13f + 0.07f * rng.nextFloat());
                const auto bl = wobble (ellipse (q, s * 1.2f, s), 2.2f, 60 + i, true, 4.0f);
                g.setColour (Ink::cheese); g.fillPath (bl);
                g.setColour (Colours::white.withAlpha (0.8f)); g.fillEllipse (Rectangle<float> (s * 0.8f, s * 0.45f).withCentre (q.translated (-s * 0.25f, -s * 0.3f)));
                g.setColour (Colour (0xffd98f3a).withAlpha (0.55f)); g.fillEllipse (Rectangle<float> (s * 0.42f, s * 0.36f).withCentre (q.translated (s * 0.4f, s * 0.25f)));
                g.setColour (Ink::ink.withAlpha (0.55f)); g.strokePath (bl, pen (1.1f));
            }
            // salame piccante
            for (int i = 0; i < 6; ++i)
            {
                const auto q = c.getPointOnCircumference (Rs * (i % 2 ? 0.74f : 0.44f), ((float) i + 0.5f) / 6.0f * twoPi);
                const float s = R * 0.125f;
                g.setColour (Ink::ink.withAlpha (0.35f)); g.fillEllipse (Rectangle<float> (s * 2, s * 2).withCentre (q.translated (1.5f, 2.0f)));
                const auto pp = wobble (ellipse (q, s, s), 0.6f, 80 + i, true, 3.0f);
                g.setColour (Colour (0xffb3261a)); g.fillPath (pp);
                g.setColour (Colour (0xffe8735a)); for (int k = 0; k < 4; ++k) g.fillEllipse (Rectangle<float> (2.4f, 2.0f).withCentre (q.getPointOnCircumference (s * 0.5f, (float) k * 1.7f + (float) i)));
                g.setColour (Ink::ink); g.strokePath (pp, pen (1.4f));
            }
            // basilico
            for (int i = 0; i < 4; ++i)
            {
                const float a = (float) i / 4.0f * twoPi + 0.95f, L = R * 0.19f;
                const auto tr = AffineTransform::rotation (a * 1.7f).translated (c.getPointOnCircumference (Rs * 0.56f, a));
                Path leaf;
                leaf.startNewSubPath (-L, 0.0f); leaf.quadraticTo (-L * 0.1f, -L * 0.95f, L, 0.0f); leaf.quadraticTo (-L * 0.1f, L * 0.95f, -L, 0.0f); leaf.closeSubPath();
                g.setColour (Ink::basil); g.fillPath (leaf, tr);
                Path vein; vein.startNewSubPath (-L * 0.8f, 0.0f); vein.lineTo (L * 0.75f, 0.0f);
                g.setColour (Colour (0xffa6cf86)); g.strokePath (vein, pen (1.2f), tr);
                g.setColour (Ink::ink); g.strokePath (leaf, pen (1.4f), tr);
            }
            // tagli
            g.setColour (Ink::ink.withAlpha (0.3f));
            for (int k = 1; k < 6; ++k)
            {
                Path cut; cut.startNewSubPath (c); cut.lineTo (c.getPointOnCircumference (R, gap + (twoPi - 2 * gap) * (float) k / 6.0f));
                g.strokePath (cut, pen (1.3f));
            }
        }
        g.setColour (Ink::ink); g.strokePath (edge, pen (2.6f));
    }

    // fiamme: una lingua per ogni barra della forma d'onda
    Path flames (const std::vector<float>& h, Rectangle<float> r, float scale, int seed)
    {
        Path p;
        const int n = (int) h.size();
        const float bw = r.getWidth() / (float) n, yb = r.getBottom() + 4.0f;
        Random rng (seed);
        p.startNewSubPath (r.getX() - 4.0f, yb);
        for (int i = 0; i < n; ++i)
        {
            const float x0 = r.getX() + bw * (float) i, x1 = x0 + bw;
            const float a = h[(size_t) i] * scale * (0.86f + 0.14f * rng.nextFloat()), nx = (i + 1 < n ? h[(size_t) i + 1] : a) * scale;
            const float tip = x0 + bw * (0.72f + 0.35f * rng.nextFloat());                // la fiamma si piega verso destra
            const float yt = r.getBottom() - a, yv = r.getBottom() - 0.50f * jmin (a, nx) - 1.0f;
            // pancia larga a sinistra, punta arricciata
            p.cubicTo (x0 - bw * 0.22f, yt + a * 0.34f, x0 + bw * 0.62f, yt + a * 0.26f, tip, yt);
            p.cubicTo (tip - bw * 0.10f, yt + a * 0.16f, x1 + bw * 0.34f, yv - a * 0.16f, x1, yv);
        }
        p.lineTo (r.getRight() + 4.0f, yb);
        p.closeSubPath();
        return p;
    }
}

//==============================================================================
RiserLookAndFeel::RiserLookAndFeel() { setColour (TooltipWindow::textColourId, Ink::ink); }

void RiserLookAndFeel::drawTooltip (Graphics& g, const String& t, int w, int h)
{
    const auto r = Rectangle<float> (0.0f, 0.0f, (float) w, (float) h);
    g.setColour (Ink::ink);   g.fillRoundedRectangle (r, 5.0f);
    g.setColour (Ink::cream); g.fillRoundedRectangle (r.reduced (1.5f), 4.0f);
    g.setColour (Ink::ink);
    g.setFont (hand (15.0f, 0.0f));
    g.drawFittedText (t, r.reduced (5.0f, 1.0f).toNearestInt(), Justification::centred, 4, 0.8f);
}

void RiserLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                         float startAngle, float endAngle, Slider& s)
{
    const auto c = Rectangle<int> (x, y, w, h).toFloat().getCentre();
    const float R = (float) jmin (w, h) * 0.5f - 27.0f;

    // il piatto della pala (qui e non nello sfondo: deve stare davanti alle fiamme)
    {
        Graphics::ScopedSaveState ss (g);
        const auto pala = ellipse (c, R + 7.0f, R + 7.0f);
        g.reduceClipRegion (Rectangle<float> ((float) x, (float) y, (float) w, c.y + R * 0.80f - (float) y).getSmallestIntegerContainer());
        g.setColour (Ink::ink); g.fillPath (pala, AffineTransform::translation (3.0f, 5.0f));
        shape (g, pala, Ink::wood, 46, 2.5f);
    }

    // la scala del piccante
    const int n = 11;
    for (int i = 0; i < n; ++i)
    {
        const float t = (float) i / (float) (n - 1), a = startAngle + t * (endAngle - startAngle);
        const bool lit = pos >= t - 0.049f && pos > 0.001f;
        chilli (g, c.getPointOnCircumference (R + 16.0f, a), a, lit ? 18.0f + 5.0f * t : 16.0f + 5.0f * t, lit);
    }

    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor(), side = R * 2.0f + 20.0f;
    if (pizzaCache.isNull() || std::abs (pizzaCacheRadius - R) > 0.5f || std::abs (pizzaCacheScale - scale) > 0.01f)
    {
        pizzaCacheRadius = R; pizzaCacheScale = scale;
        pizzaCache = Image (Image::ARGB, jmax (1, roundToInt (side * scale)), jmax (1, roundToInt (side * scale)), true);
        Graphics pg (pizzaCache);
        pg.addTransform (AffineTransform::scale (scale));
        drawPizza (pg, { side * 0.5f, side * 0.5f }, R);
    }
    // ombra ferma, pizza che gira
    g.setColour (Ink::ink.withAlpha (0.35f));
    g.fillEllipse (Rectangle<float> (R * 2, R * 2).withCentre (c.translated (2.5f, 5.0f)));
    g.setOpacity (1.0f);
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    g.drawImageTransformed (pizzaCache, AffineTransform::scale (1.0f / pizzaCacheScale).translated (-side * 0.5f, -side * 0.5f)
                                            .rotated (startAngle + pos * (endAngle - startAngle)).translated (c.x, c.y));
    if (s.isMouseOverOrDragging())
    {
        g.setColour (Ink::cream.withAlpha (0.9f));
        g.strokePath (ellipse (c, R + 3.0f, R + 3.0f), pen (2.0f));
    }
}

void RiserLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down)
{
    const auto style = b.getProperties()["style"].toString();
    const bool on = b.getToggleState() || (bool) b.getProperties()["forceOn"];
    auto r = b.getLocalBounds().toFloat().reduced (3.0f).withTrimmedBottom (2.0f);
    const int seed = (int) (b.getButtonText().length() * 7 + b.getWidth()) & 63;
    if (style == "check" || style == "icon") return;
    if (down) r.translate (1.2f, 2.0f);

    if (style == "fx")
    {
        const Colour onCols[] = { Colour (0xffbfe0b0), Colour (0xffffc9a0), Colour (0xffffe59a) };
        const int k = b.getProperties()["index"];
        shape (g, roundRect (r, 10.0f), on ? onCols[k] : over ? Ink::cream : Ink::paper.brighter (0.25f), seed + k, 2.3f, down ? 1.0f : 3.5f);
        return;
    }
    if (style == "eggs")
    {
        shape (g, roundRect (r, 10.0f), over && b.isEnabled() ? Ink::cream.brighter (0.4f) : Ink::cream, seed, 2.0f, down ? 1.0f : 3.0f);
        return;
    }
    Colour fill = on ? (style == "loop" ? Ink::basil : Ink::tomato) : Ink::cream;
    if (over && ! on) fill = Colours::white;
    if (! b.isEnabled()) fill = fill.interpolatedWith (Ink::stone, 0.6f);
    shape (g, roundRect (r, jmin (12.0f, r.getHeight() * 0.42f)), fill, seed, 2.2f, down ? 1.0f : 3.5f);
}

void RiserLookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool over, bool down)
{
    const auto style = b.getProperties()["style"].toString();
    const bool on = b.getToggleState() || (bool) b.getProperties()["forceOn"];
    auto r = b.getLocalBounds().toFloat();
    if (down) r.translate (1.2f, 2.0f);

    if (style == "icon")
    {
        const auto e = r.reduced (2.0f);
        g.setColour (over ? Colours::white : Ink::cream); g.fillEllipse (e);
        g.setColour (Ink::ink);                           g.drawEllipse (e, 1.6f);
        icon (g, "gear", r.withSizeKeepingCentre (11.0f, 11.0f), Ink::ink);
        return;
    }
    if (style == "fx")
    {
        const int k = b.getProperties()["index"];
        const auto c = Point<float> (r.getCentreX(), r.getY() + 37.0f);
        {
            Graphics::ScopedSaveState ss (g);
            g.addTransform (AffineTransform::scale (k == 1 ? 1.14f : 1.2f, k == 1 ? 1.14f : 1.2f, c.x, c.y));
            if (k == 0) drawColander (g, c.translated (0.0f, 2.0f), on);
            if (k == 1) drawChopping (g, c.translated (-4.0f, 2.0f), on);
            if (k == 2) drawBanana (g, c, on);
        }
        const auto f = sign (15.5f, 0.02f);
        const auto t = b.getButtonText();
        g.setFont (f);
        const float tw = widthOf (f, t), d = 9.0f, x0 = r.getCentreX() - (tw + d + 6.0f) * 0.5f, y = r.getBottom() - 32.0f;
        const auto led = Rectangle<float> (x0, y + 5.5f, d, d);
        g.setColour (on ? Ink::tomato : Ink::stone); g.fillEllipse (led);
        g.setColour (Ink::ink);                      g.drawEllipse (led, 1.6f);
        text (g, t, { x0 + d + 6.0f, y, tw + 4.0f, 20.0f }, Justification::centredLeft, on ? Ink::ink : Ink::ink.withAlpha (0.65f));
        return;
    }
    if (style == "eggs")
    {
        // padella con uno (MONO) o due uova (STEREO)
        const auto c = Point<float> (r.getX() + 47.0f, r.getCentreY() - 1.0f);
        Path handle; handle.addRoundedRectangle (c.x + 24.0f, c.y - 4.0f, 32.0f, 8.0f, 4.0f);
        handle.applyTransform (AffineTransform::rotation (0.35f, c.x, c.y));
        shape (g, handle, Ink::brick, 3, 1.8f);
        shape (g, ellipse (c, 28.0f, 21.0f), Colour (0xff4a4543), 4, 2.2f);
        g.setColour (Colours::white.withAlpha (0.18f)); g.drawEllipse (Rectangle<float> (46.0f, 33.0f).withCentre (c), 1.5f);
        if (on) { drawEgg (g, c.translated (-10.5f, -1.0f), 11.5f, 5); drawEgg (g, c.translated (10.5f, 1.5f), 11.5f, 8); }
        else      drawEgg (g, c, 13.5f, 5);
        const auto tr = r.withTrimmedLeft (84.0f).withTrimmedRight (6.0f);
        g.setFont (sign (18.0f));
        text (g, b.getButtonText(), tr.withTrimmedBottom (b.isEnabled() ? 0.0f : 13.0f), Justification::centred);
        if (! b.isEnabled())
        {
            g.setFont (hand (12.0f, 0.02f));
            text (g, "dalla voce", tr.withTrimmedTop (26.0f), Justification::centred, Ink::ink.withAlpha (0.65f));
        }
        return;
    }
    if (style == "check")
    {
        const auto box = Rectangle<float> (r.getX() + 4.0f, r.getCentreY() - 8.0f, 16.0f, 16.0f);
        shape (g, roundRect (box, 3.0f), on ? Ink::tomato : Colours::white, 21, 1.8f);
        if (on)
        {
            Path k; k.startNewSubPath (box.getX() + 3.5f, box.getCentreY()); k.lineTo (box.getX() + 7.0f, box.getBottom() - 4.0f); k.lineTo (box.getRight() - 2.5f, box.getY() + 3.5f);
            g.setColour (Colours::white); g.strokePath (k, pen (2.4f));
        }
        g.setFont (sign (15.0f));
        text (g, b.getButtonText(), r.withTrimmedLeft (28.0f), Justification::centredLeft);
        return;
    }

    const auto f = sign ((float) b.getProperties().getWithDefault ("size", 16.0f), 0.01f);
    const auto t = b.getButtonText();
    const auto ic = b.getProperties()["icon"].toString();
    const auto col = (on ? Ink::cream : Ink::ink).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f);
    const float tw = widthOf (f, t), iw = ic.isNotEmpty() ? 13.0f : 0.0f, gap = ic.isNotEmpty() ? 6.0f : 0.0f;
    float x = r.getCentreX() - (iw + gap + tw) * 0.5f;
    const float cy = r.getCentreY() - 1.0f;
    if (iw > 0.0f) { icon (g, ic, { x, cy - 6.5f, iw, iw }, col); x += iw + gap; }
    g.setFont (f);
    text (g, t, { x, cy - 13.0f, tw + 4.0f, 26.0f }, Justification::centredLeft, col);
}

void RiserLookAndFeel::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                         Slider::SliderStyle, Slider& s)
{
    // QUANTITA: il mattarello che scorre
    const float cy = (float) y + (float) h * 0.5f, x0 = (float) x + 4.0f, x1 = (float) (x + w) - 4.0f;
    const auto track = roundRect ({ x0, cy - 4.0f, x1 - x0, 8.0f }, 4.0f);
    g.setColour (Colours::white); g.fillPath (track);
    g.setColour (Ink::tomato);    g.fillRoundedRectangle (x0, cy - 4.0f, jmax (8.0f, pos - x0), 8.0f, 4.0f);
    g.setColour (Ink::ink);       g.strokePath (track, pen (1.7f));
    const float px = jlimit (x0 + 15.0f, x1 - 15.0f, jmap (pos, (float) x, (float) (x + w), x0 + 15.0f, x1 - 15.0f));
    shape (g, roundRect ({ px - 17.0f, cy - 2.5f, 34.0f, 5.0f }, 2.5f), Ink::woodDark, 13, 1.4f);
    shape (g, roundRect ({ px - 11.0f, cy - 7.0f, 22.0f, 14.0f }, 4.0f), s.isMouseOverOrDragging() ? Ink::wood.brighter (0.25f) : Ink::wood, 14, 1.7f);
}

//==============================================================================
SegmentSelector::SegmentSelector (RangedAudioParameter& param, StringArray v, Style st)
    : values (std::move (v)), style (st),
      attachment (param, [this] (float value) { index = jlimit (0, values.size() - 1, roundToInt (value)); repaint(); })
{
    setMouseCursor (MouseCursor::PointingHandCursor);
    attachment.sendInitialUpdate();
}

void SegmentSelector::mouseMove (const MouseEvent& e)
{
    const int k = jlimit (0, values.size() - 1, e.x * values.size() / jmax (1, getWidth()));
    if (k != hover) { hover = k; repaint(); }
}

void SegmentSelector::mouseDown (const MouseEvent& e)
{
    const int k = jlimit (0, values.size() - 1, e.x * values.size() / jmax (1, getWidth()));
    if (k == index) return;
    index = k;
    attachment.setValueAsCompleteGesture ((float) index);
    repaint();
}

void SegmentSelector::paint (Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (3.0f).withTrimmedBottom (2.0f);
    const int n = values.size();
    const float sw = r.getWidth() / (float) n;
    shape (g, roundRect (r, 10.0f), Ink::cream, 9 + n, 2.0f, 3.0f);
    for (int i = 0; i < n; ++i)
    {
        auto c = Rectangle<float> (r.getX() + sw * (float) i, r.getY(), sw, r.getHeight());
        const bool on = i == index;
        if (on)               { g.setColour (Ink::mustard);                  g.fillRoundedRectangle (c.reduced (3.0f), 7.0f);
                                g.setColour (Ink::ink);                      g.drawRoundedRectangle (c.reduced (3.0f), 7.0f, 1.6f); }
        else if (i == hover)  { g.setColour (Ink::mustard.withAlpha (0.3f)); g.fillRoundedRectangle (c.reduced (3.0f), 7.0f); }

        if (style == pies)
        {
            drawPortion (g, { c.getCentreX(), c.getY() + 18.0f }, 13.0f, i, on || i == hover);
            g.setFont (sign (12.5f));
            text (g, values[i], c.withTop (c.getBottom() - 18.0f).withTrimmedBottom (3.0f), Justification::centred, on ? Ink::ink : Ink::ink.withAlpha (0.7f));
        }
        else
        {
            g.setFont (sign (14.0f));
            text (g, values[i], c, Justification::centred, on ? Ink::ink : Ink::ink.withAlpha (0.7f));
        }
    }
}

//==============================================================================
StutterPopup::StutterPopup (VocalRiserAudioProcessor& p)
    : timing (*p.apvts.getParameter ("stutRate"), { "1/4", "1/8", "1/16", "1/32" }, SegmentSelector::plain)
{
    timing.setTooltip ("Ogni quanto cade il colpo. Nell'ultimo quarto del riser raddoppia");
    addAndMakeVisible (timing);

    depth.setSliderStyle (Slider::LinearHorizontal);
    depth.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    depth.setDoubleClickReturnValue (true, 0.5);
    depth.setTooltip ("Quanto scende il volume tra un colpo e l'altro (100 % = silenzio)");
    depth.onValueChange = [this] { repaint(); };
    addAndMakeVisible (depth);
    depthAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, "stutDepth", depth);

    pingPong.setClickingTogglesState (true);
    pingPong.getProperties().set ("style", "check");
    pingPong.setMouseCursor (MouseCursor::PointingHandCursor);
    pingPong.setTooltip ("Un colpo a sinistra, uno a destra");
    addAndMakeVisible (pingPong);
    ppAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "pingPong", pingPong);

    setSize (width, height);
}

void StutterPopup::paint (Graphics& g)
{
    const auto box = getLocalBounds().toFloat().reduced (3.0f).withTrimmedBottom ((float) arrowH);
    Path p;                                             // un solo contorno, punta compresa
    const float cr = 9.0f, b = box.getBottom();
    p.startNewSubPath (box.getX() + cr, box.getY());
    p.lineTo (box.getRight() - cr, box.getY());      p.quadraticTo (box.getRight(), box.getY(), box.getRight(), box.getY() + cr);
    p.lineTo (box.getRight(), b - cr);               p.quadraticTo (box.getRight(), b, box.getRight() - cr, b);
    p.lineTo (arrowX + 9.0f, b); p.lineTo (arrowX, b + (float) arrowH); p.lineTo (arrowX - 9.0f, b);
    p.lineTo (box.getX() + cr, b);                   p.quadraticTo (box.getX(), b, box.getX(), b - cr);
    p.lineTo (box.getX(), box.getY() + cr);          p.quadraticTo (box.getX(), box.getY(), box.getX() + cr, box.getY());
    p.closeSubPath();
    g.setColour (Ink::ink.withAlpha (0.3f)); g.fillPath (p, AffineTransform::translation (2.0f, 3.0f));
    g.setColour (Ink::paper);                g.fillPath (p);
    g.setColour (Ink::ink);                  g.strokePath (p, pen (2.3f));

    const auto d = depth.getBounds().toFloat();
    const auto line = Rectangle<float> (d.getX() + 2.0f, d.getY() - 18.0f, d.getWidth() - 4.0f, 18.0f);
    g.setFont (sign (13.5f));
    text (g, CharPointer_UTF8 ("Quantit\xc3\xa0"), line, Justification::centredLeft);
    text (g, String (roundToInt (depth.getValue() * 100.0)) + "%", line, Justification::centredRight);
}

void StutterPopup::resized()
{
    auto r = getLocalBounds().withTrimmedBottom (arrowH).reduced (12, 9);
    timing.setBounds (r.removeFromTop (38));
    r.removeFromTop (20);
    depth.setBounds (r.removeFromTop (22));
    r.removeFromTop (4);
    pingPong.setBounds (r.removeFromTop (26));
}

//==============================================================================
Path RiserWaveView::mouth (Rectangle<float> r)
{
    // arco ribassato, con la soglia dritta
    Path p;
    const float spring = r.getY() + r.getHeight() * 0.36f;
    p.startNewSubPath (r.getX(), r.getBottom());
    p.lineTo (r.getX(), spring);
    p.cubicTo (r.getX() + r.getWidth() * 0.02f, r.getY() + r.getHeight() * 0.06f, r.getX() + r.getWidth() * 0.22f, r.getY(), r.getCentreX(), r.getY());
    p.cubicTo (r.getRight() - r.getWidth() * 0.22f, r.getY(), r.getRight() - r.getWidth() * 0.02f, r.getY() + r.getHeight() * 0.06f, r.getRight(), spring);
    p.lineTo (r.getRight(), r.getBottom());
    p.closeSubPath();
    return p;
}

void RiserWaveView::rebuildLayers (float scale)
{
    layerScale = scale;
    layerGen   = proc.getRenderGeneration();
    const int pw = jmax (1, roundToInt ((float) getWidth() * scale)), ph = jmax (1, roundToInt ((float) getHeight() * scale));
    for (auto* img : { &fireImg, &emberImg }) *img = Image (Image::ARGB, pw, ph, true);

    const auto peaks = proc.getPeaks();
    if (peaks == nullptr || peaks->empty()) return;

    // le fiamme riempiono sempre la bocca: la piu alta arriva quasi in cima, qualunque sia il livello
    auto r = getLocalBounds().toFloat().reduced (10.0f, 0.0f).withTrimmedBottom (4.0f);
    float mx = 1.0e-6f;
    for (auto v : *peaks) mx = jmax (mx, v);
    const int tongues = 31, nb = (int) peaks->size();
    std::vector<float> h ((size_t) tongues);
    for (int i = 0; i < tongues; ++i)
    {
        float m = 0.0f;
        for (int k = i * nb / tongues; k < jmax (i * nb / tongues + 1, (i + 1) * nb / tongues); ++k) m = jmax (m, (*peaks)[(size_t) k]);
        h[(size_t) i] = 5.0f + std::pow (m / mx, 0.8f) * (r.getHeight() * 0.80f - 5.0f);
    }

    auto paintFire = [&] (Image& img, std::array<Colour, 3> cols, Colour line)
    {
        Graphics lg (img);
        lg.addTransform (AffineTransform::scale (scale));
        lg.reduceClipRegion (mouth (getLocalBounds().toFloat()));
        const float k[] = { 1.0f, 0.66f, 0.34f };
        for (int i = 0; i < 3; ++i)
        {
            const auto f = flames (h, r, k[i], 5 + i);
            lg.setColour (cols[(size_t) i]); lg.fillPath (f);
            if (i == 0) { lg.setColour (line); lg.strokePath (f, pen (1.8f)); }
        }
    };
    paintFire (fireImg,  { Ink::tomato, Ink::orange, Ink::mustard.brighter (0.25f) }, Colour (0xff7d1a0f));
    paintFire (emberImg, { Colour (0xff5e2219), Colour (0xff7a3220), Colour (0xff94452a) }, Colour (0xff3b120e));
}

void RiserWaveView::paint (Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    if (! proc.hasRender())
    {
        // forno in attesa: brace che pulsa mentre il plugin ascolta
        g.reduceClipRegion (mouth (r));
        Random rng (4);
        g.setGradientFill (ColourGradient (Ink::orange.withAlpha (0.18f + 0.5f * glow), r.getCentreX(), r.getBottom(), Ink::orange.withAlpha (0.0f), r.getCentreX(), r.getY() + r.getHeight() * 0.25f, true));
        g.fillRect (r);
        for (int i = 0; i < 30; ++i)
        {
            const float x = r.getX() + 12.0f + (r.getWidth() - 24.0f) * ((float) i + 0.5f * rng.nextFloat()) / 30.0f, s = 9.0f + 7.0f * rng.nextFloat();
            const auto coal = wobble (ellipse ({ x, r.getBottom() - 3.0f - 4.0f * rng.nextFloat() }, s, s * 0.6f), 1.2f, i, true, 4.0f);
            g.setColour (Colour (0xff4a1d17).interpolatedWith (i % 3 == 0 ? Ink::orange : Ink::tomato, 0.35f * rng.nextFloat() + 0.65f * glow));
            g.fillPath (coal);
            g.setColour (Ink::ink); g.strokePath (coal, pen (1.5f));
        }
        return;
    }

    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (fireImg.isNull() || layerGen != proc.getRenderGeneration() || std::abs (layerScale - scale) > 0.01f)
        rebuildLayers (scale);

    g.setOpacity (1.0f);
    if (! proc.isPreviewPlaying())
    {
        g.drawImage (fireImg, r);
        return;
    }
    // in loop il fuoco si accende al passaggio della testina
    const float px = 10.0f + (r.getWidth() - 20.0f) * proc.previewProgress.load();
    g.drawImage (emberImg, r);
    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (r.withRight (px).getSmallestIntegerContainer());
        g.drawImage (fireImg, r);
    }
    Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (mouth (r));
    g.setGradientFill (ColourGradient (Ink::mustard.withAlpha (0.55f), px, 0.0f, Ink::mustard.withAlpha (0.0f), px - 34.0f, 0.0f, false));
    g.fillRect (Rectangle<float> (px - 34.0f, 0.0f, 34.0f, r.getHeight()));
    g.setColour (Ink::cream);
    g.fillRoundedRectangle (px - 1.3f, 0.0f, 2.6f, r.getHeight(), 1.3f);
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
VocalRiserAudioProcessorEditor::VocalRiserAudioProcessorEditor (VocalRiserAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), wave (p),
      lengthSel (*p.apvts.getParameter ("length"), { "1/4", "1/2", "1", "2" }, SegmentSelector::pies),
      stutPopup (p)
{
    setLookAndFeel (&lnf);
    auto& apvts = proc.apvts;

    addAndMakeVisible (wave);
    wave.setTooltip ("Trascina le fiamme sulla traccia: il riser finisce dove attacca la voce");

    // La pizza (intensita): prima degli altri controlli, cosi sta sotto
    amountKnob.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    amountKnob.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    amountKnob.setDoubleClickReturnValue (true, 0.6);
    amountKnob.setMouseCursor (MouseCursor::PointingHandCursor);
    addAndMakeVisible (amountKnob);
    amountAtt = std::make_unique<SliderAtt> (apvts, "amount", amountKnob);
    amountKnob.onValueChange = [this] { repaint (intensityArea.toFloat().transformedBy (AffineTransform::scale (uiScale)).getSmallestIntegerContainer().expanded (2)); };

    captureBtn.getProperties().set ("icon", "rec");
    captureBtn.setTooltip ("Premi CATTURA, poi play: il plugin ascolta la prossima frase");
    captureBtn.onClick = [this]
    {
        if (proc.getCaptureState() == VocalRiserAudioProcessor::stateIdle) proc.armCapture();
        else                                                               proc.cancelCapture();
    };

    loopBtn.getProperties().set ("icon", "loop");
    loopBtn.getProperties().set ("style", "loop");
    loopBtn.setTooltip ("Con la DAW ferma suona il riser in loop");
    loopBtn.setClickingTogglesState (true);
    loopBtn.setToggleState (proc.getPreviewLoop(), dontSendNotification);
    loopBtn.onClick = [this] { proc.setPreviewLoop (loopBtn.getToggleState()); };

    saveBtn.getProperties().set ("icon", "save");
    saveBtn.setTooltip ("Salva il WAV e apri la cartella");
    saveBtn.onClick = [this]
    {
        const auto f = proc.writeRiserFile();
        if (f.existsAsFile()) f.revealToUser();
    };

    resetBtn.getProperties().set ("icon", "reset");
    resetBtn.setTooltip ("Cancella la frase catturata (i controlli restano come sono)");
    resetBtn.onClick = [this] { proc.clearCapture(); wave.repaint(); };

    for (auto* b : { &saveBtn, &resetBtn }) b->getProperties().set ("size", 14.0f);
    for (auto* b : { &captureBtn, &loopBtn, &saveBtn, &resetBtn })
    {
        b->setMouseCursor (MouseCursor::PointingHandCursor);
        addAndMakeVisible (*b);
    }

    lengthSel.setTooltip ("Durata del riser, in battute");
    addAndMakeVisible (lengthSel);

    stereoBtn.getProperties().set ("style", "eggs");
    stereoBtn.setClickingTogglesState (true);
    stereoBtn.setMouseCursor (MouseCursor::PointingHandCursor);
    stereoBtn.setTooltip ("Un uovo = mono, due uova = stereo");
    addAndMakeVisible (stereoBtn);
    buttonAtts.push_back (std::make_unique<ButtonAtt> (apvts, "stereoOn", stereoBtn));

    const char* fxNames[] = { "FILTRO", "STUTTER", "PHONE" };
    const char* fxIds[]   = { "filterOn", "stutOn", "phoneOn" };
    const char* fxTips[]  = { "Il suono si apre fino alla voce", "Taglia il riser a tempo", "Voce al telefono" };
    for (int i = 0; i < 3; ++i)
    {
        auto& b = fxBtns[(size_t) i];
        b.setButtonText (fxNames[i]);
        b.setTooltip (fxTips[i]);
        b.getProperties().set ("style", "fx");
        b.getProperties().set ("index", i);
        b.setClickingTogglesState (true);
        b.setMouseCursor (MouseCursor::PointingHandCursor);
        addAndMakeVisible (b);
        buttonAtts.push_back (std::make_unique<ButtonAtt> (apvts, fxIds[i], b));
    }
    // accendendo lo STUTTER si apre anche il suo menu
    fxBtns[1].onClick = [this] { showStutterMenu (fxBtns[1].getToggleState()); };

    stutMenuBtn.getProperties().set ("style", "icon");
    stutMenuBtn.setTooltip ("Opzioni dello stutter");
    stutMenuBtn.setMouseCursor (MouseCursor::PointingHandCursor);
    stutMenuBtn.onClick = [this] { showStutterMenu (! stutPopup.isVisible()); };
    addAndMakeVisible (stutMenuBtn);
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

//==============================================================================
void VocalRiserAudioProcessorEditor::paint (Graphics& g)
{
    // Sfondo statico: disegnato una volta e riusato
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (bgCache.isNull() || std::abs (bgScale - scale) > 0.01f)
    {
        bgScale = scale;
        bgCache = Image (Image::RGB, jmax (1, roundToInt ((float) getWidth() * scale)), jmax (1, roundToInt ((float) getHeight() * scale)), true);
        Graphics bg (bgCache);
        bg.addTransform (AffineTransform::scale (scale * uiScale));
        paintStatic (bg);
    }
    g.setOpacity (1.0f);
    g.drawImage (bgCache, getLocalBounds().toFloat());
    g.addTransform (AffineTransform::scale (uiScale));

    // percentuale marchiata a fuoco sul manico della pala
    g.setFont (sign (21.0f));
    text (g, String (roundToInt (amountKnob.getValue() * 100.0)) + "%", intensityArea.toFloat(), Justification::centred, Colour (0xff5a2c12));
}

void VocalRiserAudioProcessorEditor::paintStatic (Graphics& g)
{
    const float W = (float) logicalW, H = (float) logicalH;
    const auto  m = wave.getBounds().toFloat();
    const auto  kc = amountKnob.getBounds().toFloat().getCentre();
    const float ledge = m.getBottom(), counter = 388.0f;
    Random rng (21);

    //---------------------------------------------------------------- muro di piastrelle
    g.fillAll (Ink::teal.darker (0.5f));
    const float tw = 38.0f, th = 19.0f;
    for (int row = 0; (float) row * th < counter; ++row)
        for (int col = -1; (float) col * tw < W; ++col)
        {
            const auto t = Rectangle<float> ((float) col * tw + (row & 1 ? tw * 0.5f : 0.0f), (float) row * th, tw, th).reduced (1.0f);
            g.setColour (Ink::teal.interpolatedWith (rng.nextBool() ? Colour (0xff2f8a86) : Colour (0xff155457), 0.55f * rng.nextFloat()));
            g.fillRoundedRectangle (t, 2.5f);
            g.setColour (Colours::white.withAlpha (0.10f + 0.10f * rng.nextFloat()));
            g.fillRoundedRectangle (t.getX() + 3.0f, t.getY() + 2.5f, t.getWidth() * (0.3f + 0.3f * rng.nextFloat()), 2.0f, 1.0f);
        }

    //---------------------------------------------------------------- insegna
    chefHat (g, { 18.0f, 12.0f, 42.0f, 42.0f }, 4);
    {
        const auto f = sign (33.0f);
        const auto r = Rectangle<float> (66.0f, 12.0f, 210.0f, 42.0f);
        g.setFont (f);
        for (int i = 4; i >= 1; --i) text (g, "Chef Riser", r.translated (0.75f * (float) i, 0.9f * (float) i), Justification::centredLeft, i > 2 ? Ink::ink : Ink::tomato);
        text (g, "Chef Riser", r, Justification::centredLeft, Ink::cream);
    }

    //---------------------------------------------------------------- forno
    // corpo intonacato
    {
        Path body;
        const float x0 = 10.0f, x1 = W - 10.0f, top = m.getY() - 27.0f;
        body.startNewSubPath (x0, counter + 6.0f);
        body.lineTo (x0, m.getY() + 52.0f);
        body.cubicTo (x0 + 4.0f, top + 8.0f, x0 + 90.0f, top, W * 0.5f, top);
        body.cubicTo (x1 - 90.0f, top, x1 - 4.0f, top + 8.0f, x1, m.getY() + 52.0f);
        body.lineTo (x1, counter + 6.0f);
        body.closeSubPath();
        shape (g, body, Ink::paper, 40, 2.8f, 0.0f);
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (body);
        // intonaco: ombra in basso e qualche crepa
        g.setGradientFill (ColourGradient (Colour (0x00b98a55), 0.0f, ledge, Colour (0x66b98a55), 0.0f, counter, false));
        g.fillRect (0.0f, ledge, W, counter - ledge + 8.0f);
        for (int i = 0; i < 130; ++i)
        {
            g.setColour (Ink::woodDark.withAlpha (0.10f + 0.18f * rng.nextFloat()));
            const float s = 1.0f + 1.8f * rng.nextFloat();
            g.fillEllipse (rng.nextFloat() * W, m.getY() - 24.0f + rng.nextFloat() * (counter - m.getY() + 20.0f), s, s);
        }
    }
    // arco di mattoni
    const auto mouthP = RiserWaveView::mouth (m);
    {
        const float len = [&] { Path arc; const auto r = m; arc = RiserWaveView::mouth (r); return arc.getLength(); }();
        const float straight = m.getWidth();                       // la soglia non ha mattoni
        const float arcLen = len - straight;
        const int   n = 27;
        const float depthB = 20.0f;
        for (int i = 0; i < n; ++i)
        {
            const float d0 = arcLen * ((float) i + 0.04f) / (float) n, d1 = arcLen * ((float) i + 0.96f) / (float) n;
            auto at = [&] (float d, float off)
            {
                const auto p = mouthP.getPointAlongPath (d), q = mouthP.getPointAlongPath (d + 0.8f);
                auto t = q - p; const float l = jmax (0.001f, std::sqrt (t.x * t.x + t.y * t.y));
                return p + Point<float> (t.y / l, -t.x / l) * off;
            };
            const float dep = depthB + (i == n / 2 ? 6.0f : 0.0f);   // chiave di volta
            Path b;
            b.startNewSubPath (at (d0, 1.0f)); b.lineTo (at ((d0 + d1) * 0.5f, 1.0f)); b.lineTo (at (d1, 1.0f));
            b.lineTo (at (d1, dep)); b.lineTo (at ((d0 + d1) * 0.5f, dep + 0.6f)); b.lineTo (at (d0, dep)); b.closeSubPath();
            const auto col = i == n / 2 ? Ink::mustard : Ink::brick.interpolatedWith (rng.nextBool() ? Colour (0xffe08a5c) : Colour (0xff9c3f2a), 0.6f * rng.nextFloat());
            shape (g, b, col, 100 + i, 1.8f);
        }
    }
    // interno
    g.setGradientFill (ColourGradient (Colour (0xff7a2414), m.getCentreX(), m.getBottom(), Ink::dark, m.getCentreX(), m.getY() + 20.0f, true));
    g.fillPath (mouthP);
    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (mouthP);
        g.setColour (Colours::black.withAlpha (0.35f));
        g.strokePath (mouthP, pen (16.0f));
        g.setColour (Ink::orange.withAlpha (0.10f));
        for (int r = 0; r < 6; ++r)
            for (int c = 0; c < 10; ++c)
                g.drawRoundedRectangle (m.getX() + (float) c * 42.0f - (r & 1 ? 21.0f : 0.0f), m.getY() + (float) r * 30.0f, 42.0f, 30.0f, 3.0f, 1.2f);
    }
    outline (g, mouthP, 41, 2.6f);
    // soglia di pietra
    shape (g, roundRect ({ 4.0f, ledge - 1.0f, W - 8.0f, 15.0f }, 5.0f), Ink::stone, 42, 2.4f, 3.0f);

    //---------------------------------------------------------------- banco di legno
    {
        const auto r = Rectangle<float> (0.0f, counter, W, H - counter);
        g.setColour (Colour (0xfff0c58b)); g.fillRect (r);
        for (int k = 0; k < 6; ++k)
        {
            const float y = counter + 12.0f + 46.0f * (float) k;
            g.setColour (Ink::wood.withAlpha (k & 1 ? 0.35f : 0.12f)); g.fillRect (0.0f, y, W, 46.0f);
            for (int v = 0; v < 5; ++v)
            {
                const float yy = y + 5.0f + 8.5f * (float) v, a = rng.nextFloat() * W;
                Path vein; vein.startNewSubPath (0.0f, yy);
                vein.cubicTo (a * 0.6f, yy - 5.0f + 8.0f * rng.nextFloat(), a, yy - 3.0f + 7.0f * rng.nextFloat(), W, yy + 3.0f * rng.nextFloat());
                g.setColour (Ink::woodDark.withAlpha (0.20f)); g.strokePath (vein, pen (1.1f));
            }
            g.setColour (Ink::woodDark.withAlpha (0.7f)); g.fillRect (0.0f, y - 0.8f, W, 1.6f);
        }
        g.setColour (Ink::wood); g.fillRect (0.0f, counter, W, 12.0f);
        g.setColour (Ink::ink);  g.fillRect (0.0f, counter - 1.2f, W, 2.6f); g.fillRect (0.0f, counter + 11.0f, W, 2.0f);
        // farina
        for (int i = 0; i < 150; ++i)
        {
            const float a = rng.nextFloat() * twoPi, d = 60.0f + 80.0f * rng.nextFloat() * rng.nextFloat();
            const auto q = Point<float> (kc.x, counter + 60.0f).getPointOnCircumference (d * 1.6f, d * 0.7f, a);
            if (q.y < counter + 16.0f) continue;
            const float s = 1.0f + 2.2f * rng.nextFloat();
            g.setColour (Colours::white.withAlpha (0.55f)); g.fillEllipse (q.x, q.y, s, s);
        }
    }

    //---------------------------------------------------------------- pala da pizza
    {
        const float R = (float) amountKnob.getWidth() * 0.5f - 27.0f + 7.0f;
        Path pala;
        pala.addEllipse (kc.x - R, kc.y - R, R * 2, R * 2);
        Path man;
        man.startNewSubPath (kc.x - 34.0f, kc.y + R * 0.80f);
        man.cubicTo (kc.x - 24.0f, kc.y + R + 14.0f, kc.x - 27.0f, kc.y + R + 14.0f, kc.x - 27.0f, kc.y + R + 24.0f);
        man.lineTo (kc.x - 25.0f, (float) intensityArea.getBottom());
        man.quadraticTo (kc.x, (float) intensityArea.getBottom() + 14.0f, kc.x + 25.0f, (float) intensityArea.getBottom());
        man.lineTo (kc.x + 27.0f, kc.y + R + 24.0f);
        man.cubicTo (kc.x + 27.0f, kc.y + R + 14.0f, kc.x + 24.0f, kc.y + R + 14.0f, kc.x + 34.0f, kc.y + R * 0.80f);
        man.closeSubPath();
        for (auto* p : { &man, &pala }) { g.setColour (Ink::ink); g.fillPath (*p, AffineTransform::translation (3.0f, 5.0f)); }
        shape (g, man, Ink::wood, 45, 2.5f);
        shape (g, pala, Ink::wood, 46, 2.5f);
        g.setColour (Ink::wood); g.fillRect (kc.x - 27.0f, kc.y + R * 0.80f, 54.0f, R * 0.24f);
        g.setColour (Ink::woodDark.withAlpha (0.5f));
        for (int i = -2; i <= 2; ++i)
        {
            Path v; v.startNewSubPath (kc.x + 9.0f * (float) i, kc.y + R + 10.0f); v.lineTo (kc.x + 9.0f * (float) i + 1.5f, (float) intensityArea.getY() - 2.0f);
            g.strokePath (v, pen (1.1f));
        }
    }

    //---------------------------------------------------------------- cartellini
    auto label = [&] (const String& t, Rectangle<int> over)
    {
        g.setFont (sign (13.5f, 0.03f));
        text (g, t, over.toFloat().withHeight (16.0f).translated (0.0f, -15.0f), Justification::centred, Ink::ink);
    };
    label ("DURATA", lengthSel.getBounds());
    label ("IMMAGINE", stereoBtn.getBounds());

    //---------------------------------------------------------------- firma, su un cartiglio di pomodoro
    {
        const auto f = sign (15.5f, 0.05f);
        const float tw2 = widthOf (f, "CHEF CATTA"), total = 24.0f + 7.0f + tw2 + 6.0f + 22.0f;
        const auto pl = Rectangle<float> (W * 0.5f - total * 0.5f - 16.0f, H - 41.0f, total + 32.0f, 30.0f);
        Path rib;                                       // code del nastro
        for (int s = -1; s <= 1; s += 2)
        {
            const float e = s < 0 ? pl.getX() : pl.getRight(), d = (float) s;
            rib.startNewSubPath (e - d * 6.0f, pl.getY() + 6.0f); rib.lineTo (e + d * 20.0f, pl.getY() + 6.0f); rib.lineTo (e + d * 12.0f, pl.getCentreY() + 6.0f);
            rib.lineTo (e + d * 20.0f, pl.getBottom() + 5.0f); rib.lineTo (e - d * 6.0f, pl.getBottom() + 5.0f); rib.closeSubPath();
        }
        g.setColour (Ink::tomato.darker (0.5f)); g.fillPath (rib);
        g.setColour (Ink::ink); g.strokePath (rib, pen (2.0f));
        shape (g, roundRect (pl, 4.0f), Ink::tomato, 77, 2.2f);
        float x = pl.getX() + 16.0f;
        chefHat (g, { x, pl.getY() + 3.0f, 24.0f, 23.0f }, 8);
        x += 31.0f;
        g.setFont (f);
        text (g, "CHEF CATTA", { x, pl.getY(), tw2 + 4.0f, pl.getHeight() }, Justification::centredLeft, Ink::cream);
        g.setFont (hand (16.0f));
        text (g, "dsp", { x + tw2 + 6.0f, pl.getY() + 1.0f, 30.0f, pl.getHeight() }, Justification::centredLeft, Ink::cream.withAlpha (0.85f));
    }
}

void VocalRiserAudioProcessorEditor::resized()
{
    bgCache = {};
    const int W = logicalW;

    resetBtn.setBounds (W - 98, 15, 88, 37);
    saveBtn.setBounds  (W - 188, 15, 88, 37);

    // la bocca del forno
    wave.setBounds (36, 92, W - 72, 174);

    // la pizza sulla pala
    amountKnob.setBounds (W / 2 - 101, 218, 202, 202);
    intensityArea = { W / 2 - 40, 428, 80, 30 };

    captureBtn.setBounds (14, 300, 112, 46);
    loopBtn.setBounds    (W - 126, 300, 112, 46);

    lengthSel.setBounds (12, 424, 180, 60);
    stereoBtn.setBounds (W - 192, 424, 180, 60);

    const int fw = 144, gap = 4, x0 = (W - 3 * fw - 2 * gap) / 2;
    for (int i = 0; i < 3; ++i)
        fxBtns[(size_t) i].setBounds (x0 + i * (fw + gap), 496, fw, 104);
    stutMenuBtn.setBounds (fxBtns[1].getRight() - 32, fxBtns[1].getY() + 9, 22, 22);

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
        const auto sb = fxBtns[1].getBounds();
        const int x = jlimit (8, logicalW - StutterPopup::width - 8, sb.getCentreX() - StutterPopup::width / 2);
        stutPopup.setTopLeftPosition (x, sb.getY() - StutterPopup::height + 10);
        stutPopup.setArrowX ((float) (stutMenuBtn.getBounds().getCentreX() - x));
        stutPopup.toFront (false);
    }
    stutPopup.setVisible (show);
}

void VocalRiserAudioProcessorEditor::mouseDown (const MouseEvent& e)
{
    if (! stutPopup.isVisible()) return;
    const auto pos = e.getEventRelativeTo (this).getPosition();
    if (! stutPopup.getBoundsInParent().contains (pos) && ! stutMenuBtn.getBoundsInParent().contains (pos)
         && ! fxBtns[1].getBoundsInParent().contains (pos))
        showStutterMenu (false);
}

void VocalRiserAudioProcessorEditor::timerCallback()
{
    proc.requestRenderIfNeeded();   // il calcolo avviene su un altro thread

    const int gen = proc.getRenderGeneration();
    const bool playingPreview = proc.isPreviewPlaying();
    if (gen != lastGeneration || playingPreview || playingPreview != lastPreviewPlaying)
        wave.repaint();
    lastGeneration = gen;
    lastPreviewPlaying = playingPreview;

    saveBtn.setEnabled (proc.hasRender());
    const int  state = proc.getCaptureState();
    const bool armed = state != VocalRiserAudioProcessor::stateIdle;
    captureBtn.setToggleState (armed, dontSendNotification);
    const String capText = armed ? "ASCOLTO" : "CATTURA", capIcon = armed ? "ear" : "rec";
    if (captureBtn.getButtonText() != capText)
    {
        captureBtn.getProperties().set ("icon", capIcon);
        captureBtn.setButtonText (capText);
    }
    const float t = (float) (Time::getMillisecondCounter() % 1400) / 1400.0f;
    wave.setGlow (state == VocalRiserAudioProcessor::stateRecording ? 1.0f : armed ? 0.35f + 0.3f * std::sin (twoPi * t) : 0.0f);

    // Voce stereo: resta stereo, il selettore si blocca su STEREO
    const int src = proc.getSourceStereo();
    if (src != lastSourceStereo)
    {
        lastSourceStereo = src;
        stereoBtn.setEnabled (src != 1);
        stereoBtn.getProperties().set ("forceOn", src == 1);
        stereoBtn.repaint();
    }
    const String st = src == 1 || stereoBtn.getToggleState() ? "STEREO" : "MONO";
    if (stereoBtn.getButtonText() != st) stereoBtn.setButtonText (st);
}
