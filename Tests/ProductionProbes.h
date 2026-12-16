#pragma once
#include "PluginProcessor.h"
#include <chrono>
#include <cstring>
#include <iostream>

namespace ProductionProbes
{
inline void set (TapeStop9000Processor& processor, const char* key, float value)
{
    auto* param = processor.getState().getParameter (key);
    param->setValueNotifyingHost (param->convertTo0to1 (value));
}

inline bool exact (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < a.getNumChannels(); ++c)
        if (std::memcmp (a.getReadPointer (c), b.getReadPointer (c), sizeof (float) * (size_t) a.getNumSamples()) != 0)
            return false;
    return true;
}

inline bool variableBlocks (bool oversized)
{
    TapeStop9000Processor processor;
    processor.prepareToPlay (48000, 256);
    juce::MidiBuffer midi;
    const int normal[] { 0, 1, 127, 256, 9, 64, 255 };
    if (oversized)
    {
        TapeStop9000Processor reference;
        reference.prepareToPlay (48000, 256);
        for (auto* instance : { &processor, &reference })
        {
            set (*instance, P::kMix, 0.35f);
            set (*instance, P::kOutput, -3.0f);
            set (*instance, P::kKill, 1.f);
        }
        juce::AudioBuffer<float> audio (2, 1025);
        for (int c = 0; c < 2; ++c)
            for (int n = 0; n < audio.getNumSamples(); ++n)
                audio.setSample (c, n, 0.3f * std::sin ((n + c * 3) * .029f));
        auto expected = audio;
        processor.processBlock (audio, midi);
        for (int offset = 0; offset < expected.getNumSamples(); offset += 256)
        {
            juce::AudioBuffer<float> view (expected.getArrayOfWritePointers(), 2, offset,
                                           juce::jmin (256, expected.getNumSamples() - offset));
            reference.processBlock (view, midi);
        }
        return exact (audio, expected);
    }
    int sequence = 0;
    for (int length : normal)
    {
        juce::AudioBuffer<float> audio (2, length);
        for (int c = 0; c < 2; ++c)
            for (int n = 0; n < length; ++n)
                audio.setSample (c, n, ((n + c * 3 + sequence) % 17 - 8) * .0625f);
        const auto dry = audio;
        processor.processBlock (audio, midi);
        if (! exact (audio, dry)) return false;
        sequence += length;
    }
    return true;
}

inline bool latency()
{
    for (double rate : { 44100., 48000., 96000., 192000. })
        for (bool wow : { false, true })
        {
            TapeStop9000Processor processor;
            set (processor, P::kWow, wow ? 1.f : 0.f);
            processor.prepareToPlay (rate, 1024);
            juce::MidiBuffer midi;
            juce::AudioBuffer<float> audio (2, 1024);
            // Keep the silence gate open after the impulse.
            for (int c = 0; c < 2; ++c)
                for (int n = 0; n < 1024; ++n)
                    audio.setSample (c, n, n == 0 ? 1.f : .001f);
            processor.processBlock (audio, midi);
            int peak = 0;
            for (int n = 1; n < 1024; ++n)
                if (std::abs (audio.getSample (0, n)) > std::abs (audio.getSample (0, peak))) peak = n;
            std::cout << rate << " Hz, wow " << wow << ", peak sample " << peak
                      << ", reported latency " << processor.getLatencySamples() << '\n';
            if (processor.getLatencySamples() != 0 || (! wow && peak != 0) || (wow && peak == 0))
                return false;
        }
    return true;
}

inline juce::AudioBuffer<float> render (int quality)
{
    TapeStop9000Processor processor;
    processor.setNonRealtime (true);
    set (processor, P::kQuality, (float) quality);
    processor.prepareToPlay (48000, 512);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> audio (2, 512);
    for (int c = 0; c < 2; ++c)
        for (int n = 0; n < 512; ++n)
            audio.setSample (c, n, .24f * std::sin (n * .13f));
    processor.processBlock (audio, midi);
    return audio;
}

inline bool stress()
{
    TapeStop9000Processor processor;
    processor.prepareToPlay (48000, 256);
    juce::MidiBuffer midi;
    for (int i = 0; i < 2048; ++i)
    {
        set (processor, P::kKill, (float) ((i % 7) < 3));
        set (processor, P::kStartTrigger, (float) (i % 11 == 0));
        set (processor, P::kDirection, (float) ((i / 9) % 3));
        set (processor, P::kLoopActive, (float) ((i / 7) % 2));
        set (processor, P::kLoopLen, (float) (i % 8));
        set (processor, P::kMix, (i % 45) / 44.f);
        juce::AudioBuffer<float> audio (2, 1 + (i * 13) % 256);
        for (int c = 0; c < 2; ++c)
            for (int n = 0; n < audio.getNumSamples(); ++n)
                audio.setSample (c, n, .25f * std::sin ((i + n) * .19f));
        processor.processBlock (audio, midi);
        for (int c = 0; c < 2; ++c)
            for (int n = 0; n < audio.getNumSamples(); ++n)
                if (! std::isfinite (audio.getSample (c, n))) return false;
    }
    return true;
}

inline bool many (double rate, int amount)
{
    if (amount < 1 || amount > 64 || rate < 44100. || rate > 192000.) return false;
    std::vector<std::unique_ptr<TapeStop9000Processor>> instances;
    for (int i = 0; i < amount; ++i)
    {
        auto processor = std::make_unique<TapeStop9000Processor>();
        processor->prepareToPlay (rate, 64);
        instances.push_back (std::move (processor));
    }
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> audio (2, 64);
    for (int c = 0; c < 2; ++c)
        for (int n = 0; n < 64; ++n)
            audio.setSample (c, n, .125f * std::cos (n * .11f));
    const auto dry = audio;
    const auto begin = std::chrono::steady_clock::now();
    for (int block = 0; block < 128; ++block)
        for (auto& processor : instances)
            processor->processBlock (audio, midi);
    const auto elapsed = std::chrono::duration<double> (std::chrono::steady_clock::now() - begin).count();
    std::cout << amount << " instances, " << rate << " Hz, " << elapsed
              << " s for 128 serial callbacks per instance\n";
    return exact (audio, dry);
}

inline bool diagnostic()
{
    const bool idle = exact (render (0), render (0));
    const bool cassette = exact (render (2), render (2));
    std::cout << "Identical independent renders, clean " << idle << ", cassette " << cassette << '\n';
    TapeStopEngine engine;
    engine.prepare (48000, 64, 1);
    DualCurveModel curves;
    engine.setCurves (&curves);
    engine.setKill (true);
    engine.triggerStart();
    const auto during = engine.getState();
    engine.setKill (true);
    std::cout << "Simultaneous STOP+START picks START " << (during == TapeStopEngine::State::Starting)
              << ", held STOP next block picks STOP " << (engine.getState() == TapeStopEngine::State::Stopping) << '\n';
    return idle;
}
}
