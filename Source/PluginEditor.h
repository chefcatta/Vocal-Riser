#pragma once

#include "PluginProcessor.h"

//==============================================================================
class RiserLookAndFeel : public juce::LookAndFeel_V4
{
public:
    RiserLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;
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
// Display: forma d'onda del riser sulla griglia dei quarti. Da qui si trascina nella sessione
class RiserWaveView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit RiserWaveView (VocalRiserAudioProcessor& p) : proc (p) {}

    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { dragStarted = false; }
    void mouseMove (const juce::MouseEvent&) override;
    void setListening (float level)  { if (std::abs (level - listening) > 0.01f) { listening = level; repaint(); } }

private:
    void rebuildLayers (float scale);
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (16.0f, 14.0f); }

    VocalRiserAudioProcessor& proc;
    bool  dragStarted = false;
    float listening = 0.0f;                 // 0 = fermo, > 0 = in ascolto

    juce::Image idleImg, dimImg, litImg;    // forma d'onda gia disegnata (si rifa solo quando cambia il riser)
    int   layerGen = -1;
    float layerScale = 0.0f;
};

//==============================================================================
// Scelta diretta tra poche opzioni, con un clic
class SegmentSelector : public juce::Component, public juce::SettableTooltipClient
{
public:
    SegmentSelector (juce::RangedAudioParameter& param, juce::StringArray values);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }

private:
    int indexAt (int x) const { return juce::jlimit (0, values.size() - 1, x * values.size() / juce::jmax (1, getWidth())); }

    juce::StringArray values;
    int index = 0, hover = -1;
    juce::ParameterAttachment attachment;
};

//==============================================================================
// Opzioni dello stutter (componente figlio: niente finestre modali)
class StutterPopup : public juce::Component
{
public:
    explicit StutterPopup (VocalRiserAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void setArrowX (float x) { arrowX = x; repaint(); }

    static constexpr int width = 224, height = 158, margin = 10, arrowH = 7;

private:
    SegmentSelector timing;
    juce::Slider depth;
    juce::TextButton pingPong { "Ping pong" };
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

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    VocalRiserAudioProcessor& proc;
    RiserLookAndFeel lnf;

    RiserWaveView wave;
    juce::TextButton captureBtn { "Cattura" }, loopBtn { "Loop" }, saveBtn { "Salva" }, resetBtn { "Reset" };

    RoundKnob amountKnob;
    SegmentSelector lengthSel;
    juce::TextButton stutMenuBtn;                       // mostra il timing e apre le opzioni dello stutter
    std::array<juce::TextButton, 3> fxBtns;
    StutterPopup stutPopup;
    juce::TooltipWindow tooltips { this, 700 };          // per ultimo: sta sopra a tutto

    std::unique_ptr<SliderAtt> amountAtt;
    std::vector<std::unique_ptr<ButtonAtt>> buttonAtts;

    int  lastGeneration = -1;
    bool lastPreviewPlaying = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalRiserAudioProcessorEditor)
};
