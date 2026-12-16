#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

// A bundled "character" stack that adds wow + flutter (modulated delay),
// dropouts (random level cuts), saturation (tanh), pitch drift (slow random
// modulation), and noise. Also implements engine-quality color (bitcrush + LP).
class WowFlutter
{
public:
    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    void setWow      (float v) noexcept { wow_      = juce::jlimit (0.f, 1.f, v); }
    void setFlutter  (float v) noexcept { flutter_  = juce::jlimit (0.f, 1.f, v); }
    void setNoise    (float v) noexcept { noise_    = juce::jlimit (0.f, 1.f, v); }
    void setSaturate (float v) noexcept { saturate_ = juce::jlimit (0.f, 1.f, v); }
    void setWobble   (float v) noexcept { wobble_   = juce::jlimit (0.f, 1.f, v); }
    void setDropouts (float v) noexcept { dropouts_ = juce::jlimit (0.f, 1.f, v); }
    void setDrift    (float v) noexcept { drift_    = juce::jlimit (0.f, 1.f, v); }
    void setRandom   (float v) noexcept { random_   = juce::jlimit (0.f, 1.f, v); }
    void setQuality  (int idx) noexcept;

    void process (juce::AudioBuffer<float>& buffer) noexcept;

private:
    float modulatedRead (int ch, float delaySamples) noexcept;
    void advanceLfoPhases (float wowStep, float flutterStep,
                           float driftStep, float wobbleStep) noexcept;

    double sampleRate_ = 44100.0;
    int    numCh_      = 2;
    int    bufLen_     = 0;
    std::vector<std::vector<float>> delay_;
    int    writePos_   = 0;

    // LFOs
    float wowPhase_ = 0.f, flutterPhase_ = 0.f, driftPhase_ = 0.f, wobblePhase_ = 0.f;
    float dropoutEnv_ = 1.f;
    // Independent streams keep noise and stereo channel count from
    // changing the dropout rhythm or the pitch modulation.
    juce::Random noiseRng_, dropoutRng_, pitchRng_;

    // Simple one-pole LP for engine-quality
    std::vector<float> lpState_;

    // Bitcrush state (sample & hold for downsampling)
    std::vector<float> shState_;
    float shCounter_ = 0.f;

    // Params — defaults are 0 (no audible processing) to match the APVTS
    // defaults; the previous hard-coded values caused noise even when the
    // GUI showed 0%.
    float wow_ = 0.f, flutter_ = 0.f, noise_ = 0.f, saturate_ = 0.f;
    float wobble_ = 0.f, dropouts_ = 0.f, drift_ = 0.f, random_ = 0.f;
    int   quality_ = 0;
};
