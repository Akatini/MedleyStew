#include "user_settings.h"

#include <algorithm>

namespace {

const auto ScrollAccelerationKey = QStringLiteral("userInteraction/scrollAcceleration");
const auto ParagraphHoverEnabledKey = QStringLiteral("review/paragraphHoverEnabled");
const auto ModuleDockPlacementPrefix = QStringLiteral("moduleDock/placement/");
const auto FooterPresetsKey = QStringLiteral("footer/customPresets");
constexpr bool DefaultParagraphHoverEnabled = false;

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
    paragraphHoverEnabled_ = storage_.value(ParagraphHoverEnabledKey, DefaultParagraphHoverEnabled).toBool();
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

int UserSettings::moduleDockSide(const QString& moduleId) const
{
    if (moduleId.isEmpty()) return 0;
    bool valid = false;
    const int side = storage_.value(ModuleDockPlacementPrefix + moduleId, 0).toInt(&valid);
    return valid && side >= 0 && side <= 2 ? side : 0;
}

void UserSettings::setModuleDockSide(const QString& moduleId, int side)
{
    if (moduleId.isEmpty() || side < 0 || side > 2 || moduleDockSide(moduleId) == side) return;
    storage_.setValue(ModuleDockPlacementPrefix + moduleId, side);
    storage_.sync();
}

QList<UserSettings::FooterPreset> UserSettings::footerPresets() const
{
    QList<FooterPreset> presets;
    const int count = storage_.beginReadArray(FooterPresetsKey);
    for (int index = 0; index < count; ++index) {
        storage_.setArrayIndex(index);
        FooterPreset preset;
        preset.name = storage_.value(QStringLiteral("name")).toString().trimmed();
        preset.expression = storage_.value(QStringLiteral("expression")).toString();
        if (!preset.name.isEmpty() && !preset.expression.trimmed().isEmpty()) {
            presets.append(preset);
        }
    }
    storage_.endArray();
    return presets;
}

void UserSettings::saveFooterPreset(const QString& name, const QString& expression)
{
    const auto trimmedName = name.trimmed();
    if (trimmedName.isEmpty() || expression.trimmed().isEmpty()) return;
    auto presets = footerPresets();
    const auto found = std::find_if(presets.begin(), presets.end(), [&](const FooterPreset& preset) {
        return preset.name == trimmedName;
    });
    if (found != presets.end()) {
        found->expression = expression;
    } else {
        presets.append(FooterPreset{trimmedName, expression});
    }
    storage_.beginWriteArray(FooterPresetsKey, presets.size());
    for (int index = 0; index < presets.size(); ++index) {
        storage_.setArrayIndex(index);
        storage_.setValue(QStringLiteral("name"), presets.at(index).name);
        storage_.setValue(QStringLiteral("expression"), presets.at(index).expression);
    }
    storage_.endArray();
    storage_.sync();
}

void UserSettings::removeFooterPreset(const QString& name)
{
    auto presets = footerPresets();
    const auto removed = std::remove_if(presets.begin(), presets.end(), [&](const FooterPreset& preset) {
        return preset.name == name;
    });
    if (removed == presets.end()) return;
    presets.erase(removed, presets.end());
    storage_.beginWriteArray(FooterPresetsKey, presets.size());
    for (int index = 0; index < presets.size(); ++index) {
        storage_.setArrayIndex(index);
        storage_.setValue(QStringLiteral("name"), presets.at(index).name);
        storage_.setValue(QStringLiteral("expression"), presets.at(index).expression);
    }
    storage_.endArray();
    storage_.sync();
}
