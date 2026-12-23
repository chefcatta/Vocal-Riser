#pragma once

#include "PluginProcessor.h"

// Interfaccia disegnata a mano: una cucina con il forno a legna.
//  - la bocca del forno e il display: la forma d'onda del riser sono le fiamme
//  - la pizza sulla pala e la manopola dell'intensita, i peperoncini intorno la misurano
//  - DURATA si sceglie a fette di pizza, IMMAGINE con uno o due uova in padella
class RiserLookAndFeel : public juce::LookAndFeel_V4
{
public:
    RiserLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;

private:
    juce::Image pizzaCache;          // pizza gia disegnata (si ruota e basta)
    float pizzaCacheRadius = 0.0f, pizzaCacheScale = 0.0f;
};

//==============================================================================
// La pizza risponde solo dentro il cerchio (non copre i pulsanti vicini)
class PizzaKnob : public juce::Slider
{
public:
    bool hitTest (int x, int y) override
    {
        const auto c = getLocalBounds().toFloat().getCentre();
        return c.getDistanceFrom ({ (float) x, (float) y }) < (float) getWidth() * 0.45f;
    }
};

//==============================================================================
// La bocca del forno: fiamme = forma d'onda. Da qui il riser si trascina nella sessione
class RiserWaveView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit RiserWaveView (VocalRiserAudioProcessor& p) : proc (p) {}

    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { dragStarted = false; }
    void mouseMove (const juce::MouseEvent&) override;
    void setGlow (float g)      { if (std::abs (g - glow) > 0.01f) { glow = g; repaint(); } }

    // sagoma della bocca del forno, nelle coordinate del rettangolo dato
    static juce::Path mouth (juce::Rectangle<float>);

private:
    void rebuildLayers (float scale);

    VocalRiserAudioProcessor& proc;
    bool  dragStarted = false;
    float glow = 0.0f;               // brace che pulsa mentre il plugin ascolta

    juce::Image fireImg, emberImg;   // fiamme accese e fiamme spente (si rifanno solo quando cambia il riser)
    int   layerGen = -1;
    float layerScale = 0.0f;
};

//==============================================================================
// Scelta diretta tra poche opzioni, con un clic
class SegmentSelector : public juce::Component, public juce::SettableTooltipClient
{
public:
    enum Style { pies, plain };
    SegmentSelector (juce::RangedAudioParameter& param, juce::StringArray values, Style);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }

private:
    juce::StringArray values;
    Style style;
    int index = 0, hover = -1;
    juce::ParameterAttachment attachment;
};

//==============================================================================
// Opzioni dello stutter: una comanda appesa sopra STUTTER (componente figlio, niente finestre modali)
class StutterPopup : public juce::Component
{
public:
    explicit StutterPopup (VocalRiserAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void setArrowX (float x) { arrowX = x; repaint(); }

    static constexpr int width = 196, height = 146, arrowH = 10;

private:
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

private:
    void timerCallback() override;
    void paintStatic (juce::Graphics&);

    juce::Image bgCache;
    float bgScale = 0.0f;
    int lastGeneration = -1;

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    VocalRiserAudioProcessor& proc;
    RiserLookAndFeel lnf;

    RiserWaveView wave;
    juce::TextButton captureBtn { "CATTURA" }, loopBtn { "LOOP" }, saveBtn { "SALVA" }, resetBtn { "RESET" };

    PizzaKnob amountKnob;
    SegmentSelector lengthSel;
    juce::TextButton stutMenuBtn;                       // apre le opzioni dello stutter
    juce::TextButton stereoBtn { "MONO" };
    std::array<juce::TextButton, 3> fxBtns;
    StutterPopup stutPopup;
    juce::TooltipWindow tooltips { this, 600 };          // per ultimo: sta sopra a tutto

    std::unique_ptr<SliderAtt> amountAtt;
    std::vector<std::unique_ptr<ButtonAtt>> buttonAtts;

    juce::Rectangle<int> intensityArea;
    bool lastPreviewPlaying = false;
    int lastSourceStereo = -2;
    juce::String lastStutterText;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalRiserAudioProcessorEditor)
};
