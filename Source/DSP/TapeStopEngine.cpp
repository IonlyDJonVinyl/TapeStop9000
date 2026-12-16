#include "TapeStopEngine.h"

void TapeStopEngine::prepare (double sampleRate, int /*maxBlockSize*/, int numChannels)
{
    sampleRate_ = sampleRate;
    numCh_      = juce::jmax (1, numChannels);
    // 8 seconds of buffer at any reasonable rate is enough headroom for
    // real-time reverse + extreme tape-stop slowdown.
    bufLen_ = juce::nextPowerOfTwo ((int) (sampleRate * 8.0));
    buffer_.assign ((size_t) numCh_, std::vector<float> ((size_t) bufLen_, 0.f));
    reset();
}

void TapeStopEngine::reset()
{
    writePos_       = 0;
    readPos_        = 0.0;
    currentRate_    = 1.0f;
    targetRate_     = 1.0f;
    phaseProgress_  = 0.0;
    rampInitialRate_ = 1.f;
    state_          = State::Normal;
    killLatched_    = false;
    direction_      = Direction::Fwd;
    reverseAmount_  = 0.f;
    nextReadPos_    = 0.0;
    passRemaining_  = 0;
    modJitter_      = 0.f;
    meltPhase_      = 0.f;
    vinylPhase_     = 0.f;
    liveMix_        = 0.f;
    liveMixStep_    = 0.f;
    outputFade_     = 1.f;
}

void TapeStopEngine::setDirection (int dir) noexcept
{
    const auto d = static_cast<Direction> (juce::jlimit (0, 2, dir));
    if (d == direction_) return;

    const auto previous = direction_;

    if (d == Direction::SlipRev)
        reverseAmount_ = 1.f;

    direction_ = d;
    if (d == Direction::Fwd && previous != Direction::Fwd && state_ == State::Normal)
        beginReturnToLive();
    else if (d != Direction::Fwd)
        cancelReturnToLive();
}

void TapeStopEngine::setMode (int idx) noexcept
{
    if (idx == 0 && mode_ != 0 && state_ == State::Normal && direction_ == Direction::Fwd)
        beginReturnToLive();
    mode_ = idx;
}

void TapeStopEngine::beginReturnToLive() noexcept
{
    const float fadeSec = 0.005f + rebound_ * 0.060f;
    liveMixStep_ = 1.f / juce::jmax (1.f, fadeSec * (float) sampleRate_);
}

void TapeStopEngine::cancelReturnToLive() noexcept
{
    // An interrupted crossfade must retain its current balance on the edge.
    const float fadeSec = 0.005f + rebound_ * 0.060f;
    liveMixStep_ = liveMix_ > 0.f ? -1.f / juce::jmax (1.f, fadeSec * (float) sampleRate_) : 0.f;
}

void TapeStopEngine::setKill (bool down) noexcept
{
    if (down == killLatched_)
        return;

    killLatched_ = down;
    if (down)
    {
        rampInitialRate_ = currentRate_;
        state_ = State::Stopping;
        phaseProgress_ = 0.0;
        cancelReturnToLive();
    }
    else if (state_ == State::Stopped || state_ == State::Stopping)
    {
        triggerStart();
    }
}

void TapeStopEngine::triggerStart() noexcept
{
    rampInitialRate_ = state_ == State::Normal ? 0.f : currentRate_;
    state_ = State::Starting;
    phaseProgress_ = 0.0;
    cancelReturnToLive();
}

float TapeStopEngine::advanceRate (float curveProgress) noexcept
{
    if (state_ == State::Stopping)
    {
        // Keep the selected beat boundary fixed. Friction biases the
        // travel along a synced curve, with neutral timing at one third.
        if (tempoSync_)
            curveProgress += (1.f / 3.f - friction_) * curveProgress * (1.f - curveProgress);
        if (mode_ == 5) // GRAVITY: ease into the brake even on a straight user curve.
            curveProgress *= curveProgress;
        const float curve = curves_ != nullptr ? curves_->evalStop (curveProgress) : 1.f - curveProgress;
        return rampInitialRate_ * juce::jlimit (0.f, 1.f, curve);
    }

    const float curve = juce::jlimit (0.f, 1.f, curves_ != nullptr ? curves_->evalStart (curveProgress) : curveProgress);
    const float kick = 1.f + torque_ * 0.15f * (1.f - curveProgress);
    return rampInitialRate_ + (1.f - rampInitialRate_) * curve * kick;
}

void TapeStopEngine::applyModeModulation (float curveProgress) noexcept
{
    switch (mode_)
    {
        case 1: // VINYL — slow wow + slight pitch drift
        {
            vinylPhase_ += juce::MathConstants<float>::twoPi * 0.55f / (float) sampleRate_;
            if (vinylPhase_ > juce::MathConstants<float>::twoPi) vinylPhase_ -= juce::MathConstants<float>::twoPi;
            const float wow = std::sin (vinylPhase_) * 0.012f;
            targetRate_ += wow;
            break;
        }
        case 2: // POWER LOSS — erratic jitter, rate drops
        {
            modJitter_ += 0.001f * (rng_.nextFloat() * 2.f - 1.f);
            modJitter_ *= 0.995f;
            targetRate_ += modJitter_ * 0.15f;
            // Sudden dropouts in rate
            if (rng_.nextFloat() < 0.00002f) targetRate_ *= 0.7f;
            break;
        }
        case 3: // MELT — slow warbling pitch droop
        {
            meltPhase_ += juce::MathConstants<float>::twoPi * 0.13f / (float) sampleRate_;
            if (meltPhase_ > juce::MathConstants<float>::twoPi) meltPhase_ -= juce::MathConstants<float>::twoPi;
            const float droop = std::sin (meltPhase_) * 0.02f
                              + std::sin (meltPhase_ * 2.7f) * 0.008f;
            targetRate_ += droop;
            break;
        }
        case 4: // DRUNK MOTOR — heavy random jitter
        {
            modJitter_ += 0.001f * (rng_.nextFloat() * 2.f - 1.f);
            modJitter_ *= 0.995f;
            targetRate_ += modJitter_ * 0.4f;
            break;
        }
        case 6: // REVERSE BRAKE — rate goes slightly negative during stop,
                // creating a brief reverse-bite before full stop
        {
            if (state_ == State::Stopping && curveProgress > 0.6f)
            {
                const float bite = (curveProgress - 0.6f) / 0.4f; // 0..1 in last 40%
                targetRate_ = juce::jmax (-0.15f, targetRate_ - bite * 0.15f);
            }
            break;
        }
        default: // 0 = TAPE — clean, no modulation
            break;
    }
}

void TapeStopEngine::process (juce::AudioBuffer<float>& buffer, BeatLooper::Playback loop) noexcept
{
    const int numCh = juce::jmin (numCh_, buffer.getNumChannels());
    const int numSamp = buffer.getNumSamples();
    if (bufLen_ == 0 || numSamp == 0 || numCh == 0)
        return;

    const int mask = bufLen_ - 1;
    const auto isTransparent = [this]
    {
        return state_ == State::Normal && direction_ == Direction::Fwd && mode_ == 0
            && reverseAmount_ < 1.0e-4f && liveMixStep_ == 0.f && outputFade_ > 0.9999f;
    };

    if (isTransparent())
    {
        // Prime the delay line in contiguous spans. The clean signal never
        // needs to pass through interpolation or the per-sample effect code.
        for (int offset = 0; offset < numSamp;)
        {
            const int index = (int) (writePos_ & mask);
            const int count = juce::jmin (numSamp - offset, bufLen_ - index);
            for (int ch = 0; ch < numCh; ++ch)
                std::copy_n (buffer.getReadPointer (ch, offset), count, buffer_[(size_t) ch].data() + index);
            writePos_ += count;
            offset += count;
        }
        readPos_ = (double) (writePos_ - 1);
        currentRate_ = 1.f;
        reverseAmount_ = 0.f;
        outputFade_ = 1.f;
        return;
    }

    if (curves_ != nullptr)
        curves_->beginAudioBlock();

    const float tauMs = 1.f + inertia_ * 200.f;
    const float alpha = 1.f - std::exp (-1.f / (tauMs * 0.001f * (float) sampleRate_));
    const float revTau = 5.f + (1.f - rebound_) * 80.f;
    const float revAlpha = 1.f - std::exp (-1.f / (revTau * 0.001f * (float) sampleRate_));
    const float fadeCoeff = 1.f - std::exp (-1.f / (0.003f * (float) sampleRate_));
    const double duration = tempoSync_ ? 1.0 : 0.6 + friction_ * 1.2;
    const double stopStep = 1.0 / juce::jmax (1.0, stopTimeSec_ * duration * sampleRate_);
    const double startStep = 1.0 / juce::jmax (1.0, startTimeSec_ * (1.8 - friction_ * 1.2) * sampleRate_);
    const int passFade = juce::jmax (1, juce::roundToInt (0.004 * sampleRate_));
    const bool isReverse = direction_ != Direction::Fwd;
    const float reverseTarget = isReverse ? 1.f : 0.f;
    // Leave room for forward pitch modulation to swing above unity. The
    // small correction lets the modulated head settle without pitch jumps.
    const double delayTarget = mode_ >= 1 && mode_ <= 4 ? sampleRate_ * 0.012 : 0.0;
    const double delayCorrection = 1.0 / (0.18 * sampleRate_);
    auto* audio = buffer.getArrayOfWritePointers();

    for (int n = 0; n < numSamp; ++n, ++writePos_)
    {
        const int writeIndex = (int) (writePos_ & mask);
        for (int ch = 0; ch < numCh; ++ch)
            buffer_[(size_t) ch][(size_t) writeIndex] = audio[ch][n];

        if (state_ == State::Stopping || state_ == State::Starting)
        {
            const bool stopping = state_ == State::Stopping;
            phaseProgress_ += stopping ? stopStep : startStep;
            if (phaseProgress_ >= 1.0 - 1.0e-9)
            {
                phaseProgress_ = 1.0;
                state_ = stopping ? State::Stopped : State::Normal;
                targetRate_ = stopping ? 0.f : 1.f;
                if (! stopping && ! isReverse)
                    beginReturnToLive();
            }
            else
            {
                targetRate_ = advanceRate ((float) phaseProgress_);
            }
        }
        else
        {
            targetRate_ = state_ == State::Stopped ? 0.f : 1.f;
        }

        if (state_ != State::Stopped)
            applyModeModulation ((float) phaseProgress_);

        currentRate_ += alpha * (targetRate_ - currentRate_);
        reverseAmount_ += revAlpha * (reverseTarget - reverseAmount_);

        const double latest = (double) writePos_;
        if (isTransparent())
        {
            readPos_ = latest;
            currentRate_ = 1.f;
            reverseAmount_ = 0.f;
            outputFade_ = 1.f;
            continue;
        }

        const double step = (1.0 - 2.0 * reverseAmount_) * currentRate_;
        readPos_ += step;
        if (state_ == State::Normal && ! isReverse && reverseAmount_ < 0.5f)
            readPos_ += juce::jlimit (-0.04, 0.04, (latest - delayTarget - readPos_) * delayCorrection);

        const bool onLoop = loop.audio != nullptr && n >= loop.firstFrame;
        int loopFrame = 0;
        const auto oldest = (double) juce::jmax (std::int64_t { 0 }, writePos_ - mask);
        if (onLoop)
        {
            // Moving backwards through an active pad must wrap inside that
            // capture, even if its length exceeds the tape history.
            passRemaining_ = 0;
            const double lag = juce::jmax (0.0, latest - readPos_);
            if (lag >= loop.length)
                readPos_ = latest - std::fmod (lag, (double) loop.length);
            readPos_ = juce::jmin (latest, readPos_);
            loopFrame = (loop.endPosition + n - numSamp + (int) std::floor (readPos_ - latest)) % loop.length;
            if (loopFrame < 0) loopFrame += loop.length;
        }
        else
        {
            // Clamping to the oldest sample indefinitely would first hold
            // DC and then play forwards once the write head wraps.
            if (passRemaining_ == 0 && step < .999 && readPos_ - oldest < 3 * passFade
                && latest - oldest > 8 * passFade && latest - readPos_ > 4 * passFade)
            {
                nextReadPos_ = latest;
                passRemaining_ = passFade;
            }
            readPos_ = juce::jlimit (oldest, latest, readPos_);
        }

        const float fraction = (float) (readPos_ - std::floor (readPos_));
        const auto readTape = [&] (const auto& history, double pos)
        {
            const auto firstSample = (std::int64_t) pos;
            const auto first = (size_t) (firstSample & mask);
            const auto second = (size_t) (juce::jmin (firstSample + 1, writePos_) & mask);
            return history[first] + (float) (pos - (double) firstSample) * (history[second] - history[first]);
        };
        const float live = liveMix_ * liveMix_ * (3.f - 2.f * liveMix_);
        for (int ch = 0; ch < numCh; ++ch)
        {
            const auto& history = buffer_[(size_t) ch];
            float y = onLoop ? loop.read (ch, loopFrame, fraction) : readTape (history, readPos_);
            if (passRemaining_ > 0)
            {
                const float t = 1.f - (float) passRemaining_ / (float) passFade;
                y += (readTape (history, nextReadPos_) - y) * (t * t * (3.f - 2.f * t));
            }
            if (live > 0.f)
                y += (audio[ch][n] - y) * live;
            audio[ch][n] = y * outputFade_;
        }

        if (passRemaining_ > 0)
        {
            if (--passRemaining_ == 0)
                readPos_ = nextReadPos_;
            else
                nextReadPos_ = juce::jlimit (oldest, latest + 1.0, nextReadPos_ + step);
        }

        const float fadeTarget = state_ == State::Stopped ? 0.f : 1.f;
        outputFade_ += (fadeTarget - outputFade_) * fadeCoeff;
        if (liveMixStep_ != 0.f)
        {
            liveMix_ = juce::jlimit (0.f, 1.f, liveMix_ + liveMixStep_);
            if (liveMix_ >= 1.f)
            {
                readPos_ = latest;
                passRemaining_ = 0;
                reverseAmount_ = 0.f;
                liveMix_ = 0.f;
                liveMixStep_ = 0.f;
            }
            else if (liveMix_ <= 0.f)
            {
                liveMixStep_ = 0.f;
            }
        }
    }
}
