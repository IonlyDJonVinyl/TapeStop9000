#include "PluginProcessor.h"
#if ! defined (TAPESTOP9000_TESTING)
#include "PluginEditor.h"
#endif

#include <optional>

namespace
{
constexpr auto kStateVersionProperty = "TapeStop9000StateVersion";
constexpr int kCurrentStateVersion = 2;

constexpr auto kParameterType = "PARAM";

juce::ValueTree findParameter (const juce::ValueTree& state, const char* id)
{
    return state.getChildWithProperty ("id", id);
}

CurveShape normaliseCurve (CurveShape curve, const CurveShape& fallback)
{
    if (curve.nodes.size() < 2
        || std::any_of (curve.nodes.begin(), curve.nodes.end(), [] (const CurveShape::Node& node)
        {
            return ! std::isfinite (node.x) || ! std::isfinite (node.y);
        }))
        return fallback;

    std::sort (curve.nodes.begin(), curve.nodes.end(),
               [] (const CurveShape::Node& a, const CurveShape::Node& b) { return a.x < b.x; });

    for (auto& node : curve.nodes)
    {
        node.x = juce::jlimit (0.0f, 1.0f, node.x);
        node.y = juce::jlimit (0.0f, 1.0f, node.y);
    }

    curve.nodes.front() = fallback.nodes.front();
    curve.nodes.back() = fallback.nodes.back();
    for (size_t i = 1; i + 1 < curve.nodes.size(); ++i)
    {
        const float minX = curve.nodes[i - 1].x + 0.001f;
        const float maxX = curve.nodes[i + 1].x - 0.001f;
        if (minX >= maxX)
            return fallback;
        curve.nodes[i].x = juce::jlimit (minX, maxX, curve.nodes[i].x);
    }

    curve.tension.resize (curve.nodes.size() - 1, 0.0f);
    for (auto& tension : curve.tension)
        tension = std::isfinite (tension) ? juce::jlimit (-1.0f, 1.0f, tension) : 0.f;
    return curve;
}

juce::ValueTree serialiseCurve (const char* name, const CurveShape& curve)
{
    juce::ValueTree result (name);
    for (const auto& node : curve.nodes)
    {
        juce::ValueTree value ("N");
        value.setProperty ("x", node.x, nullptr);
        value.setProperty ("y", node.y, nullptr);
        result.addChild (value, -1, nullptr);
    }
    for (const auto tension : curve.tension)
    {
        juce::ValueTree value ("T");
        value.setProperty ("v", tension, nullptr);
        result.addChild (value, -1, nullptr);
    }
    return result;
}

CurveShape deserialiseCurve (const juce::ValueTree& tree, const CurveShape& fallback)
{
    CurveShape result;
    for (int i = 0; i < tree.getNumChildren(); ++i)
    {
        const auto child = tree.getChild (i);
        if (child.hasType ("N"))
            result.nodes.push_back ({ (float) child.getProperty ("x"),
                                      (float) child.getProperty ("y") });
        else if (child.hasType ("T"))
            result.tension.push_back ((float) child.getProperty ("v"));
    }
    return normaliseCurve (std::move (result), fallback);
}
}

TapeStop9000Processor::TapeStop9000Processor()
    : AudioProcessor (BusesProperties()
        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
        .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
    , apvts_ (*this, nullptr, "STATE", P::createLayout())
{
    tapeStop_.setCurves (&curves_);
    for (auto& sample : outputDisplay_)
        sample.store (0.0f, std::memory_order_relaxed);
}

void TapeStop9000Processor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const int numCh = getTotalNumOutputChannels();
    tapeStop_ .prepare (sampleRate, samplesPerBlock, numCh);
    looper_   .prepare (sampleRate, numCh);
    character_.prepare (sampleRate, samplesPerBlock, numCh);
    dryBuffer_.setSize (numCh, juce::jmax (1, samplesPerBlock), false, false, true);
    startTrigger_.reset();
    meterChannels_.store (numCh, std::memory_order_relaxed);
    takeMeterPeaks();

    const auto dbToGain = [] (std::atomic<float>* value)
    {
        return juce::Decibels::decibelsToGain (value->load());
    };
    inputGain_.reset (sampleRate, 0.020);
    outputGain_.reset (sampleRate, 0.020);
    mix_.reset (sampleRate, 0.020);
    inputGain_.setCurrentAndTargetValue (dbToGain (apvts_.getRawParameterValue (P::kInput)));
    outputGain_.setCurrentAndTargetValue (dbToGain (apvts_.getRawParameterValue (P::kOutput)));
    mix_.setCurrentAndTargetValue (apvts_.getRawParameterValue (P::kMix)->load());
    outputDisplayWrite_.store (0, std::memory_order_relaxed);
    for (auto& sample : outputDisplay_)
        sample.store (0.0f, std::memory_order_relaxed);
}

bool TapeStop9000Processor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& main = layouts.getMainOutputChannelSet();
    if (main != juce::AudioChannelSet::mono() && main != juce::AudioChannelSet::stereo()) return false;
    return main == layouts.getMainInputChannelSet();
}

void TapeStop9000Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int capacity = dryBuffer_.getNumSamples();
    if (capacity == 0)
        return;

    // Clear unused outputs
    const int totalIn  = getTotalNumInputChannels();
    const int totalOut = getTotalNumOutputChannels();
    for (int i = totalIn; i < totalOut; ++i) buffer.clear (i, 0, buffer.getNumSamples());

    auto p = [&] (auto id) { return apvts_.getRawParameterValue (id); };

    // Pull parameter values
    const float input    = p (P::kInput)->load();
    const float output   = p (P::kOutput)->load();
    const float mix      = p (P::kMix)->load();
    const bool  kill     = p (P::kKill)->load() > 0.5f;
    const float time     = p (P::kTime)->load();
    const bool  sync     = p (P::kSync)->load() > 0.5f;
    const int   syncDiv  = (int) p (P::kSyncDiv)->load();
    const float inertia  = p (P::kInertia)->load();
    const float friction = p (P::kFriction)->load();
    const float torque   = p (P::kTorque)->load();
    const int   mode     = (int) p (P::kMode)->load();
    const int   quality  = (int) p (P::kQuality)->load();
    const float wow      = p (P::kWow)->load();
    const float flutter  = p (P::kFlutter)->load();
    const float noise    = p (P::kNoise)->load();
    const float saturate = p (P::kSaturate)->load();
    const float wobble   = p (P::kWobble)->load();
    const float dropouts = p (P::kDropouts)->load();
    const float drift    = p (P::kPitchDrift)->load();
    const float random   = p (P::kRandom)->load();
    // Direction: 3-state SLIP REV / FWD / REV from the APVTS choice param.
    // Older session states migrate their Reverse bool to this choice.
    const int   directionIdx = (int) p (P::kDirection)->load();
    const float rebound  = p (P::kRebound)->load();
    const bool  loopOn   = p (P::kLoopActive)->load() > 0.5f;
    const int   loopLen  = (int) p (P::kLoopLen)->load();

    // Determine effective stop time. With sync, we use host BPM and the chosen division.
    double bpm = 120.0;
    std::optional<double> ppq;
    bool hostPlaying = false;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (pos->getBpm().hasValue()) bpm = BeatLooper::normaliseBpm (*pos->getBpm());
            if (pos->getPpqPosition().hasValue()) ppq = *pos->getPpqPosition();
            hostPlaying = pos->getIsPlaying();
        }
    }
    looper_.setBpm (bpm);
    looper_.setPlayheadPpq (ppq);
    looper_.setHostPlaying (hostPlaying);

    float stopSec = time;
    if (sync) stopSec = (float) ((60.0 / bpm) * P::syncDivBeats (syncDiv));

    // Configure tape engine
    tapeStop_.setTempoSync (sync);
    tapeStop_.setStopTimeSeconds  (stopSec);
    tapeStop_.setStartTimeSeconds (stopSec * 0.4f); // start ramp is shorter than stop ramp
    tapeStop_.setInertia  (inertia);
    tapeStop_.setFriction (friction);
    tapeStop_.setTorque   (torque);
    tapeStop_.setMode      (mode);
    tapeStop_.setRebound   (rebound);
    tapeStop_.setDirection (directionIdx);
    tapeStop_.setKill     (kill);
    if (resetStartTrigger_.exchange (false, std::memory_order_acq_rel))
        startTrigger_.reset();
    if (startTrigger_.consume (p (P::kStartTrigger)->load() > 0.5f)) tapeStop_.triggerStart();

    // Configure looper
    looper_.setLengthInBeats (P::loopLenBeats (loopLen));
    looper_.setActive (loopOn);

    // Configure character
    character_.setWow      (wow);
    character_.setFlutter  (flutter);
    character_.setNoise    (noise);
    character_.setSaturate (saturate);
    character_.setWobble   (wobble);
    character_.setDropouts (dropouts);
    character_.setDrift    (drift);
    character_.setRandom   (random);
    character_.setQuality  (quality);

    inputGain_.setTargetValue (juce::Decibels::decibelsToGain (input));
    outputGain_.setTargetValue (juce::Decibels::decibelsToGain (output));
    mix_.setTargetValue (juce::jlimit (0.f, 1.f, mix));

    // JUCE's prepared block size is an estimate. Use views into oversized
    // blocks so the dry buffer can stay fixed and the DSP timeline is continuous.
    const int samples = buffer.getNumSamples();
    ChannelPeaks inputPeaks {};
    if (samples > 0 && samples <= capacity)
    {
        processAudio (buffer, inputPeaks);
    }
    else
    {
        for (int offset = 0; offset < samples;)
        {
            const int count = juce::jmin (capacity, samples - offset);
            juce::AudioBuffer<float> chunk (buffer.getArrayOfWritePointers(), totalOut, offset, count);
            processAudio (chunk, inputPeaks);
            offset += count;
        }
    }
    inLevel_.store (juce::jmax (inputPeaks[0], inputPeaks[1]), std::memory_order_relaxed);

    float outPeak = 0.f;
    if (displayEnabled_.load (std::memory_order_relaxed))
    {
        ChannelPeaks outputPeaks {};
        const int channels = juce::jmin (buffer.getNumChannels(), (int) outputPeaks.size());
        auto displayWrite = outputDisplayWrite_.load (std::memory_order_relaxed);
        for (int n = 0; n < buffer.getNumSamples(); ++n)
        {
            float mono = 0.0f;
            for (int ch = 0; ch < channels; ++ch)
            {
                const float sample = buffer.getReadPointer (ch)[n];
                mono += sample;
                auto& peak = outputPeaks[(size_t) ch];
                peak = juce::jmax (peak, std::abs (sample));
            }
            mono /= (float) juce::jmax (1, channels);
            outputDisplay_[(size_t) displayWrite].store (mono, std::memory_order_relaxed);
            displayWrite = (displayWrite + 1u) & (kDisplaySampleCount - 1u);
        }
        outputDisplayWrite_.store (displayWrite, std::memory_order_release);
        outPeak = juce::jmax (outputPeaks[0], outputPeaks[1]);

        // The audio thread is the sole producer. The editor only exchanges
        // a peak for zero, so a louder block always gets published.
        for (size_t ch = 0; ch < outputPeaks.size(); ++ch)
        {
            if (inputPeaks[ch] > inputPeaks_[ch].load (std::memory_order_relaxed))
                inputPeaks_[ch].store (inputPeaks[ch], std::memory_order_relaxed);
            if (outputPeaks[ch] > outputPeaks_[ch].load (std::memory_order_relaxed))
                outputPeaks_[ch].store (outputPeaks[ch], std::memory_order_relaxed);
        }
    }
    else
    {
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            outPeak = juce::jmax (outPeak, buffer.getMagnitude (ch, 0, buffer.getNumSamples()));
    }
    outLevel_.store (outPeak, std::memory_order_relaxed);
    displayRate_.store (tapeStop_.getPlaybackRate(), std::memory_order_relaxed);
    displayEngineState_.store ((int) tapeStop_.getState(), std::memory_order_relaxed);
    displayCurveProgress_.store (tapeStop_.getPhaseProgress(), std::memory_order_relaxed);
    displayLoopState_.store ((looper_.isWaiting() ? 1 : 0)
                             | (looper_.isCapturing() ? 2 : 0)
                             | (looper_.isActive() ? 4 : 0), std::memory_order_relaxed);
}

TapeStop9000Processor::MeterReadings TapeStop9000Processor::takeMeterPeaks() noexcept
{
    MeterReadings readings {};
    readings.channels = meterChannels_.load (std::memory_order_relaxed);
    for (size_t ch = 0; ch < readings.input.size(); ++ch)
    {
        readings.input[ch] = inputPeaks_[ch].exchange (0.f, std::memory_order_relaxed);
        readings.output[ch] = outputPeaks_[ch].exchange (0.f, std::memory_order_relaxed);
    }
    return readings;
}

void TapeStop9000Processor::processAudio (juce::AudioBuffer<float>& buffer, ChannelPeaks& inputPeaks) noexcept
{
    const int channels = buffer.getNumChannels();
    const int samples = buffer.getNumSamples();
    inputGain_.applyGain (buffer, samples);
    for (int ch = 0; ch < juce::jmin (channels, (int) inputPeaks.size()); ++ch)
    {
        auto& peak = inputPeaks[(size_t) ch];
        peak = juce::jmax (peak, buffer.getMagnitude (ch, 0, samples));
    }

    const bool blend = mix_.isSmoothing() || mix_.getTargetValue() != 1.f;
    if (blend)
        for (int ch = 0; ch < channels; ++ch)
            dryBuffer_.copyFrom (ch, 0, buffer, ch, 0, samples);

    looper_.process (buffer);
    tapeStop_.process (buffer, looper_.playback());
    character_.process (buffer);

    if (blend)
    {
        auto* wetAudio = buffer.getArrayOfWritePointers();
        auto* dryAudio = dryBuffer_.getArrayOfReadPointers();
        for (int n = 0; n < samples; ++n)
        {
            const float wet = mix_.getNextValue();
            for (int ch = 0; ch < channels; ++ch)
                wetAudio[ch][n] = wetAudio[ch][n] * wet + dryAudio[ch][n] * (1.f - wet);
        }
    }

    outputGain_.applyGain (buffer, samples);
}

void TapeStop9000Processor::copyOutputDisplay (std::array<float, kDisplaySampleCount>& destination) const noexcept
{
    const auto write = outputDisplayWrite_.load (std::memory_order_acquire);
    for (std::size_t i = 0; i < kDisplaySampleCount; ++i)
    {
        const auto index = (write + (std::uint32_t) i) & (kDisplaySampleCount - 1u);
        destination[i] = outputDisplay_[index].load (std::memory_order_relaxed);
    }
}

juce::AudioProcessorEditor* TapeStop9000Processor::createEditor()
{
#if defined (TAPESTOP9000_TESTING)
    return nullptr;
#else
    return new TapeStop9000Editor (*this);
#endif
}

juce::ValueTree TapeStop9000Processor::createCompleteState()
{
    auto state = apvts_.copyState();
    state.setProperty (kStateVersionProperty, kCurrentStateVersion, nullptr);

    findParameter (state, P::kStartTrigger).setProperty ("value", 0.f, nullptr);
    state.removeChild (state.getChildWithName ("CURVES"), nullptr);
    juce::ValueTree curves ("CURVES");
    const auto snapshot = curves_.getSnapshot();
    curves.addChild (serialiseCurve ("START", snapshot.start), -1, nullptr);
    curves.addChild (serialiseCurve ("STOP", snapshot.stop), -1, nullptr);
    state.addChild (curves, -1, nullptr);
    return state;
}

bool TapeStop9000Processor::restoreCompleteState (const juce::ValueTree& state)
{
    if (! state.isValid() || ! state.hasType ("STATE"))
        return false;

    auto restored = state.createCopy();
    if (! findParameter (restored, P::kDirection).isValid())
    {
        const auto legacy = findParameter (restored, P::kReverse);
        const auto direction = (float) legacy.getProperty ("value", 0.f) > 0.5f ? P::Direction::Rev : P::Direction::Fwd;
        restored.appendChild (juce::ValueTree (kParameterType, {
            { "id", P::kDirection }, { "value", (float) direction }
        }), nullptr);
    }

    // Clear the transient START parameter before exposing the restored state.
    // The edge detector itself remains owned by the audio thread.
    auto start = findParameter (restored, P::kStartTrigger);
    if (start.isValid())
    {
        start.setProperty ("value", 0.f, nullptr);
    }
    else
    {
        restored.appendChild (juce::ValueTree (kParameterType, {
            { "id", P::kStartTrigger }, { "value", 0.f }
        }), nullptr);
    }
    apvts_.replaceState (restored);
    resetStartTrigger_.store (true, std::memory_order_release);

    const auto curveTree = restored.getChildWithName ("CURVES");
    curves_.setBoth ({
        deserialiseCurve (curveTree.getChildWithName ("START"), CurveShape::defaultStart()),
        deserialiseCurve (curveTree.getChildWithName ("STOP"), CurveShape::defaultStop())
    });
    return true;
}

void TapeStop9000Processor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = createCompleteState().createXml())
        copyXmlToBinary (*xml, destData);
}

void TapeStop9000Processor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        restoreCompleteState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TapeStop9000Processor();
}
