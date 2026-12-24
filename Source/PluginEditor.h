#pragma once

#include "PluginProcessor.h"

//==============================================================================
// Tema chiaro o scuro: la scelta vale per tutte le istanze e resta salvata
struct Theme
{
    bool dark = false;
    juce::Colour panelTop, panelBottom, ink, ink2, line, window, windowEdge, wave, capTop, capBottom, capEdge, glass, accent;
    static Theme make (bool dark);
    static bool  loadDark();
    static void  saveDark (bool);
};

//==============================================================================
class RiserLookAndFeel : public juce::LookAndFeel_V4
{
public:
    Theme theme { Theme::make (false) };
    void setTheme (bool dark)   { theme = Theme::make (dark); knobCache = {}; }

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;

private:
    juce::Image knobCache;           // corpo in metallo tornito (fermo: ruota solo l'indice)
    float knobCacheR = 0.0f, knobCacheScale = 0.0f;
};

//==============================================================================
// Risponde solo dentro il cerchio (non copre i controlli vicini)
class RoundKnob : public juce::Slider
{
public:
    bool hitTest (int x, int y) override
    {
        return getLocalBounds().toFloat().getCentre().getDistanceFrom ({ (float) x, (float) y }) < (float) getWidth() * 0.5f;
    }
};

//==============================================================================
// Finestra del riser: strati traslucidi. Da qui si trascina nella sessione
class RiserWaveView : public juce::Component, public juce::SettableTooltipClient
{
public:
    RiserWaveView (VocalRiserAudioProcessor& p, RiserLookAndFeel& l) : proc (p), lnf (l) {}

    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { dragStarted = false; }
    void mouseMove (const juce::MouseEvent&) override;
    void themeChanged()                             { layerGen = -1; repaint(); }

private:
    void rebuildLayers (float scale);
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (14.0f, 12.0f); }

    VocalRiserAudioProcessor& proc;
    RiserLookAndFeel& lnf;
    bool dragStarted = false;
    juce::Image idleImg, litImg;            // forma d'onda gia disegnata (si rifa solo quando cambia il riser)
    int   layerGen = -1;
    float layerScale = 0.0f;
};

//==============================================================================
// La frase catturata in piccolo: un clic (o le frecce) sceglie la sillaba da cui nasce il riser
class PhraseStrip : public juce::Component, public juce::SettableTooltipClient
{
public:
    PhraseStrip (VocalRiserAudioProcessor& p, RiserLookAndFeel& l) : proc (p), lnf (l) {}

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }

private:
    juce::Rectangle<float> lane() const { return getLocalBounds().toFloat().reduced (30.0f, 0.0f); }
    int syllableAt (float x) const;

    VocalRiserAudioProcessor& proc;
    RiserLookAndFeel& lnf;
    int hover = -1;                         // -2 e -3: le frecce
};

//==============================================================================
// Scelta diretta tra poche opzioni, con un clic
class SegmentSelector : public juce::Component, public juce::SettableTooltipClient
{
public:
    SegmentSelector (juce::RangedAudioParameter& param, juce::StringArray values, RiserLookAndFeel&);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }

private:
    int indexAt (int x) const { return juce::jlimit (0, values.size() - 1, x * values.size() / juce::jmax (1, getWidth())); }

    RiserLookAndFeel& lnf;
    juce::StringArray values;
    int index = 0, hover = -1;
    juce::ParameterAttachment attachment;
};

//==============================================================================
// Opzioni dello stutter (componente figlio: niente finestre modali)
class StutterPopup : public juce::Component
{
public:
    StutterPopup (VocalRiserAudioProcessor&, RiserLookAndFeel&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void setArrowX (float x) { arrowX = x; repaint(); }

    static constexpr int width = 224, height = 158, margin = 10, arrowH = 7;

private:
    RiserLookAndFeel& lnf;
    SegmentSelector timing;
    juce::Slider depth;
    juce::TextButton pingPong { "PING PONG" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> depthAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> ppAtt;
    float arrowX = width * 0.5f;
};

//==============================================================================
class VocalRiserAudioProcessorEditor : public juce::AudioProcessorEditor,
                                       private juce::Timer
{
public:
    explicit VocalRiserAudioProcessorEditor (VocalRiserAudioProcessor&);
    ~VocalRiserAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;   // clic fuori dal menu dello stutter = chiudi

    void showStutterMenu (bool show);
    bool isStutterMenuVisible() const { return stutPopup.isVisible(); }
    void setDark (bool dark);

private:
    void timerCallback() override;
    void paintStatic (juce::Graphics&, float scale);

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    VocalRiserAudioProcessor& proc;
    RiserLookAndFeel lnf;
    juce::Image bgCache;
    float bgScale = 0.0f;

    RiserWaveView wave;
    PhraseStrip   strip;
    RoundKnob     amountKnob;
    SegmentSelector lengthSel;
    juce::TextButton newBtn { "NUOVA VOCE" }, themeBtn, loopBtn { "LOOP" };
    juce::TextButton filterBtn { "FILTRO" }, stutBtn { "STUTTER" }, stutMenuBtn;
    StutterPopup stutPopup;
    juce::TooltipWindow tooltips { this, 700 };          // per ultimo: sta sopra a tutto

    std::unique_ptr<SliderAtt> amountAtt;
    std::vector<std::unique_ptr<ButtonAtt>> buttonAtts;

    int  lastGeneration = -1, lastState = -1;
    bool lastPreviewPlaying = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalRiserAudioProcessorEditor)
};
