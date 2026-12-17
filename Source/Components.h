#pragma once

#include "LookAndFeel.h"
#include "PluginProcessor.h"
#include <tuple>

namespace ui
{

inline float niceCeil (float v)
{
    static constexpr float steps[] = { 0.5f, 1, 2, 3, 4, 5, 6, 8, 10, 12, 15, 20, 25, 30 };
    for (auto s : steps) if (v <= s) return s;
    return 30.0f;
}

inline juce::String hzText (float f)
{
    if (f >= 1000.0f)
    {
        const float k = f / 1000.0f;
        return (std::abs (k - std::round (k)) < 0.05f ? juce::String (juce::roundToInt (k)) : juce::String (k, 1)) + "k";
    }
    return juce::String (juce::roundToInt (f));
}

//==============================================================================
//  Interactive reverb display: energy/time envelope (left) and decay-vs-frequency (right).
//  Every handle can be dragged, just like the graph in a classic studio reverb.
//==============================================================================
class ReverbDisplay : public juce::Component, private juce::Timer
{
public:
    explicit ReverbDisplay (SanctumAudioProcessor& p) : proc (p)
    {
        startTimerHz (30);
        setMouseCursor (juce::MouseCursor::NormalCursor);
    }

    void resized() override
    {
        auto r = getLocalBounds().toFloat();
        timeArea = r.removeFromLeft (r.getWidth() * 0.585f);
        r.removeFromLeft (8.0f);
        freqArea = r;
        timePlot = timeArea.withTrimmedLeft (34).withTrimmedRight (12).withTrimmedTop (26).withTrimmedBottom (20);
        freqPlot = freqArea.withTrimmedLeft (34).withTrimmedRight (12).withTrimmedTop (26).withTrimmedBottom (20);
    }

    void paint (juce::Graphics& g) override
    {
        const auto p = proc.getCurrentParams();
        if (drag == Target::None) updateScales (p);
        paintPanel (g, timeArea, "REVERB ENVELOPE");
        paintPanel (g, freqArea, "DECAY TIME / FREQUENCY");
        paintTime (g, p);
        paintFreq (g, p);
    }

    //==========================================================================
    void mouseMove (const juce::MouseEvent& e) override
    {
        auto t = findTarget (e.position);
        if (t != hover) { hover = t; repaint(); }
        setMouseCursor (t == Target::None ? juce::MouseCursor::NormalCursor
                        : (t == Target::LowNode || t == Target::HighNode) ? juce::MouseCursor::DraggingHandCursor
                        : (t == Target::DecayLevel) ? juce::MouseCursor::UpDownResizeCursor
                                                    : juce::MouseCursor::LeftRightResizeCursor);
    }

    void mouseExit (const juce::MouseEvent&) override { if (hover != Target::None) { hover = Target::None; repaint(); } }

    void mouseDown (const juce::MouseEvent& e) override
    {
        drag = findTarget (e.position);
        if (drag == Target::None) return;
        dragStartParams = proc.getCurrentParams();
        proc.undoManager.beginNewTransaction();
        for (auto* id : idsFor (drag))
            if (auto* prm = proc.apvts.getParameter (id)) prm->beginChangeGesture();
        mouseDrag (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (drag == Target::None) return;
        const auto pos = e.position;
        const auto& s = dragStartParams;
        switch (drag)
        {
            case Target::PreDelay:
                set (ParamIDs::preDelay, juce::jlimit (0.0f, 250.0f, tFromX (pos.x) * 1000.0f));
                break;
            case Target::Decay:
            {
                const float t0 = tailStart (s);
                set (ParamIDs::decay, juce::jlimit (0.4f, 12.0f, 2.0f * (tFromX (pos.x) - t0)));
                break;
            }
            case Target::DecayLevel:
                set (ParamIDs::decay, juce::jlimit (0.4f, 12.0f, rtFromY (pos.y)));
                break;
            case Target::LowNode:
                set (ParamIDs::lowFreq,  juce::jlimit (50.0f, 1000.0f, fFromX (pos.x)));
                set (ParamIDs::lowRatio, juce::jlimit (0.5f, 2.5f, rtFromY (pos.y) / s.decay));
                break;
            case Target::HighNode:
                set (ParamIDs::highFreq,  juce::jlimit (1000.0f, 16000.0f, fFromX (pos.x)));
                set (ParamIDs::highRatio, juce::jlimit (0.1f, 1.0f, rtFromY (pos.y) / s.decay));
                break;
            case Target::LoCut: set (ParamIDs::loCut, juce::jlimit (20.0f, 1000.0f, fFromX (pos.x))); break;
            case Target::HiCut: set (ParamIDs::hiCut, juce::jlimit (1000.0f, 20000.0f, fFromX (pos.x))); break;
            case Target::None: break;
        }
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (drag == Target::None) return;
        for (auto* id : idsFor (drag))
            if (auto* prm = proc.apvts.getParameter (id)) prm->endChangeGesture();
        drag = Target::None;
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        auto t = findTarget (e.position);
        proc.undoManager.beginNewTransaction();
        for (auto* id : idsFor (t))
            if (auto* prm = proc.apvts.getParameter (id))
                prm->setValueNotifyingHost (prm->getDefaultValue());
    }

private:
    enum class Target { None, PreDelay, Decay, DecayLevel, LowNode, HighNode, LoCut, HiCut };

    static std::vector<const char*> idsFor (Target t)
    {
        switch (t)
        {
            case Target::PreDelay:   return { ParamIDs::preDelay };
            case Target::Decay:      return { ParamIDs::decay };
            case Target::DecayLevel: return { ParamIDs::decay };
            case Target::LowNode:    return { ParamIDs::lowFreq, ParamIDs::lowRatio };
            case Target::HighNode:   return { ParamIDs::highFreq, ParamIDs::highRatio };
            case Target::LoCut:      return { ParamIDs::loCut };
            case Target::HiCut:      return { ParamIDs::hiCut };
            case Target::None:       break;
        }
        return {};
    }

    void set (const char* id, float v)
    {
        if (auto* prm = proc.apvts.getParameter (id))
            prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    }

    void timerCallback() override
    {
        const auto p = proc.getCurrentParams();
        const float sig = p.preDelayMs + p.size * 7 + p.decay * 13 + p.diffusion * 17 + p.lowFreq * 0.1f + p.lowRatio * 23
                        + p.highFreq * 0.01f + p.highRatio * 29 + p.loCut * 0.3f + p.hiCut * 0.003f + p.earlyDb * 31
                        + p.reverbDb * 37 + p.width * 41 + (float) p.space * 43;
        if (sig != lastSig) { lastSig = sig; repaint(); }
    }

    // ---------- axes ------------------------------------------------------------
    static float tailStart (const sanctum::ReverbParams& p)
    {
        return p.preDelayMs * 0.001f + 0.008f * sanctum::spaceScale (p.space) * sanctum::sizeToScale (p.size);
    }

    void updateScales (const sanctum::ReverbParams& p)
    {
        const float longest = p.decay * std::max (1.0f, p.lowRatio);
        tMax  = niceCeil (p.preDelayMs * 0.001f + longest * 0.85f + 0.05f);
        rtMax = niceCeil (longest * 1.2f);
    }

    static constexpr float dbTop = 6.0f, dbBottom = -72.0f;
    float xFromT (float t) const  { return timePlot.getX() + t / tMax * timePlot.getWidth(); }
    float tFromX (float x) const  { return (x - timePlot.getX()) / timePlot.getWidth() * tMax; }
    float yFromDb (float db) const { return timePlot.getY() + (dbTop - db) / (dbTop - dbBottom) * timePlot.getHeight(); }

    float xFromF (float f) const  { return freqPlot.getX() + std::log (f / 20.0f) / std::log (1000.0f) * freqPlot.getWidth(); }
    float fFromX (float x) const  { return 20.0f * std::pow (1000.0f, (x - freqPlot.getX()) / freqPlot.getWidth()); }
    float yFromRt (float rt) const { return freqPlot.getBottom() - rt / rtMax * freqPlot.getHeight(); }
    float rtFromY (float y) const  { return (freqPlot.getBottom() - y) / freqPlot.getHeight() * rtMax; }

    static float tailDb (float t, float t0, float rt, float level, float attack)
    {
        if (t < t0) return -200.0f;
        const float u = t - t0;
        const float build = 1.0f - std::exp (-u / attack);
        return level + 20.0f * std::log10 (std::max (build, 1.0e-5f)) - 60.0f * u / rt;
    }

    static float rtAtFreq (const sanctum::ReverbParams& p, float f)
    {
        // analytical response of the per-line decay filters (low shelf * high shelf * mid gain)
        const float scale = sanctum::spaceScale (p.space) * sanctum::sizeToScale (p.size);
        const float d = 0.060f * scale; // mean loop delay (s)
        const float gM = std::pow (10.0f, -3.0f * d / p.decay);
        const float GL = std::pow (10.0f, -3.0f * d / (p.decay * p.lowRatio)) / gM;
        const float GH = std::pow (10.0f, -3.0f * d / std::max (0.05f, p.decay * p.highRatio)) / gM;
        const float w = f, wl = p.lowFreq, wh = p.highFreq;
        const float ls = std::sqrt ((w * w + GL * GL * wl * wl) / (w * w + wl * wl));
        const float hs = std::sqrt ((GH * GH * w * w + wh * wh) / (w * w + wh * wh));
        const float mag = gM * ls * hs;
        return -3.0f * d / std::log10 (std::max (1.0e-6f, std::min (0.999999f, mag)));
    }

    juce::Point<float> lowNodePos (const sanctum::ReverbParams& p) const  { return { xFromF (p.lowFreq),  yFromRt (p.decay * p.lowRatio) }; }
    juce::Point<float> highNodePos (const sanctum::ReverbParams& p) const { return { xFromF (p.highFreq), yFromRt (p.decay * p.highRatio) }; }
    juce::Point<float> decayHandlePos (const sanctum::ReverbParams& p) const
    {
        const float t0 = tailStart (p);
        const float t = t0 + p.decay * 0.5f;
        return { xFromT (t), yFromDb (juce::jmax (dbBottom + 4.0f, tailDb (t, t0, p.decay, levelOf (p), attackOf (p)))) };
    }
    static float levelOf (const sanctum::ReverbParams& p)  { return p.reverbDb - 3.0f; }
    static float attackOf (const sanctum::ReverbParams& p)
    {
        return 0.015f + 0.05f * sanctum::spaceScale (p.space) * sanctum::sizeToScale (p.size) * (0.4f + p.diffusion);
    }

    Target findTarget (juce::Point<float> pt) const
    {
        const auto p = proc.getCurrentParams();
        auto near = [pt] (juce::Point<float> q, float r = 11.0f) { return pt.getDistanceFrom (q) <= r; };
        if (freqPlot.expanded (8).contains (pt))
        {
            if (near (lowNodePos (p)))  return Target::LowNode;
            if (near (highNodePos (p))) return Target::HighNode;
            if (pt.y > freqPlot.getBottom() - 16)
            {
                if (std::abs (pt.x - xFromF (p.loCut)) < 9) return Target::LoCut;
                if (std::abs (pt.x - xFromF (p.hiCut)) < 9) return Target::HiCut;
            }
            if (std::abs (pt.y - yFromRt (rtAtFreq (p, fFromX (pt.x)))) < 8) return Target::DecayLevel;
        }
        if (timePlot.expanded (8).contains (pt))
        {
            if (near (decayHandlePos (p))) return Target::Decay;
            if (pt.y < timePlot.getY() + 18 && std::abs (pt.x - xFromT (p.preDelayMs * 0.001f)) < 9) return Target::PreDelay;
        }
        return Target::None;
    }

    // ---------- painting -------------------------------------------------------
    void paintPanel (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title)
    {
        g.setColour (col::display);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (juce::Colour (0xff050607));
        g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
        g.setColour (col::title);
        g.setFont (uiFont (11.0f, true));
        g.drawText (title, r.reduced (10, 6).removeFromTop (14), juce::Justification::topLeft);
    }

    void drawHandle (juce::Graphics& g, juce::Point<float> c, juce::Colour colour, bool active, const juce::String& label = {})
    {
        const float rad = active ? 7.0f : 5.5f;
        g.setColour (colour.withAlpha (0.25f));
        g.fillEllipse (juce::Rectangle<float> (rad * 3.2f, rad * 3.2f).withCentre (c));
        g.setColour (col::display);
        g.fillEllipse (juce::Rectangle<float> (rad * 2, rad * 2).withCentre (c));
        g.setColour (colour);
        g.drawEllipse (juce::Rectangle<float> (rad * 2, rad * 2).withCentre (c), 2.0f);
        if (label.isNotEmpty())
        {
            g.setFont (uiFont (10.0f, true));
            g.drawText (label, juce::Rectangle<float> (40, 12).withCentre (c.translated (0, -15)), juce::Justification::centred);
        }
    }

    void paintTime (juce::Graphics& g, const sanctum::ReverbParams& p)
    {
        auto r = timePlot;
        g.setFont (uiFont (10.0f));
        // grid
        const float step = tMax <= 1 ? 0.1f : tMax <= 3 ? 0.5f : tMax <= 6 ? 1.0f : tMax <= 12 ? 2.0f : 5.0f;
        for (float t = 0.0f; t <= tMax + 1e-4f; t += step)
        {
            const float x = xFromT (t);
            g.setColour (col::grid);
            g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
            g.setColour (col::title.withAlpha (0.8f));
            g.drawText (juce::String (t, step < 1.0f ? 1 : 0) + "s", juce::Rectangle<float> (40, 14).withCentre ({ x, r.getBottom() + 10 }),
                        juce::Justification::centred);
        }
        for (float db = 0.0f; db >= -72.0f; db -= 12.0f)
        {
            const float y = yFromDb (db);
            g.setColour (col::grid);
            g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
            g.setColour (col::title.withAlpha (0.8f));
            g.drawText (juce::String ((int) db), juce::Rectangle<float> (r.getX() - 32, y - 7, 28, 14), juce::Justification::centredRight);
        }

        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (r.toNearestInt());

        // direct sound
        g.setColour (col::title.withAlpha (0.6f));
        g.drawLine (xFromT (0.0f) + 1.0f, r.getBottom(), xFromT (0.0f) + 1.0f, yFromDb (0.0f), 2.0f);

        const float t0 = tailStart (p), level = levelOf (p), att = attackOf (p);
        auto tailPath = [&] (float rt, bool closed)
        {
            juce::Path path;
            const float tEnd = tMax;
            bool started = false;
            const int nPts = 240;
            for (int i = 0; i <= nPts; ++i)
            {
                const float t = t0 + (tEnd - t0) * (float) i / (float) nPts;
                const float y = yFromDb (juce::jmax (dbBottom - 2.0f, tailDb (t, t0, rt, level, att)));
                if (! started) { if (closed) { path.startNewSubPath (xFromT (t0), r.getBottom()); path.lineTo (xFromT (t), y); }
                                 else path.startNewSubPath (xFromT (t), y);
                                 started = true; }
                else path.lineTo (xFromT (t), y);
            }
            if (closed) { path.lineTo (xFromT (tEnd), r.getBottom()); path.closeSubPath(); }
            return path;
        };

        if (p.reverbDb > -59.5f)
        {
            auto fill = tailPath (p.decay, true);
            g.setGradientFill (juce::ColourGradient (col::gold.withAlpha (0.45f), 0, yFromDb (level),
                                                     col::gold.withAlpha (0.03f), 0, r.getBottom(), false));
            g.fillPath (fill);

            g.setColour (col::lowCurve.withAlpha (0.85f));
            juce::Path low = tailPath (p.decay * p.lowRatio, false), dashed;
            const float dashes[] = { 5.0f, 4.0f };
            juce::PathStrokeType (1.4f).createDashedStroke (dashed, low, dashes, 2);
            g.fillPath (dashed);

            g.setColour (col::highCurve.withAlpha (0.65f));
            g.strokePath (tailPath (p.decay * p.highRatio, false), juce::PathStrokeType (1.2f));

            g.setColour (col::gold);
            g.strokePath (tailPath (p.decay, false), juce::PathStrokeType (2.0f));
        }

        // early reflections
        if (p.earlyDb > -59.5f)
        {
            if (tapSpace != p.space || std::abs (tapSize - p.size) > 1e-4f)
            {
                taps = sanctum::computeEarlyTaps (p.space, p.size);
                tapSpace = p.space; tapSize = p.size;
            }
            for (auto& t : taps)
            {
                const float x = xFromT (p.preDelayMs * 0.001f + t.delayMs * 0.001f);
                const float db = 20.0f * std::log10 (std::max (1e-5f, t.gain * 1.6f)) + p.earlyDb;
                g.setColour (col::highCurve.withAlpha (0.85f));
                g.drawLine (x, r.getBottom(), x, yFromDb (juce::jmax (dbBottom, db)), 1.3f);
            }
        }

        // pre-delay marker
        {
            const float x = xFromT (p.preDelayMs * 0.001f);
            const bool act = hover == Target::PreDelay || drag == Target::PreDelay;
            g.setColour (col::gold.withAlpha (act ? 0.9f : 0.45f));
            juce::Path line; line.startNewSubPath (x, r.getY()); line.lineTo (x, r.getBottom());
            juce::Path dl; const float dashes[] = { 3.0f, 3.0f };
            juce::PathStrokeType (1.0f).createDashedStroke (dl, line, dashes, 2);
            g.fillPath (dl);
            juce::Path tri; tri.addTriangle (x - 6, r.getY(), x + 6, r.getY(), x, r.getY() + 9);
            g.setColour (act ? col::gold.brighter (0.2f) : col::gold);
            g.fillPath (tri);
            g.setFont (uiFont (10.0f, true));
            g.drawText ("PRE " + juce::String (juce::roundToInt (p.preDelayMs)) + " ms",
                        juce::Rectangle<float> (x + 8, r.getY() + 1, 90, 12), juce::Justification::left);
        }

        if (p.reverbDb > -59.5f)
            drawHandle (g, decayHandlePos (p), col::gold, hover == Target::Decay || drag == Target::Decay,
                        juce::String (p.decay, 2) + "s");

        // legend
        g.setFont (uiFont (10.0f, true));
        auto lg = juce::Rectangle<float> (r.getRight() - 150, r.getY() + 4, 146, 12);
        g.setColour (col::lowCurve);  g.drawText ("LOW",  lg.removeFromLeft (40), juce::Justification::right);
        g.setColour (col::gold);      g.drawText ("MID",  lg.removeFromLeft (40), juce::Justification::right);
        g.setColour (col::highCurve); g.drawText ("HIGH", lg.removeFromLeft (44), juce::Justification::right);
    }

    void paintFreq (juce::Graphics& g, const sanctum::ReverbParams& p)
    {
        auto r = freqPlot;
        g.setFont (uiFont (10.0f));
        for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
        {
            const float x = xFromF (f);
            g.setColour (col::grid);
            g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
            g.setColour (col::title.withAlpha (0.8f));
            g.drawText (hzText (f), juce::Rectangle<float> (36, 14).withCentre ({ x, r.getBottom() + 10 }), juce::Justification::centred);
        }
        const float ystep = rtMax <= 3 ? 0.5f : rtMax <= 6 ? 1.0f : rtMax <= 12 ? 2.0f : 5.0f;
        for (float s = 0.0f; s <= rtMax + 1e-4f; s += ystep)
        {
            const float y = yFromRt (s);
            g.setColour (col::grid);
            g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
            g.setColour (col::title.withAlpha (0.8f));
            g.drawText (juce::String (s, ystep < 1.0f ? 1 : 0) + "s", juce::Rectangle<float> (r.getX() - 32, y - 7, 28, 14),
                        juce::Justification::centredRight);
        }

        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (r.expanded (0, 2).toNearestInt());

        // wet EQ cut regions
        {
            const float xl = xFromF (p.loCut), xh = xFromF (p.hiCut);
            g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.55f), r.getX(), 0,
                                                     juce::Colours::black.withAlpha (0.0f), xl, 0, false));
            g.fillRect (juce::Rectangle<float> (r.getX(), r.getY(), xl - r.getX(), r.getHeight()));
            g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.0f), xh, 0,
                                                     juce::Colours::black.withAlpha (0.55f), r.getRight(), 0, false));
            g.fillRect (juce::Rectangle<float> (xh, r.getY(), r.getRight() - xh, r.getHeight()));

            for (auto [x, t] : { std::pair<float, Target> { xl, Target::LoCut }, { xh, Target::HiCut } })
            {
                const bool act = hover == t || drag == t;
                g.setColour (col::lowCurve.withAlpha (act ? 1.0f : 0.6f));
                g.drawVerticalLine ((int) x, r.getY() + 14, r.getBottom());
                juce::Path tri; tri.addTriangle (x - 6, r.getBottom(), x + 6, r.getBottom(), x, r.getBottom() - 9);
                g.fillPath (tri);
            }
            g.setFont (uiFont (9.5f, true));
            g.setColour (col::lowCurve.withAlpha (0.9f));
            g.drawText ("LO CUT", juce::Rectangle<float> (xl + 4, r.getBottom() - 24, 50, 11), juce::Justification::left);
            g.drawText ("HI CUT", juce::Rectangle<float> (xh - 54, r.getBottom() - 24, 50, 11), juce::Justification::right);
        }

        // reference line at mid decay
        {
            g.setColour (col::gold.withAlpha (0.25f));
            const float y = yFromRt (p.decay);
            juce::Path line; line.startNewSubPath (r.getX(), y); line.lineTo (r.getRight(), y);
            juce::Path dl; const float dashes[] = { 2.0f, 4.0f };
            juce::PathStrokeType (1.0f).createDashedStroke (dl, line, dashes, 2);
            g.fillPath (dl);
        }

        // RT(f) curve
        juce::Path curve, fill;
        const int nPts = 160;
        for (int i = 0; i <= nPts; ++i)
        {
            const float x = r.getX() + r.getWidth() * (float) i / (float) nPts;
            const float y = yFromRt (rtAtFreq (p, fFromX (x)));
            if (i == 0) { curve.startNewSubPath (x, y); fill.startNewSubPath (x, r.getBottom()); }
            else curve.lineTo (x, y);
            fill.lineTo (x, y);
        }
        fill.lineTo (r.getRight(), r.getBottom()); fill.closeSubPath();
        g.setGradientFill (juce::ColourGradient (col::gold.withAlpha (0.35f), 0, yFromRt (rtMax * 0.8f),
                                                 col::gold.withAlpha (0.03f), 0, r.getBottom(), false));
        g.fillPath (fill);
        const bool decAct = hover == Target::DecayLevel || drag == Target::DecayLevel;
        g.setColour (decAct ? col::gold.brighter (0.3f) : col::gold);
        g.strokePath (curve, juce::PathStrokeType (decAct ? 2.6f : 2.0f));

        // shelf plateaus: dashed guides from each node towards its side of the spectrum
        for (auto [pt, left, c] : { std::tuple<juce::Point<float>, bool, juce::Colour> { lowNodePos (p), true, col::lowCurve },
                                     { highNodePos (p), false, col::highCurve } })
        {
            juce::Path guide; guide.startNewSubPath (pt.x, pt.y); guide.lineTo (left ? r.getX() : r.getRight(), pt.y);
            juce::Path dl; const float dashes[] = { 3.0f, 3.0f };
            juce::PathStrokeType (1.0f).createDashedStroke (dl, guide, dashes, 2);
            g.setColour (c.withAlpha (0.45f));
            g.fillPath (dl);
        }

        drawHandle (g, lowNodePos (p),  col::lowCurve,  hover == Target::LowNode  || drag == Target::LowNode,  "LOW");
        drawHandle (g, highNodePos (p), col::highCurve, hover == Target::HighNode || drag == Target::HighNode, "HIGH");
    }

    SanctumAudioProcessor& proc;
    juce::Rectangle<float> timeArea, freqArea, timePlot, freqPlot;
    float tMax = 6.0f, rtMax = 8.0f, lastSig = 0.0f;
    Target hover = Target::None, drag = Target::None;
    sanctum::ReverbParams dragStartParams;
    std::vector<sanctum::ERTap> taps;
    int tapSpace = -1; float tapSize = -1.0f;
};

//==============================================================================
//  Segmented peak meters (IN L/R, OUT L/R) with peak hold and clip LEDs
//==============================================================================
class LevelMeters : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit LevelMeters (SanctumAudioProcessor& p) : proc (p) { startTimerHz (30); }

    void mouseDown (const juce::MouseEvent&) override { for (auto& c : clip) c = false; for (auto& h : hold) h = -100.0f; }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (col::display);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (juce::Colour (0xff050607));
        g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);

        auto inner = r.reduced (8.0f, 6.0f);
        auto header = inner.removeFromTop (14);
        auto footer = inner.removeFromBottom (16);
        inner.removeFromTop (8);  // clip LEDs
        auto scale = inner.removeFromLeft (20);
        const float barW = (inner.getWidth() - 10.0f) / 4.0f;

        g.setFont (uiFont (10.0f, true));
        g.setColour (col::title);
        g.drawText ("IN",  header.withTrimmedLeft (20).removeFromLeft (barW * 2), juce::Justification::centred);
        g.drawText ("OUT", header.withTrimmedLeft (20 + barW * 2 + 10), juce::Justification::centred);

        auto yOf = [&] (float db) { return inner.getY() + (6.0f - juce::jlimit (-60.0f, 6.0f, db)) / 66.0f * inner.getHeight(); };
        g.setFont (uiFont (9.0f));
        for (float db : { 6.0f, 0.0f, -6.0f, -12.0f, -24.0f, -36.0f, -48.0f, -60.0f })
        {
            g.setColour (col::title.withAlpha (0.75f));
            g.drawText (juce::String ((int) db), juce::Rectangle<float> (scale.getX() - 4, yOf (db) - 6, 20, 12), juce::Justification::centredRight);
        }

        for (int i = 0; i < 4; ++i)
        {
            const float x = inner.getX() + (float) i * barW + (i >= 2 ? 10.0f : 0.0f);
            auto bar = juce::Rectangle<float> (x + 2, inner.getY(), barW - 4, inner.getHeight());
            g.setColour (juce::Colour (0xff07080a));
            g.fillRect (bar);

            const float top = yOf (level[i]);
            juce::ColourGradient grad (juce::Colour (0xffd8453a), 0, yOf (6.0f), juce::Colour (0xff3d9a57), 0, yOf (-60.0f), false);
            grad.addColour ((6.0 - 0.0) / 66.0, juce::Colour (0xffe0b84a));
            grad.addColour ((6.0 + 12.0) / 66.0, juce::Colour (0xff6cc070));
            g.setGradientFill (grad);
            g.fillRect (bar.withTop (top));

            // segment gaps
            g.setColour (juce::Colour (0xff07080a));
            for (float y = bar.getY(); y < bar.getBottom(); y += 3.0f)
                g.drawHorizontalLine ((int) y, bar.getX(), bar.getRight());

            if (hold[i] > -59.0f)
            {
                g.setColour (col::highCurve);
                g.fillRect (bar.getX(), yOf (hold[i]) - 1.0f, bar.getWidth(), 2.0f);
            }
            // clip LED
            g.setColour (clip[i] ? juce::Colour (0xffff4a3a) : juce::Colour (0xff3a1a18));
            g.fillRoundedRectangle (bar.getX(), inner.getY() - 7, bar.getWidth(), 4, 1.5f);
        }

        // peak readouts
        g.setFont (uiFont (10.0f, true));
        for (int pair = 0; pair < 2; ++pair)
        {
            const float pk = juce::jmax (hold[pair * 2], hold[pair * 2 + 1]);
            const float x = inner.getX() + (float) pair * (barW * 2 + 10.0f);
            auto box = juce::Rectangle<float> (x + 1, footer.getY() + 2, barW * 2 - 2, 14);
            g.setColour (col::lcdBg); g.fillRoundedRectangle (box, 2.0f);
            g.setColour (pk > 0.0f ? juce::Colour (0xffff6a5a) : col::lcdText);
            g.drawText (pk <= -59.0f ? juce::String ("-inf") : juce::String (pk, 1), box, juce::Justification::centred);
        }
    }

private:
    void timerCallback() override
    {
        float vals[4] = { proc.inPeak[0].exchange (0.0f), proc.inPeak[1].exchange (0.0f),
                          proc.outPeak[0].exchange (0.0f), proc.outPeak[1].exchange (0.0f) };
        const double now = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 4; ++i)
        {
            const float db = juce::Decibels::gainToDecibels (vals[i], -100.0f);
            level[i] = db > level[i] ? db : std::max (db, level[i] - 1.4f);
            if (db >= hold[i]) { hold[i] = db; holdTime[i] = now; }
            else if (now - holdTime[i] > 1500.0) hold[i] = std::max (level[i], hold[i] - 1.0f);
            if (vals[i] > 1.0f) clip[i] = true;
        }
        repaint();
    }

    SanctumAudioProcessor& proc;
    float level[4] { -100, -100, -100, -100 }, hold[4] { -100, -100, -100, -100 };
    double holdTime[4] {};
    bool clip[4] {};
};

} // namespace ui
