#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include <algorithm>
#include <cstdint>
#include <mutex>
#include <vector>

// A Serum-2-style segment curve: a list of nodes with per-segment tension.
// Tension < 0  → concave / log-ish, > 0 → convex / exp-ish, == 0 → linear.
struct CurveShape
{
    struct Node { float x, y; }; // both in [0,1]
    std::vector<Node>  nodes;    // size >= 2, sorted by x. First.x must be 0, last.x must be 1.
    std::vector<float> tension;  // size = nodes.size()-1, range [-1,1]

    // Default curves are straight lines — clean resting state, the user can
    // add nodes / drag tension to shape them.
    static CurveShape defaultStop()
    {
        CurveShape c;
        c.nodes   = { {0.f, 1.f}, {1.f, 0.f} };
        c.tension = { 0.0f };
        return c;
    }
    static CurveShape defaultStart()
    {
        CurveShape c;
        c.nodes   = { {0.f, 0.f}, {1.f, 1.f} };
        c.tension = { 0.0f };
        return c;
    }

    // Evaluate the curve at normalized t in [0,1]. Returns y in [0,1].
    float evaluate (float t) const noexcept
    {
        if (nodes.size() < 2) return 0.f;
        t = juce::jlimit (0.f, 1.f, t);
        // Find segment
        for (size_t i = 1; i < nodes.size(); ++i)
        {
            if (t <= nodes[i].x)
            {
                const auto& a = nodes[i - 1];
                const auto& b = nodes[i];
                const float span = juce::jmax (1.0e-6f, b.x - a.x);
                const float u    = (t - a.x) / span;
                const float k    = (i - 1 < tension.size() ? tension[i - 1] : 0.f);
                const float shaped = applyTension (u, k);
                return a.y + (b.y - a.y) * shaped;
            }
        }
        return nodes.back().y;
    }

    // Tension warp: k in [-1,1], k=0 linear, k>0 pushes toward exponential, k<0 toward log.
    static float applyTension (float u, float k) noexcept
    {
        u = juce::jlimit (0.f, 1.f, u);
        if (std::abs (k) < 1.0e-4f) return u;
        const float exponent = std::pow (8.f, -k); // k>0 -> <1 ; k<0 -> >1
        return std::pow (u, exponent);
    }
};

// Three slots keep each audio snapshot immutable for the duration of a block.
// The audio thread owns one slot, the writer owns another, and a single atomic
// hand-off exchanges either slot with the middle one. A mutex serialises GUI
// edits and host state calls. Copying and reclaiming vectors stay on that side.
class DualCurveModel
{
public:
    struct Snapshot
    {
        CurveShape start = CurveShape::defaultStart();
        CurveShape stop = CurveShape::defaultStop();
    };

    void setStart (CurveShape shape)
    {
        const std::lock_guard<std::mutex> lock (writerMutex_);
        slots_[writerSlot_] = { std::move (shape), slots_[latestSlot_].stop };
        publish();
    }

    void setStop (CurveShape shape)
    {
        const std::lock_guard<std::mutex> lock (writerMutex_);
        slots_[writerSlot_] = { slots_[latestSlot_].start, std::move (shape) };
        publish();
    }

    void setBoth (Snapshot snapshot)
    {
        const std::lock_guard<std::mutex> lock (writerMutex_);
        slots_[writerSlot_] = std::move (snapshot);
        publish();
    }

    Snapshot getSnapshot() const
    {
        const std::lock_guard<std::mutex> lock (writerMutex_);
        return slots_[latestSlot_];
    }

    CurveShape getStart() const
    {
        const std::lock_guard<std::mutex> lock (writerMutex_);
        return slots_[latestSlot_].start;
    }

    CurveShape getStop() const
    {
        const std::lock_guard<std::mutex> lock (writerMutex_);
        return slots_[latestSlot_].stop;
    }

    void beginAudioBlock() noexcept
    {
        if ((middle_.load (std::memory_order_acquire) & pending) != 0u)
            audioSlot_ = middle_.exchange (audioSlot_, std::memory_order_acq_rel) & slotMask;
    }

    float evalStart (float t) const noexcept { return slots_[audioSlot_].start.evaluate (t); }
    float evalStop  (float t) const noexcept { return slots_[audioSlot_].stop.evaluate (t); }
    std::uint64_t getRevision() const noexcept { return revision_.load (std::memory_order_acquire); }

private:
    void publish() noexcept
    {
        latestSlot_ = writerSlot_;
        writerSlot_ = middle_.exchange (writerSlot_ | pending, std::memory_order_acq_rel) & slotMask;
        revision_.fetch_add (1, std::memory_order_release);
    }

    static constexpr unsigned slotMask = 3u;
    static constexpr unsigned pending = 4u;
    static_assert (std::atomic<unsigned>::is_always_lock_free);

    std::array<Snapshot, 3> slots_;
    std::atomic<unsigned> middle_ { 1 };
    unsigned audioSlot_ = 0;
    unsigned writerSlot_ = 2;
    unsigned latestSlot_ = 0;
    std::atomic<std::uint64_t> revision_ { 0 };
    mutable std::mutex writerMutex_;
};
