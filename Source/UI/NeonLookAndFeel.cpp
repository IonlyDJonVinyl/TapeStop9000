#include "NeonLookAndFeel.h"

namespace
{
void drawControlPlate (juce::Graphics& g, juce::Rectangle<float> bounds,
                       juce::Colour accent, bool focused, bool down)
{
    const auto face = Theme::cutPlate (bounds.reduced (.5f), bounds.getHeight() * .18f);
    const auto top = focused ? Theme::panelLight.brighter (.13f) : Theme::panelLight;
    const auto bottom = Theme::bg.interpolatedWith (accent, focused ? .14f : .03f);
    g.setGradientFill (juce::ColourGradient (down ? bottom : top, bounds.getX(), bounds.getY(),
                                            down ? top : bottom, bounds.getX(), bounds.getBottom(), false));
    g.fillPath (face);
    g.setColour (accent.withAlpha (focused ? .96f : .44f));
    g.strokePath (face, juce::PathStrokeType (1.f));
    g.setColour (juce::Colours::white.withAlpha (.09f));
    g.drawHorizontalLine (2, bounds.getX() + bounds.getHeight() * .21f, bounds.getRight() - 3.f);
}
}

NeonLookAndFeel::NeonLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId,        Theme::panelDark);
    setColour (juce::PopupMenu::textColourId,              Theme::textBright);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Theme::pink.darker (.13f));
    setColour (juce::PopupMenu::highlightedTextColourId,   Theme::bg);
    setColour (juce::ComboBox::backgroundColourId,         Theme::panelDark);
    setColour (juce::ComboBox::textColourId,               Theme::textBright);
    setColour (juce::ComboBox::outlineColourId,            Theme::stroke);
    setColour (juce::ComboBox::arrowColourId,              Theme::pink);
    setColour (juce::Label::textColourId,                  Theme::textBright);
}

void NeonLookAndFeel::setAccentForSlider (juce::Slider* s, juce::Colour c) { accents_.set (s, c); }

void NeonLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h,
                                        float pos, float rotaryStart, float rotaryEnd,
                                        juce::Slider& slider)
{
    using C = juce::Colour;
    const auto accent = accents_.contains (&slider) ? accents_[&slider] : Theme::pink;
    const float radius = 0.49f * juce::jmin (w, h);
    if (radius <= 0.f) return;
    g.addTransform (juce::AffineTransform::scale (radius / 50.f).translated (x + w * .5f, y + h * .5f));
    auto point = [] (float a, float r) { return juce::Point<float> { r * std::sin (a), -r * std::cos (a) }; };
    const float angle = rotaryStart + pos * (rotaryEnd - rotaryStart);
    auto arc = [&] (float end, C colour, float thickness)
    {
        juce::Path path;
        path.addCentredArc (0, 0, 41, 41, 0, rotaryStart, end, true);
        g.setColour (colour);
        g.strokePath (path, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    arc (rotaryEnd, C (0xff020202), 13.f);
    arc (rotaryEnd, C (0xff282727), 8.f);
    if (pos > 0) arc (angle, accent.darker (.23f), 8.f);
    for (int i = 0; i <= 56; ++i)
    {
        const float a = rotaryStart + (rotaryEnd - rotaryStart) * i / 56.f;
        g.setColour (C (0xbb080809));
        g.drawLine ({ point (a, 37), point (a, 46) }, 1.15f);
        if (i % 7 == 0)
        {
            g.setColour (a <= angle ? accent : C (0xffaaa69e));
            g.drawLine ({ point (a, 43), point (a, 49) }, 1.4f);
        }
    }
    if (pos > 0)
    {
        arc (angle, accent.withAlpha (.45f), 1.6f);
        g.setColour (accent);
        g.drawLine ({ point (angle, 38), point (angle, 48) }, 2.f);
    }
    g.setColour (C (0x99000000));
    g.fillEllipse (-36, -32, 72, 73);
    g.setGradientFill (juce::ColourGradient (C (0xff444440), 0, -36, C (0xff050507), 0, 32, false));
    g.fillEllipse (-36, -36, 72, 72);
    for (int i = 0; i < 48; ++i)
    {
        const float a = i * juce::MathConstants<float>::twoPi / 48.f;
        g.setColour (C (0x99050507));
        g.drawLine ({ point (a, 30), point (a, 36) }, 1.9f);
    }
    g.setGradientFill (juce::ColourGradient (C (0xff77746f), -9, -32, C (0xff06070a), 5, 28, false));
    g.fillEllipse (-31, -32, 62, 62);
    g.setGradientFill (juce::ColourGradient (C (0xff262626), -15, -29, C (0xff050505), 12, 24, false));
    g.fillEllipse (-29, -30, 58, 58);
    Theme::grain (g, { -34, -34, 68, 68 }, .57f);
    g.setColour (C (0xff080809));
    g.drawLine ({ point (angle, 11), point (angle, 32) }, 6.f);
    g.setColour (accent);
    g.drawLine ({ point (angle, 6), point (angle, 32) }, 2.4f);
}

void NeonLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                                    int, int, int, int, juce::ComboBox& box)
{
    const auto bounds = juce::Rectangle<float> (0, 0, (float) width, (float) height);
    const auto accent = box.findColour (juce::ComboBox::arrowColourId);
    drawControlPlate (g, bounds, accent,
                      box.isMouseOver() || box.hasKeyboardFocus (true) || box.isPopupActive(), isButtonDown);

    const float channel = (float) height * 0.80f;
    const float split = bounds.getRight() - channel;
    g.setColour (accent.withAlpha (.32f));
    g.drawLine (split, 4.f, split, bounds.getBottom() - 4.f, 1.f);

    const auto centre = juce::Point<float> { split + channel * .46f, bounds.getCentreY() };
    const float arrow = channel * .17f;
    juce::Path chevron;
    chevron.startNewSubPath (centre.x - arrow, centre.y - arrow * .48f);
    chevron.lineTo (centre.x, centre.y + arrow * .48f);
    chevron.lineTo (centre.x + arrow, centre.y - arrow * .48f);
    g.setColour (accent);
    g.strokePath (chevron, juce::PathStrokeType (juce::jmax (1.f, channel * .075f)));
}

juce::Font NeonLookAndFeel::getComboBoxFont (juce::ComboBox& box)
{
    return Theme::panelFont (box.getHeight() * .57f, .035f);
}

void NeonLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    auto bounds = box.getLocalBounds();
    bounds.removeFromRight (juce::roundToInt (bounds.getHeight() * .80f));
    label.setBorderSize (juce::BorderSize<int>());
    const int inset = juce::jmax (1, juce::roundToInt (box.getHeight() * .08f));
    label.setBounds (bounds.reduced (inset, 0));
    label.setFont (getComboBoxFont (box));
    label.setJustificationType (juce::Justification::centred);
}

juce::Font NeonLookAndFeel::getPopupMenuFont()
{
    return Theme::panelFont (16.f, .025f);
}

void NeonLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    g.fillAll (Theme::bg);
    const auto bounds = juce::Rectangle<float> (0, 0, (float) width, (float) height);
    drawControlPlate (g, bounds, Theme::pink, false, false);
    g.setColour (Theme::pink.withAlpha (.72f));
    g.fillRect (bounds.reduced (6.f, 0.f).withHeight (2.f));
}

void NeonLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                            const juce::Colour&,
                                            bool highlighted, bool down)
{
    const bool active = button.getToggleState();
    const auto accent = active ? button.findColour (juce::TextButton::buttonOnColourId)
                               : button.findColour (juce::TextButton::buttonColourId);
    drawControlPlate (g, button.getLocalBounds().toFloat(), accent,
                      active || highlighted || button.hasKeyboardFocus (true), down);
}

juce::Font NeonLookAndFeel::getTextButtonFont (juce::TextButton&, int height)
{
    return Theme::panelFont (height * .51f, .085f);
}

void NeonLookAndFeel::drawTickBox (juce::Graphics& g, juce::Component&, float x, float y, float w, float h,
                                   bool ticked, bool, bool, bool)
{
    juce::Rectangle<float> r (x, y, w, h);
    g.setColour (Theme::panelDark);
    g.fillRoundedRectangle (r, 2.f);
    g.setColour (Theme::stroke);
    g.drawRoundedRectangle (r, 2.f, 1.f);
    if (ticked)
    {
        g.setColour (Theme::lime);
        g.fillRoundedRectangle (r.reduced (3.f), 1.f);
    }
}

void NeonLookAndFeel::drawLabel (juce::Graphics& g, juce::Label& label)
{
    g.fillAll (label.findColour (juce::Label::backgroundColourId));
    if (! label.isBeingEdited())
    {
        g.setColour (label.findColour (juce::Label::textColourId));
        g.setFont (label.getFont());
        const auto area = label.getBorderSize().subtractedFrom (label.getLocalBounds());
        g.drawFittedText (label.getText(), area, label.getJustificationType(), 1, 0.85f);
    }
}
