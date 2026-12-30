#pragma once
#include "LookAndFeel.h"

namespace aza
{
// Slider giratorio enlazado a un parámetro; doble clic = valor por defecto
class RotaryKnob : public juce::Slider
{
public:
    RotaryKnob (juce::AudioProcessorValueTreeState& apvts, const juce::String& id, const juce::String& tip,
                float range = 2.356f)
    {
        setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        setRotaryParameters (-range + juce::MathConstants<float>::twoPi,
                             range + juce::MathConstants<float>::twoPi, true);
        setTooltip (tip);
        setPopupDisplayEnabled (true, false, nullptr);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, id, *this);
        if (auto* p = apvts.getParameter (id))
            setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    }

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};
}
