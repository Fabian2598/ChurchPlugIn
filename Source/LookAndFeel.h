#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace ui
{
namespace col
{
    inline const juce::Colour bgTop      { 0xff2c2f34 };
    inline const juce::Colour bgBottom   { 0xff1d1f22 };
    inline const juce::Colour toolbar    { 0xff151618 };
    inline const juce::Colour section    { 0xff26292d };
    inline const juce::Colour sectionEdge{ 0xff3a3e44 };
    inline const juce::Colour title      { 0xff8f969e };
    inline const juce::Colour text       { 0xffd4d8dd };
    inline const juce::Colour gold       { 0xffe2aa4c };
    inline const juce::Colour goldDim    { 0xff8a6a33 };
    inline const juce::Colour lcdBg      { 0xff0e0f11 };
    inline const juce::Colour lcdText    { 0xfff3c46a };
    inline const juce::Colour display    { 0xff0f1114 };
    inline const juce::Colour grid       { 0xff22262b };
    inline const juce::Colour lowCurve   { 0xff6fa8c9 };
    inline const juce::Colour highCurve  { 0xffece4cf };
    inline const juce::Colour button     { 0xff2b2e33 };
    inline const juce::Colour buttonOn   { 0xff4a3a1e };
}

inline juce::Font uiFont (float size, bool bold = false)
{
   #if JUCE_MAJOR_VERSION >= 8
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
   #else
    return juce::Font (size, bold ? juce::Font::bold : juce::Font::plain);
   #endif
}

//==============================================================================
class SanctumLookAndFeel : public juce::LookAndFeel_V4
{
public:
    SanctumLookAndFeel()
    {
        setColour (juce::Slider::textBoxBackgroundColourId, col::lcdBg);
        setColour (juce::Slider::textBoxTextColourId,       col::lcdText);
        setColour (juce::Slider::textBoxOutlineColourId,    juce::Colour (0xff050506));
        setColour (juce::Slider::textBoxHighlightColourId,  col::goldDim);
        setColour (juce::Label::textColourId,               col::text);
        setColour (juce::Label::textWhenEditingColourId,    col::lcdText);
        setColour (juce::TextEditor::backgroundColourId,    col::lcdBg);
        setColour (juce::TextEditor::textColourId,          col::lcdText);
        setColour (juce::TextEditor::highlightColourId,     col::goldDim);
        setColour (juce::TextEditor::focusedOutlineColourId,col::gold);
        setColour (juce::CaretComponent::caretColourId,     col::gold);
        setColour (juce::ComboBox::backgroundColourId,      col::lcdBg);
        setColour (juce::ComboBox::textColourId,            col::lcdText);
        setColour (juce::ComboBox::outlineColourId,         juce::Colour (0xff3a3e44));
        setColour (juce::ComboBox::arrowColourId,           col::gold);
        setColour (juce::PopupMenu::backgroundColourId,     juce::Colour (0xff1b1d20));
        setColour (juce::PopupMenu::textColourId,           col::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, col::buttonOn);
        setColour (juce::PopupMenu::highlightedTextColourId, col::lcdText);
        setColour (juce::TextButton::buttonColourId,        col::button);
        setColour (juce::TextButton::buttonOnColourId,      col::buttonOn);
        setColour (juce::TextButton::textColourOffId,       col::text);
        setColour (juce::TextButton::textColourOnId,        col::lcdText);
        setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xf01b1d20));
        setColour (juce::TooltipWindow::textColourId,       col::text);
        setColour (juce::TooltipWindow::outlineColourId,    col::goldDim);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
        const float size = std::min (bounds.getWidth(), bounds.getHeight());
        auto r = bounds.withSizeKeepingCentre (size, size);
        const auto c = r.getCentre();
        const float radius = size * 0.5f;
        const float angle = startAngle + pos * (endAngle - startAngle);
        const bool hover = s.isMouseOverOrDragging();

        // scale ticks
        for (int i = 0; i <= 10; ++i)
        {
            const float a = startAngle + (float) i / 10.0f * (endAngle - startAngle);
            const float r1 = radius * 0.93f, r2 = radius * (i % 5 == 0 ? 1.0f : 0.97f);
            g.setColour (juce::Colour (0xff4a4f56));
            g.drawLine (c.x + r1 * std::sin (a), c.y - r1 * std::cos (a),
                        c.x + r2 * std::sin (a), c.y - r2 * std::cos (a), 1.0f);
        }

        // track + value arc
        const float arcR = radius * 0.82f, arcW = std::max (2.5f, radius * 0.09f);
        juce::Path track; track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (juce::Colour (0xff0b0c0e));
        g.strokePath (track, juce::PathStrokeType (arcW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        if (pos > 0.001f)
        {
            juce::Path val; val.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, angle, true);
            g.setColour (hover ? col::gold.brighter (0.15f) : col::gold);
            g.strokePath (val, juce::PathStrokeType (arcW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // knob body (brushed metal cap)
        const float kr = radius * 0.64f;
        auto body = juce::Rectangle<float> (kr * 2.0f, kr * 2.0f).withCentre (c);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (body.translated (0.0f, kr * 0.08f).expanded (kr * 0.05f));
        juce::ColourGradient grad (juce::Colour (0xff6b7078), c.x - kr * 0.6f, c.y - kr * 0.8f,
                                   juce::Colour (0xff22252a), c.x + kr * 0.6f, c.y + kr * 0.9f, false);
        g.setGradientFill (grad);
        g.fillEllipse (body);
        juce::ColourGradient cap (juce::Colour (0xff50555c), c.x, c.y - kr * 0.7f,
                                  juce::Colour (0xff2c2f34), c.x, c.y + kr * 0.7f, false);
        g.setGradientFill (cap);
        g.fillEllipse (body.reduced (kr * 0.12f));
        g.setColour (juce::Colour (0xff0c0d0f));
        g.drawEllipse (body, 1.0f);

        // pointer
        const float p1 = kr * 0.25f, p2 = kr * 0.85f;
        g.setColour (juce::Colour (0xfff4efe3));
        g.drawLine (c.x + p1 * std::sin (angle), c.y - p1 * std::cos (angle),
                    c.x + p2 * std::sin (angle), c.y - p2 * std::cos (angle), std::max (2.0f, kr * 0.09f));
    }

    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        l->setFont (uiFont (12.5f, true));
        l->setJustificationType (juce::Justification::centred);
        l->setColour (juce::Label::backgroundColourId, col::lcdBg);
        l->setColour (juce::Label::outlineColourId, juce::Colour (0xff050506));
        l->setColour (juce::Label::textColourId, col::lcdText);
        return l;
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                               bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        auto base = on ? col::buttonOn : col::button;
        if (over) base = base.brighter (0.12f);
        if (down) base = base.darker (0.2f);
        g.setGradientFill (juce::ColourGradient (base.brighter (0.08f), 0, r.getY(), base.darker (0.15f), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (on ? col::gold.withAlpha (0.8f) : juce::Colour (0xff0d0e10));
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return uiFont (std::min (12.5f, (float) h * 0.55f), true); }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (col::lcdBg);
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (juce::Colour (0xff3a3e44));
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
        juce::Path arrow;
        const float ax = (float) w - 16.0f, ay = (float) h * 0.5f;
        arrow.addTriangle (ax - 4.5f, ay - 2.5f, ax + 4.5f, ay - 2.5f, ax, ay + 3.0f);
        g.setColour (col::gold);
        g.fillPath (arrow);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return uiFont (14.0f, true); }
    juce::Font getPopupMenuFont() override { return uiFont (14.0f); }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (8, 1, box.getWidth() - 30, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
        label.setJustificationType (juce::Justification::centred);
    }
};

} // namespace ui
