#pragma once

#include "PluginProcessor.h"
#include "LookAndFeel.h"
#include "Components.h"

class SanctumAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SanctumAudioProcessorEditor (SanctumAudioProcessor&);
    ~SanctumAudioProcessorEditor() override;

    void resized() override;

    static constexpr int designW = 960, designH = 612;

private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    struct Section { juce::String name; juce::Rectangle<int> bounds; };

    class Panel : public juce::Component
    {
    public:
        std::function<void (juce::Graphics&)> painter;
        void paint (juce::Graphics& g) override { if (painter) painter (g); }
    };

    Knob& addKnob (const char* paramId, const juce::String& name, const juce::String& tip);
    void layoutKnobRow (juce::Rectangle<int> area, std::initializer_list<Knob*> knobs, int knobSize);
    void paintBackground (juce::Graphics&);
    void timerCallback() override;
    void refreshPresetBox();
    void savePreset();
    void loadPreset();

    SanctumAudioProcessor& proc;
    ui::SanctumLookAndFeel lnf;
    Panel content;

    std::vector<std::unique_ptr<Knob>> knobs;
    Knob *kPre, *kSize, *kDecay, *kDiff, *kMod, *kLowF, *kLowR, *kHighF, *kHighR,
         *kLoCut, *kHiCut, *kEarly, *kReverb, *kWidth, *kMix, *kOut;

    ui::ReverbDisplay display;
    ui::LevelMeters meters;

    juce::TextButton undoBtn { "UNDO" }, redoBtn { "REDO" }, abBtn { "A" }, copyBtn { "A>B" },
                     prevBtn { "<" }, nextBtn { ">" }, saveBtn { "SAVE" }, loadBtn { "LOAD" };
    juce::ComboBox presetBox;
    std::array<juce::TextButton, 4> spaceBtns;

    std::vector<Section> sections;
    juce::TooltipWindow tooltips { this, 700 };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String shownPreset;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SanctumAudioProcessorEditor)
};
