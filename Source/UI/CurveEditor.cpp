#include "CurveEditor.h"
#include "Theme.h"
#include <algorithm>

CurveEditor::CurveEditor (Direction d, juce::Colour accent)
    : dir_ (d), accent_ (accent)
{
    curve_ = (d == Direction::StartUp) ? CurveShape::defaultStart() : CurveShape::defaultStop();
    setMouseCursor (juce::MouseCursor::CrosshairCursor);
}

void CurveEditor::setCurve (CurveShape c)
{
    if (c.nodes.size() < 2)
        c = (dir_ == Direction::StartUp) ? CurveShape::defaultStart() : CurveShape::defaultStop();

    std::sort (c.nodes.begin(), c.nodes.end(), [] (const auto& a, const auto& b) { return a.x < b.x; });
    for (auto& node : c.nodes)
    {
        node.x = juce::jlimit (0.0f, 1.0f, node.x);
        node.y = juce::jlimit (0.0f, 1.0f, node.y);
    }
    c.nodes.front() = dir_ == Direction::StartUp ? CurveShape::Node { 0.0f, 0.0f }
                                                  : CurveShape::Node { 0.0f, 1.0f };
    c.nodes.back()  = dir_ == Direction::StartUp ? CurveShape::Node { 1.0f, 1.0f }
                                                  : CurveShape::Node { 1.0f, 0.0f };
    c.tension.resize (c.nodes.size() - 1, 0.0f);
    // A restore can replace a longer curve during a mouse gesture.
    draggingNode_ = draggingTension_ = -1;
    curveDirty_ = false;
    curve_ = std::move (c);
    repaint();
}

void CurveEditor::setPlaybackProgress (float progress, bool active)
{
    progress = juce::jlimit (0.0f, 1.0f, progress);
    if (playbackActive_ == active && std::abs (playbackProgress_ - progress) < 0.001f)
        return;

    playbackProgress_ = progress;
    playbackActive_ = active;
    repaint();
}

juce::Rectangle<float> CurveEditor::getPlotArea() const
{
    return getLocalBounds().toFloat().reduced (12.f, 12.f);
}

juce::Point<float> CurveEditor::nodeToPx (CurveShape::Node n) const
{
    auto r = getPlotArea();
    return { r.getX() + n.x * r.getWidth(),
             r.getBottom() - n.y * r.getHeight() };
}

juce::Point<float> CurveEditor::pxToNorm (juce::Point<float> px) const
{
    auto r = getPlotArea();
    const float x = juce::jlimit (0.f, 1.f, (px.x - r.getX()) / r.getWidth());
    const float y = juce::jlimit (0.f, 1.f, 1.f - (px.y - r.getY()) / r.getHeight());
    return { x, y };
}

int CurveEditor::hitTestNode (juce::Point<float> px) const
{
    for (int i = 0; i < (int) curve_.nodes.size(); ++i)
    {
        if (nodeToPx (curve_.nodes[(size_t) i]).getDistanceFrom (px) < 10.f)
            return i;
    }
    return -1;
}

int CurveEditor::hitTestTension (juce::Point<float> px) const
{
    // Tension handle is positioned at the curve midpoint of each segment.
    for (int i = 0; i + 1 < (int) curve_.nodes.size(); ++i)
    {
        const auto a = curve_.nodes[(size_t) i];
        const auto b = curve_.nodes[(size_t) (i + 1)];
        const float mx = (a.x + b.x) * 0.5f;
        const float k  = (i < (int) curve_.tension.size() ? curve_.tension[(size_t) i] : 0.f);
        const float u  = CurveShape::applyTension (0.5f, k);
        const float my = a.y + (b.y - a.y) * u;
        const auto pt  = nodeToPx ({ mx, my });
        if (pt.getDistanceFrom (px) < 8.f) return i;
    }
    return -1;
}

void CurveEditor::drawGrid (juce::Graphics& g)
{
    const auto r = getPlotArea();
    g.setColour (Theme::stroke.withAlpha (0.5f));
    for (int i = 1; i < 8; ++i)
    {
        const float x = r.getX() + r.getWidth() * i / 8.f;
        g.drawLine (x, r.getY(), x, r.getBottom(), 0.5f);
    }
    for (int i = 1; i < 4; ++i)
    {
        const float y = r.getY() + r.getHeight() * i / 4.f;
        g.drawLine (r.getX(), y, r.getRight(), y, 0.5f);
    }
    g.setColour (Theme::stroke);
    g.drawRoundedRectangle (r, 3.f, 1.f);
}

void CurveEditor::drawCurve (juce::Graphics& g)
{
    const auto r = getPlotArea();
    juce::Path path;
    const int steps = juce::jmax (1, juce::roundToInt (r.getWidth()));
    for (int i = 0; i <= steps; ++i)
    {
        const float t = (float) i / (float) steps;
        const float y = curve_.evaluate (t);
        const auto pt = nodeToPx ({ t, y });
        if (i == 0) path.startNewSubPath (pt);
        else        path.lineTo (pt);
    }

    // Glow
    Theme::drawGlow (g, path, accent_, 8.f);

    // Stroke
    g.setColour (accent_);
    g.strokePath (path, juce::PathStrokeType (2.f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Fill underneath the curve, very subtle
    juce::Path filled = path;
    filled.lineTo (r.getRight(), r.getBottom());
    filled.lineTo (r.getX(),     r.getBottom());
    filled.closeSubPath();
    g.setColour (accent_.withAlpha (0.12f));
    g.fillPath (filled);

    // The playhead is presentation-only telemetry from the processor. It
    // makes the START/STOP graphs explain what the engine is doing instead of
    // leaving them as static decoration while audio is moving.
    if (playbackActive_)
    {
        const float x = r.getX() + playbackProgress_ * r.getWidth();
        const float y = nodeToPx ({ playbackProgress_, curve_.evaluate (playbackProgress_) }).y;
        g.setColour (accent_.withAlpha (0.38f));
        g.drawLine (x, r.getY(), x, r.getBottom(), 1.0f);
        g.setColour (accent_.withAlpha (0.22f));
        g.fillEllipse (juce::Rectangle<float> (18.0f, 18.0f).withCentre ({ x, y }));
        g.setColour (accent_.brighter (0.45f));
        g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ x, y }));
    }

    // Nodes
    for (size_t i = 0; i < curve_.nodes.size(); ++i)
    {
        const auto pt = nodeToPx (curve_.nodes[i]);
        g.setColour (Theme::bg);
        g.fillEllipse (juce::Rectangle<float> (12, 12).withCentre (pt));
        g.setColour (accent_);
        g.drawEllipse (juce::Rectangle<float> (12, 12).withCentre (pt), 2.f);
        g.setColour (accent_.brighter (0.5f));
        g.fillEllipse (juce::Rectangle<float> (5, 5).withCentre (pt));
    }

    // Tension handles
    for (int i = 0; i + 1 < (int) curve_.nodes.size(); ++i)
    {
        const auto a = curve_.nodes[(size_t) i];
        const auto b = curve_.nodes[(size_t) (i + 1)];
        const float mx = (a.x + b.x) * 0.5f;
        const float k  = (i < (int) curve_.tension.size() ? curve_.tension[(size_t) i] : 0.f);
        const float u  = CurveShape::applyTension (0.5f, k);
        const float my = a.y + (b.y - a.y) * u;
        const auto pt  = nodeToPx ({ mx, my });
        g.setColour (accent_.withAlpha (0.22f));
        g.drawLine ({ nodeToPx (a), pt }, 1.0f);
        g.drawLine ({ pt, nodeToPx (b) }, 1.0f);
        g.setColour (accent_.withAlpha (0.5f));
        g.fillEllipse (juce::Rectangle<float> (8, 8).withCentre (pt));
        g.setColour (accent_);
        g.drawEllipse (juce::Rectangle<float> (8, 8).withCentre (pt), 1.0f);
    }
}

void CurveEditor::paint (juce::Graphics& g)
{
    drawGrid (g);
    drawCurve (g);
}

void CurveEditor::mouseDown (const juce::MouseEvent& e)
{
    const auto px = e.position;
    const int n = hitTestNode (px);

    if (e.mods.isRightButtonDown())
    {
        if (n > 0 && n < (int) curve_.nodes.size() - 1)
            deleteNode (n);
        else if (n < 0 && getPlotArea().contains (px))
            insertNodeAt (px);
        return;
    }

    if (n >= 0)
    {
        draggingNode_ = n;
        dragOrigin_ = px;
        curveDirty_ = false;
        return;
    }
    const int t = hitTestTension (px);
    if (t >= 0)
    {
        draggingTension_ = t;
        dragOrigin_ = px;
        tensionAtDragStart_ = (t < (int) curve_.tension.size() ? curve_.tension[(size_t) t] : 0.f);
        curveDirty_ = false;
        return;
    }
}

void CurveEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (draggingNode_ >= 0)
    {
        const auto norm = pxToNorm (e.position);
        auto& nd = curve_.nodes[(size_t) draggingNode_];
        const bool isFirst = (draggingNode_ == 0);
        const bool isLast  = (draggingNode_ == (int) curve_.nodes.size() - 1);
        if (! isFirst && ! isLast)
        {
            // X bounded between neighbors
            const float minX = curve_.nodes[(size_t) (draggingNode_ - 1)].x + 0.001f;
            const float maxX = curve_.nodes[(size_t) (draggingNode_ + 1)].x - 0.001f;
            if (minX <= maxX) nd.x = juce::jlimit (minX, maxX, norm.x);
            nd.y = norm.y;
            curveDirty_ = true;
        }
        repaint();
        return;
    }
    if (draggingTension_ >= 0)
    {
        // Drag vertically: dragging the handle UP should always bulge the curve UP visually,
        // regardless of whether the underlying segment is rising or falling. For a falling
        // segment (b.y < a.y), positive k pulls the midpoint TOWARD b (visually DOWN), so
        // we invert the sign of dy in that case.
        const auto& a = curve_.nodes[(size_t) draggingTension_];
        const auto& b = curve_.nodes[(size_t) (draggingTension_ + 1)];
        const float dirSign = (b.y >= a.y) ? 1.f : -1.f;
        const float dy = (dragOrigin_.y - e.position.y) / juce::jmax (1.f, getPlotArea().getHeight() * 0.5f);
        float k = juce::jlimit (-1.f, 1.f, tensionAtDragStart_ + dy * dirSign);
        if ((int) curve_.tension.size() <= draggingTension_)
            curve_.tension.resize ((size_t) draggingTension_ + 1, 0.f);
        curve_.tension[(size_t) draggingTension_] = k;
        curveDirty_ = true;
        repaint();
    }
}

void CurveEditor::mouseUp (const juce::MouseEvent&)
{
    if (curveDirty_)
        notifyChanged();
    draggingNode_ = -1;
    draggingTension_ = -1;
    curveDirty_ = false;
}

void CurveEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int n = hitTestNode (e.position);
    if (n > 0 && n < (int) curve_.nodes.size() - 1)
        deleteNode (n);
    else if (n < 0 && getPlotArea().contains (e.position))
        insertNodeAt (e.position);
}

void CurveEditor::insertNodeAt (juce::Point<float> px)
{
    const auto norm = pxToNorm (px);
    for (size_t i = 1; i < curve_.nodes.size(); ++i)
    {
        if (norm.x < curve_.nodes[i].x)
        {
            if (norm.x - curve_.nodes[i - 1].x < .001f || curve_.nodes[i].x - norm.x < .001f)
                return;
            curve_.nodes.insert (curve_.nodes.begin() + (long) i, { norm.x, norm.y });
            curve_.tension.insert (curve_.tension.begin() + (long) (i - 1), 0.0f);
            notifyChanged();
            repaint();
            return;
        }
    }
}

void CurveEditor::deleteNode (int index)
{
    if (index <= 0 || index >= (int) curve_.nodes.size() - 1) return;
    curve_.nodes.erase (curve_.nodes.begin() + index);
    if ((int) curve_.tension.size() > index - 1)
        curve_.tension.erase (curve_.tension.begin() + (index - 1));
    notifyChanged();
    repaint();
}

void CurveEditor::notifyChanged()
{
    if (curve_.tension.size() < curve_.nodes.size() - 1)
        curve_.tension.resize (curve_.nodes.size() - 1, 0.f);
    if (onCurveChanged) onCurveChanged (curve_);
}
