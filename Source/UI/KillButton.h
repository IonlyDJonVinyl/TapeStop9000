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
        using C = juce::Colour;
        const float side = (float) juce::jmin (getWidth(), getHeight());
        g.addTransform (juce::AffineTransform::scale (side / 134.f)
            .translated ((getWidth() - side) * 0.5f, (getHeight() - side) * 0.5f));
        auto disc = [&] (float radius, float y, C colour)
        {
            g.setColour (colour);
            g.fillEllipse (67 - radius, y - radius, radius * 2, radius * 2);
        };

        // The socket stays fixed while the cap travels down its skirt.
        disc (64, 69, C (0xff08080b));
        juce::ColourGradient steel (C (0xff77716a), 22, 16, C (0xff17181b), 110, 117, false);
        steel.addColour (0.17, C (0xff636367));
        steel.addColour (0.39, C (0xff27282d));
        steel.addColour (0.65, C (0xff101015));
        steel.addColour (0.88, C (0xff484747));
        g.setGradientFill (steel);
        g.fillEllipse (5, 6, 124, 124);
        disc (59, 68, C (0xff0a090b));
        disc (56, 68, C (0xff471011));
        disc (54, 68, C (0xff080507));
        for (int i = 0; i < 6; ++i)
        {
            g.setColour (C (0xffff3300).withAlpha (depth_ * (0.32f - 0.045f * i)));
            g.drawEllipse (10.f - i, 11.f - i, 114.f + 2 * i, 114.f + 2 * i, 2.f);
        }
        g.setColour (C (0xffff4c18).withAlpha (0.24f + 0.76f * depth_));
        g.drawEllipse (10, 11, 114, 114, 2.f);
        g.setColour (C (0xffffcc83).withAlpha (depth_));
        g.drawEllipse (10, 11, 114, 114, 1.f);

        const float y = 57.f + 13.f * depth_;
        const float radius = 49.f - 4.5f * depth_;
        const float left = 67.f - radius;
        juce::ColourGradient skirt (C (0xff590006), left, 0, C (0xff320005), 134 - left, 0, false);
        skirt.addColour (0.14, C (0xffad210e));
        skirt.addColour (0.25, C (0xff980005));
        skirt.addColour (0.76, C (0xff580001));
        skirt.addColour (0.92, C (0xffb90808));
        g.setGradientFill (skirt);
        g.fillEllipse (left, 74 - radius, 2 * radius, 2 * radius);
        g.fillRect (left, y, 2 * radius, 74 - y);
        disc (radius, y + 2, C (0xff710003));
        disc (radius, y, C (0xffb33217));
        juce::ColourGradient resin (C (0xffff6021), 49, y - 28, C (0xff750003), 77, y + radius, true);
        resin.addColour (0.38, C (0xffe52208));
        resin.addColour (0.75, C (0xffad0a05));
        resin.addColour (0.92, C (0xff730705));
        g.setGradientFill (resin);
        g.fillEllipse (left + 1, y - radius + 1, 2 * radius - 2, 2 * radius - 2);
        disc (radius - 2, y, C (0xffff330e).withAlpha (0.26f * depth_));

        // Diffuse red rubber with a shallow moulded ridge.
        g.setColour (C (0x55ff8b57));
        g.drawEllipse (left + 3, y - radius + 3, 2 * radius - 6, 2 * radius - 6, 1.1f);
        Theme::grain (g, { 2, 2, 130, 130 }, .46f);
        if (hasKeyboardFocus (false))
        {
            g.setColour (juce::Colours::white);
            g.drawEllipse (2, 3, 130, 130, 1.5f);
        }
    }

private:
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
