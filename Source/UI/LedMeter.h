#pragma once
#include <array>
#include <cmath>
#include <juce_gui_basics/juce_gui_basics.h>
#include "Theme.h"

// One peak-hold display per bus. Both channels are sampled on the editor's
// 30 Hz timer, including transients that fall between successive UI frames.
class LedMeter : public juce::Component
{
public:
    void update (const std::array<float, 2>& peaks, int channels)
    {
        const bool mono = channels == 1;
        bool changed = mono != mono_;
        if (changed)
        {
            mono_ = mono;
            lanes_ = {};
        }

        for (size_t ch = 0; ch < peaks.size(); ++ch)
        {
            auto& lane = lanes_[ch];
            const float db = juce::Decibels::gainToDecibels (peaks[ch], floorDb);
            const float previousLevel = lane.level;
            const float previousPeak = lane.peak;
            lane.level = juce::jmax (db, lane.level - 1.f);
            if (db >= lane.peak)
            {
                lane.peak = db;
                lane.holdFrames = 18;
            }
            else if (lane.holdFrames > 0)
                --lane.holdFrames;
            else
                lane.peak = juce::jmax (lane.level, lane.peak - .55f);

            changed |= previousLevel != lane.level || previousPeak != lane.peak;
        }
        if (changed)
            repaint();
    }

    void paint (juce::Graphics& g) override
    {
        using C = juce::Colour;
        g.addTransform (juce::AffineTransform::scale (getWidth() / 50.f, getHeight() / 301.f));

        const auto well = Theme::cutPlate ({ 1, 3, 48, 295 }, 5);
        g.setColour (C (0xff060709));
        g.fillPath (well);
        g.setGradientFill (juce::ColourGradient (C (0xff040406), 0, 3, C (0xff514f54), 45, 296, false));
        g.strokePath (well, juce::PathStrokeType (1.3f));

        if (mono_)
            drawLane (g, lanes_[0], { 10, 23, 30, 230 }, "MONO");
        else
        {
            drawLane (g, lanes_[0], { 6, 23, 14, 230 }, "L");
            drawLane (g, lanes_[1], { 30, 23, 14, 230 }, "R");
            for (int i = 0; i < segments; i += 3)
            {
                const float y = 23.f + (i + .5f) * 230.f / segments;
                const float half = i % 6 == 0 ? 2.7f : 1.5f;
                g.setColour (C (0xff716e71));
                g.drawLine (25.f - half, y, 25.f + half, y, .9f);
            }
        }

        const float peak = mono_ ? lanes_[0].peak : juce::jmax (lanes_[0].peak, lanes_[1].peak);
        const bool silent = peak < -60.f;
        const auto text = silent ? juce::String ("--") : juce::String (peak, 1);
        g.setColour (C (0xff26262a));
        g.fillRect (6, 259, 38, 1);
        g.setColour (silent ? Theme::textDim : colourAt (peak));
        g.setFont (Theme::valueFont (15.5f));
        g.drawFittedText (text, 3, 261, 44, 20, juce::Justification::centred, 1);
        g.setFont (Theme::panelFont (12.f, .08f));
        g.setColour (Theme::textDim);
        g.drawText ("dBFS", 3, 279, 44, 15, juce::Justification::centred);
    }

private:
    static constexpr int segments = 31;
    static constexpr float floorDb = -62.f;

    struct Lane
    {
        float level = floorDb, peak = floorDb;
        int holdFrames = 0;
    };

    static juce::Colour colourAt (float db)
    {
        if (db >= 0.f)   return juce::Colour (0xffff4636);
        if (db >= -6.f)  return Theme::orange;
        if (db >= -12.f) return Theme::amber;
        return juce::Colour (0xff55e847).interpolatedWith (Theme::lime,
                             juce::jlimit (0.f, 1.f, (db + 60.f) / 46.f));
    }

    static void drawLane (juce::Graphics& g, const Lane& lane, juce::Rectangle<float> rail,
                          const char* channel)
    {
        g.setColour (Theme::textDim);
        g.setFont (Theme::panelFont (12.f));
        g.drawText (channel, rail.withY (6.f).withHeight (15.f).expanded (2.f, 0.f),
                    juce::Justification::centred);
        const float pitch = rail.getHeight() / segments;
        const int peakIndex = (int) std::ceil (juce::jlimit (0.f, 60.f, -lane.peak) * .5f);
        for (int i = 0; i < segments; ++i)
        {
            const float threshold = -2.f * i;
            const bool lit = lane.level >= threshold;
            const bool holding = lane.peak >= -60.f && peakIndex == i;
            const auto ink = colourAt (threshold);
            const auto cell = rail.withY (rail.getY() + pitch * i).withHeight (pitch).reduced (0.f, .88f);
            if (lit || holding)
            {
                g.setColour (ink.withAlpha (.16f));
                g.fillRoundedRectangle (cell.expanded (1.5f, .9f), 1.7f);
            }
            const auto lens = lit || holding ? ink : juce::Colour (0xff16171b).interpolatedWith (ink, .09f);
            g.setColour (lens);
            g.fillRoundedRectangle (cell, 1.1f);
            g.setColour (juce::Colours::white.withAlpha (holding ? .83f : lit ? .30f : .07f));
            g.fillRect (cell.reduced (1.f, 0.f).withHeight (holding ? 1.5f : .85f));
        }
    }

    std::array<Lane, 2> lanes_ {};
    bool mono_ = false;
};
