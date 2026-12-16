#pragma once
#include "PluginProcessor.h"
#include <iterator>

namespace Factory
{
enum Mode { tape, vinyl, powerLoss, melt, drunk, gravity, reverseBrake };
enum Quality { clean, sampler, cassette, vhs, mpc, cdj, crushed };
enum Shape { line, snap, glide, cliff, drag, doubleDip, steps, stall, kickback, coast };
enum Division { sixteenth, eighth, quarter, half, bar, twoBars, fourBars, eightBars };

struct Timing
{
    float seconds;
    int division;
};

constexpr Timing sync (Division d, float fallback = 8.f) { return { fallback, d }; }
constexpr Timing freeTime (float seconds) { return { seconds, -1 }; }

struct Motion
{
    int inertia, torque;
    // 0.6 + 1.2 * friction scales STOP duration in TapeStopEngine.
    float friction = .333f;
};

struct Colour
{
    int wow = 0, flutter = 0, noise = 0, saturation = 0;
    int wobble = 0, dropouts = 0, drift = 0;
};

struct Preset
{
    const char* bank;
    const char* name;
    Timing timing;
    Mode mode;
    Quality quality;
    Shape shape;
    Motion motion;
    Colour colour;
    int mix = 100;
    int loopPad = -1;
};

// IDs 2..5 retain the original sounds including their linear curves and friction.
// All fields in Colour, plus inertia, torque and mix, are percentages.
inline constexpr Preset presets[] {
    { "Originals", "Boss Fight Pause", sync (fourBars, .7f), tape, cassette, line, {60,50,.3f}, {30,20,15,40} },
    { "Originals", "Bedroom Bender", sync (half, .2f), drunk, clean, line, {30,70,.6f}, {} },
    { "Originals", "Vinyl Murder", sync (bar, .5f), vinyl, vhs, line, {70,30,.2f}, {50,30,20,60} },
    { "Originals", "Tape Meltdown", freeTime (.9f), melt, crushed, line, {80,20,.1f}, {60,50,40,80,30,20,40} },

    { "On the Grid", "1/16 Hat Choke", sync (sixteenth), tape, clean, snap, {1,96}, {} },
    { "On the Grid", "1/8 Snare Catch", sync (eighth), tape, cdj, cliff, {4,80}, {0,0,0,5} },
    { "On the Grid", "1/4 Kick Dive", sync (quarter), tape, clean, drag, {8,78}, {} },
    { "On the Grid", "1/2 Deck Brake", sync (half), tape, cdj, glide, {14,72}, {} },
    { "On the Grid", "1 Bar Freefall", sync (bar), tape, clean, cliff, {11,86}, {} },
    { "On the Grid", "1 Bar Two-Step", sync (bar), tape, clean, doubleDip, {8,68}, {} },
    { "On the Grid", "2 Bar Stairwell", sync (twoBars), tape, sampler, steps, {9,50}, {0,0,0,6} },
    { "On the Grid", "4 Bar Blackout", sync (fourBars), tape, clean, coast, {34,16}, {} },

    { "Cuts & Brakes", "Relay Click 60ms", freeTime (.06f), tape, clean, snap, {0,94}, {} },
    { "Cuts & Brakes", "Fader Chop", freeTime (.12f), tape, clean, cliff, {1,86}, {} },
    { "Cuts & Brakes", "Backspin Bite", freeTime (.37f), reverseBrake, cdj, kickback, {3,98}, {} },
    { "Cuts & Brakes", "Needle Tug", freeTime (.48f), tape, clean, doubleDip, {6,55}, {12,2} },
    { "Cuts & Brakes", "Platter Pinch", freeTime (.67f), tape, cdj, drag, {10,72}, {4,0,0,8} },
    { "Cuts & Brakes", "Gravity Well", freeTime (1.25f), gravity, clean, coast, {20,18}, {} },
    { "Cuts & Brakes", "Brake Then Bite", sync (half), reverseBrake, clean, kickback, {7,90}, {0,0,0,7} },
    { "Cuts & Brakes", "Dead Belt", freeTime (1.7f), tape, cassette, stall, {14,12}, {23,9,2,7,17,7,24} },

    { "Turntables", "Slipmat Drag", sync (quarter), tape, clean, glide, {12,92}, {7,1} },
    { "Turntables", "Bent Spindle", sync (half), tape, clean, coast, {24,34}, {61,3,0,0,0,0,12} },
    { "Turntables", "Runout Groove", sync (bar), tape, cdj, drag, {27,41}, {28,4,8,7} },
    { "Turntables", "Dusty B-Side", freeTime (1.18f), tape, sampler, glide, {35,45}, {16,5,11,14,0,3} },
    { "Turntables", "Warped Dubplate", sync (twoBars), tape, clean, doubleDip, {41,27}, {79,7,2,16,6,0,36} },
    { "Turntables", "Heavy Flywheel", freeTime (3.4f), tape, clean, coast, {86,11}, {11,1} },
    { "Turntables", "Off-Centre 45", freeTime (.78f), tape, cdj, kickback, {17,70}, {46,2,3,6,12,0,8} },
    { "Turntables", "Motor Unplugged", sync (twoBars), tape, clean, glide, {62,9}, {32,11,0,0,5,0,29} },

    { "Tape Room", "Clean Bias", sync (bar), tape, clean, glide, {24,64}, {0,0,0,5}, 65 },
    { "Tape Room", "Cassette Hiss", sync (half), tape, cassette, line, {22,51}, {6,2,18,3} },
    { "Tape Room", "Walkman Jog", sync (quarter), tape, cassette, snap, {7,72}, {29,16,3,8,24} },
    { "Tape Room", "Sunbaked C90", freeTime (1.9f), tape, cassette, drag, {39,20}, {55,21,5,13,9,4,37} },
    { "Tape Room", "Capstan Flutter", sync (half), tape, clean, stall, {16,61}, {3,49,0,6} },
    { "Tape Room", "VHS Tracking", sync (bar), tape, vhs, steps, {18,42}, {22,16,5,8,13,19,32} },
    { "Tape Room", "Splice Dropout", freeTime (.82f), tape, cassette, doubleDip, {5,81}, {11,3,2,2,0,45} },
    { "Tape Room", "Reel Drift", sync (twoBars), tape, clean, coast, {57,22}, {19,0,0,2,0,0,82} },

    { "Sampler Damage", "12-Bit Drum Bus", sync (quarter), tape, mpc, snap, {5,77}, {0,0,0,13}, 72 },
    { "Sampler Damage", "32k Chop Shop", sync (eighth), tape, sampler, cliff, {3,90}, {0,0,0,9} },
    { "Sampler Damage", "8-Bit Downshift", sync (half), tape, crushed, steps, {4,65}, {} },
    { "Sampler Damage", "Broken DAC", freeTime (.44f), tape, crushed, stall, {6,38}, {0,0,3,9,0,37} },
    { "Sampler Damage", "MPC Pitch Ladder", sync (bar), tape, mpc, steps, {7,62}, {0,0,0,8} },
    { "Sampler Damage", "Bitcrushed Tail", sync (bar), tape, crushed, drag, {18,27}, {21,9,0,6,6} },
    { "Sampler Damage", "Crunch in Parallel", freeTime (.32f), tape, sampler, snap, {3,75}, {0,0,0,36}, 34 },
    { "Sampler Damage", "Buffer Stumble", sync (half), tape, crushed, doubleDip, {10,91}, {0,18,0,5,21,13} },

    { "Live Loops (auto capture)", "1/16 Hat Rattle", sync (eighth), tape, clean, snap, {3,90}, {}, 100, 0 },
    { "Live Loops (auto capture)", "1/8 Chip Roll", sync (quarter), tape, crushed, steps, {5,77}, {}, 100, 1 },
    { "Live Loops (auto capture)", "1/4 Kick Lock", sync (quarter), tape, clean, cliff, {4,85}, {}, 100, 2 },
    { "Live Loops (auto capture)", "1/2 Snare Repeat", sync (half), tape, mpc, doubleDip, {8,65}, {0,0,0,7}, 100, 3 },
    { "Live Loops (auto capture)", "3/4 Polymeter", sync (bar), tape, sampler, coast, {13,50}, {}, 100, 4 },
    { "Live Loops (auto capture)", "1 Bar Drum Break", sync (bar), tape, mpc, glide, {19,81}, {0,0,0,9}, 100, 5 },
    { "Live Loops (auto capture)", "2 Bar Tape Bed", sync (twoBars), tape, cassette, drag, {33,41}, {15,6,1,6}, 100, 6 },
    { "Live Loops (auto capture)", "4 Bar Slow Drift", sync (twoBars), tape, clean, coast, {49,29}, {28,1,0,0,0,0,47}, 100, 7 }
};

constexpr int firstUserId = 100;
static_assert (std::size (presets) + 1 < firstUserId);

inline void setCurves (DualCurveModel& model, Shape shape)
{
    if (shape == line) return;
    CurveShape down, up;
    switch (shape)
    {
        case snap:
            down = { {{0,1},{.29f,.19f},{1,0}}, {.13f,.26f} };
            up = { {{0,0},{.18f,.92f},{1,1}}, {.24f,.2f} };
            break;
        case glide:
            down = { {{0,1},{.54f,.49f},{1,0}}, {-.29f,.28f} };
            up = { {{0,0},{.4f,.63f},{1,1}}, {-.1f,.26f} };
            break;
        case cliff:
            down = { {{0,1},{.66f,.96f},{.93f,.17f},{1,0}}, {-.3f,-.21f,.19f} };
            up = { {{0,0},{.12f,.85f},{1,1}}, {.11f,.43f} };
            break;
        case drag:
            down = { {{0,1},{.22f,.45f},{.7f,.12f},{1,0}}, {.1f,.17f,-.08f} };
            up = { {{0,0},{.3f,.72f},{1,1}}, {.08f,.23f} };
            break;
        case doubleDip:
            down = { {{0,1},{.28f,.42f},{.48f,.78f},{.86f,.1f},{1,0}}, {-.14f,.22f,-.18f,.12f} };
            up = { {{0,0},{.31f,.8f},{.48f,.63f},{1,1}}, {.14f,0,.24f} };
            break;
        case steps:
            down = { {{0,1},{.22f,1},{.26f,.75f},{.47f,.75f},{.51f,.5f},{.72f,.5f},{.76f,.25f},{.95f,.25f},{1,0}},
                     {0,0,0,0,0,0,0,0} };
            up = { {{0,0},{.12f,.5f},{.42f,.5f},{.55f,.75f},{.79f,.75f},{1,1}}, {0,0,0,0,0} };
            break;
        case stall:
            down = { {{0,1},{.17f,.71f},{.42f,.68f},{.52f,.18f},{.68f,.4f},{1,0}}, {0,0,.12f,0,-.2f} };
            up = { {{0,0},{.22f,.38f},{.43f,.16f},{.65f,.73f},{1,1}}, {0,0,-.18f,.1f} };
            break;
        case kickback:
            down = { {{0,1},{.32f,.89f},{.62f,.04f},{1,0}}, {-.22f,.16f,.12f} };
            up = { {{0,0},{.26f,.94f},{1,1}}, {.21f,.14f} };
            break;
        case coast:
            down = { {{0,1},{.38f,.9f},{1,0}}, {-.23f,-.29f} };
            up = { {{0,0},{.45f,.27f},{1,1}}, {-.25f,.2f} };
            break;
        default: return;
    }
    model.setStop (std::move (down));
    model.setStart (std::move (up));
}

// Build on a fresh instance so omitted controls always return to defaults.
// Only the message thread creates these snapshots.
inline juce::ValueTree makeState (int id)
{
    TapeStop9000Processor defaults;
    if (id == 1) return defaults.createCompleteState();
    if (id < 2 || id > (int) std::size (presets) + 1) return {};
    const auto& p = presets[id - 2];
    auto set = [&] (const char* key, float value)
    {
        auto* parameter = defaults.getState().getParameter (key);
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    };
    set (P::kMode, (float) p.mode);
    set (P::kQuality, (float) p.quality);
    set (P::kTime, p.timing.seconds);
    set (P::kSync, p.timing.division >= 0 ? 1.f : 0.f);
    if (p.timing.division >= 0) set (P::kSyncDiv, (float) p.timing.division);
    set (P::kInertia, p.motion.inertia * .01f);
    set (P::kFriction, p.motion.friction);
    set (P::kTorque, p.motion.torque * .01f);
    set (P::kWow, p.colour.wow * .01f);
    set (P::kFlutter, p.colour.flutter * .01f);
    set (P::kNoise, p.colour.noise * .01f);
    set (P::kSaturate, p.colour.saturation * .01f);
    set (P::kWobble, p.colour.wobble * .01f);
    set (P::kDropouts, p.colour.dropouts * .01f);
    set (P::kPitchDrift, p.colour.drift * .01f);
    set (P::kMix, p.mix * .01f);
    if (p.loopPad >= 0)
    {
        set (P::kLoopLen, (float) p.loopPad);
        set (P::kLoopActive, 1.f);
    }
    setCurves (defaults.getCurves(), p.shape);
    auto state = defaults.createCompleteState();
    state.setProperty ("factoryName", p.name, nullptr);
    return state;
}
}
