#pragma once

// Turns a held bool parameter into one trigger per 0 -> 1 transition.
// Intended for use on the audio thread only.
class RisingEdgeTrigger
{
public:
    bool consume (bool active) noexcept
    {
        const bool triggered = active && ! wasActive_;
        wasActive_ = active;
        return triggered;
    }

    void reset (bool active = false) noexcept
    {
        wasActive_ = active;
    }

private:
    bool wasActive_ = false;
};
