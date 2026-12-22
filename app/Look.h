#pragma once
#include "Common.h"

// The app's own look: thin lines, one typeface, colour only where it means something.
class AuspexLook : public juce::LookAndFeel_V4
{
public:
    AuspexLook()
    {
        setDefaultSansSerifTypefaceName ("Avenir Next");
        setColour (juce::ResizableWindow::backgroundColourId, look::background);
        setColour (juce::PopupMenu::backgroundColourId, look::raised);
        setColour (juce::PopupMenu::textColourId, look::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, look::line);
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour (juce::Label::textColourId, look::text);
        setColour (juce::ComboBox::textColourId, look::text);
        setColour (juce::TextButton::buttonOnColourId, look::species[1]);
        setColour (juce::Slider::textBoxTextColourId, look::text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::TextEditor::backgroundColourId, look::background);
        setColour (juce::TextEditor::focusedOutlineColourId, look::dim);
        setColour (juce::TextEditor::highlightColourId, look::line);
        setColour (juce::CaretComponent::caretColourId, look::text);
        setColour (juce::TooltipWindow::textColourId, look::text);
    }

    static juce::Font font (float height, bool strong = false)
    {
        return juce::Font (juce::FontOptions ("Avenir Next", strong ? "Demi Bold" : "Medium", height));
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float at, float from, float to, juce::Slider& s) override
    {
        const auto area = juce::Rectangle<int> (x, y, w, h).toFloat();
        const float radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 4.0f;
        if (radius < 6) return;
        const auto c = area.getCentre();
        const auto colour = s.findColour (juce::Slider::rotarySliderFillColourId);
        const float angle = from + at * (to - from);
        const bool lit = s.isMouseOverOrDragging();
        const auto arc = [&] (float a, float b, juce::Colour col, float width)
        {
            juce::Path p;
            p.addCentredArc (c.x, c.y, radius, radius, 0, a, b, true);
            g.setColour (col);
            g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };
        arc (from, to, look::line, 2.0f);
        if (at > 0.001f) arc (from, angle, colour.withMultipliedAlpha (lit ? 1.0f : 0.85f), 3.0f);

        const float inner = radius - 7.0f;
        g.setGradientFill ({ look::raised.brighter (lit ? 0.18f : 0.08f), c.x, c.y - inner, look::panel, c.x, c.y + inner, false });
        g.fillEllipse (juce::Rectangle<float> (inner * 2, inner * 2).withCentre (c));
        g.setColour (at > 0.001f || lit ? look::text : look::dim);
        g.drawLine ({ c.getPointOnCircumference (inner * 0.45f, angle), c.getPointOnCircumference (inner - 2.0f, angle) }, 2.0f);
    }

    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        l->setFont (font (13.0f));
        return l;
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const float round = r.getHeight() * 0.5f;
        if (b.getToggleState())
        {
            g.setColour (b.findColour (juce::TextButton::buttonOnColourId).withMultipliedBrightness (down ? 0.8f : over ? 1.1f : 1.0f));
            g.fillRoundedRectangle (r, round);
            return;
        }
        g.setColour (down ? look::line : over ? look::raised : look::panel);
        g.fillRoundedRectangle (r, round);
        g.setColour (look::line);
        g.drawRoundedRectangle (r, round, 1.0f);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        g.setFont (font (14.0f, b.getToggleState()));
        g.setColour (b.getToggleState() ? look::background : look::text);
        g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
    {
        const auto r = b.getLocalBounds().toFloat();
        const auto track = juce::Rectangle<float> (26, 14).withCentre ({ 14.0f, r.getCentreY() });
        const bool on = b.getToggleState();
        g.setColour (on ? look::species[1].withAlpha (0.75f) : look::line);
        g.fillRoundedRectangle (track, 7.0f);
        g.setColour (on || over ? look::text : look::dim);
        g.fillEllipse (juce::Rectangle<float> (10, 10).withCentre ({ on ? track.getRight() - 7 : track.getX() + 7, track.getCentreY() }));
        g.setFont (font (13.0f));
        g.setColour (on || over ? look::text : look::dim);
        g.drawText (b.getButtonText(), r.withTrimmedLeft (34), juce::Justification::centredLeft);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        const auto r = juce::Rectangle<int> (w, h).toFloat().reduced (0.5f);
        g.setColour (box.isMouseOver (true) ? look::raised : look::panel);
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (look::line);
        g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
        juce::Path p;
        const float x = r.getRight() - 16.0f, y = r.getCentreY() - 1.5f;
        p.startNewSubPath (x - 4, y);
        p.lineTo (x, y + 4);
        p.lineTo (x + 4, y);
        g.setColour (look::dim);
        g.strokePath (p, juce::PathStrokeType (1.5f));
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (14.0f); }
    juce::Font getPopupMenuFont() override { return font (14.0f); }
    void positionComboBoxText (juce::ComboBox& box, juce::Label& l) override
    {
        l.setBounds (8, 0, box.getWidth() - 32, box.getHeight());
        l.setFont (font (14.0f));
    }

    void drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h) override
    {
        g.fillAll (look::raised);
        g.setColour (look::line);
        g.drawRect (0, 0, w, h);
        juce::AttributedString s;
        s.setJustification (juce::Justification::centred);
        s.append (text, font (13.0f), look::text);
        s.draw (g, juce::Rectangle<int> (w, h).toFloat().reduced (6, 3));
    }
};
