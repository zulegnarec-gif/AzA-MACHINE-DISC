#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace aza;

struct AzAMachineProcessor::Settings
{
    int pattern, mode;
    float depth[NumPatterns];
    double ratio, cycleBeats, bpm, ppq, echoBeats;
    bool hostPlaying, hasHost, play, brake, reverse, hold, sync, oneShot, muteIn;
    float cutAttack, crossfade, fxMix;
};

namespace
{
    constexpr double cycleChoices[] = { 2.0, 1.0, 0.5, 0.25 };
    constexpr double echoChoices[]  = { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0 };
    constexpr double secondsPerTurn = 1.8; // 33 1/3 rpm

    void atomicAdd (std::atomic<float>& a, float v)
    {
        auto old = a.load();
        while (! a.compare_exchange_weak (old, old + v)) {}
    }

    double wrap (double x, double length)
    {
        x = std::fmod (x, length);
        return x < 0.0 ? x + length : x;
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout AzAMachineProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto choice = [&] (const char* id, const char* name, StringArray items, int def)
    {
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def));
    };
    auto number = [&] (const char* id, const char* name, float lo, float hi, float def)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
                                                           NormalisableRange<float> (lo, hi), def));
    };
    auto toggle = [&] (const char* id, const char* name, bool def)
    {
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def));
    };

    choice ("pattern", "Scratch Pattern", { "Baby", "Chirp", "Flare", "Tear", "Orbit", "Transform", "Freehand", "Reverse" }, Baby);
    choice ("mode",    "Scratch Mode",    { "Off", "Hold", "Latch", "Sync" }, ModeLatch);
    choice ("rate",    "Scratch Rate",    { "1/2", "1/4", "1/8", "1/16" }, 1);
    choice ("time",    "Echo Time",       { "1/16", "1/8", "3/16", "1/4", "3/8", "1/2" }, 2);
    number ("baby",   "Baby Depth",  0.0f, 1.0f, 0.5f);
    number ("chirp",  "Chirp Depth", 0.0f, 1.0f, 0.5f);
    number ("flare",  "Flare Depth", 0.0f, 1.0f, 0.3f);
    number ("tear",   "Tear Depth",  0.0f, 1.0f, 0.5f);
    number ("cut",    "Cut / Attack", 0.0f, 1.0f, 0.5f);
    number ("speed",  "Vinyl Speed", -50.0f, 50.0f, 0.0f);
    number ("pitch",  "Pitch",       -12.0f, 12.0f, 0.0f);
    number ("xfade",  "Crossfade",    0.0f, 1.0f, 0.667f);
    number ("fx",     "FX Dry/Wet",   0.0f, 1.0f, 0.0f);
    toggle ("play",    "Play",       true);
    toggle ("brake",   "Brake",      false);
    toggle ("reverse", "Reverse",    false);
    toggle ("sync",    "Host Sync",  true);
    toggle ("hold",    "Needle Hold", false);
    toggle ("oneshot", "One Shot",   false);
    toggle ("mutein",  "Mute Input", false);
    toggle ("rpm45",   "45 RPM",     false);
    return layout;
}

AzAMachineProcessor::AzAMachineProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "AZA_DISC", createLayout())
{
    formatManager.registerBasicFormats();
    makeDemoSample();
    startTimerHz (30);
}

AzAMachineProcessor::~AzAMachineProcessor() { stopTimer(); }

bool AzAMachineProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo())
            && l.getMainInputChannelSet() == out;
}

void AzAMachineProcessor::prepareToPlay (double sampleRate, int)
{
    hostRate = sampleRate;
    {
        const juce::ScopedLock l (poolLock); // el temporizador puede estar copiando la grabación
        recordState = Idle;
        recordRate = sampleRate;
        recordBuffer.setSize (2, (int) (sampleRate * 10.0));
    }
    delayBuffer.setSize (2, (int) (sampleRate * 4.0));
    delayBuffer.clear();
    delayWrite = 0;
    delaySamples = (float) (sampleRate * 0.375);
    motor = 0.0;
    gateEnv = 1.0f;
    heldCuePads = heldPatternPads = 0;
    padHeld.fill (false);
    for (auto& p : uiPadDown) p = false;
}

//==============================================================================
// Gestión de la muestra
void AzAMachineProcessor::setSample (Sample::Ptr s)
{
    {
        const juce::ScopedLock l (poolLock);
        pool.add (s);
    }
    {
        const juce::SpinLock::ScopedLockType l (sampleLock);
        sharedSample = s;
    }
    const int channels = s->buffer.getNumChannels(), length = s->buffer.getNumSamples();
    thumbnail.reset (channels, s->sampleRate, length);
    thumbnail.addBlock (0, s->buffer, 0, length);
}

AzAMachineProcessor::Sample::Ptr AzAMachineProcessor::getSample() const
{
    const juce::SpinLock::ScopedLockType l (sampleLock);
    return sharedSample;
}

void AzAMachineProcessor::makeDemoSample()
{
    // Golpes sintéticos para que el plugin suene nada más insertarlo
    Sample::Ptr s = new Sample();
    s->sampleRate = 44100.0;
    s->buffer.setSize (1, (int) (44100 * 3.6));
    auto* d = s->buffer.getWritePointer (0);
    juce::Random rng (1234);
    const int step = s->buffer.getNumSamples() / 8;

    for (int i = 0; i < s->buffer.getNumSamples(); ++i)
    {
        const int hit = juce::jmin (7, i / step);
        const float t = (float) (i - hit * step) / 44100.0f;
        const float env = std::exp (-t * (hit % 2 == 0 ? 9.0f : 14.0f));
        const float freq = 110.0f * (float) (1 + (hit * 3) % 5);
        const float tone = std::sin (6.2831853f * freq * t) + 0.5f * std::sin (6.2831853f * freq * 2.02f * t);
        d[i] = env * (0.35f * tone + 0.25f * (rng.nextFloat() * 2.0f - 1.0f)) * juce::jmin (1.0f, t * 400.0f);
    }
    computeCues (*s, false);
    setSample (s);
}

bool AzAMachineProcessor::loadFile (const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples < 8 || reader->sampleRate <= 0.0)
        return false;

    const int length = (int) juce::jmin ((juce::int64) (reader->sampleRate * 600.0), reader->lengthInSamples);
    Sample::Ptr s = new Sample();
    s->sampleRate = reader->sampleRate;
    s->buffer.setSize (juce::jmin (2, (int) reader->numChannels), length);
    if (! reader->read (&s->buffer, 0, length, 0, true, true))
        return false;

    computeCues (*s, sliced.load());
    setSample (s);
    const juce::ScopedLock l (poolLock);
    sampleFile = file;
    sampleIsRecording = false;
    return true;
}

// Puntos de cue: divisiones iguales, o los ataques más fuertes si SLICE está activo
void AzAMachineProcessor::computeCues (const Sample& s, bool useTransients)
{
    const int length = s.buffer.getNumSamples();
    juce::Array<int> starts;

    if (useTransients)
    {
        constexpr int hop = 512;
        juce::Array<std::pair<float, int>> onsets;
        float previous = 0.0f;
        for (int i = 0; i + hop <= length; i += hop)
        {
            const float level = s.buffer.getRMSLevel (0, i, hop);
            if (level - previous > 0.02f)
                onsets.add ({ level - previous, i });
            previous = level;
        }
        std::sort (onsets.begin(), onsets.end(), [] (auto& a, auto& b) { return a.first > b.first; });

        const int minimumGap = (int) (s.sampleRate * 0.08);
        starts.add (0);
        for (auto& o : onsets)
        {
            if (starts.size() >= numCues) break;
            bool farEnough = true;
            for (int x : starts) farEnough = farEnough && std::abs (x - o.second) >= minimumGap;
            if (farEnough) starts.add (o.second);
        }
        starts.sort();
    }

    for (int i = 0; i < numCues; ++i)
        cues[(size_t) i] = (useTransients && i < starts.size()) ? (double) starts[i] / length
                                                                : (double) i / numCues;
}

void AzAMachineProcessor::toggleSlicing()
{
    sliced = ! sliced.load();
    if (auto s = getSample())
        computeCues (*s, sliced.load());
}

void AzAMachineProcessor::toggleSampling()
{
    int expected = Idle;
    if (recordState.compare_exchange_strong (expected, Recording))
        return;
    expected = Recording;
    recordState.compare_exchange_strong (expected, StopRequested);
}

void AzAMachineProcessor::setCueHere (int cue)
{
    if (cue >= 0 && cue < numCues)
        cues[(size_t) cue] = (double) uiPosition.load();
}

void AzAMachineProcessor::timerCallback()
{
    if (recordState.load (std::memory_order_acquire) == Ready)
    {
        const juce::ScopedLock recordGuard (poolLock);
        if (recordPos > 512)
        {
            Sample::Ptr s = new Sample();
            s->sampleRate = recordRate;
            s->buffer.setSize (2, recordPos);
            for (int ch = 0; ch < 2; ++ch)
                s->buffer.copyFrom (ch, 0, recordBuffer, ch, 0, recordPos);
            computeCues (*s, sliced.load());
            setSample (s);
            const juce::ScopedLock l (poolLock);
            sampleIsRecording = true;
            sampleFile = juce::File();
        }
        recordState = Idle;
    }

    const int pattern = patternToPublish.exchange (-1);
    if (pattern >= 0)
        setParam ("pattern", (float) pattern);

    const juce::ScopedLock l (poolLock);
    for (int i = pool.size(); --i >= 0;)
        if (pool.getObjectPointerUnchecked (i)->getReferenceCount() == 1)
            pool.remove (i);
}

void AzAMachineProcessor::setParam (const juce::String& id, float value)
{
    if (auto* p = apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    }
}

//==============================================================================
// Eventos desde la interfaz
void AzAMachineProcessor::pushEvent (UiEvent e)
{
    const auto scope = fifo.write (1);
    if (scope.blockSize1 > 0)
        events[(size_t) scope.startIndex1] = e;
}

void AzAMachineProcessor::padEvent (int pad, bool down)             { pushEvent ({ pad, -1, down }); }
void AzAMachineProcessor::selectPattern (int pattern, bool down)    { pushEvent ({ -1, pattern, down }); }
void AzAMachineProcessor::setPlatterTouched (bool t)                { platterTouched = t; }
void AzAMachineProcessor::dragPlatter (float seconds)               { atomicAdd (platterDrag, seconds); }

//==============================================================================
// Hilo de audio
void AzAMachineProcessor::setEngaged (bool shouldEngage)
{
    if (engaged != shouldEngage)
    {
        engaged = shouldEngage;
        needsAnchor = true;
        internalPhase = 0.0;
    }
}

void AzAMachineProcessor::jumpTo (double newPosition)
{
    fadeFrom = position;
    fadeLeft = 256;
    position = manualTarget = newPosition;
    needsAnchor = true;
    oneShotDone = false;
}

// pad >= 0: pad físico. pad < 0: LED de técnica, codificado como -1 - pattern.
void AzAMachineProcessor::handlePad (int pad, bool down, const Settings& s)
{
    int pattern = pad < 0 ? -1 - pad : padInfo (pad).pattern;
    const int cue = pad < 0 ? -1 : padInfo (pad).cue;

    if (pad >= 0)
    {
        if (padHeld[(size_t) pad] == down) return;
        padHeld[(size_t) pad] = down;
        uiPadDown[(size_t) pad] = down;
    }

    if (cue >= 0)
    {
        heldCuePads = juce::jmax (0, heldCuePads + (down ? 1 : -1));
        if (down && audioSample != nullptr)
            jumpTo (cues[(size_t) cue].load() * audioSample->buffer.getNumSamples());
        return;
    }

    heldPatternPads = juce::jmax (0, heldPatternPads + (down ? 1 : -1));
    if (down)
    {
        const bool same = pattern == activePattern;
        activePattern = pattern;
        patternToPublish = pattern;
        needsAnchor = true;
        if (s.mode == ModeLatch) setEngaged (! (engaged && same));
        if (s.mode == ModeHold)  setEngaged (true);
    }
    else if (s.mode == ModeHold && heldPatternPads == 0)
    {
        setEngaged (false);
    }
}

void AzAMachineProcessor::handleMidi (const juce::MidiMessage& m, const Settings& s)
{
    if (m.isNoteOnOrOff())
    {
        const int pad = m.getNoteNumber() - firstPadNote;
        if (pad >= 0 && pad < numPads)
            handlePad (pad, m.isNoteOn(), s);
    }
    else if (m.isController() && m.getControllerNumber() == 1) // rueda de modulación = Freehand
    {
        const int value = m.getControllerValue();
        if (lastModWheel >= 0)
            atomicAdd (platterDrag, (float) (value - lastModWheel) / 127.0f);
        lastModWheel = value;
    }
    else if (m.isPitchWheel()) // empujón al plato
    {
        pitchBend = (float) (m.getPitchWheelValue() - 8192) / 8192.0f;
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        for (int i = 0; i < numPads; ++i) handlePad (i, false, s);
        setEngaged (false);
    }
}

void AzAMachineProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);
    if (numSamples == 0 || buffer.getNumChannels() == 0 || delayBuffer.getNumSamples() == 0)
        return;

    {
        const juce::SpinLock::ScopedTryLockType l (sampleLock);
        if (l.isLocked() && audioSample != sharedSample)
        {
            audioSample = sharedSample; // el pool mantiene viva la anterior
            position = manualTarget = fadeFrom = 0.0;
            fadeLeft = 0;
            needsAnchor = true;
            oneShotDone = false;
        }
    }

    // Medidor AUDIO IN
    const float peak = buffer.getMagnitude (0, numSamples);
    const int w = scopeWrite.load();
    inputScope[(size_t) w] = peak;
    scopeWrite = (w + 1) % scopeSize;

    // Grabación de la entrada (botón SAMPLE)
    const int state = recordState.load (std::memory_order_acquire);
    if (state == Recording || state == StopRequested)
    {
        const int n = state == Recording ? juce::jmin (numSamples, recordBuffer.getNumSamples() - recordPos) : 0;
        for (int ch = 0; ch < 2; ++ch)
            if (n > 0)
                recordBuffer.copyFrom (ch, recordPos, buffer, juce::jmin (ch, buffer.getNumChannels() - 1), 0, n);
        recordPos += n;
        if (state == StopRequested || recordPos >= recordBuffer.getNumSamples())
            recordState.store (Ready, std::memory_order_release);
    }
    else if (state == Idle)
    {
        recordPos = 0;
    }

    // Parámetros
    auto value = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    Settings s {};
    s.pattern = (int) value ("pattern");
    s.mode = (int) value ("mode");
    const float baby = value ("baby"), flare = value ("flare");
    s.depth[Baby] = s.depth[Transform] = s.depth[Freehand] = s.depth[Reverse] = baby;
    s.depth[Chirp] = value ("chirp");
    s.depth[Flare] = s.depth[Orbit] = flare;
    s.depth[Tear] = value ("tear");
    s.cycleBeats = cycleChoices[(int) value ("rate")];
    s.echoBeats = echoChoices[(int) value ("time")];
    s.play = value ("play") > 0.5f;       s.brake = value ("brake") > 0.5f;
    s.reverse = value ("reverse") > 0.5f; s.hold = value ("hold") > 0.5f;
    s.sync = value ("sync") > 0.5f;       s.oneShot = value ("oneshot") > 0.5f;
    s.muteIn = value ("mutein") > 0.5f;
    s.cutAttack = value ("cut");
    s.crossfade = value ("xfade");
    s.fxMix = value ("fx");
    s.ratio = (1.0 + value ("speed") / 100.0) * std::pow (2.0, value ("pitch") / 12.0)
                * (value ("rpm45") > 0.5f ? 1.35 : 1.0);
    s.bpm = 120.0;

    if (auto* head = getPlayHead())
        if (auto info = head->getPosition())
        {
            if (auto bpm = info->getBpm()) s.bpm = juce::jlimit (30.0, 300.0, *bpm);
            if (auto ppq = info->getPpqPosition()) { s.ppq = *ppq; s.hasHost = true; }
            s.hostPlaying = info->getIsPlaying();
        }

    if (s.pattern != lastParamPattern) // cambio por automatización o LED
    {
        lastParamPattern = activePattern = s.pattern;
        needsAnchor = true;
    }
    if (s.mode == ModeSync) setEngaged (true);
    if (s.mode == ModeOff)  setEngaged (false);

    // Eventos de la interfaz
    {
        const auto scope = fifo.read (fifo.getNumReady());
        scope.forEach ([&] (int i)
        {
            const auto e = events[(size_t) i];
            handlePad (e.pad >= 0 ? e.pad : -1 - e.pattern, e.down, s);
        });
    }

    // MIDI con precisión de muestra
    int done = 0;
    for (const auto metadata : midi)
    {
        const int at = juce::jlimit (done, numSamples, metadata.samplePosition);
        if (at > done) { renderSegment (buffer, done, at - done, s); done = at; }
        handleMidi (metadata.getMessage(), s);
    }
    if (done < numSamples)
        renderSegment (buffer, done, numSamples - done, s);
}

void AzAMachineProcessor::renderSegment (juce::AudioBuffer<float>& buffer, int start, int num, const Settings& s)
{
    if (audioSample == nullptr) return;

    const auto& source = audioSample->buffer;
    const int length = source.getNumSamples();
    const int outputs = juce::jmin (2, buffer.getNumChannels());
    const double step = audioSample->sampleRate / hostRate;
    const double samplesPerBeat = hostRate * 60.0 / s.bpm;

    const bool touched = platterTouched.load();
    if (touched && ! wasTouched) manualTarget = position;
    if (! touched && wasTouched) needsAnchor = true;
    wasTouched = touched;

    const float drag = platterDrag.exchange (0.0f);
    const double dragPerSample = (double) drag * audioSample->sampleRate / num;
    const bool manual = touched || std::abs (drag) > 0.0f;
    if (manual && ! touched) manualTarget = position; // rueda MIDI

    if (! s.play || ! s.oneShot) oneShotDone = false;
    const bool hostStopped = s.sync && s.hasHost && ! s.hostPlaying;
    const bool motorOn = (s.play && ! hostStopped && ! oneShotDone) || heldCuePads > 0;
    const double motorTarget = (motorOn && ! s.brake) ? 1.0 : 0.0;
    // arranque rápido y frenada tipo vinilo
    const double motorCoef = 1.0 - std::exp (-1.0 / (hostRate * (s.brake ? 0.25 : 0.02)));
    const double followCoef = 1.0 - std::exp (-1.0 / (hostRate * 0.001));
    const double dragCoef = 1.0 - std::exp (-1.0 / (hostRate * 0.008));
    const float gateCoef = 1.0f - std::exp (-1.0f / (float) (hostRate * 0.0001 * std::pow (200.0, (double) s.cutAttack)));
    const float mixCoef = 1.0f - std::exp (-1.0f / (float) (hostRate * 0.01));

    const float inTarget = s.muteIn ? 0.0f : juce::jmin (1.0f, 2.0f * (1.0f - s.crossfade));
    const float discTarget = juce::jmin (1.0f, 2.0f * s.crossfade);
    const float delayTarget = (float) juce::jlimit (1.0, (double) delayBuffer.getNumSamples() - 2.0,
                                                    s.echoBeats * samplesPerBeat);

    // con el DAW parado, los patrones solo suenan mientras se mantiene un pad
    const bool allowed = heldPatternPads > 0 || (s.mode == ModeSync ? motorOn : ! hostStopped);
    const bool usePattern = engaged && allowed && ! manual && ! s.hold
                             && activePattern != Freehand && activePattern != Reverse;
    const double cycles = activePattern == Transform ? s.cycleBeats * 2.0 : s.cycleBeats;
    const bool lockToHost = s.sync && s.hasHost && s.hostPlaying;
    const double stroke = cycles * samplesPerBeat * step * s.depth[activePattern] * s.ratio;

    for (int i = start; i < start + num; ++i)
    {
        motor += (motorTarget - motor) * motorCoef;
        const double previous = position;
        float gateTarget = 1.0f;

        if (manual)
        {
            needsAnchor = true;
            manualTarget += dragPerSample;
            position += (manualTarget - position) * dragCoef;
        }
        else if (s.hold)
        {
            // aguja detenida
        }
        else if (usePattern)
        {
            double phase = lockToHost ? (s.ppq + i / samplesPerBeat) / cycles : internalPhase;
            phase -= std::floor (phase);
            internalPhase += 1.0 / (cycles * samplesPerBeat);

            const double offset = stroke * patternOffset (activePattern, phase);
            if (needsAnchor) { anchor = position - offset; needsAnchor = false; }
            position += (anchor + offset - position) * followCoef;
            gateTarget = (float) patternGate (activePattern, phase);
        }
        else
        {
            needsAnchor = true;
            const bool backwards = s.reverse || (engaged && activePattern == Reverse);
            position += step * s.ratio * (1.0 + 0.5 * pitchBend) * motor * (backwards ? -1.0 : 1.0);

            if (s.oneShot && heldCuePads == 0 && (position >= length || position < 0.0))
                oneShotDone = true;
        }

        const double speed = (position - previous) / step; // 1.0 = velocidad normal
        lastSpeed = speed;

        // mantiene las referencias dentro de la muestra sin provocar saltos
        const double wrapped = wrap (position, (double) length);
        const double shift = wrapped - position;
        position = wrapped;
        anchor += shift;
        manualTarget += shift;

        gateEnv += (gateTarget - gateEnv) * gateCoef;
        inputGain += (inTarget - inputGain) * mixCoef;
        discGain += (discTarget - discGain) * mixCoef;
        fxGain += (s.fxMix - fxGain) * mixCoef;
        delaySamples += (delayTarget - delaySamples) * mixCoef * 0.1f;

        // un disco quieto no suena
        const float level = gateEnv * discGain * (float) juce::jmin (1.0, std::abs (speed) * 8.0);

        double readDelay = delayWrite - (double) delaySamples;
        if (readDelay < 0.0) readDelay += delayBuffer.getNumSamples();

        for (int ch = 0; ch < outputs; ++ch)
        {
            const float* data = source.getReadPointer (juce::jmin (ch, source.getNumChannels() - 1));
            float disc = hermite (data, length, position);

            if (fadeLeft > 0)
            {
                const float old = (float) fadeLeft / 256.0f;
                disc = disc * (1.0f - old) + old * hermite (data, length, wrap (fadeFrom, (double) length));
            }
            disc *= level;

            const float echo = hermite (delayBuffer.getReadPointer (ch), delayBuffer.getNumSamples(), readDelay);
            delayBuffer.setSample (ch, delayWrite, disc + echo * 0.4f);

            float* out = buffer.getWritePointer (ch);
            out[i] = out[i] * inputGain + disc + echo * fxGain;
        }

        if (fadeLeft > 0) { --fadeLeft; fadeFrom += step * s.ratio; }
        delayWrite = (delayWrite + 1) % delayBuffer.getNumSamples();
        angle += speed / hostRate / secondsPerTurn * juce::MathConstants<double>::twoPi;
    }

    angle = std::fmod (angle, juce::MathConstants<double>::twoPi);
    uiAngle = (float) angle;
    uiPosition = (float) (position / length);
    uiMoving = std::abs (lastSpeed) > 0.01;
    uiEngaged = engaged;
    uiPattern = activePattern;
}

//==============================================================================
// Estado
void AzAMachineProcessor::getStateInformation (juce::MemoryBlock& data)
{
    auto state = apvts.copyState();
    for (int i = 0; i < numCues; ++i)
        state.setProperty ("cue" + juce::String (i), cues[(size_t) i].load(), nullptr);
    state.setProperty ("sliced", sliced.load(), nullptr);

    juce::File file;
    bool recorded;
    {
        const juce::ScopedLock l (poolLock);
        file = sampleFile;
        recorded = sampleIsRecording;
    }
    state.setProperty ("file", file.getFullPathName(), nullptr);
    state.removeProperty ("audio", nullptr);

    // Lo grabado con SAMPLE no existe en disco: se guarda dentro del proyecto como FLAC
    if (recorded)
        if (auto s = getSample())
        {
            juce::MemoryBlock flac;
            std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::MemoryOutputStream> (flac, false);
            juce::FlacAudioFormat format;
            if (auto writer = format.createWriterFor (stream, juce::AudioFormatWriterOptions()
                                                                  .withSampleRate (s->sampleRate)
                                                                  .withNumChannels (s->buffer.getNumChannels())
                                                                  .withBitsPerSample (24)))
            {
                writer->writeFromAudioSampleBuffer (s->buffer, 0, s->buffer.getNumSamples());
                writer.reset();
                state.setProperty ("audio", flac.toBase64Encoding(), nullptr);
            }
        }

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, data);
}

void AzAMachineProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto state = juce::ValueTree::fromXml (*xml);
    apvts.replaceState (state);
    sliced = (bool) state.getProperty ("sliced", false);

    const juce::String audio = state.getProperty ("audio").toString();
    const juce::String path = state.getProperty ("file").toString();

    if (audio.isNotEmpty())
    {
        juce::MemoryBlock flac;
        if (flac.fromBase64Encoding (audio))
        {
            juce::FlacAudioFormat format;
            std::unique_ptr<juce::AudioFormatReader> reader (
                format.createReaderFor (new juce::MemoryInputStream (flac, true), true));
            if (reader != nullptr && reader->lengthInSamples > 8)
            {
                Sample::Ptr s = new Sample();
                s->sampleRate = reader->sampleRate;
                s->buffer.setSize ((int) reader->numChannels, (int) reader->lengthInSamples);
                reader->read (&s->buffer, 0, s->buffer.getNumSamples(), 0, true, true);
                setSample (s);
                const juce::ScopedLock l (poolLock);
                sampleIsRecording = true;
                sampleFile = juce::File();
            }
        }
    }
    else if (juce::File::isAbsolutePath (path) && ! loadFile (juce::File (path)))
    {
        // archivo movido o borrado: se conserva la ruta para no perderla al volver a guardar
        const juce::ScopedLock l (poolLock);
        sampleFile = juce::File (path);
        sampleIsRecording = false;
    }

    for (int i = 0; i < numCues; ++i)
        cues[(size_t) i] = (double) state.getProperty ("cue" + juce::String (i), (double) i / numCues);
}

juce::AudioProcessorEditor* AzAMachineProcessor::createEditor() { return new AzAMachineEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()        { return new AzAMachineProcessor(); }
