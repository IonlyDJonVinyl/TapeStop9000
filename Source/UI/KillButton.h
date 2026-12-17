#pragma once
#include <cmath>
#include "Theme.h"
#include <juce_gui_basics/juce_gui_basics.h>

// Latching STOP plunger with independent mouse-down and automation states.
class KillButton : public juce::Component,
                   public juce::SettableTooltipClient,
                   private juce::Timer
{
public:
    KillButton()
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setWantsKeyboardFocus (true);
        setRepaintsOnMouseActivity (true);
    }

    std::function<void (bool)> onPressedChange;
    bool isLatched() const noexcept { return latched_; }

    void setLatched (bool value)
    {
        if (latched_ == value) return;
        latched_ = value;
        startTimerHz (60);
        repaint();
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        grabKeyboardFocus();
        pressed_ = true;
        startTimerHz (60);
        repaint();
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const bool click = pressed_ && getLocalBounds().contains (e.getPosition());
        pressed_ = false;
        startTimerHz (60);
        if (click)
            toggle();
        repaint();
    }
    void mouseExit (const juce::MouseEvent&) override { if (pressed_) { pressed_ = false; startTimerHz (60); repaint(); } }
    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::spaceKey || key == juce::KeyPress::returnKey)
        {
            toggle();
            return true;
        }
        return false;
    }

    void paint (juce::Graphics& g) override
    {
        juce::Graphics::ScopedSaveState save (g);
        const float side = (float) juce::jmin (getWidth(), getHeight());
        g.addTransform (juce::AffineTransform::scale (side / 134.f)
            .translated (getWidth() * .5f, (getHeight() - side) * .5f));

        drawSocket (g);
        const float scale = 1.f - depth_ * .075f;
        g.addTransform (juce::AffineTransform::scale (scale).translated (0, 53.f + 18.f * depth_));
        drawCap (g);
    }

private:
    using C = juce::Colour;
    using Gradient = juce::ColourGradient;

    static juce::Rectangle<float> oval (float y, float rx, float ry)
    {
        return { -rx, y - ry, 2 * rx, 2 * ry };
    }

    void drawSocket (juce::Graphics& g) const
    {
        const auto plate = Theme::cutPlate ({ -64, 16, 128, 104 }, 6);
        g.setColour (C (0xff0a070b));
        g.fillPath (plate);
        g.setColour (hasKeyboardFocus (false) ? juce::Colours::white
                                               : Theme::pink.withAlpha (.66f + .34f * depth_));
        g.strokePath (plate, juce::PathStrokeType (1.2f));

        // Warm metal bezel, with a separate lamp that follows the switch travel.
        g.setColour (C (0xdf010003));
        g.fillEllipse (oval (76, 63, 57));
        auto rim = Gradient::vertical (C (0xffffb95b), 18, C (0xff5b0f03), 129);
        rim.addColour (.45, C (0xffff8c29));
        rim.addColour (.64, C (0xffaa3307));
        rim.addColour (.81, C (0xff601108));
        rim.addColour (.95, C (0xffff7621));
        g.setGradientFill (rim);
        g.fillEllipse (oval (74, 61, 55));

        auto metal = Gradient::horizontal (C (0xfff87b18), -60, C (0xff8e1907), 60);
        metal.addColour (.05, C (0xffed3803));
        metal.addColour (.11, C (0xff0f0004));
        metal.addColour (.23, C (0xff6a0801));
        metal.addColour (.4, C (0xff100004));
        metal.addColour (.65, C (0xff550302));
        metal.addColour (.78, C (0xfff83102));
        metal.addColour (.87, C (0xff2a0004));
        metal.addColour (.96, C (0xff070005));
        g.setGradientFill (metal);
        g.fillEllipse (oval (74, 59.5f, 53.5f));
        g.setColour (C (0xff030104));
        g.fillEllipse (oval (73, 56, 50));
        g.setColour (C (0xffff5400).withAlpha (.1f + .9f * depth_));
        g.drawEllipse (oval (74, 57, 51), 4.f);
        g.setColour (C (0xffffef9e).withAlpha (depth_));
        g.drawEllipse (oval (74, 57, 51), 1.8f);

        // A narrow red reflection on the barrel falls away under the overhang.
        g.setGradientFill (metal);
        g.fillEllipse (oval (74, 52, 45));
        Gradient shade (C (0xff060106), 0, 60, C (0x00330801), 0, 121, true);
        shade.addColour (.72, C (0xf0090003));
        g.setGradientFill (shade);
        g.fillEllipse (oval (74, 52, 45));
        g.setColour (C (0x7ce74706));
        g.drawEllipse (oval (74, 51, 45), .7f);
    }

    void drawCap (juce::Graphics& g) const
    {
        auto lip = Gradient::horizontal (C (0xff7c0300), -51, C (0xffff6d07), 51);
        lip.addColour (.05, C (0xffff4f02));
        lip.addColour (.09, C (0xff780001));
        lip.addColour (.135, C (0xffb60c01));
        lip.addColour (.25, C (0xff460004));
        lip.addColour (.53, C (0xff910002));
        lip.addColour (.78, C (0xff3f0001));
        lip.addColour (.91, C (0xffff2c00));
        g.setGradientFill (lip);
        g.fillEllipse (oval (5, 51, 47));

        // Foreshorten the glass and its rolled edge together.
        g.addTransform (juce::AffineTransform::scale (1.f, .91f));
        Gradient lens (C (0xffffc413), -12, -30, C (0xff580002), 1, 45, true);
        lens.addColour (.23, C (0xffff6d00));
        lens.addColour (.46, C (0xfffb2100));
        lens.addColour (.76, C (0xffc70600));
        g.setGradientFill (lens);
        g.fillEllipse (oval (0, 51, 51));

        Gradient edge (C (0x00ff3300), 0, 0, C (0xffb51102), 51, 0, true);
        edge.addColour (.77, C (0x00ff3300));
        edge.addColour (.85, C (0x44520000));
        edge.addColour (.94, C (0xcdff3500));
        edge.addColour (.975, C (0xc5830000));
        g.setGradientFill (edge);
        g.fillEllipse (oval (0, 51, 51));

        Gradient rim (C (0xffffef91), -20, -45, C (0x00ff5800), -8, 24, true);
        rim.addColour (.28, C (0xffffa212));
        g.setGradientFill (rim);
        g.drawEllipse (oval (0, 50, 50), 2.4f);
        g.setColour (C (0xffff3100).withAlpha (.25f * depth_));
        g.fillEllipse (oval (0, 49, 49));

        // Narrow curved reflections follow the bevel at grazing angles.
        juce::Path reflection;
        reflection.startNewSubPath (-46, -3);
        reflection.cubicTo (-44, -33, -16, -52, 12, -44);
        reflection.cubicTo (-15, -47, -38, -30, -46, -3);
        reflection.startNewSubPath (20, 42);
        reflection.quadraticTo (35, 36, 44, 16);
        reflection.quadraticTo (36, 38, 20, 42);
        g.setColour (C (0xa5ffb81b));
        g.fillPath (reflection);

        Gradient bounce (C (0xffffb31a), 33, 35, C (0x00ff3a00), 43, 35, true);
        g.setGradientFill (bounce);
        g.fillEllipse (oval (0, 49, 49));
        g.setColour (C (0x9fffffcc));
        g.drawEllipse (oval (0, 50.8f, 50.8f), .38f);
        g.addTransform (juce::AffineTransform::scale (1.f, .73f).rotated (-.34f).translated (-12, -30));
        Gradient glint (C (0xffffffff), 0, 0, C (0x00ffb000), 20, 0, true);
        glint.addColour (.26, C (0xfffffff1));
        glint.addColour (.39, C (0xf9fff387));
        glint.addColour (.6, C (0x99ffce10));
        g.setGradientFill (glint);
        g.fillEllipse (oval (0, 20, 20));
        g.setColour (C (0xdfffffdb));
        g.fillRoundedRectangle (-6.f, -5.5f, 12.f, 11.f, 3.f);
    }

    void toggle()
    {
        setLatched (! latched_);
        if (onPressedChange) onPressedChange (latched_);
    }
    void timerCallback() override
    {
        const float target = pressed_ ? 1.f : (latched_ ? 0.82f : 0.f);
        if (target == depth_) { stopTimer(); return; }
        depth_ += (target - depth_) * 0.32f;
        if (std::abs (target - depth_) < 0.002f) depth_ = target;
        repaint();
    }

    bool pressed_ = false, latched_ = false;
    float depth_ = 0.f;
};
