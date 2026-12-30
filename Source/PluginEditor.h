#pragma once
#include "PluginProcessor.h"
#include "UI/LookAndFeel.h"

// Todo el diseño se dibuja en un lienzo de 1040 x 565 y se escala a la ventana.
class AzAMachineEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget
{
public:
    static constexpr int designWidth = 1040, designHeight = 565;

    explicit AzAMachineEditor (AzAMachineProcessor&);
    ~AzAMachineEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    class Canvas;

    aza::AzAMachineLookAndFeel lookAndFeel;
    std::unique_ptr<Canvas> canvas;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AzAMachineEditor)
};
