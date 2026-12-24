#pragma once

#include <QList>
#include <QSettings>
#include <QString>

class UserSettings final
{
public:
    struct Preset {
        QString name;
        QString expression;
    };
    using FooterPreset = Preset;

    static constexpr double DefaultScrollAcceleration = 1.5;
    static constexpr double MinimumScrollAcceleration = 1.0;
    static constexpr double MaximumScrollAcceleration = 10.0;

    static UserSettings& instance();

    double scrollAcceleration() const;
    void setScrollAcceleration(double multiplier);
    bool paragraphHoverEnabled() const;
    void setParagraphHoverEnabled(bool enabled);
    int moduleDockSide(const QString& moduleId) const;
    void setModuleDockSide(const QString& moduleId, int side);
    QList<FooterPreset> footerPresets() const;
    void saveFooterPreset(const QString& name, const QString& expression);
    void removeFooterPreset(const QString& name);
    QList<Preset> headerPresets() const;
    void saveHeaderPreset(const QString& name, const QString& expression);
    void removeHeaderPreset(const QString& name);

private:
    UserSettings();

    mutable QSettings storage_;
    double scrollAcceleration_ = DefaultScrollAcceleration;
    bool paragraphHoverEnabled_ = false;
};
