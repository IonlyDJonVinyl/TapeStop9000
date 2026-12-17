#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Theme.h"

class UpdatePrompt final : public juce::Component
{
public:
    UpdatePrompt()
    {
        setTitle ("TapeStop 9000 update");
        setFocusContainerType (FocusContainerType::keyboardFocusContainer);

        later_.setExplicitFocusOrder (1);
        later_.setColour (juce::TextButton::buttonColourId, Theme::edgeLight);
        later_.setColour (juce::TextButton::textColourOffId, Theme::textBright);
        later_.onClick = [this] { dismiss(); };
        addAndMakeVisible (later_);

        viewRelease_.setExplicitFocusOrder (2);
        viewRelease_.setColour (juce::TextButton::buttonColourId, Theme::pink);
        viewRelease_.setColour (juce::TextButton::textColourOffId, Theme::pink);
        viewRelease_.setTooltip ("Open the release page on GitHub");
        viewRelease_.onClick = [this]
        {
            dismiss();
            if (onViewRelease)
                onViewRelease();
        };
        addAndMakeVisible (viewRelease_);
    }

    std::function<void()> onViewRelease;

    void show (const juce::String& installedVersion, const juce::String& latestVersion)
    {
        if (isVisible())
            return;

        installedVersion_ = installedVersion;
        latestVersion_ = latestVersion.trimCharactersAtStart ("vV");
        setDescription ("Installed version " + installedVersion_ + ". Version "
                           + latestVersion_ + " is available on GitHub.");

        auto* focused = getCurrentlyFocusedComponent();
        previousFocus_ = getParentComponent()->isParentOf (focused) ? focused : nullptr;
        const SafePointer<UpdatePrompt> safe (this);
        enterModalState (false, juce::ModalCallbackFunction::create ([safe] (int)
        {
            // The host can hide its editor while the prompt is open.
            if (safe != nullptr && ! safe->isCurrentlyModal (false))
                safe->setVisible (false);
        }));
        toFront (false);
        later_.grabKeyboardFocus();
    }

    void resized() override
    {
        const auto transform = panelTransform();
        later_.setBounds (Box (23, 156, 142, 35).transformedBy (transform).toNearestIntEdges());
        viewRelease_.setBounds (Box (175, 156, 258, 35).transformedBy (transform).toNearestIntEdges());
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (.66f));
        g.addTransform (panelTransform());

        const Box bounds { 0, 0, panelWidth, panelHeight };
        g.setColour (juce::Colours::black.withAlpha (.55f));
        g.fillPath (Theme::cutPlate (bounds.expanded (5).translated (0, 3), 15));

        const auto frame = Theme::cutPlate (bounds.reduced (.5f), 12);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff585258), 0, 0,
                                                Theme::bg, panelWidth, panelHeight, false));
        g.fillPath (frame);
        g.setColour (Theme::edgeLight.withAlpha (.72f));
        g.strokePath (frame, juce::PathStrokeType (1.f));

        const auto panel = bounds.reduced (3);
        const auto face = Theme::cutPlate (panel, 9);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2b2429), 0, 3,
                                                juce::Colour (0xff100f13), 0, panelHeight, false));
        g.fillPath (face);
        {
            juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (face);
            Theme::grain (g, panel, .9f);
        }

        // Match the STOP panel's diagonal marks and the preset rail's bevel.
        for (int stripe = 0; stripe < 4; ++stripe)
        {
            const float offset = (float) stripe * 7.f;
            g.setColour (Theme::pink.withAlpha (stripe % 2 == 0 ? .9f : .45f));
            g.drawLine (404.f + offset, 27.f, 410.f + offset, 14.f, 3.f);
        }
        g.setColour (Theme::textBright);
        g.setFont (Theme::panelFont (16.f, .11f));
        g.drawText ("TAPE STOP 9000", Box (23, 7, 350, 28), juce::Justification::centredLeft);
        g.setColour (Theme::pink.withAlpha (.55f));
        g.drawLine (23, 38, 433, 38, .9f);

        g.setColour (Theme::pink);
        g.setFont (Theme::panelFont (27.f, .075f));
        g.drawText ("UPDATE AVAILABLE", Box (23, 44, 410, 38), juce::Justification::centredLeft);

        const auto versions = Theme::cutPlate ({ 23, 87, 410, 55 }, 5);
        g.setColour (Theme::bg);
        g.fillPath (versions);
        g.setColour (Theme::stroke);
        g.strokePath (versions, juce::PathStrokeType (1.f));
        g.drawLine (228, 95, 228, 134, 1.f);
        drawVersion (g, 36, "INSTALLED", installedVersion_, Theme::textBright);
        drawVersion (g, 242, "LATEST", latestVersion_, Theme::lime);
    }

private:
    using Box = juce::Rectangle<float>;
    static constexpr float panelWidth = 456.f;
    static constexpr float panelHeight = 208.f;

    juce::AffineTransform panelTransform() const
    {
        const auto scale = juce::jmax (.01f, juce::jmin (juce::jlimit (.88f, 1.18f, getWidth() / 1200.f),
                                                        (getWidth() - 16.f) / panelWidth,
                                                        (getHeight() - 16.f) / panelHeight));
        return juce::AffineTransform::scale (scale).translated ((getWidth() - panelWidth * scale) * .5f,
                                                               (getHeight() - panelHeight * scale) * .5f);
    }

    static void drawVersion (juce::Graphics& g, int x, const char* label,
                             const juce::String& version, juce::Colour colour)
    {
        g.setColour (Theme::textDim);
        g.setFont (Theme::panelFont (12.5f, .09f));
        g.drawText (label, x, 93, 177, 17, juce::Justification::centredLeft);
        g.setColour (colour);
        g.setFont (Theme::valueFont (20.f));
        g.drawFittedText (version, x, 112, 177, 24, juce::Justification::centredLeft, 1, .6f);
    }

    void dismiss()
    {
        exitModalState();
        setVisible (false);
        if (auto* focused = previousFocus_.getComponent(); focused != nullptr && focused->isShowing())
            focused->grabKeyboardFocus();
        previousFocus_ = nullptr;
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey)
        {
            dismiss();
            return true;
        }

        return false;
    }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::dialogWindow);
    }

    SafePointer<juce::Component> previousFocus_;
    juce::String installedVersion_, latestVersion_;
    juce::TextButton later_ { "LATER" };
    juce::TextButton viewRelease_ { "VIEW RELEASE" };
};
