#pragma once

#include <QColor>
#include <QList>
#include <QString>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;
class QSlider;
class QStackedWidget;

class InlineColorPalette final : public QWidget
{
    Q_OBJECT

public:
    enum class Target {
        TextColor,
        Background,
    };

    explicit InlineColorPalette(QWidget* parent = nullptr);

    void setTarget(Target target);
    Target target() const;
    void setCurrentColor(const QColor& color);

signals:
    void colorSelected(const QColor& color);
    void inheritRequested();
    void dismissRequested();

private:
    void buildMainPage(QWidget* page);
    void buildCustomPage(QWidget* page);
    void addSwatch(QWidget* grid, int row, int column, const QColor& color);
    void updateSelectionState();
    void openCustom();
    void renderCustom(bool updateHex = true);
    void syncFromHex();
    void updateSliderStyles();
    QColor customColor() const;
    void repolish(QWidget* widget);

    Target target_ = Target::TextColor;
    QColor currentColor_;
    QList<QPushButton*> swatches_;
    QPushButton* inheritButton_ = nullptr;
    QLabel* titleLabel_ = nullptr;
    QLabel* hintLabel_ = nullptr;
    QPushButton* otherButton_ = nullptr;
    QLabel* noteLabel_ = nullptr;
    QStackedWidget* pages_ = nullptr;
    QWidget* mainPage_ = nullptr;
    QWidget* customPage_ = nullptr;
    QLabel* customTitle_ = nullptr;
    QLabel* previewLabel_ = nullptr;
    QSlider* hueSlider_ = nullptr;
    QSlider* saturationSlider_ = nullptr;
    QSlider* lightnessSlider_ = nullptr;
    QLineEdit* hexEdit_ = nullptr;
    QPushButton* applyButton_ = nullptr;
    QString customHex_;
    int hue_ = 0;
    int saturation_ = 0;
    int lightness_ = 50;
    bool updating_ = false;
};
