#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

using APVTS = juce::AudioProcessorValueTreeState;

//==============================================================================
static juce::String fmtMs (float v, int)  { return v < 10.0f ? juce::String (v, 1) + " ms" : juce::String (juce::roundToInt (v)) + " ms"; }
static juce::String fmtSec (float v, int) { return juce::String (v, v < 10.0f ? 2 : 1) + " s"; }
static juce::String fmtPct (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; }
static juce::String fmtHz (float v, int)  { return v >= 1000.0f ? juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; }
static juce::String fmtX (float v, int)   { return juce::String (v, 2) + " x"; }
static juce::String fmtDb (float v, int)  { return v <= -59.5f ? juce::String ("Off") : (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; }

static float parseNumber (const juce::String& t)
{
    auto s = t.trim().toLowerCase();
    if (s == "off" || s == "-inf") return -60.0f;
    float v = s.getFloatValue();
    if (s.contains ("khz") || s.endsWithChar ('k')) v *= 1000.0f;
    return v;
}

static juce::NormalisableRange<float> skewed (float lo, float hi, float centre, float step = 0.0f)
{
    juce::NormalisableRange<float> r (lo, hi, step);
    r.setSkewForCentre (centre);
    return r;
}

APVTS::ParameterLayout SanctumAudioProcessor::createLayout()
{
    APVTS::ParameterLayout layout;
    using P = juce::AudioParameterFloat;
    using A = juce::AudioParameterFloatAttributes;
    auto pid = [] (const char* id) { return juce::ParameterID { id, 1 }; };
    auto attrs = [] (auto fmt, juce::String label = {})
    {
        return A().withStringFromValueFunction (fmt).withValueFromStringFunction (parseNumber).withLabel (label);
    };

    layout.add (std::make_unique<juce::AudioParameterChoice> (pid (ParamIDs::space), "Space",
                    juce::StringArray { "Chapel", "Church", "Cathedral", "Basilica" }, 2));

    layout.add (std::make_unique<P> (pid (ParamIDs::preDelay),  "Pre-Delay",   skewed (0.0f, 250.0f, 40.0f, 0.1f),  35.0f, attrs (fmtMs)));
    layout.add (std::make_unique<P> (pid (ParamIDs::size),      "Size",        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 70.0f, attrs (fmtPct)));
    layout.add (std::make_unique<P> (pid (ParamIDs::decay),     "Decay",       skewed (0.4f, 12.0f, 3.0f, 0.01f),   5.2f,  attrs (fmtSec)));
    layout.add (std::make_unique<P> (pid (ParamIDs::diffusion), "Diffusion",   juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 82.0f, attrs (fmtPct)));
    layout.add (std::make_unique<P> (pid (ParamIDs::modulation),"Modulation",  juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 25.0f, attrs (fmtPct)));
    layout.add (std::make_unique<P> (pid (ParamIDs::lowFreq),   "Low Freq",    skewed (50.0f, 1000.0f, 250.0f, 1.0f), 300.0f, attrs (fmtHz)));
    layout.add (std::make_unique<P> (pid (ParamIDs::lowRatio),  "Low Ratio",   juce::NormalisableRange<float> (0.5f, 2.5f, 0.01f), 1.30f, attrs (fmtX)));
    layout.add (std::make_unique<P> (pid (ParamIDs::highFreq),  "High Freq",   skewed (1000.0f, 16000.0f, 4000.0f, 1.0f), 3800.0f, attrs (fmtHz)));
    layout.add (std::make_unique<P> (pid (ParamIDs::highRatio), "High Ratio",  juce::NormalisableRange<float> (0.1f, 1.0f, 0.01f), 0.48f, attrs (fmtX)));
    layout.add (std::make_unique<P> (pid (ParamIDs::loCut),     "Lo Cut",      skewed (20.0f, 1000.0f, 150.0f, 1.0f), 50.0f, attrs (fmtHz)));
    layout.add (std::make_unique<P> (pid (ParamIDs::hiCut),     "Hi Cut",      skewed (1000.0f, 20000.0f, 6000.0f, 1.0f), 9500.0f, attrs (fmtHz)));
    layout.add (std::make_unique<P> (pid (ParamIDs::early),     "Early Level", juce::NormalisableRange<float> (-60.0f, 6.0f, 0.1f), -4.0f, attrs (fmtDb)));
    layout.add (std::make_unique<P> (pid (ParamIDs::reverb),    "Reverb Level",juce::NormalisableRange<float> (-60.0f, 6.0f, 0.1f), 0.0f, attrs (fmtDb)));
    layout.add (std::make_unique<P> (pid (ParamIDs::width),     "Width",       juce::NormalisableRange<float> (0.0f, 150.0f, 0.1f), 110.0f, attrs (fmtPct)));
    layout.add (std::make_unique<P> (pid (ParamIDs::mix),       "Dry/Wet",     juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 30.0f, attrs (fmtPct)));
    layout.add (std::make_unique<P> (pid (ParamIDs::output),    "Output",      juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, attrs (fmtDb)));
    return layout;
}

//==============================================================================
SanctumAudioProcessor::SanctumAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "SANCTUM", createLayout())
{
    auto raw = [this] (const char* id) { return Raw { apvts.getRawParameterValue (id) }; };
    rPre = raw (ParamIDs::preDelay);   rSize = raw (ParamIDs::size);     rDecay = raw (ParamIDs::decay);
    rDiff = raw (ParamIDs::diffusion); rMod = raw (ParamIDs::modulation);
    rLowF = raw (ParamIDs::lowFreq);   rLowR = raw (ParamIDs::lowRatio);
    rHighF = raw (ParamIDs::highFreq); rHighR = raw (ParamIDs::highRatio);
    rLoCut = raw (ParamIDs::loCut);    rHiCut = raw (ParamIDs::hiCut);
    rEarly = raw (ParamIDs::early);    rReverb = raw (ParamIDs::reverb);  rWidth = raw (ParamIDs::width);
    rMix = raw (ParamIDs::mix);        rOut = raw (ParamIDs::output);     rSpace = raw (ParamIDs::space);
}

bool SanctumAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in  = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

sanctum::ReverbParams SanctumAudioProcessor::getCurrentParams() const
{
    sanctum::ReverbParams p;
    p.preDelayMs = rPre.get();
    p.size       = rSize.get() * 0.01f;
    p.decay      = rDecay.get();
    p.diffusion  = rDiff.get() * 0.01f;
    p.modulation = rMod.get() * 0.01f;
    p.lowFreq    = rLowF.get();
    p.lowRatio   = rLowR.get();
    p.highFreq   = rHighF.get();
    p.highRatio  = rHighR.get();
    p.loCut      = rLoCut.get();
    p.hiCut      = rHiCut.get();
    p.earlyDb    = rEarly.get();
    p.reverbDb   = rReverb.get();
    p.width      = rWidth.get() * 0.01f;
    p.space      = juce::roundToInt (rSpace.get());
    return p;
}

void SanctumAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.setParams (getCurrentParams(), true);
    engine.prepare (sampleRate, samplesPerBlock);
    wetBuffer.setSize (2, samplesPerBlock, false, true, true);

    for (auto* s : { &dryGain, &wetGain, &outGain }) s->reset (sampleRate, 0.03);
    const float mix = rMix.get() * 0.01f;
    dryGain.setCurrentAndTargetValue (std::cos (mix * juce::MathConstants<float>::halfPi));
    wetGain.setCurrentAndTargetValue (std::sin (mix * juce::MathConstants<float>::halfPi));
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (rOut.get()));
}

void SanctumAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    if (n == 0 || numOut == 0) return;

    for (int ch = numIn; ch < numOut; ++ch)
        buffer.copyFrom (ch, 0, buffer, 0, 0, n);   // mono-in -> stereo-out

    if (wetBuffer.getNumSamples() < n) wetBuffer.setSize (2, n, false, false, true);

    const float* inL = buffer.getReadPointer (0);
    const float* inR = buffer.getReadPointer (numOut > 1 ? 1 : 0);

    for (int c = 0; c < 2; ++c)
    {
        const float pk = buffer.getMagnitude (std::min (c, numOut - 1), 0, n);
        if (pk > inPeak[c].load()) inPeak[c].store (pk);
    }

    engine.setParams (getCurrentParams());
    engine.process (inL, inR, wetBuffer.getWritePointer (0), wetBuffer.getWritePointer (1), n);

    const float mix = rMix.get() * 0.01f;
    dryGain.setTargetValue (std::cos (mix * juce::MathConstants<float>::halfPi));
    wetGain.setTargetValue (std::sin (mix * juce::MathConstants<float>::halfPi));
    outGain.setTargetValue (juce::Decibels::decibelsToGain (rOut.get()));

    float* oL = buffer.getWritePointer (0);
    float* oR = numOut > 1 ? buffer.getWritePointer (1) : nullptr;
    const float* wL = wetBuffer.getReadPointer (0);
    const float* wR = wetBuffer.getReadPointer (1);

    for (int i = 0; i < n; ++i)
    {
        const float d = dryGain.getNextValue(), w = wetGain.getNextValue(), g = outGain.getNextValue();
        if (oR != nullptr)
        {
            oL[i] = (d * oL[i] + w * wL[i]) * g;
            oR[i] = (d * oR[i] + w * wR[i]) * g;
        }
        else
        {
            oL[i] = (d * oL[i] + w * 0.5f * (wL[i] + wR[i])) * g;
        }
    }

    for (int c = 0; c < 2; ++c)
    {
        const float pk = buffer.getMagnitude (std::min (c, numOut - 1), 0, n);
        if (pk > outPeak[c].load()) outPeak[c].store (pk);
    }
}

//==============================================================================
int SanctumAudioProcessor::getNumPrograms() { return sanctum::kNumPresets; }

const juce::String SanctumAudioProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, sanctum::kNumPresets) ? juce::String (sanctum::kPresets[index].name) : juce::String();
}

void SanctumAudioProcessor::setParamValue (const char* id, float value)
{
    if (auto* p = apvts.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (value));
}

void SanctumAudioProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, sanctum::kNumPresets)) return;
    const auto& pr = sanctum::kPresets[index];
    currentProgram = index;
    currentPresetName = pr.name;
    undoManager.beginNewTransaction();

    setParamValue (ParamIDs::space,      (float) pr.space);
    setParamValue (ParamIDs::preDelay,   pr.preDelay);
    setParamValue (ParamIDs::size,       pr.size);
    setParamValue (ParamIDs::decay,      pr.decay);
    setParamValue (ParamIDs::diffusion,  pr.diffusion);
    setParamValue (ParamIDs::modulation, pr.modulation);
    setParamValue (ParamIDs::lowFreq,    pr.lowFreq);
    setParamValue (ParamIDs::lowRatio,   pr.lowRatio);
    setParamValue (ParamIDs::highFreq,   pr.highFreq);
    setParamValue (ParamIDs::highRatio,  pr.highRatio);
    setParamValue (ParamIDs::loCut,      pr.loCut);
    setParamValue (ParamIDs::hiCut,      pr.hiCut);
    setParamValue (ParamIDs::early,      pr.early);
    setParamValue (ParamIDs::reverb,     pr.reverb);
    setParamValue (ParamIDs::width,      pr.width);
    setParamValue (ParamIDs::mix,        pr.mix);
    setParamValue (ParamIDs::output,     pr.output);
}

//==============================================================================
void SanctumAudioProcessor::toggleAB()
{
    slots[currentSlot] = apvts.copyState();
    currentSlot ^= 1;
    if (slots[currentSlot].isValid())
        apvts.replaceState (slots[currentSlot].createCopy());
    else
        slots[currentSlot] = apvts.copyState();
}

void SanctumAudioProcessor::copyToOtherSlot()
{
    slots[currentSlot ^ 1] = apvts.copyState();
}

bool SanctumAudioProcessor::savePresetToFile (const juce::File& f)
{
    auto state = apvts.copyState();
    state.setProperty ("presetName", f.getFileNameWithoutExtension(), nullptr);
    if (auto xml = state.createXml())
        if (xml->writeTo (f))
        {
            currentPresetName = f.getFileNameWithoutExtension();
            return true;
        }
    return false;
}

bool SanctumAudioProcessor::loadPresetFromFile (const juce::File& f)
{
    if (auto xml = juce::XmlDocument::parse (f))
        if (xml->hasTagName (apvts.state.getType()))
        {
            undoManager.beginNewTransaction();
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            currentPresetName = f.getFileNameWithoutExtension();
            return true;
        }
    return false;
}

//==============================================================================
void SanctumAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("presetName", currentPresetName, nullptr);
    state.setProperty ("program", currentProgram, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void SanctumAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            currentPresetName = tree.getProperty ("presetName", "Gothic Cathedral").toString();
            currentProgram = tree.getProperty ("program", 0);
            apvts.replaceState (tree);
        }
}

juce::AudioProcessorEditor* SanctumAudioProcessor::createEditor() { return new SanctumAudioProcessorEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SanctumAudioProcessor(); }
