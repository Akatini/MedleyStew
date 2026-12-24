#include "user_settings.h"

#include <algorithm>

namespace {

const auto ScrollAccelerationKey = QStringLiteral("userInteraction/scrollAcceleration");
const auto ParagraphHoverEnabledKey = QStringLiteral("review/paragraphHoverEnabled");
const auto ModuleDockPlacementPrefix = QStringLiteral("moduleDock/placement/");
const auto FooterPresetsKey = QStringLiteral("footer/customPresets");
const auto HeaderPresetsKey = QStringLiteral("header/customPresets");
constexpr bool DefaultParagraphHoverEnabled = false;

bool validAcceleration(double multiplier)
{
    return multiplier >= UserSettings::MinimumScrollAcceleration
        && multiplier <= UserSettings::MaximumScrollAcceleration;
}

QList<UserSettings::Preset> readPresets(QSettings& storage, const QString& key)
{
    QList<UserSettings::Preset> presets;
    const int count = storage.beginReadArray(key);
    for (int index = 0; index < count; ++index) {
        storage.setArrayIndex(index);
        UserSettings::Preset preset;
        preset.name = storage.value(QStringLiteral("name")).toString().trimmed();
        preset.expression = storage.value(QStringLiteral("expression")).toString();
        if (!preset.name.isEmpty() && !preset.expression.trimmed().isEmpty()) {
            presets.append(preset);
        }
    }
    storage.endArray();
    return presets;
}

void writePresets(QSettings& storage, const QString& key, const QList<UserSettings::Preset>& presets)
{
    storage.beginWriteArray(key, presets.size());
    for (int index = 0; index < presets.size(); ++index) {
        storage.setArrayIndex(index);
        storage.setValue(QStringLiteral("name"), presets.at(index).name);
        storage.setValue(QStringLiteral("expression"), presets.at(index).expression);
    }
    storage.endArray();
    storage.sync();
}

void savePreset(QSettings& storage, const QString& key, const QString& name, const QString& expression)
{
    const auto trimmedName = name.trimmed();
    if (trimmedName.isEmpty() || expression.trimmed().isEmpty()) return;
    auto presets = readPresets(storage, key);
    const auto found = std::find_if(presets.begin(), presets.end(), [&](const UserSettings::Preset& preset) {
        return preset.name == trimmedName;
    });
    if (found != presets.end()) {
        found->expression = expression;
    } else {
        presets.append(UserSettings::Preset{trimmedName, expression});
    }
    writePresets(storage, key, presets);
}

void removePreset(QSettings& storage, const QString& key, const QString& name)
{
    auto presets = readPresets(storage, key);
    const auto removed = std::remove_if(presets.begin(), presets.end(), [&](const UserSettings::Preset& preset) {
        return preset.name == name;
    });
    if (removed == presets.end()) return;
    presets.erase(removed, presets.end());
    writePresets(storage, key, presets);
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
    return readPresets(storage_, FooterPresetsKey);
}

void UserSettings::saveFooterPreset(const QString& name, const QString& expression)
{
    savePreset(storage_, FooterPresetsKey, name, expression);
}

void UserSettings::removeFooterPreset(const QString& name)
{
    removePreset(storage_, FooterPresetsKey, name);
}

QList<UserSettings::Preset> UserSettings::headerPresets() const
{
    return readPresets(storage_, HeaderPresetsKey);
}

void UserSettings::saveHeaderPreset(const QString& name, const QString& expression)
{
    savePreset(storage_, HeaderPresetsKey, name, expression);
}

void UserSettings::removeHeaderPreset(const QString& name)
{
    removePreset(storage_, HeaderPresetsKey, name);
}
