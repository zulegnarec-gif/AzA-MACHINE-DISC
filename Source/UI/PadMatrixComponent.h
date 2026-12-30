#pragma once
#include "LookAndFeel.h"
#include "../PluginProcessor.h"

namespace aza
{
// Matriz 5 x 4. Ocupa en el diseño (768,242)-(1022,450).
class PadMatrixComponent : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit PadMatrixComponent (AzAMachineProcessor& p) : processor (p)
    {
        setTooltip ("Clic: lanzar. Clic derecho en un pad de cue: fijarlo en la posicion actual. MIDI desde C1 (nota 36).");
        startTimerHz (30);
    }

    static juce::Rectangle<float> padBounds (int i)
    {
        static const float x[] = { 1.5f, 51.5f, 101.0f, 151.0f, 201.0f };
        static const float y[] = { 3.0f, 56.0f, 108.5f, 162.0f };
        return { x[i % 5] + (float) (i / 5) * 1.5f, y[i / 5], 41.0f, 43.0f };
    }

    void paint (juce::Graphics& g) override
    {
        for (int i = 0; i < numPads; ++i)
        {
            const auto& info = padInfo (i);
            const bool down = processor.uiPadDown[(size_t) i].load() || i == mousePad;
            const bool active = info.pattern >= 0 && processor.uiEngaged.load()
                                  && processor.uiPattern.load() == info.pattern;
            auto r = padBounds (i);
            const auto base = info.red ? col::padRed : col::padPink;

            if (down || active)
            {
                g.setColour (col::neon.withAlpha (0.45f));
                g.fillRoundedRectangle (r.expanded (4.0f), 8.0f);
            }
            g.setColour (col::edge);
            g.fillRoundedRectangle (r.expanded (1.8f), 6.0f);
            if (down) r = r.translated (0.0f, 1.0f);

            g.setGradientFill ({ base.brighter (down ? 0.7f : 0.35f), r.getCentreX(), r.getCentreY(),
                                 down ? base : base.darker (0.12f), r.getX(), r.getY(), true });
            g.fillRoundedRectangle (r, 4.5f);
            g.setColour (juce::Colours::white.withAlpha (0.35f));
            g.drawRoundedRectangle (r.reduced (1.0f), 3.5f, 1.0f);

            const auto ink = juce::Colour (0xff3b1f2a);
            g.setColour (ink);
            g.setFont (labelFont (11.0f));
            g.drawText (info.number, r.reduced (4.0f, 3.0f), juce::Justification::topLeft, false);

            const juce::String label (info.label);
            g.setFont (labelFont (10.0f));
            g.drawFittedText (label, r.reduced (2.0f, 3.0f).toNearestInt(),
                              label.length() <= 2 ? juce::Justification::bottomRight : juce::Justification::centredBottom,
                              1, 0.6f);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int pad = padAt (e.position);
        if (pad < 0) return;

        if (e.mods.isPopupMenu())
        {
            processor.setCueHere (padInfo (pad).cue);
            return;
        }
        mousePad = pad;
        processor.padEvent (pad, true);
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (mousePad >= 0)
            processor.padEvent (mousePad, false);
        mousePad = -1;
        repaint();
    }

private:
    static int padAt (juce::Point<float> p)
    {
        for (int i = 0; i < numPads; ++i)
            if (padBounds (i).contains (p))
                return i;
        return -1;
    }

    void timerCallback() override { repaint(); }

    AzAMachineProcessor& processor;
    int mousePad = -1;
};
}
