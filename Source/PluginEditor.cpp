#include "PluginEditor.h"
#include "BinaryData.h"

// L'interfaccia si disegna in coordinate "logiche" e viene ingrandita del 25%
static constexpr float uiScale  = 1.25f;
static constexpr int   logicalW = 480, logicalH = 532;

namespace
{
    using namespace juce;

    //==========================================================================
    // Quattro grigi caldi, il nero del display e un solo colore d'accento
    namespace Col
    {
        const Colour body    { 0xffe7e4dd };
        const Colour raised  { 0xfff4f2ed };   // pulsanti
        const Colour line    { 0xffc9c5bb };
        const Colour ink     { 0xff1c1b19 };
        const Colour ink2    { 0xff6d6960 };   // testo secondario
        const Colour glass   { 0xff141413 };   // display
        const Colour glassLn { 0xff2c2b29 };
        const Colour glassTx { 0xffd9d5cb };
        const Colour accent  { 0xffe9501f };
    }

    struct Fonts                               // Barlow (licenza SIL OFL)
    {
        Typeface::Ptr medium = Typeface::createSystemTypefaceFor (BinaryData::BarlowMedium_ttf,   (size_t) BinaryData::BarlowMedium_ttfSize);
        Typeface::Ptr semi   = Typeface::createSystemTypefaceFor (BinaryData::BarlowSemiBold_ttf, (size_t) BinaryData::BarlowSemiBold_ttfSize);
        static Fonts& get() { static Fonts f; return f; }
    };
    Font medium (float h) { return Font (FontOptions (Fonts::get().medium).withHeight (h)); }
    Font semi   (float h) { return Font (FontOptions (Fonts::get().semi).withHeight (h)); }
    float widthOf (const Font& f, const String& t) { return GlyphArrangement::getStringWidth (f, t); }

    void text (Graphics& g, const Font& f, const String& t, Rectangle<float> r, Justification j, Colour c)
    {
        g.setColour (c);
        g.setFont (f);
        g.drawText (t, r, j, false);
    }
    const String percent (double v) { return String (roundToInt (v * 100.0)) + " %"; }

    PathStrokeType pen (float w) { return PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded); }

    //==========================================================================
    void icon (Graphics& g, const String& name, Rectangle<float> r, Colour c)
    {
        const auto o = r.getCentre();
        const float s = r.getWidth();
        Path p;
        g.setColour (c);
        if (name == "rec")
            g.fillEllipse (r.reduced (s * 0.14f));
        else if (name == "stop")
            g.fillRoundedRectangle (r.reduced (s * 0.18f), 1.2f);
        else if (name == "loop")
        {
            // due frecce che si rincorrono
            const float w = s * 0.5f, h = s * 0.30f;
            p.startNewSubPath (o.x - w, o.y + 0.6f); p.lineTo (o.x - w, o.y - h + 2.0f); p.quadraticTo (o.x - w, o.y - h, o.x - w + 2.0f, o.y - h); p.lineTo (o.x + w - 0.6f, o.y - h);
            p.startNewSubPath (o.x + w, o.y - 0.6f); p.lineTo (o.x + w, o.y + h - 2.0f); p.quadraticTo (o.x + w, o.y + h, o.x + w - 2.0f, o.y + h); p.lineTo (o.x - w + 0.6f, o.y + h);
            p.startNewSubPath (o.x + w - 3.2f, o.y - h - 2.8f); p.lineTo (o.x + w - 0.4f, o.y - h); p.lineTo (o.x + w - 3.2f, o.y - h + 2.8f);
            p.startNewSubPath (o.x - w + 3.2f, o.y + h - 2.8f); p.lineTo (o.x - w + 0.4f, o.y + h); p.lineTo (o.x - w + 3.2f, o.y + h + 2.8f);
            g.strokePath (p, pen (1.4f));
        }
        else if (name == "chevron")
        {
            p.startNewSubPath (o.x - 2.8f, o.y - 1.4f); p.lineTo (o.x, o.y + 1.4f); p.lineTo (o.x + 2.8f, o.y - 1.4f);
            g.strokePath (p, pen (1.4f));
        }
    }

    // interruttore
    void toggle (Graphics& g, Rectangle<float> r, bool on)
    {
        const float d = r.getHeight();
        g.setColour (on ? Col::accent : Col::line.darker (0.12f));
        g.fillRoundedRectangle (r, d * 0.5f);
        g.setColour (Colours::white);
        g.fillEllipse (Rectangle<float> (d - 4.0f, d - 4.0f).withCentre ({ on ? r.getRight() - d * 0.5f : r.getX() + d * 0.5f, r.getCentreY() }));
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

    Rectangle<int> scaled (Rectangle<int> r)
    {
        return r.toFloat().transformedBy (AffineTransform::scale (uiScale)).getSmallestIntegerContainer().expanded (1);
    }
    const Rectangle<int> valueArea { logicalW / 2 - 50, 407, 100, 22 };
}

//==============================================================================
RiserLookAndFeel::RiserLookAndFeel() {}

Rectangle<int> RiserLookAndFeel::getTooltipBounds (const String& t, Point<int> pos, Rectangle<int> area)
{
    const int w = roundToInt (widthOf (medium (15.0f), t)) + 20, h = 26;
    return Rectangle<int> (pos.x > area.getCentreX() ? pos.x - (w + 12) : pos.x + 18, pos.y + 18, w, h).constrainedWithin (area);
}

void RiserLookAndFeel::drawTooltip (Graphics& g, const String& t, int w, int h)
{
    const auto r = Rectangle<int> (w, h).toFloat();
    g.fillAll (Col::ink);
    text (g, medium (15.0f), t, r, Justification::centred, Col::raised);
}

void RiserLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s)
{
    const auto  area = Rectangle<int> (x, y, w, h).toFloat();
    const auto  c = area.getCentre();
    const float R = area.getWidth() * 0.5f - 15.0f;
    const float ang = a0 + pos * (a1 - a0);

    // scala: tacche ogni 5 %, piu lunghe ogni 25 %
    for (int i = 0; i <= 20; ++i)
    {
        const float t = (float) i / 20.0f, a = a0 + t * (a1 - a0);
        const bool  major = i % 5 == 0;
        g.setColour (t <= pos + 0.001f ? Col::accent : major ? Col::ink2 : Col::line.darker (0.25f));
        g.drawLine ({ c.getPointOnCircumference (R + 6.0f, a), c.getPointOnCircumference (R + (major ? 13.0f : 10.5f), a) }, major ? 1.6f : 1.2f);
    }

    // corpo: disco tornito, luce dall'alto
    Path disc; disc.addEllipse (Rectangle<float> (R * 2, R * 2).withCentre (c));
    DropShadow (Colours::black.withAlpha (0.28f), 12, { 0, 5 }).drawForPath (g, disc);
    g.setGradientFill (ColourGradient (Colour (0xff4a4844), c.x, c.y - R, Colour (0xff121211), c.x, c.y + R, false));
    g.fillPath (disc);
    const auto cap = Rectangle<float> (R * 2 - 5.0f, R * 2 - 5.0f).withCentre (c);
    g.setGradientFill (ColourGradient (Colour (0xff2b2a28), c.x, c.y - R, Colour (0xff1d1c1b), c.x, c.y + R, false));
    g.fillEllipse (cap);

    // indice
    Path idx; idx.addRoundedRectangle (-1.5f, -R + 7.0f, 3.0f, R * 0.36f, 1.5f);
    g.setColour (s.isMouseOverOrDragging() ? Colours::white : Col::raised);
    g.fillPath (idx, AffineTransform::rotation (ang).translated (c));
}

void RiserLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down)
{
    const auto style = b.getProperties()["style"].toString();
    const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();

    if (style == "main")
    {
        const auto fill = on ? Col::accent : Col::raised;
        g.setColour (down ? fill.darker (0.10f) : over ? fill.brighter (0.25f) : fill);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (on ? Col::accent.darker (0.2f) : Col::line.darker (0.08f));
        g.drawRoundedRectangle (r, 5.0f, 1.0f);
    }
    else if ((style == "text" || style == "value") && over && b.isEnabled())
    {
        g.setColour (Col::ink.withAlpha (down ? 0.12f : 0.06f));
        g.fillRoundedRectangle (r, 4.0f);
    }
}

void RiserLookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool over, bool)
{
    const auto style = b.getProperties()["style"].toString();
    const auto r = b.getLocalBounds().toFloat();
    const auto t = b.getButtonText();
    const bool on = b.getToggleState();

    if (style == "main")
    {
        const auto f = semi (16.0f);
        const auto col = on ? Colours::white : Col::ink;
        const float iw = 12.0f, gap = 8.0f, tw = widthOf (f, t), x = r.getCentreX() - (iw + gap + tw) * 0.5f;
        const auto ic = b.getProperties()["icon"].toString();
        icon (g, ic, { x, r.getCentreY() - iw * 0.5f, iw, iw }, ic == "rec" ? Col::accent : col);
        text (g, f, t, { x + iw + gap, r.getY(), tw + 4.0f, r.getHeight() }, Justification::centredLeft, col);
    }
    else if (style == "text")
        text (g, medium (15.0f), t, r, Justification::centred, Col::ink.withAlpha (b.isEnabled() ? 1.0f : 0.35f));
    else if (style == "value")
    {
        const auto f = medium (14.0f);
        const float tw = widthOf (f, t), x = r.getX() + 6.0f;
        text (g, f, t, { x, r.getY(), tw + 4.0f, r.getHeight() }, Justification::centredLeft, Col::ink2);
        icon (g, "chevron", { x + tw + 4.0f, r.getCentreY() - 5.0f, 10.0f, 10.0f }, Col::ink2);
    }
    else // "switch": nome a sinistra, interruttore a destra
    {
        const float px = (float) (int) b.getProperties()["pad"];
        text (g, semi (16.0f), t, r.withTrimmedLeft (px), Justification::centredLeft, Col::ink);
        toggle (g, Rectangle<float> (28.0f, 16.0f).withCentre ({ r.getRight() - px - 14.0f, r.getCentreY() }), on);
        ignoreUnused (over);
    }
}

void RiserLookAndFeel::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float, float, float, Slider::SliderStyle, Slider& s)
{
    const float cy = (float) y + (float) h * 0.5f, x0 = (float) x + 7.0f, x1 = (float) (x + w) - 7.0f;
    const float px = x0 + (x1 - x0) * (float) s.valueToProportionOfLength (s.getValue());
    g.setColour (Col::line);   g.fillRoundedRectangle (x0, cy - 1.5f, x1 - x0, 3.0f, 1.5f);
    g.setColour (Col::accent); g.fillRoundedRectangle (x0, cy - 1.5f, px - x0, 3.0f, 1.5f);
    g.setColour (Col::ink);    g.fillEllipse (Rectangle<float> (13.0f, 13.0f).withCentre ({ px, cy }));
}

//==============================================================================
SegmentSelector::SegmentSelector (RangedAudioParameter& param, StringArray v)
    : values (std::move (v)),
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
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const float sw = r.getWidth() / (float) values.size();
    g.setColour (Col::line.withAlpha (0.55f));
    g.fillRoundedRectangle (r, 5.0f);
    for (int i = 0; i < values.size(); ++i)
    {
        const auto c = Rectangle<float> (r.getX() + sw * (float) i, r.getY(), sw, r.getHeight());
        const bool on = i == index;
        if (on)
        {
            g.setColour (Col::ink);
            g.fillRoundedRectangle (c.reduced (2.0f), 3.5f);
        }
        text (g, semi (15.0f), values[i], c, Justification::centred, on ? Col::raised : i == hover ? Col::ink : Col::ink2);
    }
}

//==============================================================================
StutterPopup::StutterPopup (VocalRiserAudioProcessor& p)
    : timing (*p.apvts.getParameter ("stutRate"), { "1/4", "1/8", "1/16", "1/32" })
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
    const auto box = getLocalBounds().reduced (margin).withTrimmedBottom (arrowH).toFloat();
    Path p;
    p.addBubble (box, getLocalBounds().toFloat(), { arrowX, box.getBottom() + (float) arrowH }, 7.0f, 14.0f);
    DropShadow (Colours::black.withAlpha (0.30f), 9, { 0, 3 }).drawForPath (g, p);
    g.setColour (Col::raised);
    g.fillPath (p);
    g.setColour (Col::line.darker (0.15f));
    g.strokePath (p, PathStrokeType (1.0f));

    const auto d = depth.getBounds().toFloat();
    const auto line = Rectangle<float> (box.getX() + 14.0f, d.getY() - 18.0f, box.getWidth() - 28.0f, 18.0f);
    text (g, semi (15.0f), CharPointer_UTF8 ("Quantit\xc3\xa0"), line, Justification::centredLeft, Col::ink);
    text (g, medium (15.0f), percent (depth.getValue()), line, Justification::centredRight, Col::ink2);
}

void StutterPopup::resized()
{
    auto r = getLocalBounds().reduced (margin).withTrimmedBottom (arrowH).reduced (14, 12);
    timing.setBounds (r.removeFromTop (28));
    r.removeFromTop (26);
    depth.setBounds (r.removeFromTop (18).expanded (14, 0));
    pingPong.setBounds (r.removeFromBottom (22));
}

//==============================================================================
void RiserWaveView::rebuildLayers (float scale)
{
    layerScale = scale;
    layerGen   = proc.getRenderGeneration();
    for (auto* img : { &idleImg, &dimImg, &litImg })
        *img = Image (Image::ARGB, jmax (1, roundToInt ((float) getWidth() * scale)), jmax (1, roundToInt ((float) getHeight() * scale)), true);

    const auto peaks = proc.getPeaks();
    if (peaks == nullptr || peaks->empty()) return;

    // la forma d'onda riempie sempre il display, qualunque sia il livello
    const auto r = plot();
    const int  n = (int) peaks->size();
    float mx = 1.0e-6f;
    for (auto v : *peaks) mx = jmax (mx, v);
    const float half = r.getHeight() * 0.5f / mx, cy = r.getCentreY(), dx = r.getWidth() / (float) (n - 1);

    Path p;
    for (int i = 0; i < n; ++i)
    {
        const Point<float> q (r.getX() + dx * (float) i, cy - jmax (0.5f, (*peaks)[(size_t) i] * half));
        if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
    }
    for (int i = n; --i >= 0;)
        p.lineTo (r.getX() + dx * (float) i, cy + jmax (0.5f, (*peaks)[(size_t) i] * half));
    p.closeSubPath();

    auto layer = [&] (Image& img, const FillType& fill)
    {
        Graphics lg (img);
        lg.addTransform (AffineTransform::scale (scale));
        lg.setFillType (fill);
        lg.fillPath (p);
    };
    // a riposo il colore sale insieme al riser
    ColourGradient rise (Col::glassTx.withAlpha (0.55f), r.getX(), 0.0f, Col::accent, r.getRight(), 0.0f, false);
    rise.addColour (0.55, Col::glassTx);
    layer (idleImg, FillType (rise));
    layer (dimImg,  FillType (Colour (0xff4b4945)));
    layer (litImg,  FillType (Col::accent));
}

void RiserWaveView::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const auto r = plot();
    g.setColour (Col::body);  g.fillRect (b);
    g.setColour (Col::glass); g.fillRoundedRectangle (b, 6.0f);

    // griglia: un tratto per quarto (contati dalla fine, dove attacca la voce)
    const double beats = jmax (0.25, proc.hasRender() ? proc.getRenderedBeats() : 4.0);
    const double step  = beats > 12.0 ? 4.0 : 1.0;
    g.setColour (Col::glassLn);
    for (double k = step; k < beats - 1.0e-3; k += step)
        g.fillRect (r.getRight() - (float) (k / beats) * r.getWidth() - 0.5f, b.getY(), 1.0f, b.getHeight());
    g.fillRect (b.getX(), r.getCentreY() - 0.5f, b.getWidth(), 1.0f);

    if (listening > 0.0f)
    {
        g.setColour (Col::accent.withAlpha (jmin (1.0f, listening)));
        g.fillRect (r.getX(), r.getCentreY() - 1.0f, r.getWidth(), 2.0f);
        text (g, medium (15.0f), "In ascolto", r.withTrimmedBottom (r.getHeight() * 0.5f + 8.0f), Justification::centredBottom, Col::glassTx);
        return;
    }
    if (! proc.hasRender()) return;

    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (idleImg.isNull() || layerGen != proc.getRenderGeneration() || std::abs (layerScale - scale) > 0.01f)
        rebuildLayers (scale);

    g.setOpacity (1.0f);
    if (! proc.isPreviewPlaying())
    {
        g.drawImage (idleImg, b);
        return;
    }
    const float px = r.getX() + r.getWidth() * proc.previewProgress.load();
    g.drawImage (dimImg, b);
    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (b.withRight (px).getSmallestIntegerContainer());
        g.drawImage (litImg, b);
    }
    g.setColour (Colours::white);
    g.fillRect (px - 0.6f, b.getY(), 1.2f, b.getHeight());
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
      lengthSel (*p.apvts.getParameter ("length"), { "1/4", "1/2", "1", "2" }),
      stutPopup (p)
{
    setLookAndFeel (&lnf);
    setOpaque (true);
    auto& apvts = proc.apvts;

    addAndMakeVisible (wave);
    wave.setTooltip ("Trascina il riser sulla traccia");

    captureBtn.getProperties().set ("icon", "rec");
    captureBtn.setTooltip ("Ascolta la prossima frase");
    captureBtn.onClick = [this]
    {
        if (proc.getCaptureState() == VocalRiserAudioProcessor::stateIdle) proc.armCapture();
        else                                                               proc.cancelCapture();
        timerCallback();
    };

    loopBtn.getProperties().set ("icon", "loop");
    loopBtn.setTooltip ("Suona in loop a DAW ferma");
    loopBtn.setClickingTogglesState (true);
    loopBtn.setToggleState (proc.getPreviewLoop(), dontSendNotification);
    loopBtn.onClick = [this] { proc.setPreviewLoop (loopBtn.getToggleState()); };

    saveBtn.setTooltip ("Salva il WAV e apri la cartella");
    saveBtn.onClick = [this]
    {
        const auto f = proc.writeRiserFile();
        if (f.existsAsFile()) f.revealToUser();
    };
    resetBtn.setTooltip ("Cancella la frase, tiene i controlli");
    resetBtn.onClick = [this] { proc.clearCapture(); wave.repaint(); };

    for (auto* b : { &captureBtn, &loopBtn }) b->getProperties().set ("style", "main");
    for (auto* b : { &saveBtn, &resetBtn })   b->getProperties().set ("style", "text");
    for (auto* b : { &captureBtn, &loopBtn, &saveBtn, &resetBtn })
    {
        b->setMouseCursor (MouseCursor::PointingHandCursor);
        addAndMakeVisible (*b);
    }

    amountKnob.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    amountKnob.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    amountKnob.setDoubleClickReturnValue (true, 0.6);
    addAndMakeVisible (amountKnob);
    amountAtt = std::make_unique<SliderAtt> (apvts, "amount", amountKnob);
    amountKnob.onValueChange = [this] { repaint (scaled (valueArea)); };

    lengthSel.setTooltip ("Durata in battute");
    addAndMakeVisible (lengthSel);

    const char* names[] = { "Filtro", "Stutter", "Phone" };
    const char* ids[]   = { "filterOn", "stutOn", "phoneOn" };
    for (int i = 0; i < 3; ++i)
    {
        auto& b = fxBtns[(size_t) i];
        b.setButtonText (names[i]);
        b.getProperties().set ("pad", i == 1 ? 16 : 20);
        b.setClickingTogglesState (true);
        b.setMouseCursor (MouseCursor::PointingHandCursor);
        addAndMakeVisible (b);
        buttonAtts.push_back (std::make_unique<ButtonAtt> (apvts, ids[i], b));
    }
    stutMenuBtn.getProperties().set ("style", "value");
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
    g.fillAll (Col::body);
    g.addTransform (AffineTransform::scale (uiScale));
    const float W = (float) logicalW, H = (float) logicalH;

    text (g, semi (22.0f), "Chef Riser", { 20.0f, 0.0f, 200.0f, 52.0f }, Justification::centredLeft, Col::ink);

    // intensita
    text (g, semi (16.0f), CharPointer_UTF8 ("Intensit\xc3\xa0"), valueArea.toFloat().translated (0.0f, -19.0f), Justification::centred, Col::ink);
    text (g, medium (16.0f), percent (amountKnob.getValue()), valueArea.toFloat(), Justification::centred, Col::ink2);

    // durata
    const auto ls = lengthSel.getBounds().toFloat();
    text (g, semi (16.0f), "Durata", { ls.getX(), ls.getY() - 25.0f, 80.0f, 20.0f }, Justification::centredLeft, Col::ink);
    text (g, medium (14.0f), "battute", { ls.getX(), ls.getY() - 25.0f, ls.getWidth(), 20.0f }, Justification::centredRight, Col::ink2);

    // effetti: una fascia divisa in tre
    const auto fx = fxBtns[0].getBounds().getUnion (fxBtns[2].getBounds()).toFloat();
    g.setColour (Col::line);
    g.fillRect (0.0f, fx.getY(), W, 1.0f);
    g.fillRect (0.0f, fx.getBottom(), W, 1.0f);
    for (int i = 1; i < 3; ++i) g.fillRect ((float) fxBtns[(size_t) i].getX(), fx.getY(), 1.0f, fx.getHeight());

    // firma
    const auto f = semi (14.0f).withExtraKerningFactor (0.06f), f2 = medium (14.0f);
    const float tw = widthOf (f, "CHEF CATTA"), dw = widthOf (f2, "dsp"), y = fx.getBottom(), h = H - y;
    float x = (W - (16.0f + 8.0f + tw + 5.0f + dw)) * 0.5f;
    mark (g, { x, y + h * 0.5f - 8.0f, 16.0f, 16.0f }, Col::ink);
    x += 24.0f;
    text (g, f, "CHEF CATTA", { x, y, tw + 4.0f, h }, Justification::centredLeft, Col::ink);
    text (g, f2, "dsp", { x + tw + 5.0f, y, dw + 4.0f, h }, Justification::centredLeft, Col::ink2);
}

void VocalRiserAudioProcessorEditor::resized()
{
    const int W = logicalW, m = 20;

    resetBtn.setBounds (W - m - 46, 13, 56, 26);
    saveBtn.setBounds  (W - m - 106, 13, 56, 26);

    wave.setBounds (m, 52, W - 2 * m, 168);

    // tre colonne: azioni, intensita, durata
    const int col = 132, top = 262;
    captureBtn.setBounds (m, top, col, 44);
    loopBtn.setBounds    (m, top + 54, col, 44);
    amountKnob.setBounds (W / 2 - 77, 234, 154, 154);
    lengthSel.setBounds  (W - m - col, top + 44, col, 34);

    const int fw = W / 3, fy = 444;
    for (int i = 0; i < 3; ++i)
        fxBtns[(size_t) i].setBounds (i * fw, fy, fw, 48);
    stutMenuBtn.setBounds (fw + 16 + 54, fy + 12, 50, 24);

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
        const int x = jlimit (8, logicalW - StutterPopup::width - 8, b.getCentreX() - StutterPopup::width / 2);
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
    const String cap = armed ? "Annulla" : "Cattura";
    if (captureBtn.getButtonText() != cap)
    {
        captureBtn.getProperties().set ("icon", armed ? "stop" : "rec");
        captureBtn.setToggleState (armed, dontSendNotification);
        captureBtn.setButtonText (cap);
    }
    const double t = (double) (Time::getMillisecondCounter() % 1600) / 1600.0;
    wave.setListening (state == VocalRiserAudioProcessor::stateRecording ? 1.0f
                       : armed ? 0.55f + 0.35f * (float) std::sin (MathConstants<double>::twoPi * t) : 0.0f);

    const auto rate = proc.apvts.getParameter ("stutRate")->getCurrentValueAsText();
    if (stutMenuBtn.getButtonText() != rate) stutMenuBtn.setButtonText (rate);
}
