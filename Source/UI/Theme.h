#pragma once
#include <juce_graphics/juce_graphics.h>

namespace Theme
{
    // Dark DJ hardware, deliberately restrained.  Structural surfaces are
    // graphite rather than a raster banner; colour is reserved for function.
    static const juce::Colour bg          { 0xFF070809 };
    static const juce::Colour panelDark   { 0xFF101214 };
    static const juce::Colour panelMed    { 0xFF171A1D };
    static const juce::Colour panelLight  { 0xFF24282B };
    static const juce::Colour stroke      { 0xFF3E4448 };
    static const juce::Colour edgeLight   { 0xFF70767A };

    static const juce::Colour pink        { 0xFFFF227C };
    static const juce::Colour pinkGlow    { 0x55FF3C96 };
    static const juce::Colour lime        { 0xFFB6EE08 }; // retained semantic name: active/clean
    static const juce::Colour limeGlow    { 0x44B9D924 };
    static const juce::Colour cyan        { 0xFF03DFED };
    static const juce::Colour cyanGlow    { 0x4421CDE2 };
    static const juce::Colour orange      { 0xFFFF7D24 };
    static const juce::Colour orangeGlow  { 0x55FF7D24 };
    static const juce::Colour red         { 0xFFFF3219 };
    static const juce::Colour redGlow     { 0x66FF3219 };
    static const juce::Colour amber       { 0xFFFFD419 };
    static const juce::Colour textDim     { 0xFF9AA1A6 };
    static const juce::Colour textBright  { 0xFFF2F4F5 };

    static const juce::Colour violet { 0xffb358ff };

    // Fine powder-coat grain. Build once on the message thread, never per repaint.
    inline void grain (juce::Graphics& g, juce::Rectangle<float> area, float opacity)
    {
        static const auto tile = []
        {
            juce::Image image (juce::Image::ARGB, 197, 197, true, juce::SoftwareImageType());
            juce::Image::BitmapData pixels (image, juce::Image::BitmapData::writeOnly);
            juce::Random random (9000);
            for (int y = 0; y < pixels.height; ++y)
                for (int x = 0; x < pixels.width; ++x)
                {
                    const bool light = random.nextInt (4) == 0;
                    const auto ink = light ? juce::Colours::white : juce::Colours::black;
                    pixels.setPixelColour (x, y, ink.withAlpha (random.nextFloat() * (light ? .057f : .15f)));
                }
            return image;
        }();
        juce::Graphics::ScopedSaveState save (g);
        g.setTiledImageFill (tile, 0, 0, opacity);
        g.fillRect (area);
    }

    // Helper: draw a soft glow halo behind a path
    inline void drawGlow (juce::Graphics& g, const juce::Path& path, juce::Colour c, float radius)
    {
        for (int i = 0; i < 5; ++i)
        {
            const float r = radius * (1.f - i * 0.15f);
            g.setColour (c.withAlpha (0.10f - i * 0.015f));
            juce::PathStrokeType st (r, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
            g.strokePath (path, st);
        }
    }

    inline void fillPanel (juce::Graphics& g, juce::Rectangle<float> r, float corner = 6.f)
    {
        juce::ColourGradient grad (
            panelLight.withAlpha (0.96f),
            r.getX(), r.getY(),
            panelDark.withAlpha (0.98f),
            r.getX(), r.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (r, corner);
        g.setColour (edgeLight.withAlpha (0.55f));
        g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.f);
        g.setColour (juce::Colours::black.withAlpha (0.65f));
        g.drawRoundedRectangle (r.reduced (1.8f), juce::jmax (0.0f, corner - 1.5f), 1.f);
    }

    inline juce::Font panelFont (float height, float tracking = 0.045f)
    {
       #if JUCE_WINDOWS
        const auto family = "Bahnschrift";
       #else
        const auto family = juce::Font::getDefaultSansSerifFontName();
       #endif
        return juce::Font (juce::FontOptions (family, height, juce::Font::bold)
                               .withHorizontalScale (0.95f).withKerningFactor (tracking));
    }

    inline juce::Font valueFont (float height)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(),
                                             height, juce::Font::bold));
    }

    inline juce::Path cutPlate (juce::Rectangle<float> box, float cut)
    {
        const auto x = box.getX(), y = box.getY();
        const auto right = box.getRight(), bottom = box.getBottom();
        const float corner = juce::jmin (cut, box.getHeight() * .5f, box.getWidth() * .5f);
        juce::Path shape;
        shape.startNewSubPath (x + corner, y);
        shape.lineTo (right, y);
        shape.lineTo (right, bottom - corner);
        shape.lineTo (right - corner, bottom);
        shape.lineTo (x, bottom);
        shape.lineTo (x, y + corner);
        shape.closeSubPath();
        return shape;
    }
}
