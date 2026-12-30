#pragma once
#include "LookAndFeel.h"
#include "../PluginProcessor.h"

namespace aza
{
// Plato + brazo. Ocupa en el diseño (385,145)-(740,448).
class TurntableComponent : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    static constexpr float originX = 385.0f, originY = 145.0f;

    explicit TurntableComponent (AzAMachineProcessor& p) : processor (p)
    {
        setTooltip ("Arrastra el disco para hacer scratch a mano");
        startTimerHz (60);
    }

    void paint (juce::Graphics& g) override
    {
        g.addTransform (juce::AffineTransform::translation (-originX, -originY));
        drawPlatter (g);
        drawRecord (g);
        drawArm (g);
    }

    bool hitTest (int x, int y) override
    {
        return juce::Point<float> (originX + (float) x, originY + (float) y).getDistanceFrom (centre) <= 138.0f;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        lastAngle = angleOf (e);
        touchAngle = processor.uiAngle.load();
        dragging = true;
        processor.setPlatterTouched (true);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        const float a = angleOf (e);
        float delta = a - lastAngle;
        if (delta > juce::MathConstants<float>::pi)  delta -= juce::MathConstants<float>::twoPi;
        if (delta < -juce::MathConstants<float>::pi) delta += juce::MathConstants<float>::twoPi;
        lastAngle = a;
        touchAngle += delta;
        processor.dragPlatter (delta / juce::MathConstants<float>::twoPi * 1.8f);
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        dragging = false;
        processor.setPlatterTouched (false);
    }

private:
    const juce::Point<float> centre { 527.0f, 294.0f };

    float angleOf (const juce::MouseEvent& e) const
    {
        const auto p = e.position.translated (originX, originY) - centre;
        return std::atan2 (p.y, p.x);
    }

    static juce::Rectangle<float> disc (juce::Point<float> c, float r)
    {
        return juce::Rectangle<float> (r * 2, r * 2).withCentre (c);
    }

    void drawPlatter (juce::Graphics& g) const
    {
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (disc (centre.translated (0, 4), 140));
        g.setColour (juce::Colour (0xff8b8d95));
        g.fillEllipse (disc (centre, 137));
        g.setGradientFill ({ juce::Colour (0xff17181c), centre.x, centre.y - 135,
                             juce::Colour (0xff5a1c3d), centre.x - 60, centre.y + 135, false });
        g.fillEllipse (disc (centre, 135));

        // brillo rosa neón alrededor del plato
        juce::ColourGradient glow (col::neon.withAlpha (0.0f), centre, col::neon.withAlpha (0.0f),
                                   centre.translated (135, 0), true);
        glow.addColour (0.86, col::neon.withAlpha (0.0f));
        glow.addColour (0.93, col::neon.withAlpha (processor.uiEngaged.load() ? 0.5f : 0.28f));
        g.setGradientFill (glow);
        g.fillEllipse (disc (centre, 135));

        const float spin = processor.uiAngle.load();
        for (int ring = 0; ring < 2; ++ring)
            for (int i = 0; i < 96; ++i)
            {
                const float a = spin + juce::MathConstants<float>::twoPi * ((float) i + 0.5f * (float) ring) / 96.0f;
                const auto p = centre.getPointOnCircumference (ring == 0 ? 130.0f : 124.5f, a);
                // más intensas abajo a la izquierda, como en la imagen
                const float light = juce::jlimit (0.25f, 1.0f, 0.7f + 0.0033f * (centre.x - p.x + p.y - centre.y));
                g.setColour (juce::Colour (0xffffd3e8).withAlpha (light));
                g.fillEllipse (disc (p, 2.0f));
            }
    }

    void drawRecord (juce::Graphics& g) const
    {
        const float spin = dragging ? touchAngle : processor.uiAngle.load();

        g.setColour (juce::Colour (0xff101115));
        g.fillEllipse (disc (centre, 119));
        for (float r = 50.0f; r < 116.0f; r += 3.0f)
        {
            g.setColour (juce::Colours::white.withAlpha (((int) r % 4 == 0) ? 0.085f : 0.04f));
            g.drawEllipse (disc (centre, r), 0.8f);
        }

        // reflejos fijos del vinilo
        for (float a : { 1.05f, 4.2f })
        {
            juce::Path wedge;
            wedge.addPieSegment (disc (centre, 118), a - 0.32f, a + 0.32f, 0.4f);
            g.setGradientFill ({ juce::Colours::white.withAlpha (0.17f), centre.getPointOnCircumference (82, a),
                                 juce::Colours::white.withAlpha (0.0f), centre.getPointOnCircumference (82, a + 0.36f), true });
            g.fillPath (wedge);
        }

        // etiqueta en espiral blanco/rojo
        g.setColour (col::white);
        g.fillEllipse (disc (centre, 45));
        g.setColour (juce::Colour (0xffc53a48));
        for (int arm = 0; arm < 10; ++arm)
        {
            juce::Path blade;
            const float base = spin + (float) arm * juce::MathConstants<float>::twoPi / 10.0f;
            auto point = [&] (float t, float offset)
            {
                return centre.getPointOnCircumference (4.0f + 37.0f * t, base + offset + 2.3f * t);
            };
            blade.startNewSubPath (point (0.0f, 0.0f));
            for (int i = 1; i <= 16; ++i) blade.lineTo (point ((float) i / 16.0f, 0.0f));
            for (int i = 16; i >= 0; --i) blade.lineTo (point ((float) i / 16.0f, 0.31f));
            blade.closeSubPath();
            g.fillPath (blade);
        }
        g.setColour (col::edge);
        g.fillEllipse (disc (centre, 6));
        g.setColour (juce::Colour (0xff6d8b90));
        g.fillEllipse (disc (centre, 4));
    }

    void drawArm (juce::Graphics& g) const
    {
        const juce::Point<float> pivot (682, 208);

        // base del brazo
        g.setColour (col::edge);
        g.fillEllipse (disc (pivot, 49));
        g.setColour (juce::Colour (0xff3a3d44));
        g.drawEllipse (disc (pivot, 47), 2.0f);
        g.setColour (juce::Colour (0xff1c1e23));
        g.fillEllipse (disc (pivot, 38));
        g.setColour (juce::Colour (0xff5b5f68));
        g.drawEllipse (disc (pivot, 27), 3.0f);
        g.fillEllipse (disc ({ 716, 208 }, 9));
        g.setColour (col::edge);
        g.fillEllipse (disc ({ 716, 208 }, 5));
        g.setColour (col::silver.darker (0.4f));
        g.drawLine (700, 225, 717, 261, 3.0f);

        // la aguja avanza ligeramente hacia el centro según la posición
        const float sweep = (processor.uiPosition.load() - 0.5f) * 0.07f;
        g.addTransform (juce::AffineTransform::rotation (sweep, pivot.x, pivot.y));

        g.setColour (col::silver);
        g.drawLine (663, 185, 700, 207, 8.0f);
        g.drawLine (pivot.x - 8, pivot.y + 8, 698, 168, 11.0f);

        juce::Path tube;
        tube.startNewSubPath (694, 176);
        tube.lineTo (673, 222);
        tube.cubicTo (662, 252, 660, 290, 646, 310);
        tube.lineTo (621, 334);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.strokePath (tube, juce::PathStrokeType (8.0f), juce::AffineTransform::translation (4, 6));
        g.setColour (juce::Colour (0xffc22f3d));
        g.strokePath (tube, juce::PathStrokeType (7.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (juce::Colour (0xffff8a93));
        g.strokePath (tube, juce::PathStrokeType (1.6f), juce::AffineTransform::translation (-1.4f, -1.0f));

        g.setColour (col::silver);
        g.drawLine (686, 193, 680, 207, 11.0f);
        g.drawLine (632, 323, 617, 337, 11.0f);

        // contrapeso rojo
        juce::Path weight;
        weight.addRoundedRectangle (691, 150, 25, 30, 5);
        weight.applyTransform (juce::AffineTransform::rotation (0.45f, 703.5f, 165));
        g.setGradientFill ({ juce::Colour (0xffe04955), 692, 160, juce::Colour (0xff7d1823), 718, 172, false });
        g.fillPath (weight);
        g.setColour (col::silver);
        g.strokePath (weight, juce::PathStrokeType (1.2f));

        // cápsula
        juce::Path shell;
        shell.addRoundedRectangle (-23, -10, 42, 20, 3);
        shell.addRectangle (-27, -7, 6, 14);
        const auto place = juce::AffineTransform::rotation (-0.66f).translated (603, 351);
        g.setColour (juce::Colour (0xffb92c39));
        g.fillPath (shell, place);
        g.setColour (col::edge);
        for (auto p : { juce::Point<float> (-13, 0), { -2, -3 }, { 8, -3 }, { 2, 4 } })
            g.fillEllipse (disc (p.transformedBy (place), 2.4f));
        g.setColour (juce::Colour (0xffd8434f));
        g.drawLine ({ juce::Point<float> (6, 10).transformedBy (place), juce::Point<float> (13, 21).transformedBy (place) }, 2.5f);
    }

    void timerCallback() override { repaint(); }

    AzAMachineProcessor& processor;
    float lastAngle = 0.0f, touchAngle = 0.0f;
    bool dragging = false;
};
}
