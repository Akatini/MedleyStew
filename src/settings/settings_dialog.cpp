#include "settings_dialog.h"

#include "user_settings.h"

#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QVBoxLayout>

SettingsDialog::SettingsDialog(QWidget* parent) : QDialog(parent)
{
    setObjectName("settingsDialog");
    setWindowTitle(tr("设置"));
    resize(660, 380);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 14);
    layout->setSpacing(14);

    auto* body = new QHBoxLayout();
    body->setSpacing(16);
    layout->addLayout(body, 1);

    auto* categories = new QListWidget(this);
    categories->setObjectName("settingsCategories");
    categories->setAccessibleName(tr("设置分类"));
    categories->setFixedWidth(152);
    categories->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    categories->addItem(tr("用户操作"));
    body->addWidget(categories);

    auto* pages = new QStackedWidget(this);
    body->addWidget(pages, 1);
    connect(categories, &QListWidget::currentRowChanged, pages, &QStackedWidget::setCurrentIndex);

    auto* scrollArea = new QScrollArea(pages);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setWidgetResizable(true);
    auto* interaction = new QWidget(scrollArea);
    auto* interactionLayout = new QVBoxLayout(interaction);
    interactionLayout->setContentsMargins(8, 5, 12, 12);
    interactionLayout->setSpacing(11);

    auto* title = new QLabel(tr("滚动"), interaction);
    title->setObjectName("settingsSectionTitle");
    interactionLayout->addWidget(title);
    auto* divider = new QFrame(interaction);
    divider->setObjectName("settingsDivider");
    divider->setFixedHeight(1);
    interactionLayout->addWidget(divider);

    auto* multiplier = new QDoubleSpinBox(interaction);
    multiplier->setObjectName("scrollAcceleration");
    multiplier->setRange(UserSettings::MinimumScrollAcceleration, UserSettings::MaximumScrollAcceleration);
    multiplier->setSingleStep(0.1);
    multiplier->setSuffix(tr(" 倍"));
    multiplier->setMinimumWidth(92);
    multiplier->setValue(UserSettings::instance().scrollAcceleration());
    auto* label = new QLabel(tr("Alt + 滚轮加速倍率"), interaction);
    label->setBuddy(multiplier);
    auto* fields = new QFormLayout();
    fields->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    fields->setHorizontalSpacing(16);
    fields->addRow(label, multiplier);
    interactionLayout->addLayout(fields);

    auto* description = new QLabel(tr("按住 Alt 滚动鼠标滚轮，可加快编辑区和审阅区的滚动。"), interaction);
    description->setObjectName("settingsDescription");
    description->setWordWrap(true);
    interactionLayout->addWidget(description);
    interactionLayout->addStretch();
    scrollArea->setWidget(interaction);
    pages->addWidget(scrollArea);
    categories->setCurrentRow(0);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("确定"));
    buttons->button(QDialogButtonBox::Ok)->setObjectName("confirmSettings");
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
    connect(buttons, &QDialogButtonBox::accepted, this, [this, multiplier] {
        multiplier->interpretText();
        UserSettings::instance().setScrollAcceleration(multiplier->value());
        accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    setStyleSheet(QStringLiteral(R"css(
        QDialog#settingsDialog, QScrollArea, QScrollArea > QWidget > QWidget { background: #fcfdfb; }
        QListWidget#settingsCategories {
            background: #f0f4f0; border: 1px solid #dbe4de; border-radius: 6px; padding: 5px;
        }
        QListWidget#settingsCategories::item { padding: 9px 10px; border-radius: 4px; }
        QListWidget#settingsCategories::item:selected { background: #deece4; color: #244b3f; }
        QListWidget#settingsCategories::item:focus { border: 1px solid #528475; }
        QLabel#settingsSectionTitle { color: #253431; font-size: 16px; font-weight: bold; }
        QFrame#settingsDivider { background: #dbe4de; }
        QLabel#settingsDescription { color: #52645b; }
        QDialogButtonBox QPushButton { min-width: 74px; min-height: 26px; }
        QPushButton#confirmSettings { background: #255c4d; color: #fff; border-radius: 4px; padding: 3px 8px; }
        QPushButton#confirmSettings:hover { background: #34725e; }
        QPushButton#confirmSettings:focus { border: 2px solid #528475; padding: 1px 6px; }
    )css"));
    multiplier->setFocus(Qt::OtherFocusReason);
}
