#include "view_zoom.h"

#include "settings/user_settings.h"

#include <QCoreApplication>
#include <QScopedValueRollback>

namespace ViewZoom {

bool WheelInput::accelerate(QObject* target, QWheelEvent& event)
{
    if (forwarding_) {
        return false;
    }

    const bool accelerated = event.modifiers() == Qt::AltModifier;
    const double multiplier = accelerated ? UserSettings::instance().scrollAcceleration() : 1.0;
    if (!accelerated || multiplier != acceleration_ || event.phase() == Qt::ScrollBegin) {
        pixelRemainder_ = {};
        angleRemainder_ = {};
    }
    if (!accelerated) {
        return false;
    }
    acceleration_ = multiplier;

    const auto scale = [multiplier](const QPoint& delta, QPointF& remainder) {
        const auto distance = QPointF(delta) * multiplier + remainder;
        const QPoint rounded(delta.x() ? qRound(distance.x()) : 0, delta.y() ? qRound(distance.y()) : 0);
        remainder = distance - QPointF(rounded);
        return rounded;
    };

    auto angleDelta = event.angleDelta();
#ifdef Q_OS_WIN
    // Qt's Windows backend reports Alt + mouse wheel as horizontal scrolling.
    if (!event.hasPixelDelta() && event.phase() == Qt::NoScrollPhase && angleDelta.y() == 0) {
        angleDelta = QPoint(0, angleDelta.x());
    }
#endif
    // Reuse the target's ordinary wheel path for scrolling and page turns.
    QWheelEvent scaled(event.position(), event.globalPosition(), scale(event.pixelDelta(), pixelRemainder_),
        scale(angleDelta, angleRemainder_), event.buttons(), Qt::NoModifier,
        event.phase(), event.inverted(), event.source(), event.pointingDevice());
    scaled.setTimestamp(event.timestamp());
    QScopedValueRollback forwarding(forwarding_, true);
    QCoreApplication::sendEvent(target, &scaled);
    event.accept();
    return true;
}

}
