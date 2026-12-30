#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <BinaryData.h>

namespace aza
{
// Paleta tomada de la imagen de referencia
namespace col
{
    const juce::Colour chassis   { 0xff1d1f24 };
    const juce::Colour panel     { 0xff22242a };
    const juce::Colour topBar    { 0xff383c43 };
    const juce::Colour edge      { 0xff0d0e11 };
    const juce::Colour red       { 0xffd8434f };
    const juce::Colour redBright { 0xfff25b68 };
    const juce::Colour redDark   { 0xff4a1d26 };
    const juce::Colour neon      { 0xffff6f9f };
    const juce::Colour pink      { 0xfff6b9d6 };
    const juce::Colour padPink   { 0xffedaed6 };
    const juce::Colour padRed    { 0xfff76672 };
    const juce::Colour white     { 0xfff1eef0 };
    const juce::Colour silver    { 0xffc9cbd0 };
}

inline juce::Font labelFont (float height)
{
    static auto face = juce::Typeface::createSystemTypefaceFor (BinaryData::LiberationSansNarrowBold_ttf,
                                                                BinaryData::LiberationSansNarrowBold_ttfSize);
    return juce::Font (juce::FontOptions (face).withHeight (height));
}

inline juce::Font titleFont (float height)
{
    static auto face = juce::Typeface::createSystemTypefaceFor (BinaryData::MichromaRegular_ttf,
                                                                BinaryData::MichromaRegular_ttfSize);
    return juce::Font (juce::FontOptions (face).withHeight (height));
}

inline void text (juce::Graphics& g, const juce::String& t, float cx, float cy, float height,
                  juce::Colour colour = col::white, float width = 240.0f)
{
    g.setFont (labelFont (height));
    g.setColour (colour);
    g.drawFittedText (t, juce::Rectangle<float> (width, height + 4.0f).withCentre ({ cx, cy }).toNearestInt(),
                      juce::Justification::centred, 1, 0.7f);
}

inline void led (juce::Graphics& g, juce::Point<float> c, float r, bool on)
{
    if (on)
    {
        g.setGradientFill ({ col::neon.withAlpha (0.65f), c, col::neon.withAlpha (0.0f), c.translated (r * 2.6f, 0), true });
        g.fillEllipse (juce::Rectangle<float> (r * 5.2f, r * 5.2f).withCentre (c));
    }
    g.setColour (col::edge);
    g.fillEllipse (juce::Rectangle<float> (r * 2 + 2, r * 2 + 2).withCentre (c));
    g.setColour (on ? juce::Colour (0xffff9db2) : col::redDark);
    g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (c));
}

class AzAMachineLookAndFeel : public juce::LookAndFeel_V4
{
public:
    AzAMachineLookAndFeel()
    {
        setColour (juce::TooltipWindow::backgroundColourId, col::edge);
        setColour (juce::TooltipWindow::textColourId, col::white);
        setColour (juce::TooltipWindow::outlineColourId, col::red);
    }

    // El componente es más grande que la tapa: deja sitio a las marcas de la escala
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        const auto area = juce::Rectangle<int> (x, y, w, h).toFloat();
        const auto c = area.getCentre();
        const float r = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f;
        const float capR = r * 0.68f;
        const float angle = startAngle + pos * (endAngle - startAngle);
        const bool selector = slider.getProperties()["selector"];
        const bool redRing = slider.getProperties()["ring"];

        const int ticks = selector ? 4 : 9;
        g.setColour (col::silver.withAlpha (0.8f));
        for (int i = 0; i < ticks; ++i)
        {
            const float a = startAngle + (endAngle - startAngle) * (float) i / (float) (ticks - 1);
            g.drawLine ({ c.getPointOnCircumference (r * 0.86f, a), c.getPointOnCircumference (r * 0.99f, a) }, 1.1f);
        }

        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (juce::Rectangle<float> (capR * 2.3f, capR * 2.3f).withCentre (c.translated (0, 2.5f)));

        if (redRing)
        {
            juce::Path arc;
            arc.addCentredArc (c.x, c.y, capR * 1.12f, capR * 1.12f, 0.0f, startAngle, endAngle, true);
            g.setColour (col::red);
            g.strokePath (arc, juce::PathStrokeType (2.2f));
        }

        g.setGradientFill ({ juce::Colour (0xff4a4d55), c.x, c.y - capR, juce::Colour (0xff101115), c.x, c.y + capR, false });
        g.fillEllipse (juce::Rectangle<float> (capR * 2, capR * 2).withCentre (c));
        g.setColour (juce::Colour (0xff1a1b20));
        g.fillEllipse (juce::Rectangle<float> (capR * 1.45f, capR * 1.45f).withCentre (c));

        g.setColour (col::white);
        g.drawLine ({ c.getPointOnCircumference (capR * 0.2f, angle), c.getPointOnCircumference (capR * 0.9f, angle) },
                    selector ? 3.6f : 2.2f);
    }

    // Botones LOAD / SLICE / SAMPLE
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1.5f);
        const bool red = (bool) b.getProperties()["red"] || b.getToggleState();
        auto base = red ? juce::Colour (0xffc23a47) : juce::Colour (0xffd9dade);
        if (over) base = base.brighter (0.12f);
        if (down) base = base.darker (0.2f);

        g.setColour (col::edge);
        g.fillRoundedRectangle (r.expanded (1.5f), 5.0f);
        g.setGradientFill ({ base.brighter (0.15f), 0, r.getY(), base.darker (0.15f), 0, r.getBottom(), false });
        g.fillRoundedRectangle (r, 4.0f);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        const bool red = (bool) b.getProperties()["red"] || b.getToggleState();
        const auto ink = red ? col::white : juce::Colour (0xff24262b);
        const juce::String icon = b.getProperties()["icon"].toString();
        const auto h = (float) b.getHeight();

        g.setColour (icon == "load" || red ? ink : col::red);
        if (icon == "load")
            g.fillRoundedRectangle (12.0f, h * 0.36f, 10.0f, h * 0.3f, 1.5f);
        else if (icon == "slice")
            for (int i = 0; i < 3; ++i)
            {
                g.fillRect (10.0f + 5.0f * (float) i, h * 0.28f, 1.6f, h * 0.44f);
                g.fillRect (8.8f + 5.0f * (float) i, h * (i == 1 ? 0.55f : 0.38f), 4.0f, 3.0f);
            }
        else if (icon == "sample")
        {
            juce::Path p;
            p.addRectangle (8.0f, h * 0.3f, 2.2f, h * 0.4f);
            p.addTriangle (12.0f, h * 0.3f, 12.0f, h * 0.7f, 19.0f, h * 0.5f);
            g.fillPath (p);
        }
        text (g, b.getButtonText(), (float) b.getWidth() * 0.58f, h * 0.5f, 13.5f, ink);
    }
};
}
