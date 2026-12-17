#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "ReverbEngine.h"

namespace ParamIDs
{
    inline constexpr const char* preDelay   = "predelay";
    inline constexpr const char* size       = "size";
    inline constexpr const char* decay      = "decay";
    inline constexpr const char* diffusion  = "diffusion";
    inline constexpr const char* modulation = "modulation";
    inline constexpr const char* lowFreq    = "lowfreq";
    inline constexpr const char* lowRatio   = "lowratio";
    inline constexpr const char* highFreq   = "highfreq";
    inline constexpr const char* highRatio  = "highratio";
    inline constexpr const char* loCut      = "locut";
    inline constexpr const char* hiCut      = "hicut";
    inline constexpr const char* early      = "early";
    inline constexpr const char* reverb     = "reverb";
    inline constexpr const char* width      = "width";
    inline constexpr const char* mix        = "mix";
    inline constexpr const char* output     = "output";
    inline constexpr const char* space      = "space";
}

class SanctumAudioProcessor : public juce::AudioProcessor
{
public:
    SanctumAudioProcessor();
    ~SanctumAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Sanctum Church Reverb"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 14.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==========================================================================
    // A/B comparison (Waves-style)
    void toggleAB();
    void copyToOtherSlot();
    bool isOnSlotB() const noexcept { return currentSlot == 1; }

    // Preset files
    bool savePresetToFile (const juce::File& f);
    bool loadPresetFromFile (const juce::File& f);

    juce::String currentPresetName { "Gothic Cathedral" };

    sanctum::ReverbParams getCurrentParams() const;

    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;

    // metering (written on audio thread, read & reset by the UI)
    std::atomic<float> inPeak[2]  { {0.0f}, {0.0f} };
    std::atomic<float> outPeak[2] { {0.0f}, {0.0f} };

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    void setParamValue (const char* id, float value);

    sanctum::ChurchReverb engine;
    juce::AudioBuffer<float> wetBuffer;
    juce::SmoothedValue<float> dryGain, wetGain, outGain;

    int currentProgram = 0;
    juce::ValueTree slots[2];
    int currentSlot = 0;

    struct Raw { std::atomic<float>* p = nullptr; float get() const { return p->load(); } };
    Raw rPre, rSize, rDecay, rDiff, rMod, rLowF, rLowR, rHighF, rHighR, rLoCut, rHiCut,
        rEarly, rReverb, rWidth, rMix, rOut, rSpace;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SanctumAudioProcessor)
};
