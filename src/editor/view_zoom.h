#pragma once

#include <QWheelEvent>
#include <cmath>

namespace ViewZoom {

inline int boundedSteps(int steps)
{
    return qBound(-4, steps, 8);
}

inline qreal factor(int steps)
{
    return std::pow(1.2, steps);
}

struct WheelMotion {
    enum class Kind { None, Zoom, Pan };
    Kind kind = Kind::None;
    int amount = 0;
};

class WheelInput {
public:
    bool accelerate(QObject* target, QWheelEvent& event);

    WheelMotion motion(const QWheelEvent& event)
    {
        const bool pixels = !event.pixelDelta().isNull();
        const auto delta = pixels ? event.pixelDelta() : event.angleDelta();
        if (event.modifiers() != Qt::ControlModifier) {
            zoomDelta_ = 0;
            if (event.modifiers() == Qt::ShiftModifier) {
                const int distance = qAbs(delta.x()) > qAbs(delta.y()) ? delta.x() : delta.y();
                return {WheelMotion::Kind::Pan, pixels ? -distance : qRound(-distance * (48.0 / 120))};
            }
            return {};
        }

        if (event.phase() == Qt::ScrollBegin || event.phase() == Qt::ScrollEnd || pixels != pixelZoom_) {
            zoomDelta_ = 0;
        }
        pixelZoom_ = pixels;
        if (event.phase() == Qt::ScrollMomentum) {
            return {WheelMotion::Kind::Zoom, 0};
        }
        const int threshold = pixels ? 50 : 120;
        zoomDelta_ += delta.y();
        const int steps = zoomDelta_ / threshold;
        zoomDelta_ %= threshold;
        return {WheelMotion::Kind::Zoom, steps};
    }

private:
    QPointF pixelRemainder_;
    QPointF angleRemainder_;
    double acceleration_ = 1.0;
    bool forwarding_ = false;
    int zoomDelta_ = 0;
    bool pixelZoom_ = false;
};

}
