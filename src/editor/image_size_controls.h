#pragma once

#include "document/image_size.h"

#include <QWidget>

class QLineEdit;
class QPushButton;

class ImageSizeControls final : public QWidget
{
    Q_OBJECT

public:
    explicit ImageSizeControls(QWidget* parent = nullptr);

    void setState(const ImageSizeState& state);
    void setLocked(bool locked);
    bool locked() const;

signals:
    void widthCommitted(double centimetres, bool lockRatio);
    void heightCommitted(double centimetres, bool lockRatio);

private:
    void resetFields();
    void updateLockIcon();
    void updateCounterpart(bool widthChanged);

    ImageSizeState state_;
    bool locked_ = true;
    bool updating_ = false;
    qreal ratio_ = 1.0;
    QLineEdit* widthEdit_ = nullptr;
    QLineEdit* heightEdit_ = nullptr;
    QPushButton* lockButton_ = nullptr;
};
