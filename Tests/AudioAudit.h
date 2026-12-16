#pragma once
#include "DSP/BeatLooper.h"
#include "DSP/TapeStopEngine.h"
#include <iostream>

// Diagnostic measurements for the follow-up audio audit. Unlike the pass/fail
// suite these report the current behaviour, including known discontinuities.
inline void runAudioAudit()
{
    DualCurveModel curves;
    juce::AudioBuffer<float> sample (1, 1);
    for (int sr : { 44100, 48000, 96000 })
    {
        TapeStopEngine engine;
        engine.prepare (sr, 256, 1);
        engine.setCurves (&curves);
        for (float seconds : { 2.f, 30.f })
            for (float friction : { 0.f, .333f, .5f, 1.f })
            {
                engine.reset();
                engine.setFriction (friction);
                engine.setStopTimeSeconds (seconds);
                engine.setKill (true);
                int n = 0;
                sample.clear();
                while (n < sr * 65 && engine.getState() != TapeStopEngine::State::Stopped)
                {
                    engine.process (sample);
                    ++n;
                }
                std::cout << sr << " Hz, base " << seconds << " s, friction " << friction
                          << ", measured " << (double) n / sr << " s\n";
            }
    }

    constexpr int rate = 48000;
    auto tone = [=] (int hz, int n)
    {
        return (float) (.5 * std::sin (juce::MathConstants<double>::twoPi * hz * n / rate));
    };
    TapeStopEngine tape;
    tape.setCurves (&curves);
    tape.prepare (rate, 256, 1);
    tape.setInertia (.5f);
    tape.setFriction (.5f);
    tape.setTorque (.5f);
    tape.setStopTimeSeconds (.5f);
    tape.setStartTimeSeconds (.2f);

    for (int hz : { 110, 220, 440, 1000 })
    {
        tape.reset();
        float last = 0, peak = 0;
        int when = -1, transition = -1;
        for (int n = 0; n < 110000; ++n)
        {
            if (n == 48000) tape.setKill (true);
            if (n == 85000) tape.setKill (false);
            sample.setSample (0, 0, tone (hz, n));
            const auto before = tape.getState();
            tape.process (sample);
            if (before == TapeStopEngine::State::Starting && tape.getState() == TapeStopEngine::State::Normal)
                transition = n;
            const float y = sample.getSample (0, 0);
            if (n > 85000 && std::abs (y - last) > peak)
            {
                peak = std::abs (y - last);
                when = n;
            }
            last = y;
        }
        std::cout << hz << " Hz, peak restart step " << peak << " at " << when
                  << ", transition " << transition << ", dry bound "
                  << std::sin (juce::MathConstants<double>::pi * hz / rate) << "\n";
    }

    for (int mode = 0; mode < 7; ++mode)
    {
        TapeStopEngine cold;
        cold.setCurves (&curves);
        cold.prepare (rate, 256, 1);
        cold.setMode (mode);
        cold.setInertia (.5f);
        int silent = 0;
        for (int n = 0; n < rate; ++n)
        {
            sample.setSample (0, 0, .3f);
            cold.process (sample);
            if (std::abs (sample.getSample (0, 0)) < .001f) ++silent;
        }
        std::cout << "Cold mode " << mode << ", silent " << silent << "/" << rate << "\n";
    }

    BeatLooper looper;
    looper.prepare (rate, 1);
    looper.setBpm (120);
    looper.setLengthInBeats (1);
    looper.setActive (true);
    float previous = 0;
    for (int n = 0; n <= 24000; ++n)
    {
        sample.setSample (0, 0, tone (440, n));
        looper.process (sample);
        const float y = sample.getSample (0, 0);
        if (n == 24000)
            std::cout << "440 Hz, first loop seam step " << std::abs (y - previous) << "\n";
        previous = y;
    }
}
