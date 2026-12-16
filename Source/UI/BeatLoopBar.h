#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Theme.h"

// The eight keys and the spaces between them share one layout for painting
// and hit testing. The chevron strip is the loop status indicator.
class BeatLoopBar : public juce::Component,
                    public juce::SettableTooltipClient
{
public:
    BeatLoopBar() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

    std::function<void (int, bool)> onLoopChanged;
    int getActiveIndex() const noexcept { return activeIdx_; }
    bool isActive() const noexcept { return activeIdx_ >= 0; }

    void setActiveIndex (int index, bool notify = false)
    {
        index = juce::jlimit (-1, 7, index);
        if (index == activeIdx_) return;
        if (activeIdx_ >= 0) lastIdx_ = activeIdx_;
        activeIdx_ = index;
        if (notify && onLoopChanged) onLoopChanged (activeIdx_, isActive());
        repaint();
    }

    void setLoopOn (bool on, bool notify = false) { setActiveIndex (on ? lastIdx_ : -1, notify); }

    void setTransportState (bool queued, bool capturing)
    {
        if (queued == queued_ && capturing == capturing_) return;
        queued_ = queued;
        capturing_ = capturing;
        repaint();
    }

    void mouseMove (const juce::MouseEvent& e) override { setHover (indexAt (e.position)); }
    void mouseExit (const juce::MouseEvent&) override { setHover (-1); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int index = indexAt (e.position);
        if (index < 0) return;
        pressedIdx_ = index;
        setActiveIndex (index == activeIdx_ ? -1 : index, true);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        pressedIdx_ = -1;
        setHover (indexAt (e.position));
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.addTransform (juce::AffineTransform::scale (getWidth() / width, getHeight() / height));
        // A single smoked touch surface with a bevel on all four sides.
        g.fillAll (C (0xff050506));
        g.setColour (C (0xff555659));
        g.drawRect (Box { .5f, .5f, width - 1, height - 1 }, .85f);
        g.setColour (C (0xff101011));
        g.fillRect (Box { 2, 2, 224, 110 });
        g.setColour (C (0xff030303));
        g.fillRect (Box { 4, 3, 220, 106 });
        g.setColour (C (0xff858586));
        g.drawLine (8, 8, 220, 8, 1.1f);
        for (const float x : { 1.f, width - 1.f })
        {
            const float dx = x < width * .5f ? 8.f : -8.f;
            g.setColour (C (0xff5d5e60));
            g.drawLine (x, 1, x + dx, 9, .8f);
            g.drawLine (x, 113, x + dx, 103, 1.f);
            g.setColour (C (0xff252527));
            g.drawLine (x + dx, 9, x + dx, 103, 2.3f);
        }

        juce::Path lip;
        lip.addQuadrilateral (9, 103, 219, 103, 226, 112, 2, 112);
        g.setGradientFill (juce::ColourGradient (C (0xff535355), 0, 103, C (0xff111112), 0, 112, false));
        g.fillPath (lip);
        g.setColour (C (0xff909092));
        g.drawLine (10, 103, 218, 103, .85f);

        juce::ColourGradient glass (C (0xff636365), 11, 9, C (0xff09090a), 152, 86, false);
        glass.addColour (.29, C (0xff343437));
        glass.addColour (.67, C (0xff161618));
        g.setGradientFill (glass);
        g.fillRect (Box { 10, 9, 208, 93 });
        for (int i = 0; i < 8; ++i)
            drawPad (g, i);
        drawStrip (g);
    }

private:
    using Box = juce::Rectangle<float>;
    using C = juce::Colour;
    static constexpr float width = 228.f, height = 114.f;

    static Box padAt (int index)
    {
        return { 11.f + 52.f * (index % 4), 11.f + 52.f * (index / 4), 50.f, 38.f };
    }

    int indexAt (juce::Point<float> point) const
    {
        if (getWidth() <= 0 || getHeight() <= 0) return -1;
        const juce::Point<float> p { point.x * width / getWidth(), point.y * height / getHeight() };
        for (int i = 0; i < 8; ++i)
            if (padAt (i).contains (p)) return i;
        return -1;
    }

    void setHover (int index)
    {
        if (hoverIdx_ == index) return;
        hoverIdx_ = index;
        repaint();
    }

    void drawPad (juce::Graphics& g, int index) const
    {
        static constexpr const char* labels[] = { "1/16", "1/8", "1/4", "1/2", "3/4", "1", "2", "4" };
        const auto key = padAt (index);
        const bool active = index == activeIdx_;
        const bool lit = active && ! queued_;
        const auto paper = active && queued_ ? Theme::amber : C (0xfff3f3f2);
        if (lit || index == hoverIdx_)
        {
            g.setColour (lit ? paper.withAlpha (index == pressedIdx_ ? .74f : .95f) : C (0x38ffffff));
            g.fillRect (key.reduced (.6f));
        }

        // Printed dot matrix, open in the centre so the divisions stay legible.
        g.setColour (lit ? C (0xff39393a) : paper.withAlpha (active ? 1.f : .8f));
        for (int row = 0; row < 12; ++row)
            for (int col = 0; col < 16; ++col)
            {
                if (row >= 3 && row <= 8 && col > 0 && col < 15) continue;
                g.fillRect (key.getX() + 1.7f + col * 3.f, key.getY() + 1.7f + row * 3.f, 1.6f, 1.6f);
            }

        g.setColour (lit ? C (0xff09090a) : paper);
        g.setFont (juce::Font (juce::FontOptions (16.f, juce::Font::plain)));
        g.drawText (labels[index], key, juce::Justification::centred, false);
    }

    void drawStrip (juce::Graphics& g) const
    {
        const auto ink = isActive() ? (queued_ ? Theme::amber : Theme::orange) : C (0xffeeeeee);
        constexpr float y = 56.f;
        g.setColour (ink);
        for (float direction : { -1.f, 1.f })
        {
            const float tip = width * .5f + direction * 99.f;
            juce::Path arrow;
            arrow.startNewSubPath (tip - direction * 5.f, y - 5.f);
            arrow.lineTo (tip, y);
            arrow.lineTo (tip - direction * 5.f, y + 5.f);
            g.strokePath (arrow, juce::PathStrokeType (2.1f));
            arrow.clear();
            arrow.addTriangle (tip - direction * 4.f, y, tip - direction * 9.f, y - 4.5f,
                               tip - direction * 9.f, y + 4.5f);
            g.fillPath (arrow);
        }

        for (int i = -29; i <= 29; ++i)
        {
            if (isActive() && i > -12 && i < 12) continue;
            for (int j = -1; j <= 1; ++j)
                g.fillRect (113.f + i * 3.f, y - 1.f + j * 3.f, 2.f, 2.f);
        }
        if (isActive())
        {
            g.setFont (Theme::panelFont (12.5f, .1f));
            g.drawText (queued_ ? "QUEUED" : capturing_ ? "CAPTURE" : "LOOP",
                        Box { 0, y - 7.f, width, 14.f }, juce::Justification::centred);
        }
    }

    int activeIdx_ = -1, lastIdx_ = 5, hoverIdx_ = -1, pressedIdx_ = -1;
    bool queued_ = false, capturing_ = false;
};
