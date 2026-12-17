// Offline test tool: renders impulse responses, measures RT60 per band, checks every
// preset for stability, and saves a PNG snapshot of the editor.
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

static void setP (SanctumAudioProcessor& p, const char* id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

static std::vector<float> render (SanctumAudioProcessor& proc, double fs, double seconds, juce::AudioBuffer<float>* keep = nullptr,
                                  bool noiseBurst = false)
{
    const int block = 512;
    const int total = (int) (fs * seconds);
    proc.prepareToPlay (fs, block);
    juce::AudioBuffer<float> buf (2, block), all (2, total);
    juce::MidiBuffer midi;
    juce::Random rng (1);
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = std::min (block, total - pos);
        juce::AudioBuffer<float> b (buf.getArrayOfWritePointers(), 2, n);
        b.clear();
        if (! noiseBurst && pos == 0) { b.setSample (0, 0, 1.0f); b.setSample (1, 0, 1.0f); }
        if (noiseBurst && pos < (int) (fs * 0.5))
            for (int i = 0; i < n; ++i) { b.setSample (0, i, rng.nextFloat() * 2 - 1); b.setSample (1, i, rng.nextFloat() * 2 - 1); }
        proc.processBlock (b, midi);
        for (int c = 0; c < 2; ++c) all.copyFrom (c, pos, b, c, 0, n);
    }
    std::vector<float> mono ((size_t) total);
    for (int i = 0; i < total; ++i) mono[(size_t) i] = 0.5f * (all.getSample (0, i) + all.getSample (1, i));
    if (keep) *keep = all;
    return mono;
}

// Schroeder backward integration, T20 (-5..-25 dB) extrapolated to 60 dB
static double rt60 (const std::vector<float>& x, double fs)
{
    std::vector<double> edc (x.size());
    double acc = 0;
    for (size_t i = x.size(); i-- > 0;) { acc += (double) x[i] * x[i]; edc[i] = acc; }
    const double e0 = edc[0];
    double t5 = -1, t25 = -1;
    for (size_t i = 0; i < edc.size(); ++i)
    {
        const double db = 10 * std::log10 (edc[i] / e0 + 1e-30);
        if (t5 < 0 && db <= -5) t5 = (double) i / fs;
        if (t25 < 0 && db <= -25) { t25 = (double) i / fs; break; }
    }
    return t25 > 0 ? 3.0 * (t25 - t5) : -1;
}

static std::vector<float> bandpass (const std::vector<float>& x, double fs, double fc)
{
    auto c = juce::dsp::IIR::Coefficients<float>::makeBandPass (fs, fc, 1.4);
    juce::dsp::IIR::Filter<float> f1 (c), f2 (c);
    std::vector<float> y (x.size());
    for (size_t i = 0; i < x.size(); ++i) y[i] = f2.processSample (f1.processSample (x[i]));
    return y;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    const double fs = 48000.0;
    int failures = 0;

    // ---- 1. RT60 accuracy: late tail only, three decay settings -----------------
    std::printf ("== RT60 accuracy (late reverb only, flat damping) ==\n");
    for (float target : { 1.5f, 4.0f, 8.0f })
    {
        SanctumAudioProcessor proc;
        proc.setCurrentProgram (0);
        setP (proc, ParamIDs::mix, 100); setP (proc, ParamIDs::early, -60);
        setP (proc, ParamIDs::lowRatio, 1.0f); setP (proc, ParamIDs::highRatio, 1.0f);
        setP (proc, ParamIDs::loCut, 20); setP (proc, ParamIDs::hiCut, 20000);
        setP (proc, ParamIDs::decay, target);
        auto ir = render (proc, fs, target * 1.6 + 1.0);
        const double m = rt60 (ir, fs);
        std::printf ("  set %.1fs -> measured %.2fs\n", target, m);
        if (std::abs (m - target) / target > 0.15) { std::printf ("  ** FAIL\n"); ++failures; }
    }

    // ---- 2. frequency-dependent decay in the cathedral preset -----------------------
    std::printf ("== Gothic Cathedral preset: RT60 per band ==\n");
    {
        SanctumAudioProcessor proc;
        proc.setCurrentProgram (0);
        setP (proc, ParamIDs::mix, 100);
        juce::AudioBuffer<float> st;
        auto ir = render (proc, fs, 12.0, &st);
        for (double fc : { 125.0, 500.0, 1000.0, 4000.0, 8000.0 })
            std::printf ("  %5.0f Hz : %.2fs\n", fc, rt60 (bandpass (ir, fs, fc), fs));
        std::printf ("  broadband: %.2fs\n", rt60 (ir, fs));

        // L/R correlation of the tail (decorrelation -> width)
        double lr = 0, ll = 0, rr = 0;
        for (int i = (int) (0.2 * fs); i < (int) (2.0 * fs); ++i)
        {
            const double l = st.getSample (0, i), r = st.getSample (1, i);
            lr += l * r; ll += l * l; rr += r * r;
        }
        std::printf ("  L/R tail correlation: %.3f\n", lr / std::sqrt (ll * rr));

        juce::WavAudioFormat wav;
        auto f = outDir.getChildFile ("ir_gothic_cathedral.wav");
        f.deleteFile();
        if (auto os = std::unique_ptr<juce::OutputStream> (f.createOutputStream().release()))
        {
           #if JUCE_MAJOR_VERSION >= 8
            auto opts = juce::AudioFormatWriterOptions().withSampleRate (fs).withNumChannels (2).withBitsPerSample (24);
            if (auto w = wav.createWriterFor (os, opts))
                w->writeFromAudioSampleBuffer (st, 0, st.getNumSamples());
           #else
            if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (os.release(), fs, 2, 24, {}, 0)))
                w->writeFromAudioSampleBuffer (st, 0, st.getNumSamples());
           #endif
        }
    }

    // ---- 3. every preset: stability, finite output, sensible level -----------------
    std::printf ("== Preset stability (0.5 s noise burst, then silence) ==\n");
    for (int i = 0; i < sanctum::kNumPresets; ++i)
    {
        SanctumAudioProcessor proc;
        proc.setCurrentProgram (i);
        const double len = sanctum::kPresets[i].decay * 1.8 + 1.5;
        auto y = render (proc, fs, len, nullptr, true);
        bool finite = true; float peak = 0; double eLate = 0;
        for (size_t k = 0; k < y.size(); ++k)
        {
            if (! std::isfinite (y[k])) finite = false;
            peak = std::max (peak, std::abs (y[k]));
            if (k > y.size() - (size_t) fs / 10) eLate += (double) y[k] * y[k];
        }
        const double lateDb = 10 * std::log10 (eLate / (fs / 10) + 1e-30);
        const bool ok = finite && peak < 4.0f && lateDb < -50;
        std::printf ("  %-28s peak %5.2f  end level %6.1f dB  %s\n", sanctum::kPresets[i].name, peak, lateDb, ok ? "ok" : "** FAIL");
        if (! ok) ++failures;
    }

    // ---- 4. extreme settings ---------------------------------------------------------
    {
        SanctumAudioProcessor proc;
        setP (proc, ParamIDs::mix, 100); setP (proc, ParamIDs::decay, 12); setP (proc, ParamIDs::lowRatio, 2.5f);
        setP (proc, ParamIDs::highRatio, 1.0f); setP (proc, ParamIDs::size, 100); setP (proc, ParamIDs::space, 3);
        setP (proc, ParamIDs::modulation, 100); setP (proc, ParamIDs::reverb, 6); setP (proc, ParamIDs::early, 6);
        auto y = render (proc, 96000.0, 40.0, nullptr, true);
        float peak = 0; bool finite = true;
        for (auto v : y) { finite &= std::isfinite (v); peak = std::max (peak, std::abs (v)); }
        double eLate = 0; for (size_t k = y.size() - 9600; k < y.size(); ++k) eLate += (double) y[k] * y[k];
        std::printf ("== Extreme (30 s RT low band, 96 kHz): peak %.2f, end %.1f dB %s\n", peak,
                     10 * std::log10 (eLate / 9600 + 1e-30), finite ? "" : "** NON-FINITE");
        if (! finite) ++failures;
    }

    // ---- 5. editor snapshot ------------------------------------------------------------
    {
        SanctumAudioProcessor proc;
        proc.setCurrentProgram (0);
        proc.prepareToPlay (fs, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        ed->setSize (SanctumAudioProcessorEditor::designW, SanctumAudioProcessorEditor::designH);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        auto f = outDir.getChildFile ("ui_snapshot.png");
        f.deleteFile();
        juce::FileOutputStream os (f);
        juce::PNGImageFormat().writeImageToStream (img, os);
        std::printf ("== Snapshot written: %s\n", f.getFullPathName().toRawUTF8());
    }

    std::printf ("\n%s (%d failures)\n", failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED", failures);
    return failures == 0 ? 0 : 1;
}
