#pragma once

#include "document/image_size.h"

#include <QDialog>

class ImageSizeControls;
class QStackedWidget;

class ImageToolWindow final : public QDialog
{
    Q_OBJECT

public:
    explicit ImageToolWindow(const ImageSizeState& size, QWidget* parent = nullptr);

    void setSizeState(const ImageSizeState& state);

signals:
    void widthCommitted(double centimetres, bool lockRatio);
    void heightCommitted(double centimetres, bool lockRatio);

private:
    QWidget* createSizePage();
    QWidget* createFuturePage(const QString& title, const QString& description);
    QWidget* createPlaceholderCard(const QString& title, const QString& description);

    ImageSizeControls* sizeControls_ = nullptr;
    QStackedWidget* pages_ = nullptr;
};
