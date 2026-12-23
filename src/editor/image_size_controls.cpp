#include "image_size_controls.h"

#include <QDoubleValidator>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>

namespace {

QIcon lockIcon(bool locked)
{
    QPixmap pixmap(15, 15);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(QColor(QStringLiteral("#285c4e")), 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(QRectF(3.2, 7.0, 9.6, 6.6), 1.8, 1.8);
    if (locked) {
        painter.drawLine(QPointF(5.4, 7.0), QPointF(5.4, 5.2));
        QPainterPath path(QPointF(5.4, 5.2));
        path.cubicTo(5.4, 3.7, 6.3, 2.8, 7.8, 2.8);
        path.cubicTo(9.3, 2.8, 10.2, 3.7, 10.2, 5.2);
        path.lineTo(10.2, 7.0);
        painter.drawPath(path);
    } else {
        painter.drawLine(QPointF(5.4, 7.0), QPointF(5.4, 5.2));
        QPainterPath path(QPointF(5.4, 5.2));
        path.cubicTo(5.4, 3.7, 6.3, 2.8, 7.8, 2.8);
        path.cubicTo(9.0, 2.8, 9.8, 3.4, 10.1, 4.3);
        painter.drawPath(path);
    }
    return QIcon(pixmap);
}

}

ImageSizeControls::ImageSizeControls(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("imageSizeControls"));
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(2, 2, 2, 4);
    layout->setSpacing(4);

    const auto makeLabel = [this](const QString& text) {
        auto* label = new QLabel(text, this);
        label->setObjectName(QStringLiteral("imageSizeLabel"));
        return label;
    };
    const auto makeEdit = [this](const QString& name, const QString& accessibleName) {
        auto* edit = new QLineEdit(this);
        edit->setObjectName(name);
        edit->setAccessibleName(accessibleName);
        edit->setAlignment(Qt::AlignRight);
        edit->setMaxLength(8);
        edit->setPlaceholderText(QStringLiteral("混合"));
        edit->setFixedHeight(29);
        edit->setMinimumWidth(42);
        auto* validator = new QDoubleValidator(0.01, 999.0, 2, edit);
        validator->setNotation(QDoubleValidator::StandardNotation);
        validator->setLocale(QLocale::c());
        edit->setValidator(validator);
        return edit;
    };

    widthEdit_ = makeEdit(QStringLiteral("imageWidthInput"), tr("图片宽度"));
    widthEdit_->setToolTip(tr("宽度（cm），输入后按回车或失焦生效"));
    heightEdit_ = makeEdit(QStringLiteral("imageHeightInput"), tr("图片高度"));
    heightEdit_->setToolTip(tr("高度（cm），输入后按回车或失焦生效"));

    lockButton_ = new QPushButton(this);
    lockButton_->setObjectName(QStringLiteral("lockImageRatio"));
    lockButton_->setCheckable(true);
    lockButton_->setChecked(true);
    lockButton_->setFixedSize(25, 25);
    lockButton_->setCursor(Qt::PointingHandCursor);
    lockButton_->setFocusPolicy(Qt::NoFocus);
    lockButton_->setToolTip(tr("锁定纵横比"));
    lockButton_->setAccessibleName(tr("锁定纵横比"));
    updateLockIcon();

    layout->addWidget(makeLabel(tr("宽")));
    layout->addWidget(widthEdit_, 1);
    layout->addWidget(makeLabel(QStringLiteral("cm")));
    layout->addWidget(lockButton_);
    layout->addWidget(makeLabel(tr("高")));
    layout->addWidget(heightEdit_, 1);
    layout->addWidget(makeLabel(QStringLiteral("cm")));

    setStyleSheet(QStringLiteral(R"css(
        QLabel#imageSizeLabel { font-size: 10px; color: #5f7268; background: transparent; }
        QLineEdit#imageWidthInput, QLineEdit#imageHeightInput {
            height: 29px; border: 1px solid #d5e0da; border-radius: 6px; background: #ffffff;
            text-align: right; padding: 0 5px;
            font-family: "Consolas", "Courier New", monospace; font-size: 11px;
            color: #253431;
        }
        QLineEdit#imageWidthInput:focus, QLineEdit#imageHeightInput:focus { border-color: #7fa99a; }
        QLineEdit#imageWidthInput:disabled, QLineEdit#imageHeightInput:disabled {
            background: #f7faf8; color: #a8b4ad;
        }
        QPushButton#lockImageRatio {
            border: 1px solid #dde7e1; border-radius: 6px; background: #f7faf8; padding: 0;
        }
        QPushButton#lockImageRatio:hover { background: #eaf1ec; }
        QPushButton#lockImageRatio:checked { background: #e2eee7; border-color: #a9c9ba; }
    )css"));

    connect(lockButton_, &QPushButton::toggled, this, [this](bool checked) {
        locked_ = checked;
        updateLockIcon();
        if (locked_) {
            ratio_ = state_.heightCm > 0 ? state_.widthCm / state_.heightCm : 1.0;
        }
    });
    connect(widthEdit_, &QLineEdit::textEdited, this, [this](const QString&) {
        if (updating_) return;
        updateCounterpart(true);
    });
    connect(heightEdit_, &QLineEdit::textEdited, this, [this](const QString&) {
        if (updating_) return;
        updateCounterpart(false);
    });
    connect(widthEdit_, &QLineEdit::editingFinished, this, [this] {
        if (updating_ || !state_.hasImages()) return;
        bool ok = false;
        const qreal value = QLocale::c().toDouble(widthEdit_->text().trimmed(), &ok);
        if (!ok || value <= 0) {
            resetFields();
            return;
        }
        if (state_.uniform && qAbs(value - state_.widthCm) < 0.005) {
            resetFields();
            return;
        }
        emit widthCommitted(value, locked_);
    });
    connect(heightEdit_, &QLineEdit::editingFinished, this, [this] {
        if (updating_ || !state_.hasImages()) return;
        bool ok = false;
        const qreal value = QLocale::c().toDouble(heightEdit_->text().trimmed(), &ok);
        if (!ok || value <= 0) {
            resetFields();
            return;
        }
        if (state_.uniform && qAbs(value - state_.heightCm) < 0.005) {
            resetFields();
            return;
        }
        emit heightCommitted(value, locked_);
    });
    setState({});
}

void ImageSizeControls::setState(const ImageSizeState& state)
{
    updating_ = true;
    state_ = state;
    if (state_.hasImages() && state_.heightCm > 0) {
        ratio_ = state_.widthCm / state_.heightCm;
    }
    const bool enabled = state_.hasImages();
    widthEdit_->setEnabled(enabled);
    heightEdit_->setEnabled(enabled);
    lockButton_->setEnabled(enabled);
    resetFields();
    updating_ = false;
}

void ImageSizeControls::setLocked(bool locked)
{
    lockButton_->setChecked(locked);
}

bool ImageSizeControls::locked() const
{
    return locked_;
}

void ImageSizeControls::resetFields()
{
    const bool wasUpdating = updating_;
    updating_ = true;
    if (!state_.hasImages()) {
        widthEdit_->clear();
        heightEdit_->clear();
        widthEdit_->setPlaceholderText(QString{});
        heightEdit_->setPlaceholderText(QString{});
    } else if (state_.uniform) {
        widthEdit_->setText(QString::number(state_.widthCm, 'f', 2));
        heightEdit_->setText(QString::number(state_.heightCm, 'f', 2));
    } else {
        widthEdit_->clear();
        heightEdit_->clear();
        widthEdit_->setPlaceholderText(tr("混合"));
        heightEdit_->setPlaceholderText(tr("混合"));
    }
    updating_ = wasUpdating;
}

void ImageSizeControls::updateLockIcon()
{
    lockButton_->setIcon(lockIcon(locked_));
    lockButton_->setIconSize(QSize(15, 15));
}

void ImageSizeControls::updateCounterpart(bool widthChanged)
{
    if (!locked_) {
        return;
    }
    QLineEdit* source = widthChanged ? widthEdit_ : heightEdit_;
    QLineEdit* target = widthChanged ? heightEdit_ : widthEdit_;
    bool ok = false;
    const qreal value = QLocale::c().toDouble(source->text().trimmed(), &ok);
    if (!ok || value <= 0 || !state_.hasImages() || !state_.uniform || ratio_ <= 0) {
        if (!target->text().isEmpty()) {
            const bool wasUpdating = updating_;
            updating_ = true;
            target->clear();
            target->setPlaceholderText(tr("混合"));
            updating_ = wasUpdating;
        }
        return;
    }
    const qreal converted = widthChanged ? value / ratio_ : value * ratio_;
    const bool wasUpdating = updating_;
    updating_ = true;
    target->setText(QString::number(converted, 'f', 2));
    updating_ = wasUpdating;
}
