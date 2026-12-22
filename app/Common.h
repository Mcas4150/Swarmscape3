#pragma once
#include <JuceHeader.h>

namespace look
{
const juce::Colour background { 0xff0a0f0e }, panel { 0xff111816 }, raised { 0xff1b2522 }, line { 0xff2b3834 }, text { 0xffe6e4d8 }, dim { 0xff8b978f };
const std::array<juce::Colour, 3> species { juce::Colour (0xffe3a24f), juce::Colour (0xff62b592), juce::Colour (0xffb58ad8) };
}

class Knob : public juce::Component
{
public:
    Knob (juce::String name, double lo, double hi, double start, double middle, juce::String tip, std::atomic<float>& target)
    {
        label.setText (name, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, look::dim);
        label.setInterceptsMouseClicks (false, false);

        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 76, 18);
        slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        slider.setColour (juce::Slider::rotarySliderFillColourId, look::text);
        slider.setRange (lo, hi);
        slider.setSkewFactorFromMidPoint (middle);
        slider.textFromValueFunction = [] (double v)
        {
            return v > 0 && v < 0.001 ? juce::String (v, 1, true) : juce::String (v, v < 1 ? 3 : v < 100 ? 2 : 0);
        };
        slider.setDoubleClickReturnValue (true, start);
        slider.setTooltip (tip);
        slider.onValueChange = [this, &target] { target = (float) slider.getValue(); };
        slider.setValue (start, juce::dontSendNotification);
        slider.updateText();
        target = (float) start;
        addAndMakeVisible (label);
        addAndMakeVisible (slider);
    }

    // Whole numbers only, in steps.
    void setWhole (double step)
    {
        const double now = slider.getValue();
        slider.setRange (slider.getMinimum(), slider.getMaximum(), step);
        slider.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v)); };
        slider.setValue (now, juce::dontSendNotification);
        slider.updateText();
    }

    void setAccent (juce::Colour c)
    {
        slider.setColour (juce::Slider::rotarySliderFillColourId, c);
        label.setFont (juce::Font (juce::FontOptions ("Avenir Next", "Medium", 13.0f)));
    }

    double getValue() const { return slider.getValue(); }
    void setValue (double v) { slider.setValue (v, juce::sendNotificationSync); }

    void resized() override
    {
        auto r = getLocalBounds();
        label.setBounds (r.removeFromTop (18));
        slider.setBounds (r);
    }

private:
    juce::Label label;
    juce::Slider slider;
};
