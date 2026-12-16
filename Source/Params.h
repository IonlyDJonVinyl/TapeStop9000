#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace P
{
    // Core tape stop
    static constexpr auto kKill          = "kill";
    static constexpr auto kStartTrigger  = "start_trigger";
    static constexpr auto kTime          = "time";
    static constexpr auto kSync          = "sync";
    static constexpr auto kSyncDiv       = "sync_div";
    static constexpr auto kInertia       = "inertia";
    static constexpr auto kFriction      = "friction";
    static constexpr auto kTorque        = "torque";

    // Selectors
    static constexpr auto kMode          = "mode";
    static constexpr auto kQuality       = "quality";

    // Character
    static constexpr auto kWow           = "wow";
    static constexpr auto kFlutter       = "flutter";
    static constexpr auto kNoise         = "noise";
    static constexpr auto kSaturate      = "saturate";

    // Instability
    static constexpr auto kWobble        = "wobble";
    static constexpr auto kDropouts      = "dropouts";
    static constexpr auto kPitchDrift    = "pitch_drift";
    static constexpr auto kRandom        = "random";

    // Output
    static constexpr auto kInput         = "input";
    static constexpr auto kOutput        = "output";
    static constexpr auto kMix           = "mix";

    // Reverse / loop
    static constexpr auto kReverse       = "reverse";    // (legacy bool, kept for state compat)
    static constexpr auto kDirection     = "direction";  // 3-state: SLIP REV / FWD / REV
    static constexpr auto kRebound       = "rebound";
    static constexpr auto kLoopActive    = "loop_active";
    static constexpr auto kLoopLen       = "loop_len";

    inline juce::StringArray directionNames()
    {
        // Order matches the painted labels on the panel image (top→bottom).
        return { "SLIP REV", "FWD", "REV" };
    }
    enum class Direction { SlipRev = 0, Fwd = 1, Rev = 2 };

    // Sync divisions for the tape stop "1 BAR" selector
    inline juce::StringArray syncDivNames()
    {
        return { "1/16", "1/8", "1/4", "1/2", "1 Bar", "2 Bar", "4 Bar", "8 Bar" };
    }
    // Multiplier applied to one-beat duration to get the synced time in seconds
    inline double syncDivBeats (int idx)
    {
        // beats per division (4 beats per bar in 4/4)
        static const double v[] = { 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0, 32.0 };
        return v[juce::jlimit (0, 7, idx)];
    }

    inline juce::StringArray modeNames()
    {
        return { "TAPE", "VINYL", "POWER LOSS", "MELT", "DRUNK MOTOR", "GRAVITY", "REVERSE BRAKE" };
    }
    inline juce::StringArray qualityNames()
    {
        return { "ULTRA CLEAN", "VINTAGE SAMPLER", "CASSETTE", "VHS", "MPC 60", "CDJ BRAKE", "CORRUPTED" };
    }
    // Loop lengths — 8 values to match the reference beat-pad asset (4×2 grid).
    inline juce::StringArray loopLenNames()
    {
        return { "1/16", "1/8", "1/4", "1/2", "3/4", "1", "2", "4" };
    }
    inline double loopLenBeats (int idx)
    {
        // Beats per loop: 1/16-note … 4 bars (in 4/4)
        static const double v[] = { 0.25, 0.5, 1.0, 2.0, 3.0, 4.0, 8.0, 16.0 };
        return v[juce::jlimit (0, 7, idx)];
    }

    inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
    {
        using namespace juce;
        AudioProcessorValueTreeState::ParameterLayout layout;
        auto pct = [] (const char* id, const String& name, float def)
        {
            return std::make_unique<AudioParameterFloat> (
                ParameterID { id, 1 }, name,
                NormalisableRange<float> (0.f, 1.f, 0.001f), def);
        };

        layout.add (std::make_unique<AudioParameterBool>  (ParameterID{ kKill,         1 }, "Stop",     false));
        layout.add (std::make_unique<AudioParameterBool>  (ParameterID{ kStartTrigger, 1 }, "Start",    false));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID{ kTime,         1 }, "Time",
            NormalisableRange<float>(0.05f, 30.f, 0.01f, 0.5f), 8.0f));
        layout.add (std::make_unique<AudioParameterBool>  (ParameterID{ kSync,         1 }, "Sync",     true));
        layout.add (std::make_unique<AudioParameterChoice>(ParameterID{ kSyncDiv,      1 }, "Sync Division", syncDivNames(), 4));

        // Tape stop physics — these only matter once STOP is pressed, so any
        // sensible value is fine. Pick mid values so the curves feel natural.
        layout.add (pct (kInertia,  "Inertia",  0.50f));
        layout.add (pct (kFriction, "Friction", 0.50f));
        layout.add (pct (kTorque,   "Torque",   0.50f));

        layout.add (std::make_unique<AudioParameterChoice>(ParameterID{ kMode,    1 }, "Mode",    modeNames(),    0));
        // Quality default = 0 (ULTRA CLEAN) so the plugin is bit-clean when loaded.
        layout.add (std::make_unique<AudioParameterChoice>(ParameterID{ kQuality, 1 }, "Quality", qualityNames(), 0));

        // Character + instability default to 0.0 → no audible processing on load.
        layout.add (pct (kWow,      "Wow",      0.0f));
        layout.add (pct (kFlutter,  "Flutter",  0.0f));
        layout.add (pct (kNoise,    "Noise",    0.0f));
        layout.add (pct (kSaturate, "Saturate", 0.0f));

        layout.add (pct (kWobble,     "Wobble",     0.0f));
        layout.add (pct (kDropouts,   "Dropouts",   0.0f));
        layout.add (pct (kPitchDrift, "Pitch Drift", 0.0f));
        layout.add (pct (kRandom,     "Random",     0.0f));

        layout.add (std::make_unique<AudioParameterFloat> (ParameterID{ kInput,  1 }, "Input",
            NormalisableRange<float>(-24.f, 24.f, 0.1f), 0.f));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID{ kOutput, 1 }, "Output",
            NormalisableRange<float>(-24.f, 24.f, 0.1f), 0.f));
        layout.add (pct (kMix, "Mix", 1.0f));

        // Preserve the old ID and parameter order without offering a second
        // automation lane that competes with the direction selector.
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { kReverse, 1 }, "Reverse (legacy)", false,
                                                         AudioParameterBoolAttributes().withAutomatable (false)));
        // Direction: SLIP REV / FWD / REV — defaults to FWD (index 1) so the plugin is
        // a clean passthrough on load. SLIP reverses instantly. REV ramps the motor.
        layout.add (std::make_unique<AudioParameterChoice>(ParameterID{ kDirection,  1 }, "Direction", directionNames(), 1));
        layout.add (pct (kRebound, "Rebound", 0.32f));

        layout.add (std::make_unique<AudioParameterBool>  (ParameterID{ kLoopActive, 1 }, "Loop", false));
        layout.add (std::make_unique<AudioParameterChoice>(ParameterID{ kLoopLen,    1 }, "Loop Length", loopLenNames(), 4));

        return layout;
    }
}
