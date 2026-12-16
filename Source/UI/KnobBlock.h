#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Theme.h"

// Labeled knob: title above, slider in middle, value readout below.
// Hosts a juce::Slider so it can use APVTS attachments.
class KnobBlock : public juce::Component
{
public:
    KnobBlock (const juce::String& title, juce::Colour accent, bool percent = true)
        : title_ (title), accent_ (accent), percent_ (percent)
    {
        slider_.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider_.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider_.setRange (0.0, 1.0, 0.001);
        slider_.onValueChange = [this]{ repaint(); };
        addAndMakeVisible (slider_);
    }

    juce::Slider& getSlider() noexcept { return slider_; }
    juce::Colour  getAccent() const noexcept { return accent_; }
    void setValueSuffix (juce::String s) { suffix_ = std::move (s); }
    void setShowTitle  (bool b) { showTitle_ = b; resized(); repaint(); }
    void setReadoutInTitle() { readoutInTitle_ = true; }

    static juce::Rectangle<float> readoutArea (juce::Rectangle<float> bounds)
    {
        return bounds.removeFromBottom (bounds.getHeight() * .17f);
    }
    void setSynced (bool synced)
    {
        if (synced_ == synced) return;
        synced_ = synced;
        slider_.setEnabled (! synced);
        slider_.setAlpha (synced ? 0.55f : 1.0f);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();
        const auto readout = readoutArea (bounds);
        const bool large = getWidth() > getHeight() * .75f;
        if (showTitle_)
        {
            auto title = title_;
            if (readoutInTitle_ && ! synced_)
                title << "  " << valueText();

            g.setColour (large ? Theme::textBright : accent_);
            g.setFont (Theme::panelFont (getHeight() * .118f, .06f));
            g.drawFittedText (title, bounds.removeFromTop (getHeight() * .16f).toNearestInt(),
                              juce::Justification::centred, 1);
        }

        if (readoutInTitle_)
            return;

        const auto window = Theme::cutPlate (readout.reduced (getWidth() * .16f, 1.5f),
                                             readout.getHeight() * .19f);
        g.setColour (juce::Colour (0xff08080a));
        g.fillPath (window);
        g.setColour (accent_.withAlpha (.22f));
        g.strokePath (window, juce::PathStrokeType (1.f));
        g.setColour (accent_);
        g.setFont (Theme::valueFont (getHeight() * .118f));
        g.drawText (valueText(), readout.toNearestInt(), juce::Justification::centred);
    }

    void resized() override
    {
        auto bounds = getLocalBounds().toFloat();
        bounds.removeFromBottom (readoutArea (bounds).getHeight());
        if (showTitle_)
            bounds.removeFromTop (getHeight() * .16f);
        slider_.setBounds (bounds.toNearestIntEdges());
    }

private:
    juce::String valueText() const
    {
        const double value = slider_.getValue();
        if (suffix_.isNotEmpty())
            return juce::String (value, 2) + " " + suffix_;
        if (percent_)
            return juce::String (juce::roundToInt (value * 100.0)) + "%";
        return juce::String (value, 2);
    }

    juce::Slider slider_;
    juce::String title_;
    juce::Colour accent_;
    juce::String suffix_;
    bool         percent_;
    bool         showTitle_ = true;
    bool         readoutInTitle_ = false;
    bool         synced_ = false;
};
