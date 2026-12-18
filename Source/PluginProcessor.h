#pragma once
#include <array>
#include <cstdint>
#include <juce_audio_processors/juce_audio_processors.h>
#include "Params.h"
#include "DSP/DualCurve.h"
#include "DSP/TapeStopEngine.h"
#include "DSP/BeatLooper.h"
#include "DSP/RisingEdgeTrigger.h"
#include "DSP/WowFlutter.h"

class TapeStop9000Processor : public juce::AudioProcessor
{
public:
    static constexpr std::size_t kDisplaySampleCount = 512;
    static_assert ((kDisplaySampleCount & (kDisplaySampleCount - 1)) == 0,
                   "The display ring size must be a power of two.");

    TapeStop9000Processor();
    ~TapeStop9000Processor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "PEPPY TapeStop 9000"; }
    bool acceptsMidi()  const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int    getNumPrograms() override    { return 1; }
    int    getCurrentProgram() override { return 0; }
    void   setCurrentProgram (int) override {}
    const  juce::String getProgramName (int) override { return {}; }
    void   changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // The APVTS is the parameter authority, but editable curves are part of
    // the audible product state too.  These helpers keep session state and
    // user presets on the exact same versioned, complete-state path.
    juce::ValueTree createCompleteState();
    bool restoreCompleteState (const juce::ValueTree&);

    juce::AudioProcessorValueTreeState& getState() noexcept { return apvts_; }
    DualCurveModel&                     getCurves() noexcept { return curves_; }
    TapeStopEngine&                     getEngine() noexcept { return tapeStop_; }

    using ChannelPeaks = std::array<float, 2>;
    struct MeterReadings
    {
        ChannelPeaks input, output;
        int channels;
    };

    // The editor collects the largest per-channel peak since its previous frame.
    MeterReadings takeMeterPeaks() noexcept;

    // Instantaneous block peaks for non-editor callers.
    std::atomic<float>& getInputLevel()  noexcept { return inLevel_; }
    std::atomic<float>& getOutputLevel() noexcept { return outLevel_; }

    // Editor-only telemetry.  The audio callback publishes a preallocated,
    // lock-free rolling output history; FFT work stays entirely on the UI
    // thread.  It is deliberately approximate display data, never DSP state.
    void copyOutputDisplay (std::array<float, kDisplaySampleCount>&) const noexcept;
    void setDisplayEnabled (bool enabled) noexcept { displayEnabled_.store (enabled, std::memory_order_relaxed); }
    float getDisplayRate() const noexcept { return displayRate_.load (std::memory_order_relaxed); }
    int getDisplayEngineState() const noexcept { return displayEngineState_.load (std::memory_order_relaxed); }
    float getDisplayCurveProgress() const noexcept { return displayCurveProgress_.load (std::memory_order_relaxed); }
    int getDisplayLoopState() const noexcept { return displayLoopState_.load (std::memory_order_relaxed); }

private:
    void processAudio (juce::AudioBuffer<float>&, ChannelPeaks& inputPeaks) noexcept;

    juce::AudioProcessorValueTreeState apvts_;
    DualCurveModel                     curves_;

    TapeStopEngine tapeStop_;
    BeatLooper     looper_;
    WowFlutter     character_;
    RisingEdgeTrigger startTrigger_;
    std::atomic<bool> resetStartTrigger_ { false };

    // Prepared once; used for dry/wet blending without allocating in processBlock.
    juce::AudioBuffer<float> dryBuffer_;

    // Gain-stage and dry/wet automation are smoothed sample-by-sample.  This
    // avoids zipper/clicks when a host changes them at a block boundary while
    // retaining a bit-exact unity/default path.
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> inputGain_;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> outputGain_;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> mix_;

    std::atomic<float> inLevel_  { 0.f };
    std::atomic<float> outLevel_ { 0.f };
    std::array<std::atomic<float>, 2> inputPeaks_  { 0.f, 0.f };
    std::array<std::atomic<float>, 2> outputPeaks_ { 0.f, 0.f };
    std::atomic<int> meterChannels_ { 2 };

    std::array<std::atomic<float>, kDisplaySampleCount> outputDisplay_ {};
    std::atomic<std::uint32_t> outputDisplayWrite_ { 0 };
    std::atomic<bool> displayEnabled_ { false };
    std::atomic<float> displayRate_ { 1.0f };
    std::atomic<int> displayEngineState_ { 0 };
    std::atomic<float> displayCurveProgress_ { 0.0f };
    std::atomic<int> displayLoopState_ { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TapeStop9000Processor)
};
