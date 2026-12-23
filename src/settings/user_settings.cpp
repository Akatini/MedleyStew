#include "user_settings.h"

namespace {

const auto ScrollAccelerationKey = QStringLiteral("userInteraction/scrollAcceleration");
const auto ParagraphHoverEnabledKey = QStringLiteral("review/paragraphHoverEnabled");

bool validAcceleration(double multiplier)
{
    return multiplier >= UserSettings::MinimumScrollAcceleration
        && multiplier <= UserSettings::MaximumScrollAcceleration;
}

}

UserSettings& UserSettings::instance()
{
    static UserSettings settings;
    return settings;
}

UserSettings::UserSettings()
    : storage_(QStringLiteral("MedleyStew"), QStringLiteral("MedleyStew"))
{
    bool ok = false;
    const auto multiplier = storage_.value(ScrollAccelerationKey, DefaultScrollAcceleration).toDouble(&ok);
    if (ok && validAcceleration(multiplier)) {
        scrollAcceleration_ = multiplier;
    }
    paragraphHoverEnabled_ = storage_.value(ParagraphHoverEnabledKey, false).toBool();
}

double UserSettings::scrollAcceleration() const
{
    return scrollAcceleration_;
}

void UserSettings::setScrollAcceleration(double multiplier)
{
    if (validAcceleration(multiplier) && multiplier != scrollAcceleration_) {
        scrollAcceleration_ = multiplier;
        storage_.setValue(ScrollAccelerationKey, multiplier);
        storage_.sync();
    }
}

bool UserSettings::paragraphHoverEnabled() const
{
    return paragraphHoverEnabled_;
}

void UserSettings::setParagraphHoverEnabled(bool enabled)
{
    if (enabled == paragraphHoverEnabled_) return;
    paragraphHoverEnabled_ = enabled;
    storage_.setValue(ParagraphHoverEnabledKey, enabled);
    storage_.sync();
}
