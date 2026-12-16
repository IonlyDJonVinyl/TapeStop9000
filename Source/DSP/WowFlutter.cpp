#include "WowFlutter.h"

void WowFlutter::prepare (double sampleRate, int /*maxBlockSize*/, int numChannels)
{
    sampleRate_ = sampleRate;
    numCh_      = juce::jmax (1, numChannels);
    bufLen_     = juce::nextPowerOfTwo ((int) (sampleRate * 0.05)); // 50 ms is ample for wow/flutter
    delay_.assign ((size_t) numCh_, std::vector<float> ((size_t) bufLen_, 0.f));
    lpState_.assign ((size_t) numCh_, 0.f);
    shState_.assign ((size_t) numCh_, 0.f);
    reset();
}

void WowFlutter::reset()
{
    for (auto& ch : delay_)    std::fill (ch.begin(), ch.end(), 0.f);
    std::fill (lpState_.begin(), lpState_.end(), 0.f);
    std::fill (shState_.begin(), shState_.end(), 0.f);
    writePos_     = 0;
    wowPhase_     = 0.f;
    flutterPhase_ = 0.f;
    driftPhase_   = 0.f;
    wobblePhase_  = 0.f;
    dropoutEnv_   = 1.f;
    shCounter_    = 0.f;
}

void WowFlutter::setQuality (int idx) noexcept
{
    if (idx == quality_) return;
    quality_ = idx;
    // A bypassed filter/decimator otherwise resumes from an arbitrarily
    // old block of audio the next time a quality mode is selected.
    std::fill (lpState_.begin(), lpState_.end(), 0.f);
    std::fill (shState_.begin(), shState_.end(), 0.f);
    shCounter_ = 0.f;
}

float WowFlutter::modulatedRead (int ch, float delaySamples) noexcept
{
    auto& buf = delay_[(size_t) ch];
    const int mask = bufLen_ - 1;
    delaySamples = juce::jlimit (0.f, (float) bufLen_ - 2.f, delaySamples);
    const float pos = (float) writePos_ - delaySamples;
    const int   i0  = (int) std::floor (pos);
    const float frac = pos - (float) i0;
    const int a = (int) ((unsigned) i0 & (unsigned) mask);
    const int b = (a + 1) & mask;
    return buf[(size_t) a] + frac * (buf[(size_t) b] - buf[(size_t) a]);
}

void WowFlutter::advanceLfoPhases (float wowStep, float flutterStep,
                                   float driftStep, float wobbleStep) noexcept
{
    const float twoPi = juce::MathConstants<float>::twoPi;
    wowPhase_     += wowStep;     if (wowPhase_     > twoPi) wowPhase_     -= twoPi;
    flutterPhase_ += flutterStep; if (flutterPhase_ > twoPi) flutterPhase_ -= twoPi;
    driftPhase_   += driftStep;   if (driftPhase_   > twoPi) driftPhase_   -= twoPi;
    wobblePhase_  += wobbleStep;  if (wobblePhase_  > twoPi) wobblePhase_  -= twoPi;
}

void WowFlutter::process (juce::AudioBuffer<float>& buffer) noexcept
{
    const int numCh   = juce::jmin (numCh_, buffer.getNumChannels());
    const int numSamp = buffer.getNumSamples();
    if (bufLen_ == 0) return;

    // LFO rates are advanced even while their depths are zero. This keeps a
    // continuous modulation timeline and avoids a phase/reset artifact when a
    // control is enabled after clean or silent playback.
    const float phaseStep = juce::MathConstants<float>::twoPi / (float) sampleRate_;
    const float wowStep     = phaseStep * 0.7f;
    const float flutterStep = phaseStep * (7.0f + flutter_ * 6.0f);
    const float driftStep   = phaseStep * (0.07f + drift_ * 0.4f);
    const float wobbleStep  = phaseStep * (3.0f + wobble_ * 4.0f);
    const int mask = bufLen_ - 1;

    // Keep delay history and LFO time continuous when every effect is off.
    const bool clean = quality_ == 0
        && wow_      <= 0.0001f && flutter_  <= 0.0001f
        && noise_    <= 0.0001f && saturate_ <= 0.0001f
        && wobble_   <= 0.0001f && dropouts_ <= 0.0001f
        && drift_    <= 0.0001f && random_   <= 0.0001f
        && dropoutEnv_ >= 0.9999f;
    if (clean)
    {
        for (int offset = 0; offset < numSamp;)
        {
            const int count = juce::jmin (numSamp - offset, bufLen_ - writePos_);
            for (int ch = 0; ch < numCh; ++ch)
                std::copy_n (buffer.getReadPointer (ch, offset), count, delay_[(size_t) ch].data() + writePos_);
            writePos_ = (writePos_ + count) & mask;
            offset += count;
        }

        for (int n = 0; n < numSamp; ++n)
            advanceLfoPhases (wowStep, flutterStep, driftStep, wobbleStep);
        dropoutEnv_ = 1.f;
        return;
    }

    // Engine-quality settings
    // 0 ULTRA CLEAN, 1 VINTAGE SAMPLER, 2 CASSETTE, 3 VHS, 4 MPC 60, 5 CDJ BRAKE, 6 CORRUPTED
    float lpCoeff = 0.f;          // 0 = bypass
    int   bitDepth = 0;           // 0 = bypass
    float dsRate   = 1.f;         // 1 = bypass
    float qNoise   = 0.f;
    switch (quality_)
    {
        case 1: bitDepth = 12; dsRate = 32000.f / (float) sampleRate_; lpCoeff = 0.20f;             break; // VINTAGE SAMPLER
        case 2: lpCoeff = 0.45f; qNoise = 0.02f;                                                    break; // CASSETTE
        case 3: lpCoeff = 0.65f; qNoise = 0.06f; bitDepth = 14;                                     break; // VHS
        case 4: bitDepth = 12; dsRate = 26040.f / (float) sampleRate_; lpCoeff = 0.30f;             break; // MPC 60
        case 5: lpCoeff = 0.10f;                                                                     break; // CDJ BRAKE
        case 6: bitDepth = 8;  dsRate = 16000.f / (float) sampleRate_; lpCoeff = 0.50f; qNoise=0.1f; break; // CORRUPTED
        default:                                                                                     break; // CLEAN
    }

    const float wowDepthSamp     = wow_     * 0.0030f * (float) sampleRate_; // up to ~3 ms
    const float flutterDepthSamp = flutter_ * 0.0006f * (float) sampleRate_; // up to ~0.6 ms
    const float wobbleDepthSamp  = wobble_  * 0.0020f * (float) sampleRate_;
    const float driftDepthSamp   = drift_   * 0.0025f * (float) sampleRate_;

    // Only the pitch-modulation controls need the 5 ms delayed tap. Applying
    // it unconditionally delayed (and combed against the dry signal) even when
    // the user only wanted noise, saturation, or a quality colour.
    const bool delayActive = wow_ > 0.0001f || flutter_ > 0.0001f
                          || wobble_ > 0.0001f || drift_ > 0.0001f
                          || random_ > 0.0001f;

    const float baseDelay = (float) sampleRate_ * 0.005f;
    const float noiseGain = noise_ * 0.04f + qNoise * 0.02f;
    const float drive = 1.f + saturate_ * 5.f;
    const float satGain = 0.6f + 0.4f / drive;
    const float quantisationSteps = (float) (1 << bitDepth);
    auto* audio = buffer.getArrayOfWritePointers();

    for (int n = 0; n < numSamp; ++n)
    {
        advanceLfoPhases (wowStep, flutterStep, driftStep, wobbleStep);

        float delay = baseDelay;
        if (wowDepthSamp > 0.f)     delay += std::sin (wowPhase_) * wowDepthSamp;
        if (flutterDepthSamp > 0.f) delay += std::sin (flutterPhase_) * flutterDepthSamp;
        if (driftDepthSamp > 0.f)   delay += std::sin (driftPhase_) * driftDepthSamp;
        if (wobbleDepthSamp > 0.f)  delay += std::sin (wobblePhase_) * wobbleDepthSamp;
        if (random_ > 0.f)         delay += (pitchRng_.nextFloat() - 0.5f) * random_ * baseDelay * 0.05f;

        if (dropouts_ > 0.f && dropoutRng_.nextFloat() < dropouts_ * 0.0006f)
            dropoutEnv_ = 0.05f + dropoutRng_.nextFloat() * 0.2f;
        dropoutEnv_ += (1.f - dropoutEnv_) * 0.001f;

        for (int ch = 0; ch < numCh; ++ch)
        {
            const float in = audio[ch][n];
            // 1) push input into delay line for wow/flutter
            delay_[(size_t) ch][(size_t) writePos_] = in;

            // 2) read the modulated tap only when modulation is engaged.
            // A small base delay lets the modulation swing both ways.
            float y = delayActive ? modulatedRead (ch, delay) : in;

            if (saturate_ > 0.f)
                y = std::tanh (y * drive) * satGain;

            // Gate generated noise only. The pitch delay, filter and sample
            // hold can still emit their tail across a host block of silence.
            if (noiseGain > 0.f && std::abs (y) >= 1.0e-4f)
                y += (noiseRng_.nextFloat() * 2.f - 1.f) * noiseGain;

            // 5) Engine-quality LP
            if (lpCoeff > 0.f)
            {
                lpState_[(size_t) ch] += (1.f - lpCoeff) * (y - lpState_[(size_t) ch]);
                y = lpState_[(size_t) ch];
            }

            // 6) Bit reduction
            if (bitDepth > 0)
                y = std::round (y * quantisationSteps) / quantisationSteps;

            y *= dropoutEnv_;
            audio[ch][n] = y;
        }

        // 7) Sample-and-hold downsampling (CORRUPTED / VINTAGE / MPC modes)
        if (dsRate < 1.f)
        {
            shCounter_ += dsRate;
            if (shCounter_ < 1.f)
            {
                for (int ch = 0; ch < numCh; ++ch)
                {
                    audio[ch][n] = shState_[(size_t) ch];
                }
            }
            else
            {
                shCounter_ -= 1.f;
                for (int ch = 0; ch < numCh; ++ch)
                    shState_[(size_t) ch] = audio[ch][n];
            }
        }

        writePos_ = (writePos_ + 1) & mask;
    }
}
