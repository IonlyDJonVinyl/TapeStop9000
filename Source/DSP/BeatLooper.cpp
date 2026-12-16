#include "BeatLooper.h"

void BeatLooper::prepare (double sampleRate, int numChannels)
{
    sampleRate_ = sampleRate;
    numCh_      = juce::jmax (1, numChannels);
    // Longest pad: 16 beats at the minimum supported tempo (20 BPM).
    const int maxLen = juce::jmax (32, (int) std::ceil (sampleRate * 48.0));
    capture_.assign ((size_t) numCh_, std::vector<float> ((size_t) maxLen, 0.f));
    lastOutput_.resize ((size_t) numCh_);
    transitionAnchor_.resize ((size_t) numCh_);
    recomputeLoopLength();
    reset();
}

void BeatLooper::reset()
{
    playback_ = {};
    std::fill (lastOutput_.begin(), lastOutput_.end(), 0.f);
    transitionPending_ = false;
    transitionRemaining_ = 0;
    writePos_ = readPos_ = 0;
    active_ = capturing_ = waiting_ = hasLoop_ = false;
    hostPlaying_ = false;
    hasPpq_ = false;
    hasLastHostPpq_ = false;
    ppq_ = lastHostPpq_ = targetPpq_ = 0.0;
}

double BeatLooper::nextBeatAfter (double ppq) noexcept
{
    return std::floor (ppq + 1.0e-9) + 1.0;
}

double BeatLooper::normaliseBpm (double bpm) noexcept
{
    return std::isfinite (bpm) && bpm > 0.0 ? juce::jmax (20.0, bpm) : 120.0;
}

void BeatLooper::setBpm (double bpm) noexcept
{
    const auto clamped = normaliseBpm (bpm);
    if (std::abs (clamped - bpm_) < 1.0e-9)
        return;

    bpm_ = clamped;
    // The currently playing/capturing loop has a fixed sample length.  Tempo
    // changes are deliberately picked up by the next pad activation so audio
    // cannot jump to a new, partly uninitialised length mid-loop.
    if (! active_)
        recomputeLoopLength();
}

void BeatLooper::setActive (bool on) noexcept
{
    if (on == active_)
        return;

    transitionPending_ = transitionPending_ || hasLoop_;
    active_ = on;
    capturing_ = false;
    waiting_   = false;
    hasLoop_   = false;
    writePos_  = 0;
    readPos_   = 0;

    if (on)
    {
        // Wait for the next beat only when the host is actually rolling.
        // Otherwise (stopped transport, standalone, no playhead) capture now.
        if (hasPpq_ && hostPlaying_)
        {
            waiting_   = true;
            targetPpq_ = nextBeatAfter (ppq_);
        }
        else
        {
            beginCapture();
        }
    }
}

void BeatLooper::beginCapture() noexcept
{
    transitionPending_ = transitionPending_ || hasLoop_;
    captureLengthBeats_ = requestedLengthBeats_;
    recomputeLoopLength();
    writePos_  = 0;
    readPos_   = 0;
    capturing_ = true;
    waiting_   = false;
    hasLoop_   = false;
}

void BeatLooper::setLengthInBeats (double b) noexcept
{
    if (! std::isfinite (b))
        return;
    const auto newLength = juce::jlimit (0.0625, 16.0, b);
    if (std::abs (newLength - requestedLengthBeats_) < 1.0e-9)
        return;

    requestedLengthBeats_ = newLength;

    if (! active_)
    {
        captureLengthBeats_ = requestedLengthBeats_;
        recomputeLoopLength();
        return;
    }

    // A pad change while looping is a musical edit, not a cosmetic highlight.
    // Re-capture at the new length, quantized to the next beat when the host
    // is rolling. The old loop keeps playing until that boundary.
    if (hasPpq_ && hostPlaying_)
    {
        waiting_   = true;
        capturing_ = false;
        targetPpq_ = nextBeatAfter (ppq_);
    }
    else
    {
        beginCapture();
    }
}

void BeatLooper::recomputeLoopLength() noexcept
{
    if (capture_.empty())
    {
        capLen_ = 0;
        return;
    }

    const double seconds = (60.0 / bpm_) * captureLengthBeats_;
    const int    cap     = (int) capture_.front().size();
    capLen_ = juce::roundToInt (juce::jlimit (32.0, (double) cap, seconds * sampleRate_));
}

float BeatLooper::Playback::read (int channel, int frame, float fraction) const noexcept
{
    const auto& samples = (*audio)[(size_t) channel];
    const auto sample = [&] (int i)
    {
        float value = samples[(size_t) i];
        if (i < seam)
        {
            const float t = (float) (seam - i) / (float) seam;
            value += (samples[(size_t) length - 1] - value) * (t * t * (3.f - 2.f * t));
        }
        return value;
    };
    const float a = sample (frame);
    const float b = sample (frame + 1 == length ? 0 : frame + 1);
    return a + fraction * (b - a);
}

void BeatLooper::process (juce::AudioBuffer<float>& buffer) noexcept
{
    playback_ = {};
    if ((! active_ && ! transitionPending_ && transitionRemaining_ == 0) || capLen_ <= 0)
        return;

    const int numCh = juce::jmin (numCh_, buffer.getNumChannels());
    const int numSamp = buffer.getNumSamples();
    auto* audio = buffer.getArrayOfWritePointers();
    const double beatsPerSample = (bpm_ / 60.0) / sampleRate_;
    const int seamSamples = juce::roundToInt (sampleRate_ * 0.003);
    int firstFrame = 0;

    for (int n = 0; n < numSamp; ++n)
    {
        if (waiting_)
        {
            // Host PPQ describes sample zero. Advancing before checking
            // would capture the sample before the intended beat.
            if (ppq_ >= targetPpq_ - 1.0e-9)
                beginCapture();
            else
                ppq_ += beatsPerSample;
        }

        const bool playingLoop = hasLoop_;
        if (transitionPending_ || (playingLoop && readPos_ == 0))
        {
            transitionPending_ = false;
            const int crossfade = juce::jmin (capLen_ / 4, seamSamples);
            transitionRemaining_ = crossfade;
            transitionSamples_ = crossfade;
            if (crossfade > 0)
                std::copy (lastOutput_.begin(), lastOutput_.end(), transitionAnchor_.begin());
        }

        float seamWeight = 0.f;
        if (transitionRemaining_ > 0)
        {
            const float t = (float) transitionRemaining_ / (float) transitionSamples_;
            seamWeight = t * t * (3.f - 2.f * t);
            --transitionRemaining_;
        }

        for (int ch = 0; ch < numCh; ++ch)
        {
            const auto channel = (size_t) ch;
            float y = audio[ch][n];
            if (capturing_)
                capture_[channel][(size_t) writePos_] = y;
            else if (playingLoop)
                y = capture_[channel][(size_t) readPos_];

            if (seamWeight > 0.f)
                y += (transitionAnchor_[channel] - y) * seamWeight;
            if (playingLoop || seamWeight > 0.f)
                audio[ch][n] = y;
            lastOutput_[channel] = audio[ch][n];
        }

        if (capturing_ && ++writePos_ >= capLen_)
        {
            capturing_ = false;
            readPos_ = 0;
            hasLoop_ = true;
            firstFrame = n + 1;
        }
        else if (playingLoop && ++readPos_ >= capLen_)
        {
            readPos_ = 0;
        }
    }

    if (hasLoop_)
        playback_ = { &capture_, firstFrame, readPos_, capLen_, juce::jmin (capLen_ / 4, seamSamples) };
}
