#pragma once

#include <QColor>
#include <QFrame>
#include <QList>

class QCheckBox;
class QGridLayout;
class QToolButton;

class ParagraphHoverPalette final : public QFrame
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
    void setDocked(bool docked);
    void setDockAvailable(bool available);
    bool isDocked() const;

signals:
    void dockedChanged(bool docked);
    void colorChanged(int styleId, const QColor& color);
    void colorResetRequested(int styleId);

private:
    void showColorDialog(int styleId, const QColor& initial);
    void showColorMenu(QToolButton* button, int styleId, const QColor& initial, bool customized);

    QCheckBox* docked_ = nullptr;
    QGridLayout* rows_ = nullptr;
    QList<StyleEntry> styles_;
};
