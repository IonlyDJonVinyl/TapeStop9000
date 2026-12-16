#pragma once
#include <cmath>
#include <juce_gui_basics/juce_gui_basics.h>
#include "Theme.h"

// Three detents share their centres with the printed legends and the handle.
class ReverseSwitch : public juce::Component,
                      public juce::SettableTooltipClient,
                      private juce::Timer
{
public:
    ReverseSwitch() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

    std::function<void (int)> onPositionChanged;
    int getPosition() const noexcept { return position_; }

    void setPosition (int value, bool notify = false)
    {
        value = juce::jlimit (0, 2, value);
        if (value == position_) return;
        position_ = value;
        startTimerHz (60);
        if (notify && onPositionChanged) onPositionChanged (position_);
        repaint();
    }

    void mouseMove (const juce::MouseEvent& e) override { setHover (rowAt (e.position.y)); }
    void mouseExit (const juce::MouseEvent&) override { setHover (-1); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragging_ = true;
        setPosition (rowAt (e.position.y), true);
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragging_)
            setPosition (rowAt (e.position.y), true);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        // Only a physical SLIP gesture springs back. A host-written
        // direction remains authoritative until the next gesture.
        if (dragging_ && position_ == 0)
            setPosition (1, true);
        dragging_ = false;
        setHover (getLocalBounds().contains (e.getPosition()) ? rowAt (e.position.y) : -1);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.addTransform (juce::AffineTransform::scale (getWidth() / width, getHeight() / height));
        const Box frame { 1, 5, 154, 104 };
        g.setColour (C (0xff080809));
        g.fillRoundedRectangle (frame, 8.f);
        g.setColour (C (0xff5d5d5f));
        g.drawRoundedRectangle (frame, 8.f, 1.f);
        g.setGradientFill (juce::ColourGradient (C (0xff363638), 1, 7, C (0xff181819), 1, 107, false));
        g.fillRoundedRectangle (frame.reduced (3), 5.f);
        drawTrack (g);
        drawLegends (g);
        drawHandle (g);
    }

private:
    using Box = juce::Rectangle<float>;
    using C = juce::Colour;
    static constexpr float width = 156.f, height = 114.f;
    static constexpr float firstRow = 15.f, rowHeight = 28.f;

    static float rowCentre (float row) noexcept { return firstRow + (row + .5f) * rowHeight; }

    int rowAt (float y) const noexcept
    {
        const float local = y * height / juce::jmax (1, getHeight());
        return juce::jlimit (0, 2, (int) ((local - firstRow) / rowHeight));
    }

    void setHover (int row)
    {
        if (row == hover_) return;
        hover_ = row;
        repaint();
    }

    static void drawTrack (juce::Graphics& g)
    {
        g.setColour (C (0xff464648));
        g.fillRect (Box { 8, 12, 72, 90 });
        g.setColour (C (0xff010102));
        g.fillRect (Box { 9, 13, 70, 87 });
        // Cylindrical rocker, deep in a rectangular cutout.
        juce::ColourGradient drum (C (0xff020203), 0, 21, C (0xff030304), 0, 93, false);
        drum.addColour (.10, C (0xff202022));
        drum.addColour (.25, C (0xff39393a));
        drum.addColour (.50, C (0xff1a1a1b));
        drum.addColour (.78, C (0xff0a0a0b));
        drum.addColour (.92, C (0xff1b1b1c));
        g.setGradientFill (drum);
        g.fillRect (Box { 11, 20, 66, 75 });
    }

    void drawLegends (juce::Graphics& g) const
    {
        const Box glass { 80, 10, 69, 94 };
        g.setGradientFill (juce::ColourGradient (C (0xff201f20), 80, 11, C (0xff09090a), 143, 100, false));
        g.fillRoundedRectangle (glass, 3.f);
        juce::Path reflection;
        reflection.addTriangle (81, 11, 144, 11, 81, 79);
        g.setGradientFill (juce::ColourGradient (C (0x4cffffff), 81, 11, C (0x11ffffff), 115, 49, false));
        g.fillPath (reflection);
        g.setColour (C (0xff545455));
        g.drawRoundedRectangle (glass, 3.f, .9f);
        g.setColour (C (0xff777779));
        g.drawLine (83, 10, 145, 10, .8f);

        static constexpr const char* names[] = { "SLIP REV", "FWD", "REV" };
        for (int i = 0; i < 3; ++i)
        {
            const bool active = position_ == i;
            const auto ink = i == 2 ? C (0xffff514b) : C (0xfff6f6f6);
            const auto row = Box { glass.getX(), firstRow + i * rowHeight, glass.getWidth(), rowHeight };
            if (i == hover_ && ! dragging_)
            {
                g.setColour (C (0x12ffffff));
                g.fillRect (row.reduced (1));
            }
            if (active)
            {
                g.setColour (ink.withAlpha (.20f));
                g.fillEllipse (81.f, row.getCentreY() - 3.f, 6.f, 6.f);
                g.setColour (ink);
                g.fillEllipse (82.5f, row.getCentreY() - 1.5f, 3.f, 3.f);
            }
            g.setColour (ink.withAlpha (active ? 1.f : .84f));
            g.setFont (juce::Font (juce::FontOptions (i == 0 ? 13.5f : 16.3f, juce::Font::plain)));
            g.drawText (names[i], row, juce::Justification::centred, false);
        }
    }

    void drawHandle (juce::Graphics& g) const
    {
        const float y = rowCentre (slide_);
        const float inset = dragging_ ? 1.4f : 0.f;
        const Box back { 13, y - 15, 62, 30 };
        const Box grip = back.reduced (7.f + inset, 6.f + inset).translated (0, 1.f);
        g.setColour (C (0xd0000000));
        g.fillRoundedRectangle (back.expanded (1.f).translated (0, 4).getIntersection ({ 9, 13, 70, 87 }), 3.f);
        g.setColour (C (0xff090909));
        g.fillRoundedRectangle (back, 3.f);
        juce::Path facet;
        facet.addQuadrilateral (14, y - 14, 74, y - 14, grip.getRight(), grip.getY(), grip.getX(), grip.getY());
        g.setGradientFill (juce::ColourGradient (C (0xff242425), 0, y - 14, C (0xff737374), 0, grip.getY(), false));
        g.fillPath (facet);
        for (const float side : { -1.f, 1.f })
        {
            const float edge = 44.f + side * 30.f;
            const float x = 44.f + side * grip.getWidth() * .5f;
            facet.clear();
            facet.addQuadrilateral (edge, y - 14, x, grip.getY(), x, grip.getBottom(), edge, y + 14);
            g.setGradientFill (juce::ColourGradient (C (0xff151515), edge, y, C (0xff464647), x, y, false));
            g.fillPath (facet);
            g.setColour (C (0xff79797a));
            g.drawLine (edge, y - 14, x, grip.getY(), .7f);
        }
        g.setGradientFill (juce::ColourGradient (C (0xff434344), 0, grip.getY(), C (0xff252526), 0, grip.getBottom(), false));
        g.fillRoundedRectangle (grip, 2.f);
        g.setColour (C (0xff888889));
        g.drawLine (grip.getX() + 1, grip.getY(), grip.getRight() - 1, grip.getY(), 1.f);
        g.setColour (C (0xff141415));
        g.drawLine (grip.getX() + 1, grip.getBottom(), grip.getRight() - 1, grip.getBottom(), 1.f);
    }

    void timerCallback() override
    {
        const float target = (float) position_;
        slide_ += (target - slide_) * .4f;
        if (std::abs (slide_ - target) < .005f)
        {
            slide_ = target;
            stopTimer();
        }
        repaint();
    }

    int position_ = 1, hover_ = -1;
    float slide_ = 1.f;
    bool dragging_ = false;
};
