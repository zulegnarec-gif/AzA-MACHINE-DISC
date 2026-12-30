#include "PluginEditor.h"
#include "UI/RotaryKnob.h"
#include "UI/WaveformPanel.h"
#include "UI/TurntableComponent.h"
#include "UI/PadMatrixComponent.h"

using namespace aza;

namespace
{
    // Zona invisible y clicable sobre algo que dibuja el lienzo
    class HotSpot : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        std::function<void()> onDown, onUp;
        void mouseDown (const juce::MouseEvent&) override { if (onDown) onDown(); }
        void mouseUp (const juce::MouseEvent&) override   { if (onUp) onUp(); }
    };

    // "SCRATCH RATE": se arrastra en vertical o se hace clic para cambiar la división
    class RateLabel : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit RateLabel (juce::RangedAudioParameter& p)
            : parameter (p), attachment (p, [this] (float v) { value = (int) v; repaint(); })
        {
            setTooltip ("Scratch Rate: clic para alternar 1/2, 1/4, 1/8, 1/16");
            attachment.sendInitialUpdate();
        }
        void paint (juce::Graphics& g) override
        {
            const bool show = isMouseOverOrDragging();
            const auto label = show ? "RATE " + parameter.getCurrentValueAsText() : juce::String ("SCRATCH RATE");
            text (g, label, (float) getWidth() * 0.5f, (float) getHeight() * 0.5f, 12.5f, show ? col::neon : col::white);
        }
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override  { repaint(); }
        void mouseUp (const juce::MouseEvent& e) override
        {
            const int next = (value + (e.mods.isPopupMenu() ? 3 : 1)) % 4;
            attachment.setValueAsCompleteGesture ((float) next);
        }
    private:
        juce::RangedAudioParameter& parameter;
        int value = 1;
        juce::ParameterAttachment attachment;
    };

    // Botones pequeños iluminables (fila inferior, 33/45, START)
    class LampButton : public juce::Button
    {
    public:
        enum Style { Rect, Round, Mini };
        LampButton (Style s, const juce::String& t) : juce::Button (t), style (s)
        {
            setClickingTogglesState (true);
            setTooltip (t);
        }
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            auto r = getLocalBounds().toFloat().reduced (2.0f);
            const bool on = getToggleState();

            if (style == Round)
            {
                g.setColour (on ? col::neon.withAlpha (0.8f) : col::redDark);
                g.fillEllipse (r);
                g.setColour (col::edge);
                g.fillEllipse (r.reduced (3.0f));
                g.setColour (juce::Colour (over ? 0xff34373e : 0xff24262b));
                g.fillEllipse (r.reduced (down ? 7.0f : 6.0f));
                g.setColour (col::silver.withAlpha (0.5f));
                juce::Path arc;
                arc.addCentredArc (r.getCentreX(), r.getCentreY(), 8, 8, 0, 0.4f, 2.4f, true);
                g.strokePath (arc, juce::PathStrokeType (1.2f));
                return;
            }

            auto base = on ? col::padRed : juce::Colour (0xffcfd1d6);
            if (over) base = base.brighter (0.15f);
            if (on && style == Rect)
            {
                g.setColour (col::neon.withAlpha (0.35f));
                g.fillRoundedRectangle (r.expanded (2.0f), 5.0f);
            }
            g.setColour (col::edge);
            g.fillRoundedRectangle (r.expanded (1.0f), 4.0f);
            g.setGradientFill ({ base.brighter (0.2f), 0, r.getY(), base.darker (0.2f), 0, r.getBottom(), false });
            g.fillRoundedRectangle (down ? r.translated (0, 1) : r, 3.0f);
            if (style == Mini)
                aza::text (g, getName().substring (0, 2), r.getCentreX(), r.getCentreY(), 10.0f, col::edge);
        }
    private:
        Style style;
    };
}

//==============================================================================
class AzAMachineEditor::Canvas : public juce::Component, private juce::Timer
{
public:
    explicit Canvas (AzAMachineProcessor& p)
        : processor (p), waveform (p), turntable (p), pads (p), rate (*p.apvts.getParameter ("rate"))
    {
        auto& s = p.apvts;

        addAndMakeVisible (waveform);
        waveform.setBounds (40, 150, 248, 254);
        waveform.onBrowse = [this] { browse(); };

        addAndMakeVisible (turntable);
        turntable.setBounds (385, 145, 355, 303);
        addAndMakeVisible (pads);
        pads.setBounds (768, 242, 254, 208);

        // ---- botones del módulo izquierdo ----
        auto setup = [this] (juce::TextButton& b, const char* icon, int x, int w)
        {
            b.getProperties().set ("icon", icon);
            addAndMakeVisible (b);
            b.setBounds (x, 418, w, 30);
        };
        load.getProperties().set ("red", true);
        setup (load, "load", 41, 74);
        setup (slice, "slice", 126, 76);
        setup (sample, "sample", 212, 77);
        load.onClick = [this] { browse(); };
        slice.onClick = [this] { processor.toggleSlicing(); };
        sample.onClick = [this] { processor.toggleSampling(); };
        sample.setTooltip ("Graba AUDIO IN (hasta 10 s) y lo carga en el disco");
        slice.setTooltip ("Coloca los cues en los ataques del audio");

        // ---- perillas ----
        auto knob = [this, &s] (const char* id, const char* tip, float cx, float cy, float size, bool ring = false, float range = 2.356f)
        {
            auto* k = knobs.add (new RotaryKnob (s, id, tip, range));
            if (ring) k->getProperties().set ("ring", true);
            addAndMakeVisible (k);
            k->setBounds (juce::Rectangle<float> (size, size).withCentre ({ cx, cy }).toNearestInt());
            return k;
        };
        knob ("mode", "Scratch Mode: OFF / HOLD / LATCH / SYNC", 360, 177, 52, false, 1.05f)->getProperties().set ("selector", true);
        knob ("baby",  "Profundidad BABY",  353, 242, 36);
        knob ("chirp", "Profundidad CHIRP", 353, 301, 36);
        knob ("flare", "Profundidad FLARE / ORBIT", 353, 360, 36);
        knob ("tear",  "Profundidad TEAR",  353, 418, 36);
        knob ("cut",   "Cut / Attack: dureza del corte", 705, 325, 56);
        knob ("speed", "Vinyl Speed (%)",   706, 408, 56);
        knob ("pitch", "Pitch (semitonos)", 790, 189, 54, true);
        knob ("time",  "Tiempo del eco",    854.5f, 189, 54);
        knob ("xfade", "Crossfade: AUDIO IN <-> disco", 920, 189, 54, true);
        knob ("fx",    "Eco Dry/Wet",       984.5f, 189, 54, true);

        addAndMakeVisible (rate);
        rate.setBounds (932, 143, 92, 18);

        // ---- LEDs de técnica (la etiqueta también es clicable) ----
        auto spot = [this] (juce::Rectangle<int> area, int pattern, const char* tip)
        {
            auto* h = spots.add (new HotSpot());
            h->onDown = [this, pattern] { processor.selectPattern (pattern, true); };
            h->onUp   = [this, pattern] { processor.selectPattern (pattern, false); };
            h->setTooltip (tip);
            addAndMakeVisible (h);
            h->setBounds (area);
        };
        spot ({ 320, 257, 48, 18 }, Baby,  "Baby scratch");
        spot ({ 320, 316, 48, 18 }, Chirp, "Chirp");
        spot ({ 320, 375, 48, 18 }, Flare, "Flare");
        spot ({ 320, 435, 48, 18 }, Tear,  "Tear");
        spot ({ 330, 199, 62, 18 }, Transform, "Transform");

        // ---- barra SCRATCH PATTERNS ----
        const int barPatterns[] = { Baby, Chirp, Flare, Orbit, Transform, Freehand, Reverse };
        for (int i = 0; i < 7; ++i)
            spot ({ barX[i] - barW[i] / 2, 503, barW[i], 24 }, barPatterns[i], "Seleccionar tecnica");

        // ---- fila inferior ----
        const char* ids[]   = { "play", "brake", "reverse", "sync", "oneshot", "mutein" };
        const char* tips[]  = { "PLAY", "BRAKE (freno de vinilo)", "REVERSE", "HOST SYNC", "ONE SHOT (sin bucle)", "MUTE AUDIO IN" };
        for (int i = 0; i < 6; ++i)
            lamp (LampButton::Rect, tips[i], ids[i], { 43 + (int) (i * 44.2f), 505, 37, 26 });

        lamp (LampButton::Round, "START / STOP", "play", { 388, 379, 38, 38 });
        lamp (LampButton::Mini, "33 RPM", nullptr, { 397, 434, 27, 17 });
        lamp (LampButton::Mini, "45 RPM", "rpm45", { 427, 434, 27, 17 });
        auto* b33 = lamps[lamps.size() - 2];
        b33->setClickingTogglesState (false);
        b33->onClick = [this]
        {
            auto* p45 = processor.apvts.getParameter ("rpm45");
            p45->beginChangeGesture();
            p45->setValueNotifyingHost (0.0f);
            p45->endChangeGesture();
        };
        lamp (LampButton::Mini, "HOLD (aguja detenida)", "hold", { 610, 422, 26, 19 });
        lamps.getLast()->setAlpha (0.01f); // el interruptor metálico lo dibuja el lienzo

        startTimerHz (20);
    }

    void paint (juce::Graphics& g) override
    {
        drawChassis (g);
        drawTitle (g);
        drawModules (g);
        drawBottom (g);
    }

    WaveformPanel& getWaveform() { return waveform; }

private:
    void lamp (LampButton::Style style, const char* tip, const char* id, juce::Rectangle<int> area)
    {
        auto* b = lamps.add (new LampButton (style, tip));
        addAndMakeVisible (b);
        b->setBounds (area);
        if (id != nullptr)
            attachments.add (new juce::AudioProcessorValueTreeState::ButtonAttachment (processor.apvts, id, *b));
    }

    void browse()
    {
        chooser = std::make_unique<juce::FileChooser> ("Cargar audio en el disco", juce::File(),
                                                       processor.formatManager.getWildcardForAllFormats());
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe = juce::Component::SafePointer<Canvas> (this)] (const juce::FileChooser& c)
                              {
                                  const auto file = c.getResult();
                                  if (safe != nullptr && file.existsAsFile())
                                      safe->processor.loadFile (file);
                              });
    }

    bool value (const char* id) const { return processor.apvts.getRawParameterValue (id)->load() > 0.5f; }

    static void groove (juce::Graphics& g, float x, float y, float w, float h)
    {
        g.setColour (col::edge);
        g.fillRect (x, y, w, h);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.fillRect (x + w, y, 1.0f, h);
    }

    void drawChassis (juce::Graphics& g) const
    {
        g.setGradientFill ({ juce::Colour (0xff25272d), 0, 0, col::chassis.darker (0.25f), 0, 565, false });
        g.fillAll();

        // textura cepillada muy sutil
        g.setColour (juce::Colours::white.withAlpha (0.012f));
        for (int y = 24; y < 565; y += 3)
            g.fillRect (0, y, 1040, 1);

        // barra de ventana
        g.setColour (col::topBar);
        g.fillRect (0, 0, 1040, 23);
        const juce::Colour lights[] = { juce::Colour (0xffe5534f), juce::Colour (0xffdda43e), juce::Colour (0xff5d6066) };
        for (int i = 0; i < 3; ++i)
        {
            g.setColour (lights[i]);
            g.fillEllipse (juce::Rectangle<float> (11, 11).withCentre ({ 14.0f + 20.0f * (float) i, 11.0f }));
        }
        g.setColour (col::silver);
        g.fillRect (1003.0f, 15.0f, 8.0f, 1.6f);
        g.drawLine (1024, 7, 1032, 16, 1.6f);
        g.drawLine (1032, 7, 1024, 16, 1.6f);

        // raíles laterales
        g.setColour (juce::Colour (0xff33363d));
        g.fillRect (0, 27, 15, 538);
        g.fillRect (1027, 27, 13, 538);
        g.setColour (col::edge);
        g.fillRect (15, 27, 3, 538);
        g.fillRect (1024, 27, 3, 538);
        g.fillRect (18, 547, 1006, 18);

        // líneas rojas
        for (float y : { 98.0f, 469.0f })
        {
            g.setColour (col::red.withAlpha (0.25f));
            g.fillRect (18.0f, y - 2.0f, 1006.0f, 13.0f);
            g.setColour (col::red);
            g.fillRect (18.0f, y, 1006.0f, 8.0f);
            g.setColour (juce::Colour (0xffff8c94).withAlpha (0.6f));
            g.fillRect (18.0f, y + 1.0f, 1006.0f, 1.2f);
        }
    }

    void drawTitle (juce::Graphics& g) const
    {
        juce::GlyphArrangement main, disc;
        const auto font = titleFont (40.0f);
        main.addLineOfText (font, "AzA-MACHINE ", 0, 0);
        disc.addLineOfText (font, "DISC", main.getBoundingBox (0, -1, true).getRight(), 0);

        juce::Path a, b;
        main.createPath (a);
        disc.createPath (b);
        auto bounds = a.getBounds().getUnion (b.getBounds());
        const auto fit = juce::AffineTransform::translation (-bounds.getX(), -bounds.getY())
                            .scaled (502.0f / bounds.getWidth(), 32.0f / bounds.getHeight())
                            .translated (282.0f, 46.0f);
        a.applyTransform (fit);
        b.applyTransform (fit);

        for (auto* p : { &a, &b })
        {
            g.setColour (col::redDark.brighter (0.3f));
            g.strokePath (*p, juce::PathStrokeType (4.0f), juce::AffineTransform::translation (0, 2.0f));
        }
        g.setColour (col::white);
        g.fillPath (a);
        g.strokePath (a, juce::PathStrokeType (2.2f));
        g.setColour (col::redBright);
        g.fillPath (b);
        g.strokePath (b, juce::PathStrokeType (2.2f));

        g.setColour (col::silver.withAlpha (0.75f));
        g.drawRoundedRectangle (955.0f, 49.0f, 52.0f, 27.0f, 4.0f, 1.8f);
        text (g, "VST3", 981, 63, 19.0f, col::silver);
    }

    void drawModules (juce::Graphics& g) const
    {
        groove (g, 303, 109, 2, 360);
        groove (g, 744, 109, 2, 360);

        text (g, "IMPORT AUDIO / DRAG & DROP", 163, 131, 16.5f);
        text (g, "SCRATCH MODE", 362, 131, 13.5f);
        text (g, "SCRATCH DISC", 527, 131, 16.5f);
        text (g, "VINYL SPEED", 688, 131, 13.5f);
        text (g, "MODE & RHYTHM MACHINE", 885, 132, 16.5f);
        led (g, { 641, 131 }, 5.0f, processor.uiMoving.load());

        // posiciones del selector
        const int mode = (int) processor.apvts.getRawParameterValue ("mode")->load();
        const char* names[] = { "OFF", "HOLD", "LATCH", "SYNC" };
        const juce::Point<float> where[] = { { 330, 158 }, { 347, 147 }, { 376, 147 }, { 394, 158 } };
        for (int i = 0; i < 4; ++i)
            text (g, names[i], where[i].x, where[i].y, 10.0f, i == mode ? col::neon : col::silver, 34.0f);

        const bool engaged = processor.uiEngaged.load();
        const int pattern = processor.uiPattern.load();
        text (g, "TRANSFORM", 361, 208, 12.5f, pattern == Transform ? col::neon : col::white);

        const char* labels[] = { "BABY", "CHIRP", "FLARE", "TEAR" };
        for (int i = 0; i < 4; ++i)
        {
            const float y = 266.0f + 59.0f * (float) i;
            const bool selected = pattern == i;
            led (g, { 329, y }, 4.5f, selected);
            text (g, labels[i], 354, y, 12.5f, selected && engaged ? col::neon : col::white, 50.0f);
        }

        text (g, "CUT / ATTACK", 705, 359, 12.5f);
        text (g, "VINYL SPEED", 706, 442, 12.5f);

        text (g, "N", 790, 155, 10.0f, col::silver);
        const char* knobNames[] = { "PITCH", "TIME", "CROSSFADE", "FX DRY/WET" };
        const float knobX[] = { 790, 855, 920, 986 };
        for (int i = 0; i < 4; ++i)
            text (g, knobNames[i], knobX[i], 222, 11.5f, col::white, 66.0f);

        // adornos del plato: rejilla de puntos e interruptor
        g.setColour (col::silver);
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
                if ((i + j * 3) % 4 != 1)
                    g.fillRect (422.0f + 4.0f * (float) i, 412.0f + 4.0f * (float) j, 2.0f, 2.0f);

        g.setColour (col::edge);
        g.fillRoundedRectangle (605.0f, 422.0f, 36.0f, 20.0f, 10.0f);
        g.setColour (juce::Colour (0xff565a63));
        g.drawRoundedRectangle (605.0f, 422.0f, 36.0f, 20.0f, 10.0f, 1.2f);
        const bool hold = value ("hold");
        g.setColour (hold ? col::neon : col::silver);
        g.fillEllipse (juce::Rectangle<float> (13, 13).withCentre ({ hold ? 632.0f : 614.0f, 432.0f }));
        g.setColour (col::silver.darker (0.3f));
        g.fillEllipse (juce::Rectangle<float> (9, 9).withCentre ({ hold ? 614.0f : 632.0f, 432.0f }));
    }

    void drawBottom (juce::Graphics& g) const
    {
        const char* ids[] = { "play", "brake", "reverse", "sync", "oneshot", "mutein" };
        for (int i = 0; i < 6; ++i)
            led (g, { 61.5f + 44.2f * (float) i, 494.0f }, 3.6f, value (ids[i]));

        g.setColour (col::edge);
        g.fillRoundedRectangle (320.0f, 497.0f, 700.0f, 35.0f, 4.0f);
        g.setColour (juce::Colour (0xff2a161c));
        g.fillRoundedRectangle (322.0f, 499.0f, 696.0f, 31.0f, 3.0f);

        text (g, "SCRATCH PATTERNS:", 393, 515, 14.5f, col::white, 136.0f);
        const char* names[] = { "BABY", "CHIRP", "FLARE", "ORBIT", "TRANSFORM", "FREEHAND", "REVERSE" };
        const int patterns[] = { Baby, Chirp, Flare, Orbit, Transform, Freehand, Reverse };
        const int bars[] = { 521, 588, 658, 728, 837, 929 };
        for (int i = 0; i < 7; ++i)
        {
            const bool selected = processor.uiPattern.load() == patterns[i];
            if (selected)
            {
                g.setColour (col::neon.withAlpha (processor.uiEngaged.load() ? 0.35f : 0.16f));
                g.fillRoundedRectangle ((float) (barX[i] - barW[i] / 2), 504.0f, (float) barW[i], 22.0f, 3.0f);
            }
            text (g, names[i], (float) barX[i], 515, 15.0f, selected ? col::white : col::redBright, (float) barW[i]);
        }
        for (int x : bars)
            text (g, "|", (float) x, 515, 16.0f, col::redBright, 10.0f);
    }

    void timerCallback() override
    {
        sample.setToggleState (processor.isSampling(), juce::dontSendNotification);
        sample.setButtonText (processor.isSampling() ? "STOP" : "SAMPLE");
        slice.setToggleState (processor.isSliced(), juce::dontSendNotification);
        repaint();
    }

    static constexpr int barX[] = { 490, 555, 624, 694, 783, 885, 978 };
    static constexpr int barW[] = { 44, 52, 52, 52, 92, 86, 72 };

    AzAMachineProcessor& processor;
    WaveformPanel waveform;
    TurntableComponent turntable;
    PadMatrixComponent pads;
    RateLabel rate;
    juce::TextButton load { "LOAD" }, slice { "SLICE" }, sample { "SAMPLE" };
    juce::OwnedArray<RotaryKnob> knobs;
    juce::OwnedArray<HotSpot> spots;
    juce::OwnedArray<LampButton> lamps;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::ButtonAttachment> attachments;
    std::unique_ptr<juce::FileChooser> chooser;
};

//==============================================================================
AzAMachineEditor::AzAMachineEditor (AzAMachineProcessor& p)
    : AudioProcessorEditor (&p)
{
    setLookAndFeel (&lookAndFeel);
    canvas = std::make_unique<Canvas> (p);
    addAndMakeVisible (*canvas);
    canvas->setBounds (0, 0, designWidth, designHeight);

    setResizable (true, true);
    setResizeLimits (736, 400, 1656, 900);
    getConstrainer()->setFixedAspectRatio ((double) designWidth / designHeight);
    setSize (920, 500);
}

AzAMachineEditor::~AzAMachineEditor()
{
    canvas.reset();
    setLookAndFeel (nullptr);
}

void AzAMachineEditor::paint (juce::Graphics& g) { g.fillAll (col::chassis); }

void AzAMachineEditor::resized()
{
    if (canvas != nullptr)
        canvas->setTransform (juce::AffineTransform::scale ((float) getWidth() / designWidth,
                                                            (float) getHeight() / designHeight));
}

bool AzAMachineEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3"))
            return true;
    return false;
}

void AzAMachineEditor::fileDragEnter (const juce::StringArray&, int, int) { canvas->getWaveform().setDragOver (true); }
void AzAMachineEditor::fileDragExit (const juce::StringArray&)            { canvas->getWaveform().setDragOver (false); }

void AzAMachineEditor::filesDropped (const juce::StringArray& files, int, int)
{
    canvas->getWaveform().setDragOver (false);
    auto& engine = static_cast<AzAMachineProcessor&> (*getAudioProcessor());
    for (const auto& f : files)
        if (engine.loadFile (juce::File (f)))
            break;
}
