#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include "PadMap.h"

class AzAMachineProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    // Muestra inmutable: se crea en el hilo de mensajes y el audio solo la lee.
    struct Sample : public juce::ReferenceCountedObject
    {
        using Ptr = juce::ReferenceCountedObjectPtr<Sample>;
        juce::AudioBuffer<float> buffer;
        double sampleRate = 44100.0;
    };

    AzAMachineProcessor();
    ~AzAMachineProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                        { return true; }
    const juce::String getName() const override            { return JucePlugin_Name; }
    bool acceptsMidi() const override                      { return true; }
    bool producesMidi() const override                     { return false; }
    double getTailLengthSeconds() const override           { return 2.0; }
    int getNumPrograms() override                          { return 1; }
    int getCurrentProgram() override                       { return 0; }
    void setCurrentProgram (int) override                  {}
    const juce::String getProgramName (int) override       { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- API para la interfaz (hilo de mensajes) ----
    bool loadFile (const juce::File&);
    void toggleSampling();                 // botón SAMPLE: graba AUDIO IN al disco
    bool isSampling() const                { return recordState.load() != Idle; }
    void toggleSlicing();                  // botón SLICE
    bool isSliced() const                  { return sliced.load(); }
    void padEvent (int pad, bool down);    // clic en pad
    void selectPattern (int pattern, bool down); // LEDs BABY/CHIRP/FLARE/TEAR/TRANSFORM
    void setCueHere (int cue);             // clic derecho en un pad de cue
    void setPlatterTouched (bool);
    void dragPlatter (float seconds);
    double getCue (int i) const            { return cues[(size_t) i].load(); }
    void finishPendingWork()               { timerCallback(); }

    juce::AudioProcessorValueTreeState apvts;
    juce::AudioFormatManager formatManager;
    juce::AudioThumbnailCache thumbnailCache { 4 };
    juce::AudioThumbnail thumbnail { 64, formatManager, thumbnailCache };

    // ---- Lecturas para animación ----
    std::atomic<float> uiPosition { 0.0f };     // 0..1 en la muestra
    std::atomic<float> uiAngle { 0.0f };        // radianes del plato
    std::atomic<bool>  uiMoving { false };
    std::atomic<bool>  uiEngaged { false };
    std::atomic<int>   uiPattern { 0 };
    std::array<std::atomic<bool>, aza::numPads> uiPadDown {};
    static constexpr int scopeSize = 200;
    std::array<std::atomic<float>, scopeSize> inputScope {};
    std::atomic<int> scopeWrite { 0 };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void setSample (Sample::Ptr);
    Sample::Ptr getSample() const;
    void makeDemoSample();
    void computeCues (const Sample&, bool useTransients);

    struct Settings;                        // parámetros leídos una vez por bloque
    void handlePad (int pad, bool down, const Settings&);
    void handleMidi (const juce::MidiMessage&, const Settings&);
    void renderSegment (juce::AudioBuffer<float>&, int start, int num, const Settings&);
    void jumpTo (double position);
    void setEngaged (bool);
    void setParam (const juce::String& id, float value);

    // muestra: intercambio con SpinLock; el pool evita liberar memoria en el hilo de audio
    mutable juce::SpinLock sampleLock;
    Sample::Ptr sharedSample, audioSample;
    juce::CriticalSection poolLock;
    juce::ReferenceCountedArray<Sample> pool;
    juce::File sampleFile;
    bool sampleIsRecording = false;

    std::array<std::atomic<double>, aza::numCues> cues {};
    std::atomic<bool> sliced { false };

    // cola sin bloqueos GUI -> audio
    struct UiEvent { int pad; int pattern; bool down; };
    juce::AbstractFifo fifo { 64 };
    std::array<UiEvent, 64> events {};
    void pushEvent (UiEvent);

    std::atomic<bool> platterTouched { false };
    std::atomic<float> platterDrag { 0.0f };
    std::atomic<int> patternToPublish { -1 };

    // grabación
    enum RecordState { Idle, Recording, StopRequested, Ready };
    std::atomic<int> recordState { Idle };
    juce::AudioBuffer<float> recordBuffer;
    int recordPos = 0;
    double recordRate = 44100.0;

    // ---- estado exclusivo del hilo de audio ----
    double hostRate = 44100.0;
    double position = 0.0, anchor = 0.0, fadeFrom = 0.0, manualTarget = 0.0;
    double internalPhase = 0.0, angle = 0.0, motor = 0.0, lastSpeed = 0.0;
    int fadeLeft = 0;
    float gateEnv = 1.0f, inputGain = 1.0f, discGain = 1.0f, fxGain = 0.0f;
    int activePattern = aza::Baby, lastParamPattern = -1;
    bool engaged = false, needsAnchor = true, wasTouched = false, oneShotDone = false;
    int heldCuePads = 0, heldPatternPads = 0;
    std::array<bool, aza::numPads> padHeld {};
    int lastModWheel = -1;
    float pitchBend = 0.0f;

    juce::AudioBuffer<float> delayBuffer;
    int delayWrite = 0;
    float delaySamples = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AzAMachineProcessor)
};
