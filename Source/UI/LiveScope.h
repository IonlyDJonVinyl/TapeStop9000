#pragma once

#include <array>
#include <juce_dsp/juce_dsp.h>

#include "../PluginProcessor.h"
#include "Theme.h"

// A display-only output preview.  The processor publishes an atomic ring of
// post-effect samples; this component performs its bounded FFT on the message
// thread, so the audio callback never allocates, locks, or transforms data.
class LiveScope : public juce::Component, private juce::Timer
{
public:
    explicit LiveScope (TapeStop9000Processor& processor)
        : processor_ (processor)
        , fft_ ((int) std::log2 ((double) TapeStop9000Processor::kDisplaySampleCount))
        , window_ (TapeStop9000Processor::kDisplaySampleCount,
                   juce::dsp::WindowingFunction<float>::hann, true)
    {
        magnitudes_.fill (-84.f);
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();
        if (bounds.isEmpty())
            return;

        const float size = bounds.getHeight() * 0.093f;
        auto waveform = bounds.removeFromTop (bounds.getHeight() * .50f);
        auto spectrum = bounds;
        g.setFont (Theme::panelFont (size * 1.15f));
        g.setColour (Theme::cyan);
        g.drawText ("PREVIEW", waveform.removeFromTop (size * 1.4f), juce::Justification::centredLeft);
        g.setColour (Theme::cyan);
        g.drawText ("SPECTRUM", spectrum.removeFromTop (size * 1.4f), juce::Justification::centredLeft);
        spectrum.removeFromBottom (size * 0.4f);
        drawWaveform (g, waveform);
        drawSpectrum (g, spectrum);
    }

private:
    void timerCallback() override
    {
        processor_.copyOutputDisplay (samples_);
        fftData_.fill (0.0f);
        for (std::size_t i = 0; i < samples_.size(); ++i)
            fftData_[i] = samples_[i];
        window_.multiplyWithWindowingTable (fftData_.data(), samples_.size());
        fft_.performFrequencyOnlyForwardTransform (fftData_.data());

        for (std::size_t i = 0; i < magnitudes_.size(); ++i)
        {
            const float gain = fftData_[i] / (float) TapeStop9000Processor::kDisplaySampleCount;
            magnitudes_[i] = juce::jlimit (-84.0f, 0.0f, juce::Decibels::gainToDecibels (gain, -84.0f));
        }
        repaint();
    }

    void drawWaveform (juce::Graphics& g, juce::Rectangle<float> bounds) const
    {
        g.setColour (Theme::stroke.withAlpha (0.55f));
        g.drawLine (bounds.getX(), bounds.getCentreY(), bounds.getRight(), bounds.getCentreY(), 0.75f);

        juce::Path path;
        for (std::size_t i = 0; i < samples_.size(); ++i)
        {
            const float x = bounds.getX() + bounds.getWidth() * (float) i / (float) (samples_.size() - 1);
            const float y = bounds.getCentreY() - juce::jlimit (-1.0f, 1.0f, samples_[i]) * bounds.getHeight() * 0.43f;
            if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
        }
        g.setColour (Theme::cyan.withAlpha (0.86f));
        g.strokePath (path, juce::PathStrokeType (1.15f, juce::PathStrokeType::curved));
    }

    void drawSpectrum (juce::Graphics& g, juce::Rectangle<float> bounds) const
    {
        g.setColour (Theme::stroke.withAlpha (0.35f));
        for (int i = 1; i < 4; ++i)
        {
            const float y = bounds.getY() + bounds.getHeight() * (float) i / 4.0f;
            g.drawLine (bounds.getX(), y, bounds.getRight(), y, 0.5f);
        }

        juce::Path path;
        constexpr float minBin = 1.0f;
        const float maxBin = (float) (magnitudes_.size() - 1);
        for (std::size_t i = 1; i < magnitudes_.size(); ++i)
        {
            const float t = std::log ((float) i / minBin) / std::log (maxBin / minBin);
            const float x = bounds.getX() + bounds.getWidth() * t;
            const float y = bounds.getBottom() - ((magnitudes_[i] + 84.0f) / 84.0f) * bounds.getHeight();
            if (i == 1) path.startNewSubPath (x, y); else path.lineTo (x, y);
        }
        g.setColour (Theme::cyan.withAlpha (0.90f));
        g.strokePath (path, juce::PathStrokeType (1.15f, juce::PathStrokeType::curved));

        const auto rate = processor_.getDisplayRate();
        const auto loopState = processor_.getDisplayLoopState();
        g.setColour (Theme::textDim);
        const float size = getHeight() * 0.085f;
        g.setFont (Theme::panelFont (size * 1.15f));
        g.drawText ("RATE " + juce::String (rate, 2)
                    + ((loopState & 1) != 0 ? "  QUEUED" : ((loopState & 2) != 0 ? "  CAPTURE" : ((loopState & 4) != 0 ? "  LOOP" : ""))),
                    getLocalBounds().removeFromTop (juce::roundToInt (size * 1.55f)),
                    juce::Justification::centredRight, true);
    }

    TapeStop9000Processor& processor_;
    juce::dsp::FFT fft_;
    juce::dsp::WindowingFunction<float> window_;
    std::array<float, TapeStop9000Processor::kDisplaySampleCount> samples_ {};
    std::array<float, TapeStop9000Processor::kDisplaySampleCount * 2> fftData_ {};
    std::array<float, TapeStop9000Processor::kDisplaySampleCount / 2> magnitudes_ {};
};
