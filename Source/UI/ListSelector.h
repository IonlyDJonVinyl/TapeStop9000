#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Theme.h"

// A vertical list of options where the active one is highlighted in neon.
// Used for MODE and ENGINE QUALITY columns.
class ListSelector : public juce::Component, public juce::SettableTooltipClient
{
public:
    ListSelector (juce::StringArray items, juce::Colour accent, juce::String title)
        : items_ (std::move (items)), accent_ (accent), title_ (std::move (title)) {}

    std::function<void (int)> onSelected;
    std::function<void (int)> onShiftSelected;

    int  getSelectedIndex() const noexcept { return selected_; }
    void setSelectedIndex (int i, bool notify = false)
    {
        i = juce::jlimit (0, items_.size() - 1, i);
        if (i == selected_) return;
        selected_ = i;
        if (notify && onSelected) onSelected (selected_);
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto rects = rowRects();
        for (int i = 0; i < (int) rects.size(); ++i)
        {
            if (rects[(size_t) i].contains (e.position))
            {
                setSelectedIndex (i, true);
                if (e.mods.isShiftDown() && onShiftSelected)
                    onShiftSelected (i);
                return;
            }
        }
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (4.f);
        // Panel is OPTIONAL when title is empty — saves it from drawing on top
        // of an already-painted panel in the banner background.
        if (title_.isNotEmpty())
        {
            Theme::fillPanel (g, r, 5.f);
            g.setColour (accent_);
            g.setFont (Theme::panelFont (10.f));
            g.drawText (title_, r.removeFromTop (16.f).toNearestInt(),
                        juce::Justification::centred);
        }

        const auto rects = rowRects();
        // Font size scales with row height so the labels always fit cleanly
        // inside the painted box, regardless of how small/large the widget is.
        const float rowH = rects.empty() ? 12.f : rects.front().getHeight();
        const float fontSz = rowH * .79f;
        g.setFont (Theme::panelFont (fontSz, .045f));
        for (int i = 0; i < (int) rects.size(); ++i)
        {
            const auto rr = rects[(size_t) i].reduced (1.5f, .65f);
            const auto stripe = Theme::cutPlate (rr, rr.getHeight() * .24f);
            const bool on = (i == selected_);
            if (on)
            {
                auto ink = juce::ColourGradient (accent_.brighter (.23f), rr.getX(), rr.getY(),
                                                 accent_, rr.getRight(), rr.getBottom(), false);
                g.setGradientFill (ink);
                g.fillPath (stripe);
                g.setColour (Theme::bg);
                g.fillRect (rr.withX (rr.getRight() - 8.f).withWidth (3.f).reduced (0.f, 4.f));
            }
            else
            {
                g.setColour (Theme::panelDark.withAlpha (.52f));
                g.fillPath (stripe);
            }
            g.setColour (on ? Theme::bg : Theme::textBright.withAlpha (.84f));
            g.drawFittedText (items_[i], rr.reduced (10.f, 0.f).toNearestInt(),
                              juce::Justification::centredLeft, 1);
        }
    }

private:
    std::vector<juce::Rectangle<float>> rowRects() const
    {
        std::vector<juce::Rectangle<float>> v;
        auto r = getLocalBounds().toFloat().reduced (4.f);
        if (title_.isNotEmpty()) r = r.withTrimmedTop (18.f);
        const float h = r.getHeight() / (float) juce::jmax (1, items_.size());
        for (int i = 0; i < items_.size(); ++i)
            v.push_back ({ r.getX(), r.getY() + (float) i * h, r.getWidth(), h });
        return v;
    }

    juce::StringArray items_;
    juce::Colour      accent_;
    juce::String      title_;
    int               selected_ = 0;
};
