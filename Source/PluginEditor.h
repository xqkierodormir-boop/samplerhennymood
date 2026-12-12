#pragma once
#include "PluginProcessor.h"

// ============================================================================
//  SAMPLER HENNYMOOD  -  parte VISUAL (lo que ves en pantalla)
// ============================================================================

namespace col
{
    inline const juce::Colour black { 0xff0a0a0a };
    inline const juce::Colour panel { 0xff101010 };
    inline const juce::Colour dark  { 0xff2a2a2a };
    inline const juce::Colour dim   { 0xff4a4a4a };
    inline const juce::Colour grey  { 0xff8a8a8a };
    inline const juce::Colour white { 0xfff2f2f2 };
}

// Estilo: perillas y botones en blanco, negro y gris
class SamplerLookAndFeel : public juce::LookAndFeel_V4
{
public:
    SamplerLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
};

// La forma de onda con los dos marcadores (inicio y fin)
class WaveformView : public juce::Component
{
public:
    explicit WaveformView (SamplerProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    void rebuildPeaks();
    juce::Rectangle<float> plot() const;

    SamplerProcessor& proc;
    juce::AudioParameterFloat* startP;
    juce::AudioParameterFloat* endP;

    std::shared_ptr<const SampleData> sample;
    std::vector<float> mins, maxs;
    int peaksGeneration = -1, peaksWidth = -1;
    int dragging = 0; // 0 = nada, 1 = inicio, 2 = fin

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaveformView)
};

class SamplerEditor : public juce::AudioProcessorEditor,
                      public juce::FileDragAndDropTarget,
                      private juce::Timer
{
public:
    explicit SamplerEditor (SamplerProcessor&);
    ~SamplerEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // arrastrar un archivo sobre el plugin
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    void timerCallback() override;
    void openFileChooser();
    void setupKnob (int index, const juce::String& label, const juce::String& paramId);

    SamplerProcessor& processor;
    SamplerLookAndFeel lnf;
    WaveformView waveform;

    static constexpr int numKnobs = 5;
    juce::Slider knobs[numKnobs];       // ROOT, PITCH, VOLUME, ATTACK, RELEASE
    juce::Label knobLabels[numKnobs];
    juce::TextButton loadButton { "LOAD" };
    juce::TextButton loopButton { "LOOP" };
    juce::TextButton reverseButton { "REVERSE" };
    juce::TextButton modeButton { "KEYS" };

    using SliderAttach = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttach = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::vector<std::unique_ptr<SliderAttach>> sliderAttachments;
    std::unique_ptr<ButtonAttach> loopAttach, reverseAttach, modeAttach;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SamplerEditor)
};
