#pragma once
#include <JuceHeader.h>

namespace look
{
const juce::Colour background { 0xff101214 }, panel { 0xff181b1f }, text { 0xffd5d9de }, dim { 0xff7d858f };
const std::array<juce::Colour, 3> species { juce::Colour (0xffe8a33d), juce::Colour (0xff4fb3a5), juce::Colour (0xffb07ae0) };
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
