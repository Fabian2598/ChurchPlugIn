#include "PluginEditor.h"
#include "Presets.h"

using namespace ui;

static const char* kSpaceNames[] = { "CHAPEL", "CHURCH", "CATHEDRAL", "BASILICA" };
static const char* kSpaceTips[] =
{
    "Chapel: small stone chapel, close and intimate reflections",
    "Church: parish church nave with a wooden roof and stone walls",
    "Cathedral: tall gothic nave, distant reflections and a long bloom",
    "Basilica: vast basilica, the widest and slowest-building space"
};

//==============================================================================
SanctumAudioProcessorEditor::SanctumAudioProcessorEditor (SanctumAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), display (p), meters (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (content);
    content.painter = [this] (juce::Graphics& g) { paintBackground (g); };

    kPre   = &addKnob (ParamIDs::preDelay,   "PRE-DELAY", "Gap between the dry sound and the first reflections. Also draggable on the envelope.");
    kSize  = &addKnob (ParamIDs::size,       "SIZE",      "Scales the dimensions of the room: reflection spacing and echo density.");
    kDecay = &addKnob (ParamIDs::decay,      "DECAY",     "RT60 reverb time of the mid frequencies (seconds to fall 60 dB).");
    kDiff  = &addKnob (ParamIDs::diffusion,  "DIFFUSION", "Low = grainy, distinct echoes off bare stone. High = smooth, dense bloom.");
    kMod   = &addKnob (ParamIDs::modulation, "MOTION",    "Slow modulation of the tail. Adds air movement and removes metallic ringing.");
    kLowF  = &addKnob (ParamIDs::lowFreq,    "LOW FREQ",  "Crossover below which the Low Ratio applies.");
    kLowR  = &addKnob (ParamIDs::lowRatio,   "LOW RATIO", "Bass decay relative to Decay. Stone churches hold their low end: 1.2-1.5x.");
    kHighF = &addKnob (ParamIDs::highFreq,   "HIGH FREQ", "Frequency above which the High Ratio applies.");
    kHighR = &addKnob (ParamIDs::highRatio,  "HIGH RATIO","Treble decay relative to Decay. Air absorption in big naves: 0.4-0.6x.");
    kLoCut = &addKnob (ParamIDs::loCut,      "LO CUT",    "High-pass filter on the reverb only. Keeps the mix clean.");
    kHiCut = &addKnob (ParamIDs::hiCut,      "HI CUT",    "Low-pass filter on the reverb only. Darker = further away.");
    kEarly = &addKnob (ParamIDs::early,      "EARLY",     "Level of the early reflections (the first echoes off walls, floor and vault).");
    kReverb= &addKnob (ParamIDs::reverb,     "REVERB",    "Level of the late reverb tail.");
    kWidth = &addKnob (ParamIDs::width,      "WIDTH",     "Stereo width of the reverb. 100% = natural, >100% = wider than life.");
    kMix   = &addKnob (ParamIDs::mix,        "DRY / WET", "Balance between the dry signal and the church. Use 100% on a Return track.");
    kOut   = &addKnob (ParamIDs::output,     "OUTPUT",    "Output gain.");

    content.addAndMakeVisible (display);
    content.addAndMakeVisible (meters);
    meters.setTooltip ("Input and output peak meters. Click to reset peak hold and clip lights.");

    // ---- toolbar ----------------------------------------------------------------
    for (auto* b : { &undoBtn, &redoBtn, &abBtn, &copyBtn, &prevBtn, &nextBtn, &saveBtn, &loadBtn })
        content.addAndMakeVisible (b);

    undoBtn.setTooltip ("Undo the last change");
    redoBtn.setTooltip ("Redo");
    abBtn.setTooltip ("A/B compare: switch between two independent settings");
    copyBtn.setTooltip ("Copy the current settings to the other A/B slot");
    prevBtn.setTooltip ("Previous preset");
    nextBtn.setTooltip ("Next preset");
    saveBtn.setTooltip ("Save the current settings as a preset file");
    loadBtn.setTooltip ("Load a preset file");

    undoBtn.onClick = [this] { proc.undoManager.undo(); };
    redoBtn.onClick = [this] { proc.undoManager.redo(); };
    abBtn.onClick   = [this] { proc.toggleAB(); };
    copyBtn.onClick = [this] { proc.copyToOtherSlot(); };
    prevBtn.onClick = [this]
    {
        const int n = proc.getNumPrograms();
        proc.setCurrentProgram ((proc.getCurrentProgram() + n - 1) % n);
    };
    nextBtn.onClick = [this] { proc.setCurrentProgram ((proc.getCurrentProgram() + 1) % proc.getNumPrograms()); };
    saveBtn.onClick = [this] { savePreset(); };
    loadBtn.onClick = [this] { loadPreset(); };

    content.addAndMakeVisible (presetBox);
    for (int i = 0; i < sanctum::kNumPresets; ++i)
        presetBox.addItem (sanctum::kPresets[i].name, i + 1);
    presetBox.setTooltip ("Factory presets");
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id > 0) proc.setCurrentProgram (id - 1);
    };

    // ---- space selector -----------------------------------------------------------
    for (int i = 0; i < 4; ++i)
    {
        auto& b = spaceBtns[(size_t) i];
        b.setButtonText (kSpaceNames[i]);
        b.setClickingTogglesState (false);
        b.setTooltip (kSpaceTips[i]);
        b.onClick = [this, i]
        {
            if (auto* prm = proc.apvts.getParameter (ParamIDs::space))
            {
                proc.undoManager.beginNewTransaction();
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (prm->convertTo0to1 ((float) i));
                prm->endChangeGesture();
            }
        };
        content.addAndMakeVisible (b);
    }

    refreshPresetBox();
    timerCallback();
    startTimerHz (15);

    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) designW / (double) designH);
    setResizeLimits (designW * 3 / 4, designH * 3 / 4, designW * 2, designH * 2);
    setSize (designW, designH);
}

SanctumAudioProcessorEditor::~SanctumAudioProcessorEditor()
{
    setLookAndFeel (nullptr);
}

//==============================================================================
SanctumAudioProcessorEditor::Knob& SanctumAudioProcessorEditor::addKnob (const char* paramId, const juce::String& name, const juce::String& tip)
{
    auto k = std::make_unique<Knob>();
    k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 19);
    k->slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    k->slider.setMouseDragSensitivity (220);
    k->slider.setVelocityModeParameters (0.6, 1, 0.08, true, juce::ModifierKeys::ctrlAltCommandModifiers);
    k->slider.setTooltip (tip);
    k->slider.onDragStart = [this] { proc.undoManager.beginNewTransaction(); };

    k->label.setText (name, juce::dontSendNotification);
    k->label.setFont (uiFont (11.5f, true));
    k->label.setJustificationType (juce::Justification::centred);
    k->label.setColour (juce::Label::textColourId, col::text);
    k->label.setInterceptsMouseClicks (false, false);

    k->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, paramId, k->slider);

    content.addAndMakeVisible (k->slider);
    content.addAndMakeVisible (k->label);
    knobs.push_back (std::move (k));
    return *knobs.back();
}

void SanctumAudioProcessorEditor::layoutKnobRow (juce::Rectangle<int> area, std::initializer_list<Knob*> row, int knobSize)
{
    const int n = (int) row.size();
    const int cellW = area.getWidth() / n;
    int i = 0;
    for (auto* k : row)
    {
        auto cell = juce::Rectangle<int> (area.getX() + i * cellW, area.getY(), cellW, area.getHeight());
        k->label.setBounds (cell.removeFromTop (16));
        cell.removeFromTop (2);
        const int h = std::min (cell.getHeight(), knobSize + 22);
        k->slider.setBounds (cell.withSizeKeepingCentre (std::max (knobSize, 78), h).withY (cell.getY()));
        k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, std::min (78, cellW - 8), 19);
        ++i;
    }
}

void SanctumAudioProcessorEditor::resized()
{
    const float scale = (float) getWidth() / (float) designW;
    content.setTransform (juce::AffineTransform::scale (scale));
    content.setBounds (0, 0, designW, designH);

    // toolbar ----------------------------------------------------------------------
    auto tb = juce::Rectangle<int> (0, 0, designW, 44).reduced (12, 8);
    tb.removeFromLeft (232); // logo
    undoBtn.setBounds (tb.removeFromLeft (54)); tb.removeFromLeft (4);
    redoBtn.setBounds (tb.removeFromLeft (54)); tb.removeFromLeft (14);
    abBtn.setBounds   (tb.removeFromLeft (34)); tb.removeFromLeft (4);
    copyBtn.setBounds (tb.removeFromLeft (46)); tb.removeFromLeft (14);
    loadBtn.setBounds (tb.removeFromRight (54)); tb.removeFromRight (4);
    saveBtn.setBounds (tb.removeFromRight (54)); tb.removeFromRight (14);
    nextBtn.setBounds (tb.removeFromRight (28)); tb.removeFromRight (4);
    auto presetArea = tb.removeFromRight (tb.getWidth() - 32);
    prevBtn.setBounds (tb.removeFromRight (28));
    presetBox.setBounds (presetArea.reduced (4, 0));

    // display + meters -----------------------------------------------------------
    display.setBounds (14, 54, 818, 210);
    meters.setBounds (842, 54, 104, 210);

    sections.clear();
    // row 1
    const int r1 = 274, r1h = 160, r2 = 442, r2h = 160;
    auto reverbSec  = juce::Rectangle<int> (14, r1, 486, r1h);
    auto dampSec    = juce::Rectangle<int> (508, r1, 438, r1h);
    auto spaceSec   = juce::Rectangle<int> (14, r2, 150, r2h);
    auto eqSec      = juce::Rectangle<int> (172, r2, 200, r2h);
    auto levelSec   = juce::Rectangle<int> (380, r2, 300, r2h);
    auto outSec     = juce::Rectangle<int> (688, r2, 258, r2h);
    sections = { { "REVERB", reverbSec }, { "DAMPING", dampSec }, { "SPACE", spaceSec },
                 { "REVERB EQ", eqSec }, { "LEVELS", levelSec }, { "OUTPUT", outSec } };

    auto inner = [] (juce::Rectangle<int> r) { return r.withTrimmedTop (28).reduced (6, 6); };
    layoutKnobRow (inner (reverbSec), { kPre, kSize, kDecay, kDiff, kMod }, 70);
    layoutKnobRow (inner (dampSec),   { kLowF, kLowR, kHighF, kHighR }, 70);
    layoutKnobRow (inner (eqSec),     { kLoCut, kHiCut }, 70);
    layoutKnobRow (inner (levelSec),  { kEarly, kReverb, kWidth }, 70);
    layoutKnobRow (inner (outSec),    { kMix, kOut }, 84);

    auto sp = inner (spaceSec).reduced (6, 2);
    const int bh = (sp.getHeight() - 3 * 5) / 4;
    for (int i = 0; i < 4; ++i)
    {
        spaceBtns[(size_t) i].setBounds (sp.removeFromTop (bh));
        sp.removeFromTop (5);
    }
}

void SanctumAudioProcessorEditor::paintBackground (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (col::bgTop, 0, 0, col::bgBottom, 0, (float) designH, false));
    g.fillAll();

    // subtle brushed texture
    juce::Random rng (42);
    for (int y = 46; y < designH; y += 2)
    {
        g.setColour (juce::Colours::white.withAlpha (0.006f + 0.008f * rng.nextFloat()));
        g.drawHorizontalLine (y, 0.0f, (float) designW);
    }

    // toolbar
    auto tb = juce::Rectangle<float> (0, 0, (float) designW, 44);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1d1e21), 0, 0, col::toolbar, 0, 44, false));
    g.fillRect (tb);
    g.setColour (juce::Colour (0xff000000));
    g.drawHorizontalLine (44, 0, (float) designW);
    g.setColour (juce::Colour (0xff34373c));
    g.drawHorizontalLine (45, 0, (float) designW);

    // logo: a small gothic arch + name
    {
        juce::Path arch;
        const float ax = 22, ay = 10, aw = 18, ah = 24;
        arch.startNewSubPath (ax, ay + ah);
        arch.lineTo (ax, ay + ah * 0.45f);
        arch.quadraticTo (ax, ay + 2, ax + aw * 0.5f, ay);
        arch.quadraticTo (ax + aw, ay + 2, ax + aw, ay + ah * 0.45f);
        arch.lineTo (ax + aw, ay + ah);
        g.setColour (col::gold);
        g.strokePath (arch, juce::PathStrokeType (2.0f));
        g.drawLine (ax + aw * 0.5f, ay + 7, ax + aw * 0.5f, ay + ah, 1.5f);

        g.setFont (uiFont (21.0f, true));
        g.drawText ("SANCTUM", juce::Rectangle<float> (48, 6, 120, 32), juce::Justification::centredLeft);
        g.setColour (col::title);
        g.setFont (uiFont (10.5f, true));
        g.drawText ("CHURCH REVERB", juce::Rectangle<float> (152, 6, 90, 32), juce::Justification::centredLeft);
    }

    // sections
    for (auto& s : sections)
    {
        auto r = s.bounds.toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (r.translated (0, 2), 6.0f);
        g.setGradientFill (juce::ColourGradient (col::section.brighter (0.05f), 0, r.getY(), col::section.darker (0.12f), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (col::sectionEdge);
        g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);

        auto titleBar = r.removeFromTop (22).reduced (10, 0);
        g.setColour (col::gold.withAlpha (0.9f));
        g.setFont (uiFont (11.0f, true));
        g.drawText (s.name, titleBar, juce::Justification::centredLeft);
        g.setColour (col::sectionEdge);
        const float tw = uiFont (11.0f, true).getStringWidthFloat (s.name);
        g.drawHorizontalLine ((int) titleBar.getCentreY(), titleBar.getX() + tw + 8, titleBar.getRight());
    }
}

//==============================================================================
void SanctumAudioProcessorEditor::timerCallback()
{
    const int space = juce::roundToInt (proc.apvts.getRawParameterValue (ParamIDs::space)->load());
    for (int i = 0; i < 4; ++i)
        spaceBtns[(size_t) i].setToggleState (i == space, juce::dontSendNotification);

    const bool b = proc.isOnSlotB();
    abBtn.setButtonText (b ? "B" : "A");
    abBtn.setToggleState (b, juce::dontSendNotification);
    copyBtn.setButtonText (b ? "B>A" : "A>B");

    undoBtn.setEnabled (proc.undoManager.canUndo());
    redoBtn.setEnabled (proc.undoManager.canRedo());

    if (shownPreset != proc.currentPresetName) refreshPresetBox();
}

void SanctumAudioProcessorEditor::refreshPresetBox()
{
    shownPreset = proc.currentPresetName;
    int match = 0;
    for (int i = 0; i < sanctum::kNumPresets; ++i)
        if (shownPreset == sanctum::kPresets[i].name) match = i + 1;
    if (match > 0) presetBox.setSelectedId (match, juce::dontSendNotification);
    else           presetBox.setText (shownPreset, juce::dontSendNotification);
}

static juce::File presetDir()
{
    auto d = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Sanctum Presets");
    d.createDirectory();
    return d;
}

void SanctumAudioProcessorEditor::savePreset()
{
    chooser = std::make_unique<juce::FileChooser> ("Save Sanctum preset", presetDir().getChildFile (proc.currentPresetName + ".sanctum"), "*.sanctum");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f == juce::File()) return;
                              proc.savePresetToFile (f.withFileExtension ("sanctum"));
                              refreshPresetBox();
                          });
}

void SanctumAudioProcessorEditor::loadPreset()
{
    chooser = std::make_unique<juce::FileChooser> ("Load Sanctum preset", presetDir(), "*.sanctum");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f.existsAsFile()) proc.loadPresetFromFile (f);
                              refreshPresetBox();
                          });
}
