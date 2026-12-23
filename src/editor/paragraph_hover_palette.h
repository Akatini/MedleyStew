#pragma once

#include <QColor>
#include "side_module.h"

#include <QList>

class QGridLayout;
class QLabel;
class QPushButton;
class QToolButton;

class ParagraphHoverPalette final : public SideModule
{
    Q_OBJECT

public:
    struct StyleEntry {
        int id = -1;
        QString name;
        QColor color;
        bool customized = false;
        bool operator==(const StyleEntry&) const = default;
    };

    explicit ParagraphHoverPalette(QWidget* parent = nullptr);

    void setStyles(const QList<StyleEntry>& styles);
    void setCurrentStyle(int styleId);

signals:
    void colorChanged(int styleId, const QColor& color);
    void colorResetRequested(int styleId);

private:
    void showColorDialog(int styleId, const QColor& initial);
    void showColorMenu(QToolButton* button, int styleId, const QColor& initial, bool customized);

    QGridLayout* rows_ = nullptr;
    QList<StyleEntry> styles_;
    QList<QLabel*> currentMarkers_;
    int currentStyleId_ = -1;
};
