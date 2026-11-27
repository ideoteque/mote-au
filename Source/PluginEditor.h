#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

class MoteLook : public juce::LookAndFeel_V4
{
public:
    MoteLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
};

class MoteEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MoteEditor (MoteProcessor&);
    ~MoteEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void setChoice (const char* id, int index);
    void pressTrigger (const char* id);

    MoteProcessor& proc;
    MoteLook look;

    struct Knob { std::unique_ptr<juce::Slider> s; std::unique_ptr<juce::Label> l; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> a; };
    std::vector<Knob> mainKnobs, altKnobs;
    juce::OwnedArray<juce::TextButton> engineButtons, variationButtons;
    juce::OwnedArray<juce::ToggleButton> toggles;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> toggleAtt;
    juce::ComboBox subdiv, revmode, loopspeed;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> subdivAtt, revmodeAtt, loopspeedAtt;
    juce::TextButton recBtn { "Record" }, stopBtn { "Stop" }, eraseBtn { "Erase" };
    juce::Label desc, loopLabel, title;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MoteEditor)
};
