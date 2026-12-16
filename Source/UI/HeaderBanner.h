#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"
#include "Theme.h"

// Scale the viewBox, not the ink that extends beyond the crop.
class HeaderBanner final : public juce::Component
{
public:
    HeaderBanner()
    {
        setInterceptsMouseClicks (false, false);
        setBufferedToImage (true);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black);
        if (art_)
            art_->draw (g, 1.f, juce::AffineTransform::scale (getWidth() / 1536.f, getHeight() / 288.f));
        else
        {
            g.setColour (juce::Colours::white);
            g.drawText ("TAPE STOP 9000", getLocalBounds(), juce::Justification::centred);
        }
        Theme::grain (g, getLocalBounds().toFloat(), 0.62f);
    }

private:
    std::unique_ptr<juce::Drawable> art_ = juce::Drawable::createFromImageData (
        BinaryData::tapestop_svg, BinaryData::tapestop_svgSize);
};
