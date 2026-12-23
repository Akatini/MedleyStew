#pragma once

#include <QSettings>

class UserSettings final
{
public:
    static constexpr double DefaultScrollAcceleration = 1.5;
    static constexpr double MinimumScrollAcceleration = 1.0;
    static constexpr double MaximumScrollAcceleration = 10.0;

    static UserSettings& instance();

    double scrollAcceleration() const;
    void setScrollAcceleration(double multiplier);
    bool paragraphHoverEnabled() const;
    void setParagraphHoverEnabled(bool enabled);
    bool paragraphHoverDocked() const;
    void setParagraphHoverDocked(bool docked);

private:
    UserSettings();

    QSettings storage_;
    double scrollAcceleration_ = DefaultScrollAcceleration;
    bool paragraphHoverEnabled_ = false;
    bool paragraphHoverDocked_ = false;
};
