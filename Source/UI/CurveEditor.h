#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "../DSP/DualCurve.h"

// A single curve editor component.
//   - Draggable nodes (right click to add, double-click on a non-anchor node to delete)
//   - Tension handles (the small dot in the middle of each segment) — drag vertically
//     to bias the curve concave/convex, like Serum 2's LFO segments.
//   - Anchor nodes (first and last) can only move vertically.
class CurveEditor : public juce::Component
{
public:
    enum class Direction { StartUp, StopDown };

    CurveEditor (Direction d, juce::Colour accent);

    void setCurve (CurveShape c);
    CurveShape getCurve() const { return curve_; }

    // Display-only transport telemetry. This is deliberately separate from
    // CurveShape so repainting the live marker can never mutate/commit DSP
    // curve data.
    void setPlaybackProgress (float progress, bool active);

    std::function<void (CurveShape)> onCurveChanged;

    void paint (juce::Graphics&) override;
    void resized() override {}
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp   (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    juce::Rectangle<float> getPlotArea() const;

private:
    juce::Point<float> nodeToPx (CurveShape::Node n) const;
    juce::Point<float> pxToNorm (juce::Point<float> px) const;

    int hitTestNode    (juce::Point<float> px) const; // -1 if none
    int hitTestTension (juce::Point<float> px) const; // -1 if none
    void insertNodeAt  (juce::Point<float> px);
    void deleteNode    (int index);

    void drawGrid (juce::Graphics&);
    void drawCurve (juce::Graphics&);
    void notifyChanged();

    Direction     dir_;
    juce::Colour  accent_;
    CurveShape    curve_;

    int  draggingNode_     = -1;
    int  draggingTension_  = -1;
    juce::Point<float> dragOrigin_;
    float tensionAtDragStart_ = 0.f;
    bool  curveDirty_ = false;
    float playbackProgress_ = 0.0f;
    bool  playbackActive_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CurveEditor)
};
