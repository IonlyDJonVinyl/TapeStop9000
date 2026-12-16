#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <optional>

// CDJ-style beat looper.
//   When activated, the looper waits for the next beat boundary (if the host
//   provides a playhead position), then captures N beats of incoming audio.
//   Once captured, it plays that buffer back in a loop until deactivated.
//   If no playhead is available, capture starts immediately (fallback).
//   Loop length is set in beats, synced to host BPM.
class BeatLooper
{
public:
    void prepare (double sampleRate, int numChannels);
    void reset();

    static double normaliseBpm (double bpm) noexcept;
    void setBpm (double bpm)        noexcept;
    void setActive (bool on)        noexcept;
    void setLengthInBeats (double b) noexcept;

    // The host transport state determines whether a pad should wait for the
    // next beat. A frozen playhead while the transport is stopped would
    // otherwise leave the pad armed forever and look like a dead button.
    void setHostPlaying (bool playing) noexcept
    {
        if (playing == hostPlaying_)
            return;

        hostPlaying_ = playing;
        if (! playing && active_ && waiting_)
            beginCapture();
    }

    // Pass the playhead's beat position each block for quantized activation.
    // A value of 0.0 is a valid bar-start position; std::nullopt means the
    // host supplied no position and therefore requires immediate fallback.
    void setPlayheadPpq (std::optional<double> ppq) noexcept
    {
        hasPpq_ = ppq.has_value() && std::isfinite (*ppq);
        if (! hasPpq_)
        {
            hasLastHostPpq_ = false;
            if (waiting_)
                beginCapture();
            return;
        }

        const double newPpq = *ppq;
        // The host owns musical time.  A discontinuity while a pad is armed
        // means the old target no longer describes a useful boundary, so arm
        // the next beat from the newly reported position instead of capturing
        // at a stale point after a seek or loop-wrap.
        if (waiting_ && hasLastHostPpq_
            && (newPpq < lastHostPpq_ - 0.0625 || newPpq > targetPpq_ + 0.0625))
            targetPpq_ = nextBeatAfter (newPpq);

        ppq_ = newPpq;
        lastHostPpq_ = newPpq;
        hasLastHostPpq_ = true;
    }

    bool isActive()    const noexcept { return active_; }
    bool isCapturing() const noexcept { return capturing_; }
    bool isWaiting()   const noexcept { return waiting_; }

    // The tape head may move behind the first recorded beat. Expose a
    // read-only view just for the most recently processed audio block.
    struct Playback
    {
        const std::vector<std::vector<float>>* audio = nullptr;
        int firstFrame = 0, endPosition = 0, length = 0, seam = 0;

        float read (int channel, int frame, float fraction) const noexcept;
    };
    Playback playback() const noexcept { return playback_; }

    // In place: when active, replaces buffer contents with loop output.
    void process (juce::AudioBuffer<float>& buffer) noexcept;

private:
    void recomputeLoopLength() noexcept;
    void beginCapture() noexcept;
    static double nextBeatAfter (double ppq) noexcept;

    double sampleRate_ = 44100.0;
    int    numCh_      = 2;
    double bpm_        = 120.0;
    // Length and tempo are only committed to the capture buffer when a loop
    // starts.  Changing a pad or tempo must never change capLen_ while old
    // captured audio is being read, which previously exposed unwritten memory
    // and made active loops jump unpredictably.
    double requestedLengthBeats_ = 4.0;
    double captureLengthBeats_   = 4.0;

    Playback playback_ {};
    std::vector<std::vector<float>> capture_; // [ch][sample]
    std::vector<float> lastOutput_;
    std::vector<float> transitionAnchor_;
    bool transitionPending_ = false;
    int transitionRemaining_ = 0;
    int transitionSamples_ = 0;
    int    capLen_      = 0;
    int    writePos_    = 0;
    int    readPos_     = 0;
    bool   active_      = false;
    bool   capturing_   = false;
    bool   waiting_     = false;    // armed, waiting for beat boundary
    bool   hasLoop_     = false;    // a complete capture exists for playback
    bool   hostPlaying_ = false;
    bool   hasPpq_      = false;
    bool   hasLastHostPpq_ = false;
    double ppq_         = 0.0;     // last known playhead position in quarter notes
    double lastHostPpq_ = 0.0;
    double targetPpq_   = 0.0;     // the beat boundary we're waiting for
};
