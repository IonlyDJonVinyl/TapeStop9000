#include <juce_audio_basics/juce_audio_basics.h>

#include "DSP/BeatLooper.h"
#include "DSP/RisingEdgeTrigger.h"
#include "DSP/TapeStopEngine.h"
#include "DSP/WowFlutter.h"
#include "PluginProcessor.h"
#include "FactoryPresets.h"
#include "AudioAudit.h"
#include "ProductionProbes.h"
#include "ReleaseCheck.h"

#include <cstdint>
#include <cmath>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace
{
struct TestContext
{
    int failures = 0;
    int reportedFailures = 0;

    void expect (bool condition, const std::string& message)
    {
        if (condition)
            return;

        ++failures;
        if (reportedFailures++ < 8)
            std::cerr << "FAIL: " << message << '\n';
    }

    void expectNear (float actual, float expected, float tolerance, const std::string& message)
    {
        if (std::abs (actual - expected) <= tolerance)
            return;

        ++failures;
        if (reportedFailures++ < 8)
        {
            std::cerr << "FAIL: " << message
                      << " (expected " << expected << ", got " << actual << ")\n";
        }
    }
};

enum class Signal
{
    impulse,
    tonal,
    pseudoRandom
};

const char* signalName (Signal signal)
{
    switch (signal)
    {
        case Signal::impulse:      return "impulse";
        case Signal::tonal:        return "tonal";
        case Signal::pseudoRandom: return "pseudo-random";
    }

    return "unknown";
}

float makeSample (Signal signal, int channel, int absoluteSample, double sampleRate)
{
    if (signal == Signal::impulse)
        return absoluteSample == channel * 17 ? 0.8f - channel * 0.1f : 0.0f;

    const float time = static_cast<float> (absoluteSample / sampleRate);

    if (signal == Signal::pseudoRandom)
    {
        std::uint32_t hash = static_cast<std::uint32_t> (absoluteSample + 1) * 0x9e3779b9u;
        hash ^= static_cast<std::uint32_t> (channel + 1) * 0x85ebca6bu;
        hash ^= hash >> 16;
        hash *= 0x7feb352du;
        hash ^= hash >> 15;
        return (static_cast<float> (hash & 0xffffu) / 32767.5f - 1.0f) * 0.7f;
    }

    const float tone = std::sin (juce::MathConstants<float>::twoPi * (127.0f + channel * 43.0f) * time);
    const float wobble = std::sin (juce::MathConstants<float>::twoPi * 1.7f * time);
    return 0.11f + tone * 0.53f + wobble * 0.09f;
}

void verifyRisingEdgeTrigger (TestContext& context)
{
    RisingEdgeTrigger trigger;

    context.expect (! trigger.consume (false), "an inactive trigger must not fire");
    context.expect (  trigger.consume (true),  "the first active block must fire");
    context.expect (! trigger.consume (true),  "a held trigger must not fire again");
    context.expect (! trigger.consume (true),  "a held trigger must remain consumed");
    context.expect (! trigger.consume (false), "releasing a trigger must not fire");
    context.expect (  trigger.consume (true),  "a second rising edge must fire");

    trigger.reset (true);
    context.expect (! trigger.consume (true), "resetting active state must not manufacture an edge");
    trigger.reset();
    context.expect (  trigger.consume (true), "resetting inactive state must permit the next edge");
}

void fill (juce::AudioBuffer<float>& buffer, float value)
{
    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        juce::FloatVectorOperations::fill (buffer.getWritePointer (channel), value, buffer.getNumSamples());
}

float maxAbsoluteValue (const juce::AudioBuffer<float>& buffer)
{
    float maximum = 0.0f;
    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        maximum = juce::jmax (maximum, buffer.getMagnitude (channel, 0, buffer.getNumSamples()));
    return maximum;
}

bool isFinite (const juce::AudioBuffer<float>& buffer)
{
    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
            if (! std::isfinite (buffer.getReadPointer (channel)[sample]))
                return false;
    return true;
}

void verifyTapeStateTransitions (TestContext& context)
{
    constexpr double sampleRate = 100.0;
    constexpr int blockSize = 8;

    TapeStopEngine engine;
    DualCurveModel curves;
    engine.setCurves (&curves);
    engine.prepare (sampleRate, blockSize, 1);
    engine.setStopTimeSeconds (0.20f);
    engine.setStartTimeSeconds (0.20f);
    engine.setInertia (0.0f);

    juce::AudioBuffer<float> block (1, blockSize);
    fill (block, 0.5f);
    engine.setKill (true);
    engine.process (block);
    context.expect (engine.getState() == TapeStopEngine::State::Stopping,
                    "pressing STOP must enter the stopping state");
    context.expect (isFinite (block), "the first STOP block must remain finite");

    // Holding STOP must continue the active ramp, rather than restarting the
    // phase on every process callback.
    const float firstRate = engine.getCurrentRate();
    engine.setKill (true);
    fill (block, 0.5f);
    engine.process (block);
    context.expect (engine.getCurrentRate() < firstRate,
                    "a held STOP must continue decreasing the current rate");

    for (int i = 0; i < 16; ++i)
    {
        fill (block, 0.5f);
        engine.process (block);
    }
    context.expect (engine.getState() == TapeStopEngine::State::Stopped,
                    "a completed STOP curve must reach stopped");
    context.expectNear (engine.getCurrentRate(), 0.0f, 0.02f,
                        "a completed STOP curve must settle near zero rate");

    engine.setKill (false);
    context.expect (engine.getState() == TapeStopEngine::State::Starting,
                    "releasing STOP must start the restart curve");
    engine.setKill (true);
    context.expect (engine.getState() == TapeStopEngine::State::Stopping,
                    "STOP during START must deterministically re-enter stopping");

    engine.triggerStart();
    context.expect (engine.getState() == TapeStopEngine::State::Starting,
                    "the host START trigger must enter starting from any state");
    for (int i = 0; i < 16; ++i)
    {
        fill (block, 0.5f);
        engine.process (block);
        context.expect (isFinite (block), "START processing must never produce NaN or infinity");
    }
    context.expect (engine.getState() == TapeStopEngine::State::Normal,
                    "a completed START curve must return to normal playback");
}

void verifyWowFlutterHistoryContinuity (TestContext& context)
{
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 64;

    // Clean playback must keep a usable delay history for the first wow block.
    {
        WowFlutter character;
        character.prepare (sampleRate, blockSize, 1);
        juce::AudioBuffer<float> buffer (1, blockSize);

        for (int block = 0; block < 20; ++block)
        {
            fill (buffer, 0.25f);
            character.process (buffer);
        }

        character.setWow (1.0f);
        fill (buffer, 0.75f);
        character.process (buffer);
        context.expectNear (buffer.getReadPointer (0)[0], 0.25f, 1.0e-4f,
                            "wow enabled after clean playback must read primed history");
    }

    // Silent blocks must overwrite old history; otherwise audio returning from
    // silence leaks the pre-silence buffer into the modulated output.
    {
        WowFlutter character;
        character.prepare (sampleRate, blockSize, 1);
        character.setWow (1.0f);
        juce::AudioBuffer<float> buffer (1, blockSize);

        for (int block = 0; block < 20; ++block)
        {
            fill (buffer, 0.25f);
            character.process (buffer);
        }
        for (int block = 0; block < 20; ++block)
        {
            fill (buffer, 0.0f);
            character.process (buffer);
        }

        fill (buffer, 0.75f);
        character.process (buffer);
        context.expectNear (maxAbsoluteValue (buffer), 0.0f, 1.0e-4f,
                            "audio after silence must not read stale modulated history");
    }
}

void verifyBeatLooperTransportValidity (TestContext& context)
{
    constexpr double sampleRate = 100.0;
    constexpr int blockSize = 100;

    // PPQ 0 is the first beat of the timeline, not an absent playhead. The
    // looper must therefore arm for beat 1 instead of capturing immediately.
    BeatLooper looper;
    looper.prepare (sampleRate, 1);
    looper.setBpm (60.0);
    looper.setLengthInBeats (1.0);
    looper.setPlayheadPpq (std::optional<double> { 0.0 });
    looper.setHostPlaying (true);
    looper.setActive (true);
    context.expect (looper.isWaiting(), "PPQ zero must arm quantized capture");
    context.expect (! looper.isCapturing(), "PPQ zero must not capture immediately");

    juce::AudioBuffer<float> waitingBuffer (1, blockSize);
    fill (waitingBuffer, 0.25f);
    looper.process (waitingBuffer);
    context.expect (looper.isWaiting(), "capture must wait until the next PPQ beat");
    context.expectNear (waitingBuffer.getReadPointer (0)[0], 0.25f, 1.0e-6f,
                        "armed looper must pass through while waiting");

    juce::AudioBuffer<float> boundaryBuffer (1, 1);
    fill (boundaryBuffer, 0.5f);
    looper.process (boundaryBuffer);
    context.expect (looper.isCapturing(), "capture must begin at the PPQ boundary");
    context.expectNear (boundaryBuffer.getReadPointer (0)[0], 0.5f, 1.0e-6f,
                        "boundary capture must pass through the input sample");

    BeatLooper fallbackLooper;
    fallbackLooper.prepare (sampleRate, 1);
    fallbackLooper.setBpm (60.0);
    fallbackLooper.setPlayheadPpq (std::nullopt);
    fallbackLooper.setActive (true);
    context.expect (fallbackLooper.isCapturing(), "absent PPQ must use immediate capture fallback");
    context.expect (! fallbackLooper.isWaiting(), "absent PPQ must not queue a beat boundary");
}

void verifyBeatLooperLengthAndTempoSafety (TestContext& context)
{
    constexpr double sampleRate = 100.0;

    // A 1-beat loop at 60 BPM is 100 samples.  Once captured, selecting a
    // different pad must not change the read length into uncaptured memory.
    BeatLooper looper;
    looper.prepare (sampleRate, 1);
    looper.setBpm (60.0);
    looper.setLengthInBeats (1.0);
    looper.setPlayheadPpq (std::nullopt);
    looper.setActive (true);

    juce::AudioBuffer<float> capture (1, 100);
    fill (capture, 0.25f);
    looper.process (capture);
    context.expect (! looper.isCapturing(), "the requested 1-beat capture must complete at its expected length");

    // A pad change while looping must actually edit the loop. The processor
    // is stopped here, so the new length is captured immediately.
    looper.setLengthInBeats (2.0);
    context.expect (looper.isCapturing(), "changing a pad while looping must start a new capture");

    juce::AudioBuffer<float> recapture (1, 200);
    fill (recapture, 0.5f);
    looper.process (recapture);
    context.expect (! looper.isCapturing(), "the new 2-beat capture must complete at its length");

    juce::AudioBuffer<float> playback (1, 100);
    fill (playback, 0.75f);
    looper.process (playback);
    context.expectNear (maxAbsoluteValue (playback), 0.5f, 1.0e-6f,
                        "the new pad length must be what the loop actually plays");

    // Tempo selected before activation must determine the next capture length.
    BeatLooper tempoLooper;
    tempoLooper.prepare (sampleRate, 1);
    tempoLooper.setLengthInBeats (1.0);
    tempoLooper.setBpm (120.0);
    tempoLooper.setPlayheadPpq (std::nullopt);
    tempoLooper.setActive (true);
    juce::AudioBuffer<float> fasterCapture (1, 50);
    fill (fasterCapture, 0.5f);
    tempoLooper.process (fasterCapture);
    context.expect (! tempoLooper.isCapturing(),
                    "tempo before activation must update the next loop's sample length");

    // A host seek while a pad is queued must discard the stale target instead
    // of capturing at an arbitrary sample after the jump.
    BeatLooper seekLooper;
    seekLooper.prepare (sampleRate, 1);
    seekLooper.setBpm (60.0);
    seekLooper.setLengthInBeats (1.0);
    seekLooper.setPlayheadPpq (std::optional<double> { 0.9 });
    seekLooper.setHostPlaying (true);
    seekLooper.setActive (true); // initially armed for beat 1
    seekLooper.setPlayheadPpq (std::optional<double> { 8.0 });
    juce::AudioBuffer<float> postSeek (1, 10);
    fill (postSeek, 0.4f);
    seekLooper.process (postSeek);
    context.expect (seekLooper.isWaiting(), "a forward seek must re-arm the next musical boundary");
    context.expectNear (postSeek.getReadPointer (0)[0], 0.4f, 1.0e-6f,
                        "a re-armed looper must remain transparent while it waits");
}

void verifyBeatLooperHostStopFallback (TestContext& context)
{
    constexpr double sampleRate = 100.0;

    BeatLooper looper;
    looper.prepare (sampleRate, 1);
    looper.setBpm (60.0);
    looper.setLengthInBeats (2.0);
    looper.setPlayheadPpq (std::optional<double> { 0.0 });
    looper.setHostPlaying (true);
    looper.setActive (true);
    context.expect (looper.isWaiting(), "a playing transport must arm the next beat");

    // If the transport stops while the pad is queued, waiting forever would
    // make the pad appear dead. Capture immediately instead.
    looper.setHostPlaying (false);
    context.expect (looper.isCapturing(), "a stopped transport must capture the armed pad immediately");
    context.expect (! looper.isWaiting(), "a stopped transport must clear the queued state");

    juce::AudioBuffer<float> capture (1, 200);
    fill (capture, 0.3f);
    looper.process (capture);
    context.expect (! looper.isCapturing(), "the stopped-transport capture must complete");

    juce::AudioBuffer<float> playback (1, 50);
    fill (playback, 0.9f);
    looper.process (playback);
    context.expectNear (maxAbsoluteValue (playback), 0.3f, 1.0e-6f,
                        "the stopped-transport loop must play its captured audio");
}

void verifyBeatLooperLengthChangeWhilePlaying (TestContext& context)
{
    constexpr double sampleRate = 100.0;

    BeatLooper looper;
    looper.prepare (sampleRate, 1);
    looper.setBpm (60.0);
    looper.setLengthInBeats (1.0);
    looper.setPlayheadPpq (std::optional<double> { 0.0 });
    looper.setHostPlaying (true);
    looper.setActive (true);
    context.expect (looper.isWaiting(), "a rolling transport must arm before capture");

    juce::AudioBuffer<float> firstBeat (1, 100);
    fill (firstBeat, 0.25f);
    looper.process (firstBeat);

    looper.setPlayheadPpq (std::optional<double> { 1.0 });
    fill (firstBeat, 0.25f);
    looper.process (firstBeat);

    // Keep playing the completed loop up to the sample before beat 3.
    looper.setPlayheadPpq (std::optional<double> { 2.25 });
    looper.setLengthInBeats (0.5);
    context.expect (looper.isWaiting(), "a live pad change must wait for the next beat");
    context.expect (! looper.isCapturing(), "a live pad change must not capture off-grid");

    juce::AudioBuffer<float> untilBoundary (1, 76);
    fill (untilBoundary, 0.6f);
    looper.process (untilBoundary);
    context.expectNear (untilBoundary.getSample (0, 74), 0.25f, 1.0e-6f,
                        "the old pad must play through the last sample before the beat");
    context.expectNear (untilBoundary.getSample (0, 75), 0.6f, 1.0e-6f,
                        "the new pad must capture from the first sample on the beat");
    context.expect (! looper.isWaiting(), "the new capture must start on the next beat boundary");
    context.expect (looper.isCapturing(), "the new pad length must begin capturing at the boundary");
}

void verifyDelayTailAcrossSilentBlocks (TestContext& context)
{
    WowFlutter whole;
    WowFlutter split;
    for (auto* engine : { &whole, &split })
    {
        engine->prepare (48000.0, 512, 1);
        engine->setWow (1.f);
    }

    juce::AudioBuffer<float> contiguous (1, 512);
    contiguous.clear();
    contiguous.setSample (0, 0, 1.f);
    juce::AudioBuffer<float> first (1, 16);
    first.copyFrom (0, 0, contiguous, 0, 0, 16);
    juce::AudioBuffer<float> rest (1, 496);
    rest.clear();
    whole.process (contiguous);
    split.process (first);
    split.process (rest);

    context.expect (maxAbsoluteValue (rest) > 0.1f, "a silent host block must retain the delayed impulse");
    for (int n = 0; n < rest.getNumSamples(); ++n)
        if (rest.getSample (0, n) != contiguous.getSample (0, n + 16))
        {
            context.expect (false, "the impulse tail must be independent of block boundaries");
            break;
        }
}

void verifyTapeHistory (TestContext& context)
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (int channels : { 1, 2 })
            for (int blockSize : { 1, 64, 256, 1024 })
            {
                TapeStopEngine engine;
                engine.prepare (rate, blockSize, channels);
                juce::AudioBuffer<float> audio (channels, blockSize);
                for (int mode = 0; mode < 7; ++mode)
                {
                    engine.reset();
                    engine.setMode (mode);
                    bool valid = true;
                    for (int offset = 0; offset < (int) (rate / 5.0); offset += blockSize)
                    {
                        fill (audio, 0.3f);
                        engine.process (audio);
                        for (int ch = 0; ch < channels; ++ch)
                            for (int n = 0; n < blockSize; ++n)
                                valid = valid && std::abs (audio.getSample (ch, n) - 0.3f) < 1.0e-5f;
                    }
                    context.expect (valid, "cold forward playback must only read written audio in every mode");
                }
            }

    TapeStopEngine reverse;
    reverse.prepare (48000.0, 1024, 2);
    reverse.setDirection (2);
    juce::AudioBuffer<float> audio (2, 1024);
    bool retained = true;
    for (int offset = 0; offset < 2 * 524288; offset += audio.getNumSamples())
    {
        fill (audio, 0.3f);
        reverse.process (audio);
        for (int n = 0; n < audio.getNumSamples(); ++n)
            retained = retained && std::abs (audio.getSample (0, n) - 0.3f) < 1.0e-6f
                                && std::abs (audio.getSample (1, n) - 0.3f) < 1.0e-6f;
    }
    context.expect (retained, "reverse must stay inside retained audio across multiple ring wraps");
}

void verifyTapeRestartAndTiming (TestContext& context)
{
    constexpr double rate = 48000.0;
    constexpr double angularStep = 110.0 * juce::MathConstants<double>::twoPi / rate;
    for (const int releaseAt : { 59500, 85000 })
    {
        TapeStopEngine engine;
        DualCurveModel curves;
        engine.setCurves (&curves);
        engine.prepare (rate, 1024, 1);
        engine.setInertia (0.5f);
        engine.setFriction (0.5f);
        engine.setTorque (0.5f);
        engine.setStopTimeSeconds (0.5f);
        engine.setStartTimeSeconds (0.2f);
        float previous = 0.f;
        float restartStep = 0.f;
        bool interrupted = false;
        juce::AudioBuffer<float> audio (1, 1);

        for (int n = 0; n < 110000; ++n)
        {
            if (n == 48000) engine.setKill (true);
            if (n == releaseAt) engine.setKill (false);
            if (releaseAt == 59500 && n > releaseAt + 13000 && ! interrupted)
            {
                engine.setKill (true);
                interrupted = true;
            }
            if (interrupted && n == 73250) engine.setKill (false);
            audio.setSample (0, 0, (float) (0.5 * std::sin (angularStep * n)));
            engine.process (audio);
            const float y = audio.getSample (0, 0);
            if (n >= releaseAt)
                restartStep = juce::jmax (restartStep, std::abs (y - previous));
            previous = y;
        }
        context.expect (restartStep < 0.009f, "return to live audio must remain continuous through START and retrigger");
    }

    for (const double sampleRate : { 44100.0, 48000.0, 96000.0 })
    {
        TapeStopEngine engine;
        engine.prepare (sampleRate, 256, 1);
        engine.setStopTimeSeconds (30.f);
        engine.setFriction (1.f);
        engine.setKill (true);
        juce::AudioBuffer<float> audio (1, 256);
        const int expected = (int) (54.0 * sampleRate);
        int elapsed = 0;
        while (engine.getState() == TapeStopEngine::State::Stopping && elapsed <= expected)
        {
            fill (audio, 0.3f);
            engine.process (audio);
            elapsed += audio.getNumSamples();
        }
        context.expect (engine.getState() == TapeStopEngine::State::Stopped
                        && elapsed >= expected && elapsed < expected + audio.getNumSamples(),
                        "54-second stop must finish within the block containing its target sample");
    }

    TapeStopEngine engine;
    engine.prepare (rate, 64, 1);
    engine.setKill (true);
    engine.triggerStart();
    engine.setKill (true);
    context.expect (engine.getState() == TapeStopEngine::State::Starting,
                    "held STOP must leave a fresh START event running");
}

void verifyLoopSeamAndInvalidHostData (TestContext& context)
{
    constexpr int rate = 48000;
    constexpr int period = rate / 2;
    for (const double frequency : { 440.0, 441.5 })
    {
        BeatLooper looper;
        looper.prepare (rate, 2);
        looper.setLengthInBeats (1.0);
        looper.setBpm (std::numeric_limits<double>::quiet_NaN());
        looper.setPlayheadPpq (0.5);
        looper.setHostPlaying (true);
        looper.setActive (true);
        looper.setPlayheadPpq (std::numeric_limits<double>::infinity());
        context.expect (looper.isCapturing(), "losing valid PPQ must immediately unarm a waiting loop");
        juce::AudioBuffer<float> audio (2, 3 * period);
        for (int n = 0; n < audio.getNumSamples(); ++n)
        {
            const float y = (float) (0.5 * std::sin (juce::MathConstants<double>::twoPi * frequency * n / rate));
            audio.setSample (0, n, y);
            audio.setSample (1, n, -y);
        }
        looper.process (audio);
        float seamStep = 0.f;
        bool exactPeriod = true;
        for (int n = 0; n < period; ++n)
        {
            if (n < 145)
                seamStep = juce::jmax (seamStep, std::abs (audio.getSample (0, period + n)
                                                          - audio.getSample (0, period + n - 1)));
            exactPeriod = exactPeriod && audio.getSample (0, period + n) == audio.getSample (0, 2 * period + n)
                                      && audio.getSample (0, period + n) == -audio.getSample (1, period + n);
        }
        context.expect (seamStep < 0.036f, "a periodic or non-periodic phrase must not click at the seam");
        context.expect (exactPeriod, "each loop repetition must have the exact capture length on both channels");
    }
}

void verifyWowFlutterNoDelayWithoutModulation (TestContext& context)
{
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 64;

    // Saturation and quality colour must not drag a 5 ms wow/flutter delay
    // into the path (which used to comb against the dry signal and smear the
    // attack). A single impulse must appear at sample zero.
    WowFlutter character;
    character.prepare (sampleRate, blockSize, 1);
    character.setSaturate (0.5f);

    juce::AudioBuffer<float> buffer (1, blockSize);
    fill (buffer, 0.0f);
    buffer.getWritePointer (0)[0] = 0.5f;
    character.process (buffer);

    context.expect (buffer.getReadPointer (0)[0] > 0.05f,
                    "character-only processing must not incur the wow/flutter delay");
    context.expectNear (maxAbsoluteValue (buffer), 0.67f, 0.08f,
                        "saturation must remain a same-sample operation");
}

void verifyReverseReturnIsFiniteAndSettles (TestContext& context)
{
    constexpr double sampleRate = 1000.0;
    constexpr int blockSize = 64;

    TapeStopEngine engine;
    DualCurveModel curves;
    engine.setCurves (&curves);
    engine.prepare (sampleRate, blockSize, 1);
    engine.setInertia (0.0f);
    engine.setRebound (0.3f);
    engine.setDirection ((int) TapeStopEngine::Direction::Rev);

    juce::AudioBuffer<float> buffer (1, blockSize);
    for (int block = 0; block < 50; ++block)
    {
        fill (buffer, 0.2f);
        engine.process (buffer);
        context.expect (isFinite (buffer), "reverse playback must stay finite");
        context.expect (maxAbsoluteValue (buffer) <= 0.201f,
                        "reverse playback must stay bounded");
    }

    engine.setDirection ((int) TapeStopEngine::Direction::Fwd);
    for (int block = 0; block < 200; ++block)
    {
        fill (buffer, 0.2f);
        engine.process (buffer);
        context.expect (isFinite (buffer), "returning from reverse must stay finite");
    }

    fill (buffer, 0.2f);
    engine.process (buffer);
    context.expectNear (buffer.getReadPointer (0)[0], 0.2f, 1.0e-4f,
                        "returning from reverse must settle back to live audio");
}

void verifyFactoryBank (TestContext& context)
{
    TapeStop9000Processor processor;
    processor.prepareToPlay (48000, 256);
    juce::StringArray names;
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> audio (2, 256);
    auto value = [&] (const char* id) { return processor.getState().getRawParameterValue (id)->load(); };
    int id = 2;
    for (const auto& preset : Factory::presets)
    {
        const std::string name (preset.name);
        context.expect (! names.contains (preset.name, true), name + " duplicate name");
        names.add (preset.name);
        auto state = Factory::makeState (id++);
        context.expect (processor.restoreCompleteState (state), name + " failed to load");
        context.expect (value (P::kMode) == (float) preset.mode && value (P::kQuality) == (float) preset.quality,
                        name + " wrong mode or colour");
        context.expect (value (P::kKill) == 0.f && value (P::kStartTrigger) == 0.f,
                        name + " must not latch STOP or fire START");
        context.expect ((value (P::kLoopActive) > .5f) == (preset.loopPad >= 0), name + " loop state");
        if (preset.loopPad >= 0)
            context.expect (value (P::kLoopLen) == (float) preset.loopPad, name + " loop length");
        const bool sync = preset.timing.division >= 0;
        context.expect ((value (P::kSync) > .5f) == sync, name + " sync");
        if (sync)
            context.expect (value (P::kSyncDiv) == (float) preset.timing.division, name + " division");
        else
            context.expectNear (value (P::kTime), preset.timing.seconds, .001f, name + " seconds");
        context.expectNear (value (P::kMix), preset.mix * .01f, .001f, name + " mix");

        const auto start = processor.getCurves().getStart();
        const auto stop = processor.getCurves().getStop();
        context.expect (start.evaluate (0) == 0 && start.evaluate (1) == 1
                        && stop.evaluate (0) == 1 && std::abs (stop.evaluate (1)) < .00001f, name + " endpoints");
        context.expect ((stop.nodes.size() == 2) == (preset.shape == Factory::line), name + " stop shape");
        for (int block = 0; block < 16; ++block)
        {
            if (block == 4 || block == 12)
                processor.getState().getParameter (P::kKill)->setValueNotifyingHost (block == 4 ? 1.f : 0.f);
            for (int n = 0; n < audio.getNumSamples(); ++n)
                for (int ch = 0; ch < 2; ++ch)
                    audio.setSample (ch, n, .24f * std::sin (.051f * (n + block * 256)));
            processor.processBlock (audio, midi);
            bool finite = true;
            for (int ch = 0; ch < 2; ++ch)
                for (int n = 0; n < audio.getNumSamples(); ++n)
                    finite = finite && std::isfinite (audio.getSample (ch, n));
            context.expect (finite, name + " non-finite output");
        }
    }
    context.expect (processor.restoreCompleteState (Factory::makeState (1)), "Init failed");
    context.expect (value (P::kLoopActive) == 0 && value (P::kWow) == 0
                    && processor.getCurves().getStop().nodes.size() == 2, "Init must clear preset state");
}

void verifyCompleteStateRoundTrip (TestContext& context)
{
    TapeStop9000Processor source;
    source.prepareToPlay (48000.0, 64);
    if (auto* time = dynamic_cast<juce::AudioParameterFloat*> (source.getState().getParameter (P::kTime)))
        *time = 3.75f;
    if (auto* mode = dynamic_cast<juce::AudioParameterChoice*> (source.getState().getParameter (P::kMode)))
        *mode = 4;

    CurveShape start = CurveShape::defaultStart();
    start.nodes.insert (start.nodes.begin() + 1, { 0.35f, 0.72f });
    start.tension = { -0.4f, 0.6f };
    CurveShape stop = CurveShape::defaultStop();
    stop.nodes.insert (stop.nodes.begin() + 1, { 0.65f, 0.21f });
    stop.tension = { 0.3f, -0.5f };
    source.getCurves().setStart (start);
    source.getCurves().setStop (stop);

    const auto saved = source.createCompleteState();
    context.expect ((int) saved.getProperty ("TapeStop9000StateVersion") == 2,
                    "complete state must record its format version");

    TapeStop9000Processor restored;
    restored.prepareToPlay (48000.0, 64);
    context.expect (restored.restoreCompleteState (saved), "a complete state tree must restore successfully");
    context.expectNear (restored.getState().getRawParameterValue (P::kTime)->load(), 3.75f, 0.001f,
                        "restored complete state must retain APVTS parameters");
    context.expect ((int) restored.getState().getRawParameterValue (P::kMode)->load() == 4,
                    "restored complete state must retain choice parameters");

    const auto restoredStart = restored.getCurves().getStart();
    const auto restoredStop = restored.getCurves().getStop();
    context.expect (restoredStart.nodes.size() == 3 && restoredStop.nodes.size() == 3,
                    "restored complete state must retain both editable curves");
    context.expectNear (restoredStart.nodes[1].y, 0.72f, 0.001f,
                        "restored START curve must retain internal nodes");
    context.expectNear (restoredStop.tension[1], -0.5f, 0.001f,
                        "restored STOP curve must retain segment tension");
}

void verifyLegacyStateMigration (TestContext& context)
{
    TapeStop9000Processor legacySource;
    if (auto* reverse = dynamic_cast<juce::AudioParameterBool*> (legacySource.getState().getParameter (P::kReverse)))
        *reverse = true;
    if (auto* start = dynamic_cast<juce::AudioParameterBool*> (legacySource.getState().getParameter (P::kStartTrigger)))
        *start = true;

    auto legacyState = legacySource.getState().copyState();
    for (int i = legacyState.getNumChildren(); --i >= 0;)
    {
        const auto child = legacyState.getChild (i);
        if (child.hasProperty ("id") && child.getProperty ("id").toString() == P::kDirection)
            legacyState.removeChild (i, nullptr);
    }

    TapeStop9000Processor migrated;
    CurveShape staleStart = CurveShape::defaultStart();
    staleStart.nodes.insert (staleStart.nodes.begin() + 1, { 0.4f, 0.9f });
    staleStart.tension = { -0.3f, 0.6f };
    migrated.getCurves().setStart (staleStart);
    context.expect (migrated.restoreCompleteState (legacyState),
                    "a legacy APVTS-only state must still load");
    context.expect ((int) migrated.getState().getRawParameterValue (P::kDirection)->load() == (int) P::Direction::Rev,
                    "legacy Reverse=true must migrate to the REV direction position");
    context.expect (migrated.getState().getRawParameterValue (P::kStartTrigger)->load() < 0.5f,
                    "a persisted START trigger must be cleared during state restore");
    context.expect (migrated.getCurves().getStart().nodes.size() == 2,
                    "legacy state restore must reset stale editable curves to product defaults");
}

void verifyProcessorDefaultPathIsTransparent (TestContext& context)
{
    constexpr int totalSamples = 4096;

    // The full plugin callback—not merely the TapeStopEngine—must be exact
    // when loaded clean on an FX bus. Cover every channel layout and sample
    // rate that the processor advertises, with display publishing both off
    // and on, so a visual feature cannot perturb the audio path.
    for (const double sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        for (const int channels : { 1, 2 })
        {
            for (const bool displayEnabled : { false, true })
            {
                for (const int blockSize : { 1, 64, 2048 })
                {
                    TapeStop9000Processor processor;
                    processor.prepareToPlay (sampleRate, blockSize);
                    processor.setDisplayEnabled (displayEnabled);
                    juce::MidiBuffer midi;
                    int absoluteSample = 0;

                    while (absoluteSample < totalSamples)
                    {
                        const int samplesThisBlock = juce::jmin (blockSize, totalSamples - absoluteSample);
                        juce::AudioBuffer<float> buffer (channels, samplesThisBlock);
                        std::vector<std::vector<float>> expected ((size_t) channels,
                                                                   std::vector<float> ((size_t) samplesThisBlock));

                        for (int channel = 0; channel < channels; ++channel)
                        {
                            auto* data = buffer.getWritePointer (channel);
                            for (int sample = 0; sample < samplesThisBlock; ++sample)
                            {
                                const float value = makeSample (Signal::pseudoRandom, channel,
                                                                absoluteSample + sample, sampleRate);
                                data[sample] = value;
                                expected[(size_t) channel][(size_t) sample] = value;
                            }
                        }

                        processor.processBlock (buffer, midi);

                        for (int channel = 0; channel < channels; ++channel)
                        {
                            const auto* actual = buffer.getReadPointer (channel);
                            for (int sample = 0; sample < samplesThisBlock; ++sample)
                            {
                                context.expectNear (actual[sample], expected[(size_t) channel][(size_t) sample], 0.0f,
                                                    "default processor path must be bit-exact at "
                                                        + std::to_string (sampleRate) + " Hz, "
                                                        + std::to_string (channels) + " channel(s), display "
                                                        + std::string (displayEnabled ? "enabled" : "disabled")
                                                        + ", block " + std::to_string (blockSize) + ", sample "
                                                        + std::to_string (absoluteSample + sample));
                            }
                        }

                        absoluteSample += samplesThisBlock;
                    }
                }
            }
        }
    }
}

void verifyDryMixAndGainAutomation (TestContext& context)
{
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 64;

    // Fully dry must remain exact even if the wet-side character path is set
    // to an extreme value before preparation.
    {
        TapeStop9000Processor processor;
        if (auto* mix = dynamic_cast<juce::AudioParameterFloat*> (processor.getState().getParameter (P::kMix)))
            *mix = 0.0f;
        if (auto* quality = dynamic_cast<juce::AudioParameterChoice*> (processor.getState().getParameter (P::kQuality)))
            *quality = 6;
        if (auto* saturate = dynamic_cast<juce::AudioParameterFloat*> (processor.getState().getParameter (P::kSaturate)))
            *saturate = 1.0f;
        processor.prepareToPlay (sampleRate, blockSize);

        juce::AudioBuffer<float> buffer (2, blockSize);
        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
            for (int sample = 0; sample < blockSize; ++sample)
                buffer.getWritePointer (channel)[sample] = makeSample (Signal::pseudoRandom, channel, sample, sampleRate);
        const auto expected = buffer;
        juce::MidiBuffer midi;
        processor.processBlock (buffer, midi);
        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
            for (int sample = 0; sample < blockSize; ++sample)
                context.expectNear (buffer.getReadPointer (channel)[sample], expected.getReadPointer (channel)[sample], 0.0f,
                                    "100% dry mix must remain bit-exact despite wet processing");
    }

    // A host output-gain automation step must ramp rather than multiplying the
    // whole next block by its new target immediately.
    {
        TapeStop9000Processor processor;
        processor.prepareToPlay (sampleRate, blockSize);
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> warmup (1, blockSize);
        fill (warmup, 0.5f);
        processor.processBlock (warmup, midi);

        if (auto* output = dynamic_cast<juce::AudioParameterFloat*> (processor.getState().getParameter (P::kOutput)))
            *output = -24.0f;
        juce::AudioBuffer<float> automated (1, blockSize);
        fill (automated, 0.5f);
        processor.processBlock (automated, midi);
        const auto first = automated.getReadPointer (0)[0];
        const auto last = automated.getReadPointer (0)[blockSize - 1];
        context.expect (first > 0.45f, "output automation must not jump to its target at the first sample");
        context.expect (last < first, "output automation must progress smoothly toward its target");
        context.expect (last > 0.04f, "output automation must not reach the -24 dB target inside one short block");
    }

    // Input trim uses the same sample-rate smoothing policy, before the dry
    // copy is taken, so automation cannot make a hard level step at the
    // plugin input either.
    {
        TapeStop9000Processor processor;
        processor.prepareToPlay (sampleRate, blockSize);
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> warmup (1, blockSize);
        fill (warmup, 0.5f);
        processor.processBlock (warmup, midi);

        if (auto* input = dynamic_cast<juce::AudioParameterFloat*> (processor.getState().getParameter (P::kInput)))
            *input = -24.0f;
        juce::AudioBuffer<float> automated (1, blockSize);
        fill (automated, 0.5f);
        processor.processBlock (automated, midi);
        const auto first = automated.getReadPointer (0)[0];
        const auto last = automated.getReadPointer (0)[blockSize - 1];
        context.expect (first > 0.45f, "input automation must not jump to its target at the first sample");
        context.expect (last < first, "input automation must progress smoothly toward its target");
        context.expect (last > 0.04f, "input automation must not reach the -24 dB target inside one short block");
    }

    // A wet/dry automation step needs the same guarantee. Prime the wet
    // character path while mix is fully dry, then fade it in and prove the
    // first sample remains dry while the end of the block has begun moving.
    {
        TapeStop9000Processor processor;
        if (auto* mix = dynamic_cast<juce::AudioParameterFloat*> (processor.getState().getParameter (P::kMix)))
            *mix = 0.0f;
        if (auto* quality = dynamic_cast<juce::AudioParameterChoice*> (processor.getState().getParameter (P::kQuality)))
            *quality = 6;
        if (auto* saturate = dynamic_cast<juce::AudioParameterFloat*> (processor.getState().getParameter (P::kSaturate)))
            *saturate = 1.0f;
        processor.prepareToPlay (sampleRate, blockSize);

        juce::MidiBuffer midi;
        juce::AudioBuffer<float> warmup (1, blockSize);
        for (int block = 0; block < 8; ++block)
        {
            fill (warmup, 0.5f);
            processor.processBlock (warmup, midi);
        }

        if (auto* mix = dynamic_cast<juce::AudioParameterFloat*> (processor.getState().getParameter (P::kMix)))
            *mix = 1.0f;
        juce::AudioBuffer<float> automated (1, blockSize);
        fill (automated, 0.5f);
        processor.processBlock (automated, midi);
        const auto first = automated.getReadPointer (0)[0];
        const auto last = automated.getReadPointer (0)[blockSize - 1];
        context.expectNear (first, 0.5f, 0.002f,
                            "mix automation must start from the existing dry value at the first sample");
        context.expect (std::abs (last - 0.5f) > 0.002f,
                        "mix automation must begin a gradual move toward the wet path inside the block");
    }
}

void verifyReleaseVersions (TestContext& context)
{
    const auto tag = [] (const juce::String& version)
    {
        return ReleaseCheck::newerTag ("{\"tag_name\":\"" + version + "\",\"draft\":false,\"prerelease\":false}", "1.9.9");
    };
    context.expect (tag ("v1.10.0") == "v1.10.0" && tag ("2.0.0") == "2.0.0", "compare release numbers numerically");
    for (const auto* v : { "1.9.9", "v0.9.9", "1.10.0-beta", "2..1", "3.0", "3.0.x", "999999999999.0.1" })
        context.expect (tag (v).isEmpty(), "ignore old, invalid and preview versions");
    for (const auto* json : { R"({"tag_name":"v2.0.0","draft":true,"prerelease":false})",
                              R"({"tag_name":"v2.0.0","draft":false,"prerelease":true})",
                              R"({"message":"Not Found"})", "unavailable", "" })
        context.expect (ReleaseCheck::newerTag (json, "1.1.0").isEmpty(), "ignore drafts and network errors");
}

void verifyParameterAudio (TestContext& context)
{
    using ProductionProbes::set;
    juce::MidiBuffer midi;
    const auto render = [&] (const char* id, float value, bool braking)
    {
        TapeStop9000Processor p;
        p.prepareToPlay (48000, 256);
        set (p, P::kSync, 0.f);
        set (p, P::kTime, 1.f);
        set (p, id, value);
        juce::AudioBuffer<float> data (2, 48000);
        for (int n = 0; n < data.getNumSamples(); ++n)
            for (int ch = 0; ch < 2; ++ch)
                data.setSample (ch, n, .37f * std::sin (n * .053f + ch) + .21f * std::sin (n * .93f));
        if (braking) set (p, P::kKill, 1.f);
        p.processBlock (data, midi);
        return data;
    };
    const auto clean = render (P::kMode, 0, false);
    const auto braking = render (P::kMode, 0, true);
    for (const auto* key : { P::kWow, P::kFlutter, P::kNoise, P::kSaturate, P::kWobble, P::kDropouts,
                             P::kPitchDrift, P::kRandom, P::kInput, P::kOutput, P::kStartTrigger })
    {
        const auto audio = render (key, 1.f, false);
        context.expect (isFinite (audio) && ! ProductionProbes::exact (audio, clean),
                        std::string (key) + " must affect the signal on its own");
    }
    for (int index = 1; index < 7; ++index)
    {
        const auto mode = render (P::kMode, (float) index, true);
        const auto quality = render (P::kQuality, (float) index, false);
        context.expect (isFinite (mode) && ! ProductionProbes::exact (mode, braking), "mode must affect STOP");
        context.expect (isFinite (quality) && ! ProductionProbes::exact (quality, clean), "quality must affect audio");
    }

    const auto rate = [&] (float inertia, float torque, float rebound, int direction, bool restart)
    {
        TapeStop9000Processor p;
        p.prepareToPlay (48000, 128);
        set (p, P::kInertia, inertia);
        set (p, P::kTorque, torque);
        set (p, P::kRebound, rebound);
        set (p, P::kDirection, (float) direction);
        set (p, P::kSyncDiv, 1.f);
        set (p, P::kKill, direction == 1 ? 1.f : 0.f);
        juce::AudioBuffer<float> data (2, restart ? 24000 : 1024);
        data.clear();
        p.processBlock (data, midi);
        if (restart)
        {
            set (p, P::kKill, 0.f);
            juce::AudioBuffer<float> start (2, 2048);
            start.clear();
            p.processBlock (start, midi);
        }
        return p.getDisplayRate();
    };
    context.expect (rate (1, 0, 0, 1, false) > rate (0, 0, 0, 1, false), "INERTIA must smooth braking");
    context.expect (rate (0, 1, 0, 1, true) > rate (0, 0, 0, 1, true), "TORQUE must change restart acceleration");
    context.expect (rate (0, 0, 1, 2, false) < rate (0, 0, 0, 2, false), "REBOUND must affect reverse entry");
    context.expect (rate (0, 1, 1, 1, false) == rate (0, 0, 0, 1, false),
                    "TORQUE and REBOUND must leave normal forward braking alone");

    for (int i = 0; i < 8; ++i)
    {
        TapeStop9000Processor p;
        p.prepareToPlay (48000, 256);
        set (p, P::kLoopLen, (float) i);
        set (p, P::kLoopActive, 1.f);
        set (p, P::kSyncDiv, (float) (7 - i));
        set (p, P::kSync, (float) (i % 2));
        const int samples[] = { 6000, 12000, 24000, 48000, 72000, 96000, 192000, 384000 };
        juce::AudioBuffer<float> capture (2, samples[i] - 1);
        capture.clear();
        p.processBlock (capture, midi);
        context.expect (p.getDisplayLoopState() == 6, "pad must still capture before its last sample");
        juce::AudioBuffer<float> last (2, 1);
        last.clear();
        p.processBlock (last, midi);
        context.expect (p.getDisplayLoopState() == 4, "every pad must finish on time independent of STOP sync");
    }
}

void verifyControlInteractions (TestContext& context)
{
    using ProductionProbes::set;
    juce::MidiBuffer midi;
    {
        // A rising saw makes direction unambiguous. Check beyond two
        // full tape buffers, including the point where recorded history ends.
        constexpr int rate = 8000;
        TapeStop9000Processor p;
        p.prepareToPlay (rate, 128);
        juce::AudioBuffer<float> audio (2, 128);
        int falling = 0, total = 0;
        for (int block = 0; block < 1200; ++block)
        {
            if (block == 60) set (p, P::kDirection, 2.f);
            for (int n = 0; n < 128; ++n)
                for (int ch = 0; ch < 2; ++ch)
                    audio.setSample (ch, n, .001f * ((block * 128 + n) % 937));
            p.processBlock (audio, midi);
            if (block > 140)
                for (int n = 1; n < 128; ++n)
                {
                    if (audio.getSample (0, n) < audio.getSample (0, n - 1)) ++falling;
                    ++total;
                }
        }
        context.expect (falling > total * .95, "REV must continue backwards after history is exhausted");
        context.expect (p.getDisplayRate() < -.95f, "REV must show a negative rate");
        set (p, P::kDirection, 1.f);
        for (int block = 0; block < 6; ++block)
        {
            fill (audio, -.35f);
            p.processBlock (audio, midi);
        }
        context.expectNear (audio.getSample (0, 100), -.35f, .0001f, "FWD must stay live after the return fade");
    }

    for (const int direction : { 0, 2 })
    {
        TapeStop9000Processor p;
        p.prepareToPlay (48000, 256);
        juce::AudioBuffer<float> audio (2, 256);
        auto feed = [&] (float value, int blocks)
        {
            for (int i = 0; i < blocks; ++i)
            {
                fill (audio, value);
                p.processBlock (audio, midi);
            }
        };
        feed (-.5f, 160);
        set (p, P::kLoopLen, 0.f);
        set (p, P::kLoopActive, 1.f);
        feed (.5f, 25);
        set (p, P::kDirection, (float) direction);
        feed (-.5f, 120);
        context.expect (p.getDisplayRate() < -.95f, "held SLIP REV and REV must run backwards");
        context.expectNear (audio.getSample (0, 120), .5f, .001f, "reverse must stay inside the captured loop");
        set (p, P::kSyncDiv, 0.f);
        set (p, P::kFriction, 1.f);
        set (p, P::kKill, 1.f);
        feed (-.5f, 24);
        context.expect (p.getDisplayEngineState() == (int) TapeStopEngine::State::Stopped,
                        "synced 1/16 at 120 BPM must stop after 6000 frames regardless of friction");
        feed (-.5f, 24);
        context.expect (maxAbsoluteValue (audio) < .001f, "STOP must silence an active reversed loop");
        set (p, P::kKill, 0.f);
        set (p, P::kDirection, 1.f);
        feed (-.5f, 64);
        context.expectNear (audio.getSample (0, 120), .5f, .001f, "START must resume the same loop");
        set (p, P::kMix, 0.f);
        feed (-.5f, 6);
        context.expectNear (audio.getSample (0, 120), -.5f, .0001f, "dry MIX must bypass the loop");
        set (p, P::kMix, 1.f);
        set (p, P::kLoopActive, 0.f);
        feed (-.5f, 6);
        context.expectNear (audio.getSample (0, 120), -.5f, .0001f, "releasing pad must restore input");
    }

    for (int quality = 1; quality < 7; ++quality)
    {
        WowFlutter colour;
        colour.prepare (48000, 128, 1);
        juce::AudioBuffer<float> audio (1, 128);
        colour.setQuality (quality);
        fill (audio, .65f);
        colour.process (audio);
        colour.setQuality (0);
        audio.clear();
        colour.process (audio);
        colour.setQuality (quality);
        audio.clear();
        colour.process (audio);
        context.expect (maxAbsoluteValue (audio) == 0.f, "quality reactivation must not replay old filter or held samples");
    }

    float rates[2] {};
    for (int i = 0; i < 2; ++i)
    {
        TapeStopEngine engine;
        engine.prepare (48000, 256, 1);
        engine.setMode (i == 0 ? 0 : 5);
        engine.setStopTimeSeconds (1.f);
        engine.setInertia (0.f);
        engine.setFriction (1.f / 3.f);
        engine.setKill (true);
        juce::AudioBuffer<float> audio (1, 24000);
        fill (audio, .25f);
        engine.process (audio);
        rates[i] = engine.getCurrentRate();
    }
    context.expect (rates[1] > rates[0] + .15f, "GRAVITY must ease in with the default STOP curve");
}

void verifyMeterPeaks (TestContext& context)
{
    for (const int channels : { 1, 2 })
    {
        TapeStop9000Processor processor;
        const auto layout = channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
        auto buses = processor.getBusesLayout();
        buses.getChannelSet (true, 0) = buses.getChannelSet (false, 0) = layout;
        context.expect (processor.setBusesLayout (buses), "meter layout must be supported");
        if (auto* output = dynamic_cast<juce::AudioParameterFloat*> (processor.getState().getParameter (P::kOutput)))
            *output = -6.f;
        processor.prepareToPlay (48000.0, 64);
        processor.setDisplayEnabled (true);

        // Peaks in different chunks of an oversized block must survive a
        // silent callback before the next editor frame.
        juce::AudioBuffer<float> buffer (channels, 193);
        juce::MidiBuffer midi;
        buffer.clear();
        buffer.setSample (0, 0, -.125f);
        buffer.setSample (0, 119, .25f);
        if (channels == 2)
            buffer.setSample (1, 159, -.75f);
        processor.processBlock (buffer, midi);
        buffer.clear();
        processor.processBlock (buffer, midi);

        const auto peaks = processor.takeMeterPeaks();
        const auto next = processor.takeMeterPeaks();
        context.expect (peaks.channels == channels, "meters must match the host bus layout");
        const TapeStop9000Processor::ChannelPeaks expected { .25f, channels == 2 ? .75f : 0.f };
        for (size_t ch = 0; ch < expected.size(); ++ch)
        {
            context.expect (peaks.input[ch] == expected[ch], "input peaks must be independent per channel");
            context.expect (std::abs (peaks.output[ch] - expected[ch] * juce::Decibels::decibelsToGain (-6.f)) < 1.e-5f,
                            "output peaks must reflect the output gain");
            context.expect (next.input[ch] == 0.f && next.output[ch] == 0.f, "meter reads must consume peaks");
        }
    }
}

void verifyProcessorCurveTelemetry (TestContext& context)
{
    // The editor must animate from post-audio telemetry rather than touching
    // the engine directly. Exercise the normal APVTS -> processor route here
    // so a future UI cannot regress back to a static graph by accident.
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 64;

    TapeStop9000Processor processor;
    processor.prepareToPlay (sampleRate, blockSize);
    if (auto* sync = dynamic_cast<juce::AudioParameterBool*> (processor.getState().getParameter (P::kSync)))
        *sync = false;
    if (auto* time = dynamic_cast<juce::AudioParameterFloat*> (processor.getState().getParameter (P::kTime)))
        *time = 0.05f;
    if (auto* inertia = dynamic_cast<juce::AudioParameterFloat*> (processor.getState().getParameter (P::kInertia)))
        *inertia = 0.0f;
    if (auto* kill = dynamic_cast<juce::AudioParameterBool*> (processor.getState().getParameter (P::kKill)))
        *kill = true;

    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer (1, blockSize);
    fill (buffer, 0.25f);
    processor.processBlock (buffer, midi);
    context.expect (processor.getDisplayEngineState() == (int) TapeStopEngine::State::Stopping,
                    "processor telemetry must report an active STOP curve");
    context.expect (processor.getDisplayCurveProgress() > 0.0f
                 && processor.getDisplayCurveProgress() < 1.0f,
                    "STOP curve telemetry must publish normalized in-flight progress");

    if (auto* kill = dynamic_cast<juce::AudioParameterBool*> (processor.getState().getParameter (P::kKill)))
        *kill = false;
    fill (buffer, 0.25f);
    processor.processBlock (buffer, midi);
    context.expect (processor.getDisplayEngineState() == (int) TapeStopEngine::State::Starting,
                    "releasing STOP through APVTS must enter the START curve");
    context.expect (processor.getDisplayCurveProgress() > 0.0f
                 && processor.getDisplayCurveProgress() < 1.0f,
                    "START curve telemetry must publish normalized in-flight progress");
}

void verifyIdlePathIsTransparent (TestContext& context, Signal signal,
                                  double sampleRate, int channels, int blockSize)
{
    TapeStopEngine engine;
    engine.prepare (sampleRate, blockSize, channels);

    constexpr int totalSamples = 8192;
    int absoluteSample = 0;

    while (absoluteSample < totalSamples)
    {
        const int samplesThisBlock = juce::jmin (blockSize, totalSamples - absoluteSample);
        juce::AudioBuffer<float> buffer (channels, samplesThisBlock);
        std::vector<std::vector<float>> expected ((size_t) channels,
                                                   std::vector<float> ((size_t) samplesThisBlock));

        for (int channel = 0; channel < channels; ++channel)
        {
            auto* data = buffer.getWritePointer (channel);
            for (int sample = 0; sample < samplesThisBlock; ++sample)
            {
                const auto value = makeSample (signal, channel, absoluteSample + sample, sampleRate);
                data[sample] = value;
                expected[(size_t) channel][(size_t) sample] = value;
            }
        }

        engine.process (buffer);

        for (int channel = 0; channel < channels; ++channel)
        {
            const auto* actual = buffer.getReadPointer (channel);
            for (int sample = 0; sample < samplesThisBlock; ++sample)
            {
                context.expectNear (actual[sample], expected[(size_t) channel][(size_t) sample], 1.0e-6f,
                                    "idle path must be sample-transparent at "
                                        + std::string (signalName (signal)) + ", "
                                        + std::to_string (sampleRate) + " Hz, "
                                        + std::to_string (channels) + " channel(s), block "
                                        + std::to_string (blockSize) + ", sample "
                                        + std::to_string (absoluteSample + sample));
            }
        }

        absoluteSample += samplesThisBlock;
    }
}
}

bool runCurveRace();

int main (int argc, char** argv)
{
    if (argc == 2 && std::string (argv[1]) == "--audio-audit")
    {
        runAudioAudit();
        return 0;
    }

    if (argc == 2 && std::string (argv[1]) == "--oversized-block")
        return ProductionProbes::variableBlocks (true) ? 0 : 1;
    if (argc == 2 && std::string (argv[1]) == "--production-probes")
        return ProductionProbes::diagnostic() ? 0 : 1;
    if (argc == 4 && std::string (argv[1]) == "--instances")
        return ProductionProbes::many (std::stod (argv[2]), std::stoi (argv[3])) ? 0 : 1;

    TestContext context;
    context.expect (runCurveRace(), "concurrent curve editing, reads and audio snapshots");
    context.expect (ProductionProbes::variableBlocks (true), "oversized blocks must match sequential prepared-size blocks");
    context.expect (ProductionProbes::variableBlocks (false), "variable blocks within capacity must be bit-exact");
    context.expect (ProductionProbes::latency(), "impulse peak and reported latency");
    context.expect (ProductionProbes::stress(), "block-rate automation stress produces finite audio");

    verifyRisingEdgeTrigger (context);
    verifyTapeHistory (context);
    verifyTapeRestartAndTiming (context);
    verifyLoopSeamAndInvalidHostData (context);
    verifyDelayTailAcrossSilentBlocks (context);
    verifyWowFlutterHistoryContinuity (context);
    verifyTapeStateTransitions (context);
    verifyBeatLooperTransportValidity (context);
    verifyBeatLooperLengthAndTempoSafety (context);
    verifyBeatLooperHostStopFallback (context);
    verifyBeatLooperLengthChangeWhilePlaying (context);
    verifyWowFlutterNoDelayWithoutModulation (context);
    verifyReverseReturnIsFiniteAndSettles (context);
    verifyProcessorDefaultPathIsTransparent (context);
    verifyDryMixAndGainAutomation (context);
    verifyParameterAudio (context);
    verifyControlInteractions (context);
    verifyReleaseVersions (context);
    verifyMeterPeaks (context);
    verifyProcessorCurveTelemetry (context);
    verifyFactoryBank (context);
    verifyCompleteStateRoundTrip (context);
    verifyLegacyStateMigration (context);

    for (const auto signal : { Signal::impulse, Signal::tonal, Signal::pseudoRandom })
    {
        for (const auto sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            for (const auto channels : { 1, 2 })
            {
                for (const auto blockSize : { 1, 16, 64, 512, 2048 })
                    verifyIdlePathIsTransparent (context, signal, sampleRate, channels, blockSize);
            }
        }
    }

    if (context.failures == 0)
    {
        std::cout << "PASS: TapeStop 9000 DSP tests are sample-transparent at default state.\n";
        return 0;
    }

    std::cerr << context.failures << " TapeStopEngine test assertion(s) failed.\n";
    return 1;
}
