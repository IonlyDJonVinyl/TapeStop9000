#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "DualCurve.h"
#include "BeatLooper.h"

// A real-time tape-stop engine.
//
// Operating model:
//   The input is continuously written into a circular delay line.
//   A virtual "playhead" reads from the delay line at a varying rate.
//   When idle in clean forward mode, output is the latest input sample.
//   When STOPPING, the rate ramps from 1.0 → 0.0 along the user STOP curve.
//   When STARTING, rate ramps from 0.0 → 1.0 along the user START curve.
//
// Direction (3-state):
//   FWD     — normal forward playback.
//   REV     — full reverse. Read pointer walks backwards at currentRate_.
//   SLIP REV — immediate reverse while held, then crossfade to live time.
//
// All rate ramps respect Inertia (smoothing), Friction (curve bias), Torque (kick).
class TapeStopEngine
{
public:
    enum class State { Normal, Stopping, Stopped, Starting };
    enum class Direction { SlipRev = 0, Fwd = 1, Rev = 2 };

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    void setCurves (DualCurveModel* m) noexcept { curves_ = m; }

    // External controls -------------------------------------------------
    void setKill (bool down) noexcept;       // KILL button — engages stop curve while held / latched
    void triggerStart() noexcept;            // forces START curve from current state
    void setStopTimeSeconds (float s) noexcept { stopTimeSec_ = juce::jmax (0.01f, s); }
    void setStartTimeSeconds (float s) noexcept { startTimeSec_ = juce::jmax (0.01f, s); }
    void setTempoSync (bool on) noexcept { tempoSync_ = on; }
    void setInertia  (float v) noexcept { inertia_  = juce::jlimit (0.f, 1.f, v); }
    void setFriction (float v) noexcept { friction_ = juce::jlimit (0.f, 1.f, v); }
    void setTorque   (float v) noexcept { torque_   = juce::jlimit (0.f, 1.f, v); }

    // Direction control — 0=SLIP REV, 1=FWD, 2=REV
    void setDirection (int dir) noexcept;
    void setReverse (bool on) noexcept { setDirection (on ? 2 : 1); }
    void setRebound (float v) noexcept { rebound_ = juce::jlimit (0.f, 1.f, v); }

    // Mode preset modifies internal modulation flavor.
    void setMode (int idx) noexcept;

    // Process one block in place (replaces buffer with effected audio).
    void process (juce::AudioBuffer<float>& buffer, BeatLooper::Playback loop = {}) noexcept;

    State getState() const noexcept { return state_; }
    float getCurrentRate() const noexcept { return currentRate_; }
    float getPlaybackRate() const noexcept
    {
        return state_ == State::Stopped ? 0.f : currentRate_ * (1.f - 2.f * reverseAmount_);
    }
    float getPhaseProgress() const noexcept { return (float) phaseProgress_; }

private:
    float advanceRate (float curveProgress) noexcept;
    void  applyModeModulation (float curveProgress) noexcept;
    void  beginReturnToLive() noexcept;
    void  cancelReturnToLive() noexcept;

    DualCurveModel* curves_ = nullptr;

    double sampleRate_ = 44100.0;
    int    numCh_     = 2;
    int    bufLen_    = 0;
    std::vector<std::vector<float>> buffer_; // [ch][sample]
    std::int64_t writePos_ = 0;

    // Positions share an absolute sample timeline. Only storage indices wrap.
    double readPos_   = 0.0;
    float  currentRate_ = 1.0f;
    float  targetRate_  = 1.0f;

    // Stop / start phase progress (0..1)
    double phaseProgress_ = 0.0;
    float  rampInitialRate_ = 1.f;
    State  state_ = State::Normal;

    // Parameters
    float stopTimeSec_  = 4.0f;
    float startTimeSec_ = 1.5f;
    float inertia_      = 0.7f;
    float friction_     = 0.4f;
    float torque_       = 0.7f;
    float rebound_      = 0.3f;

    bool  killLatched_ = false;
    bool  tempoSync_ = false;

    // Direction state
    Direction direction_ = Direction::Fwd;
    float reverseAmount_ = 0.f;   // smoothed 0..1 for REV

    // Crossfade to another reverse pass before the history runs out.
    double nextReadPos_ = 0.0;
    int passRemaining_ = 0;

    // Direction hand-off. Leaving REV leaves the head seconds behind live
    // audio; crossfading to the input is click-free, whereas the old
    // read-head correction produced a huge pitch/chipmunk catch-up.
    float liveMix_ = 0.f;
    float liveMixStep_ = 0.f;

    // End-of-stop fade. A zero-rate tape head holds the last sample value,
    // which would otherwise cut to silence as a step.
    float outputFade_ = 1.f;

    int   mode_ = 0;

    // Modulation noise (for DRUNK MOTOR / POWER LOSS modes)
    juce::Random rng_;
    float modJitter_ = 0.f;

    // Mode-specific LFO phases
    float meltPhase_   = 0.f;
    float vinylPhase_  = 0.f;
};
