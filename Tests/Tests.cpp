// Pruebas sin DAW: motor de audio, MIDI, estado y captura de la interfaz.
// Uso: AzATests [captura.png]
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <iostream>

namespace
{
    int failures = 0;
    void check (bool ok, const char* what)
    {
        std::cout << (ok ? "  OK    " : "  FALLO ") << what << std::endl;
        if (! ok) ++failures;
    }

    struct Result { float peak = 0, rms = 0; bool finite = true; };

    Result run (AzAMachineProcessor& p, int blocks, juce::MidiBuffer first = {}, float input = 0.0f)
    {
        Result r;
        double sum = 0;
        for (int b = 0; b < blocks; ++b)
        {
            juce::AudioBuffer<float> buffer (2, 512);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 512; ++i)
                    buffer.setSample (ch, i, input * std::sin (0.05f * (float) (b * 512 + i)));
            juce::MidiBuffer midi;
            if (b == 0) midi = first;
            p.processBlock (buffer, midi);
            for (int i = 0; i < 512; ++i)
            {
                const float v = buffer.getSample (0, i);
                r.finite = r.finite && std::isfinite (v);
                r.peak = juce::jmax (r.peak, std::abs (v));
                sum += v * v;
            }
        }
        r.rms = (float) std::sqrt (sum / (blocks * 512.0));
        return r;
    }

    void set (AzAMachineProcessor& p, const char* id, float v)
    {
        auto* param = p.apvts.getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (v));
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    AzAMachineProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);

    auto r = run (p, 200);
    check (r.finite && r.rms > 0.01f && r.peak < 1.5f, "reproduccion normal");

    set (p, "mode", (float) aza::ModeSync);
    const char* names[] = { "Baby", "Chirp", "Flare", "Tear", "Orbit", "Transform", "Freehand", "Reverse" };
    for (int i = 0; i < aza::NumPatterns; ++i)
    {
        set (p, "pattern", (float) i);
        r = run (p, 200);
        check (r.finite && r.rms > 0.005f && r.peak < 1.5f, names[i]);
    }

    set (p, "mode", (float) aza::ModeLatch);
    set (p, "play", 0.0f);
    run (p, 100);
    check (run (p, 50).rms < 0.001f, "disco parado = silencio");

    juce::MidiBuffer on;
    on.addEvent (juce::MidiMessage::noteOn (1, aza::firstPadNote + 1, (juce::uint8) 100), 10);
    check (run (p, 100, on).rms > 0.005f, "pad BABY por MIDI (nota 37)");

    juce::MidiBuffer off;
    off.addEvent (juce::MidiMessage::allNotesOff (1), 0);
    run (p, 100, off);
    set (p, "xfade", 0.0f);
    r = run (p, 100, {}, 0.5f);
    check (r.peak > 0.45f && r.peak < 0.55f, "crossfade deja pasar AUDIO IN");

    // grabar la entrada con SAMPLE
    p.toggleSampling();
    run (p, 100, {}, 0.5f);
    p.toggleSampling();
    run (p, 1);
    p.finishPendingWork();
    check (std::abs (p.thumbnail.getTotalLength() - 100 * 512 / 48000.0) < 0.02, "SAMPLE graba al disco");

    set (p, "pitch", 3.0f);
    p.toggleSlicing();
    juce::MemoryBlock state;
    p.getStateInformation (state);
    AzAMachineProcessor q;
    q.setStateInformation (state.getData(), (int) state.getSize());
    check (std::abs (q.apvts.getRawParameterValue ("pitch")->load() - 3.0f) < 0.01f && q.isSliced(), "estado: parametros y SLICE");
    check (std::abs (q.thumbnail.getTotalLength() - p.thumbnail.getTotalLength()) < 0.02, "estado: audio grabado");

    // cargar un WAV
    const auto wav = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("aza", ".wav");
    {
        std::unique_ptr<juce::OutputStream> stream = wav.createOutputStream();
        juce::WavAudioFormat format;
        auto writer = format.createWriterFor (stream, juce::AudioFormatWriterOptions()
                                                          .withSampleRate (44100.0).withNumChannels (1).withBitsPerSample (16));
        juce::AudioBuffer<float> tone (1, 44100);
        for (int i = 0; i < 44100; ++i) tone.setSample (0, i, 0.5f * std::sin (0.0627f * (float) i));
        writer->writeFromAudioSampleBuffer (tone, 0, 44100);
    }
    check (p.loadFile (wav) && std::abs (p.thumbnail.getTotalLength() - 1.0) < 0.01, "carga de WAV");
    check (! p.loadFile (juce::File()), "archivo inexistente rechazado");
    wav.deleteFile();

    if (argc > 1)
    {
        AzAMachineProcessor shown;
        shown.setPlayConfigDetails (2, 2, 48000.0, 512);
        shown.prepareToPlay (48000.0, 512);
        run (shown, 130, {}, 0.3f);
        std::unique_ptr<juce::AudioProcessorEditor> editor (shown.createEditor());
        editor->setSize (1040, 565);
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        const juce::File file = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (image, out);
    }

    std::cout << (failures == 0 ? "TODO CORRECTO" : "HAY FALLOS") << std::endl;
    return failures;
}
