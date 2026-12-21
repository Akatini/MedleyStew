#pragma once

#include <QScrollBar>
#include <QWheelEvent>
#include <optional>

enum class PageMode { Continuous, SinglePage };

// An empty result leaves the wheel event to normal scrolling.
inline std::optional<int> wheelPageTurn(const QWheelEvent& event, const QScrollBar& scroll, int& pending)
{
    const bool pixels = !event.pixelDelta().isNull();
    const auto delta = pixels ? event.pixelDelta() : event.angleDelta();
    if (event.phase() == Qt::ScrollBegin || event.phase() == Qt::ScrollEnd) {
        pending = 0;
    }
    if (event.modifiers() != Qt::NoModifier || delta.y() == 0 || qAbs(delta.x()) > qAbs(delta.y())) {
        return {};
    }
    const bool forward = delta.y() < 0;
    if (scroll.value() != (forward ? scroll.maximum() : scroll.minimum())) {
        pending = 0;
        return {};
    }
    if (event.phase() == Qt::ScrollMomentum) {
        return 0;
    }
    if ((pending > 0 && forward) || (pending < 0 && !forward)) {
        pending = 0;
    }
    pending += delta.y();
    if (qAbs(pending) < (pixels ? 50 : 120)) {
        return 0;
    }
    pending = 0;
    return forward ? 1 : -1;
}
