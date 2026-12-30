#pragma once
#include "LookAndFeel.h"
#include "../PluginProcessor.h"

namespace aza
{
// Visor principal + AUDIO IN. Ocupa en el diseño (40,150)-(288,404).
class WaveformPanel : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    std::function<void()> onBrowse;

    explicit WaveformPanel (AzAMachineProcessor& p) : processor (p)
    {
        setTooltip ("Arrastra un audio aqui. Clic en la carpeta para abrir un archivo.");
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        using juce::Rectangle;
        const Rectangle<float> frameTop (0, 0, 248, 180), frameBottom (0, 182, 248, 72);

        for (auto f : { frameTop, frameBottom })
        {
            g.setColour (juce::Colour (0xff70747c));
            g.fillRoundedRectangle (f, 8.0f);
            g.setColour (col::edge);
            g.fillRoundedRectangle (f.reduced (3.0f), 6.0f);
        }

        // pantalla principal
        const Rectangle<float> screen (5, 5, 238, 170);
        g.setGradientFill ({ juce::Colour (0xff4a2029), screen.getCentreX(), screen.getCentreY(),
                             juce::Colour (0xff2a1218), screen.getX(), screen.getY(), true });
        g.fillRoundedRectangle (screen, 4.0f);

        const Rectangle<float> dashed (10, 13, 225, 154);
        g.setColour (col::redBright.withAlpha (0.75f));
        const float pattern[] = { 6.0f, 4.0f };
        juce::Path border;
        border.addRectangle (dashed);
        juce::Path stroked;
        juce::PathStrokeType (1.2f).createDashedStroke (stroked, border, pattern, 2);
        g.fillPath (stroked);

        const Rectangle<int> wave (12, 36, 221, 108);
        const double length = processor.thumbnail.getTotalLength();
        if (length > 0.0)
        {
            const float gain = 0.92f / juce::jmax (0.05f, processor.thumbnail.getApproximatePeak());
            g.setColour (col::red.brighter (0.1f));
            processor.thumbnail.drawChannel (g, wave, 0.0, length, 0, gain);

            // sección activa (entre el cue anterior y el siguiente) en rosa claro
            const double now = processor.uiPosition.load();
            double from = 0.0, to = 1.0;
            for (int i = 0; i < numCues; ++i)
            {
                const double c = processor.getCue (i);
                if (c <= now && c > from) from = c;
                if (c > now && c < to) to = c;
            }
            {
                const juce::Graphics::ScopedSaveState save (g);
                g.reduceClipRegion (wave.getX() + (int) (from * wave.getWidth()), wave.getY(),
                                    juce::jmax (2, (int) ((to - from) * wave.getWidth())), wave.getHeight());
                g.setColour (col::pink);
                processor.thumbnail.drawChannel (g, wave, 0.0, length, 0, gain);
            }

            if (processor.isSliced())
            {
                g.setColour (col::white.withAlpha (0.35f));
                for (int i = 1; i < numCues; ++i)
                    g.fillRect ((float) wave.getX() + (float) processor.getCue (i) * (float) wave.getWidth(),
                                (float) wave.getY(), 1.0f, (float) wave.getHeight());
            }
        }
        g.setColour (col::pink.withAlpha (0.8f));
        g.fillRect (12.0f, 89.5f, 221.0f, 1.2f);

        const float x = 12.0f + processor.uiPosition.load() * 221.0f;
        g.setColour (col::redBright);
        g.fillRect (x - 1.0f, 14.0f, 2.2f, 152.0f);
        juce::Path heads;
        heads.addTriangle (x - 7, 12, x + 7, 12, x, 23);
        heads.addTriangle (x - 7, 168, x + 7, 168, x, 157);
        g.fillPath (heads);

        if (dragOver)
        {
            g.setColour (col::neon.withAlpha (0.25f));
            g.fillRoundedRectangle (screen, 4.0f);
            text (g, "SUELTA EL AUDIO", 124, 90, 20.0f);
        }

        // AUDIO IN
        g.setColour (juce::Colour (0xff25141a));
        g.fillRoundedRectangle (5.0f, 187.0f, 238.0f, 62.0f, 4.0f);
        g.setFont (labelFont (12.5f));
        g.setColour (processor.isSampling() ? col::redBright : col::white);
        g.drawText (processor.isSampling() ? "AUDIO IN  -  REC" : "AUDIO IN", 12, 190, 130, 16,
                    juce::Justification::centredLeft);
        g.setColour (col::pink.withAlpha (0.9f));
        g.fillRect (10.0f, 219.0f, 2.0f, 30.0f);
        g.fillRect (188.0f, 208.0f, 1.0f, 36.0f);
        g.fillRect (12.0f, 225.0f, 170.0f, 1.0f);

        const int head = processor.scopeWrite.load();
        for (int i = 0; i < 170; i += 2)
        {
            const int index = (head + AzAMachineProcessor::scopeSize - 170 + i) % AzAMachineProcessor::scopeSize;
            const float level = juce::jmin (1.0f, processor.inputScope[(size_t) index].load());
            const float h = 0.8f + std::sqrt (level) * 19.0f;
            g.fillRect (12.0f + (float) i, 225.5f - h, 1.2f, h * 2.0f);
        }

        // carpeta
        juce::Path folder;
        folder.startNewSubPath (200, 242);
        folder.lineTo (200, 211);
        folder.lineTo (210, 211);
        folder.lineTo (214, 216);
        folder.lineTo (230, 216);
        folder.lineTo (230, 222);
        folder.lineTo (207, 222);
        folder.closeSubPath();
        folder.addQuadrilateral (208, 224, 235, 224, 228, 242, 201, 242);
        g.setColour (col::silver);
        g.fillPath (folder);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.x > 192 && e.y > 182 && onBrowse)
            onBrowse();
    }

    void setDragOver (bool b) { dragOver = b; repaint(); }

private:
    void timerCallback() override { repaint(); }

    AzAMachineProcessor& processor;
    bool dragOver = false;
};
}
