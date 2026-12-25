#include "notes_window.h"

#include "image_clipboard.h"
#include "image_context_menu.h"
#include "image_tool_window.h"
#include "inline_context_menu.h"
#include "latex_source_editor.h"
#include "paged_editor.h"
#include "page_header_footer_panel.h"
#include "paragraph_hover_palette.h"
#include "picture_style_dialog.h"
#include "document/document_break.h"
#include "document/document_image.h"
#include "document/image_size.h"
#include "document/image_styles.h"
#include "document/note_styles.h"
#include "document/page_header_footer.h"
#include "document/table_edit.h"
#include "document/table_styles.h"
#include "formats/latex_project.h"
#include "formats/medley_file.h"
#include "formats/word_note.h"
#include "style_card_list.h"
#include "style_dialog.h"
#include "table_style_dialog.h"
#include "latex/latex_compiler.h"
#include "review/review_pane.h"
#include "settings/settings_dialog.h"
#include "settings/user_settings.h"
#include "tool_pane.h"
#include "tool_pane_dock.h"

#include <QAbstractTextDocumentLayout>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QBuffer>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QProgressDialog>
#include <QPushButton>
#include <QSaveFile>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStyle>
#include <QTextTable>
#include <QWheelEvent>
#include <QStringDecoder>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

using NoteStyles::Style;

namespace {

QPixmap pictureStyleSample(const ImageStyle& style)
{
    QPixmap sample(53, 21);
    sample.fill(Qt::transparent);
    QPainter painter(&sample);
    painter.setPen(QPen(QColor("#789487"), 1.5, Qt::SolidLine, Qt::RoundCap));
    if (style.layout == ImageStyle::Inline) {
        painter.drawLine(5, 10, 17, 10);
        painter.drawLine(35, 10, 47, 10);
        painter.drawLine(5, 17, 43, 17);
        painter.fillRect(QRect(21, 4, 10, 9), QColor("#528475"));
    } else if (style.layout == ImageStyle::Paragraph) {
        painter.drawLine(5, 3, 47, 3);
        painter.drawLine(5, 18, 41, 18);
        painter.fillRect(QRect(15, 7, 23, 8), QColor("#528475"));
    } else {
        if (style.alignment == Qt::AlignLeft) {
            painter.translate(sample.width(), 0);
            painter.scale(-1, 1);
        }
        painter.drawLine(5, 5, 26, 5);
        painter.drawLine(5, 10, 26, 10);
        painter.drawLine(5, 17, 45, 17);
        painter.fillRect(QRect(31, 3, 15, 10), QColor("#528475"));
    }
    return sample;
}

QPixmap tableStyleSample(const TableStyle& style)
{
    QPixmap sample(53, 21);
    sample.fill(Qt::transparent);
    QPainter painter(&sample);
    painter.setRenderHint(QPainter::Antialiasing);
    if (style.headerBackground.isValid()) {
        painter.fillRect(QRectF(4, 3, 45, 7), style.headerBackground);
    }
    if (style.bandedBackground.isValid()) {
        painter.fillRect(QRectF(4, 10, 45, 8), style.bandedBackground);
    }
    const auto drawLine = [&](qreal width, const QColor& color, bool vertical, qreal pos) {
        if (width <= 0 || !color.isValid()) return;
        painter.setPen(QPen(color, qBound(0.8, width * 1.4, 2.4)));
        if (vertical) painter.drawLine(QPointF(pos, 3), QPointF(pos, 18));
        else painter.drawLine(QPointF(4, pos), QPointF(49, pos));
    };
    drawLine(style.outerBorder, style.outerColor, false, 3);
    drawLine(style.outerBorder, style.outerColor, false, 18);
    drawLine(style.outerBorder, style.outerColor, true, 4);
    drawLine(style.outerBorder, style.outerColor, true, 49);
    drawLine(style.headerBorder, style.headerColor, false, 10);
    drawLine(style.innerHorizontal, style.innerHorizontalColor, false, 14);
    for (qreal x = 15; x < 49; x += 11) {
        drawLine(style.innerVertical, style.innerVerticalColor, true, x);
    }
    return sample;
}

QPixmap paletteIconPixmap(const QColor& stroke, const QColor& dot1, const QColor& dot2,
                          const QColor& dot3, const QColor& dot4)
{
    QPixmap pixmap(40, 40);
    pixmap.setDevicePixelRatio(2.0);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(20.0 / 24.0, 20.0 / 24.0);
    QPainterPath shape;
    shape.moveTo(12, 3.2);
    shape.cubicTo(7.2, 3.2, 3.4, 6.9, 3.4, 11.6);
    shape.cubicTo(3.4, 16.2, 7.2, 19.8, 11.7, 19.8);
    shape.cubicTo(12.7, 19.8, 13.5, 19.1, 13.5, 18.2);
    shape.cubicTo(13.5, 17.7, 13.3, 17.3, 13.1, 17.0);
    shape.cubicTo(12.9, 16.7, 12.9, 16.4, 12.9, 16.1);
    shape.cubicTo(12.9, 15.3, 13.6, 14.6, 14.4, 14.6);
    shape.lineTo(16.3, 14.6);
    shape.cubicTo(18.8, 14.6, 20.7, 12.8, 20.7, 10.3);
    shape.cubicTo(20.7, 6.2, 16.8, 3.2, 12, 3.2);
    shape.closeSubpath();
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(stroke, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawPath(shape);
    painter.setPen(QPen(stroke, 1.2));
    painter.drawEllipse(QPointF(12.1, 16), 1.35, 1.35);
    painter.setPen(Qt::NoPen);
    painter.setBrush(dot1);
    painter.drawEllipse(QPointF(7.1, 11.2), 1.15, 1.15);
    painter.setBrush(dot2);
    painter.drawEllipse(QPointF(9.6, 7.7), 1.15, 1.15);
    painter.setBrush(dot3);
    painter.drawEllipse(QPointF(14.2, 7.7), 1.15, 1.15);
    painter.setBrush(dot4);
    painter.drawEllipse(QPointF(16.9, 11.2), 1.15, 1.15);
    return pixmap;
}

QIcon paletteIcon()
{
    const QColor dots[] = {QColor("#7b9b8e"), QColor("#9aa9be"), QColor("#c9b58b"), QColor("#c99188")};
    const QColor activeDots[] = {QColor("#5c8b7a"), QColor("#7d92a8"), QColor("#b39e73"), QColor("#b47b72")};
    QIcon icon;
    icon.addPixmap(paletteIconPixmap(QColor("#60736a"), dots[0], dots[1], dots[2], dots[3]), QIcon::Normal, QIcon::Off);
    icon.addPixmap(paletteIconPixmap(QColor("#253431"), dots[0], dots[1], dots[2], dots[3]), QIcon::Active, QIcon::Off);
    icon.addPixmap(paletteIconPixmap(QColor("#285c4e"), activeDots[0], activeDots[1], activeDots[2], activeDots[3]), QIcon::Normal, QIcon::On);
    icon.addPixmap(paletteIconPixmap(QColor("#285c4e"), activeDots[0], activeDots[1], activeDots[2], activeDots[3]), QIcon::Active, QIcon::On);
    return icon;
}

void setSnapZoneActive(QWidget* zone, bool active)
{
    if (!zone) return;
    if (zone->property("active").toBool() == active) return;
    zone->setProperty("active", active);
    zone->style()->unpolish(zone);
    zone->style()->polish(zone);
    zone->update();
}

bool isFileHeldOpen(const QString& path)
{
#ifdef Q_OS_WIN
    const auto filename = QDir::toNativeSeparators(path).toStdWString();
    const HANDLE handle = CreateFileW(filename.c_str(), DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle != INVALID_HANDLE_VALUE) {
        CloseHandle(handle);
        return false;
    }
    const auto error = GetLastError();
    return error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION;
#else
    Q_UNUSED(path);
    return false;
#endif
}

}

NotesWindow::NotesWindow(QWidget* parent)
    : QMainWindow(parent), editor_(new PagedEditor(resources_))
{
    resize(1120, 760);
    setMinimumSize(560, 420);
    QFont interfaceFont = font();
    interfaceFont.setFamilies({QStringLiteral("Segoe UI"), QStringLiteral("Microsoft YaHei UI")});
    setFont(interfaceFont);

    auto* frame = new QWidget(this);
    auto* layout = new QVBoxLayout(frame);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    setCentralWidget(frame);

    auto* header = new QWidget(frame);
    header->setObjectName("header");
    auto* headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(18, 0, 18, 0);
    header->setFixedHeight(49);

    auto* menus = new QMenuBar(header);
    menus->setObjectName("noteMenus");
    menus->setNativeMenuBar(false);
    auto* fileMenu = menus->addMenu(tr("文件"));
    auto* editMenu = menus->addMenu(tr("编辑"));

    auto* insertTab = new QPushButton(tr("插入"), header);
    insertTab->setObjectName("insertTab");
    insertTab->setCheckable(true);
    auto* layoutTab = new QPushButton(tr("布局"), header);
    layoutTab->setObjectName("layoutTab");
    layoutTab->setCheckable(true);
    auto* pageTab = new QPushButton(tr("页眉页脚"), header);
    pageTab->setObjectName("pageTab");
    pageTab->setCheckable(true);
    auto* stylesTab = new QPushButton(tr("样式"), header);
    stylesTab->setObjectName("stylesTab");
    stylesTab->setCheckable(true);
    auto* reviewTab = new QPushButton(tr("审阅"), header);
    reviewTab->setObjectName("reviewTab");
    reviewTab->setCheckable(true);
    auto* toolTabs = new QButtonGroup(header);
    toolTabs->setExclusive(false);
    toolTabs->addButton(insertTab);
    toolTabs->addButton(layoutTab);
    toolTabs->addButton(pageTab);
    toolTabs->addButton(stylesTab);
    toolTabs->addButton(reviewTab);
    connect(toolTabs, &QButtonGroup::buttonToggled, this, [toolTabs](QAbstractButton* active, bool checked) {
        if (!checked) {
            return;
        }
        for (auto* tab : toolTabs->buttons()) {
            if (tab != active) {
                tab->setChecked(false);
            }
        }
    });
    auto* editModes = new QWidget(header);
    editModes->setObjectName("editModes");
    auto* modeRow = new QHBoxLayout(editModes);
    modeRow->setContentsMargins(2, 2, 2, 2);
    modeRow->setSpacing(2);
    auto* editModeChoices = new QButtonGroup(editModes);
    pageModeButton_ = new QPushButton(tr("页面编辑"), editModes);
    sourceModeButton_ = new QPushButton(tr("LaTeX 编辑"), editModes);
    for (auto* button : {pageModeButton_, sourceModeButton_}) {
        button->setCheckable(true);
        editModeChoices->addButton(button);
        modeRow->addWidget(button);
    }
    pageModeButton_->setChecked(true);
    headerLayout->addWidget(menus, 0, Qt::AlignLeft | Qt::AlignVCenter);
    headerLayout->addWidget(insertTab, 0, Qt::AlignVCenter);
    headerLayout->addWidget(layoutTab, 0, Qt::AlignVCenter);
    headerLayout->addWidget(pageTab, 0, Qt::AlignVCenter);
    headerLayout->addWidget(stylesTab, 0, Qt::AlignVCenter);
    headerLayout->addWidget(reviewTab, 0, Qt::AlignVCenter);
    headerLayout->addStretch();
    headerLayout->addWidget(editModes, 0, Qt::AlignVCenter);
    layout->addWidget(header);

    auto addCommand = [this](QMenu* menu, const QString& label, QKeySequence::StandardKey shortcut,
                             auto handler) {
        auto* action = new QAction(label, this);
        action->setShortcuts(shortcut);
        connect(action, &QAction::triggered, this, handler);
        addAction(action);
        menu->addAction(action);
        return action;
    };
    addCommand(fileMenu, tr("新建"), QKeySequence::New, &NotesWindow::createNote);
    addCommand(fileMenu, tr("打开"), QKeySequence::Open, &NotesWindow::openNote);
    fileMenu->addAction(tr("打开 LaTeX 文件夹…"), this, &NotesWindow::openLatexFolder);
    fileMenu->addSeparator();
    addCommand(fileMenu, tr("保存"), QKeySequence::Save, [this] { saveNote(); });
    addCommand(fileMenu, tr("另存为"), QKeySequence::SaveAs, [this] { saveNote(true); });
    fileMenu->addSeparator();
    fileMenu->addAction(tr("按模板导出 DOCX…"), this, [this] { exportWord(false); });
    exportWordOriginal_ = fileMenu->addAction(tr("按原稿导出 DOCX…"), this, [this] { exportWord(true); });
    auto* exportLatex = fileMenu->addMenu(tr("导出 LaTeX 项目"));
    exportLatex->addAction(tr("ZIP 压缩包…"), this, [this] { exportLatexProject(true); });
    exportLatex->addAction(tr("文件夹…"), this, [this] { exportLatexProject(false); });
    fileMenu->addAction(tr("导出 PDF…"), this, &NotesWindow::exportPdf);
    fileMenu->addSeparator();
    fileMenu->addAction(tr("设置"), this, [this] {
        SettingsDialog dialog(this);
        dialog.exec();
    });
    auto* undo = addCommand(editMenu, tr("撤销"), QKeySequence::Undo, [this] {
        if (sourceMode_) {
            sourceEditor_->undo();
        } else {
            editor_->undo();
        }
    });
    auto* redo = addCommand(editMenu, tr("重做"), QKeySequence::Redo, [this] {
        if (sourceMode_) {
            sourceEditor_->redo();
        } else {
            editor_->redo();
        }
    });
    undo->setEnabled(false);
    redo->setEnabled(false);
    editMenu->addSeparator();
    auto* removeBreak = editMenu->addAction(tr("移除段前分页符"), this, [this] {
        PageBreak::instance().setBefore(editor_->textCursor(), false);
        editor_->setFocus();
    });
    connect(editor_->document(), &QTextDocument::modificationChanged, this, &NotesWindow::updateTitle);
    connect(editor_, &PagedEditor::editorContextMenuRequested, this, &NotesWindow::showEditorContextMenu);

    auto* insertTools = new QWidget(frame);
    insertTools->setObjectName("insertTools");
    auto* insertRow = new QHBoxLayout(insertTools);
    insertRow->setContentsMargins(24, 12, 24, 12);
    auto* picture = new QPushButton(tr("图片"), insertTools);
    picture->setObjectName("insertImage");
    auto* imageSettings = new QPushButton(tr("图片设置"), insertTools);
    imageSettings->setObjectName("editImage");
    auto* tableButton = new QPushButton(tr("表格"), insertTools);
    tableButton->setObjectName("insertTable");
    insertRow->addWidget(picture);
    insertRow->addWidget(imageSettings);
    insertRow->addWidget(tableButton);
    insertRow->addStretch();
    layout->addWidget(insertTools);
    insertTools->hide();
    connect(insertTab, &QPushButton::toggled, insertTools, &QWidget::setVisible);
    connect(picture, &QPushButton::clicked, this, &NotesWindow::insertImage);
    connect(editor_, &PagedEditor::imagePasted, this, &NotesWindow::pasteImage);
    connect(imageSettings, &QPushButton::clicked, this, &NotesWindow::editImage);
    connect(tableButton, &QPushButton::clicked, this, &NotesWindow::insertTable);

    auto* layoutTools = new QWidget(frame);
    layoutTools->setObjectName("layoutTools");
    auto* layoutRow = new QHBoxLayout(layoutTools);
    layoutRow->setContentsMargins(24, 12, 24, 12);
    auto* breaksButton = new QPushButton(tr("分隔符"), layoutTools);
    breaksButton->setObjectName("layoutBreaks");
    auto* breaksMenu = new QMenu(breaksButton);
    auto* insertBreaks = new QActionGroup(breaksMenu);
    for (const auto* type : DocumentBreak::available()) {
        auto* action = breaksMenu->addAction(type->label(), this, [this, type] {
            editor_->setTextCursor(type->insert(editor_->textCursor()));
            editor_->setFocus();
            editor_->ensureCursorVisible();
        });
        action->setShortcuts(type->shortcuts());
        action->setShortcutVisibleInContextMenu(true);
        insertBreaks->addAction(action);
        addAction(action);
    }
    breaksMenu->addSeparator();
    auto* showBreakMarkers = breaksMenu->addAction(tr("显示分隔符标记"));
    showBreakMarkers->setCheckable(true);
    connect(showBreakMarkers, &QAction::toggled, editor_, &PagedEditor::setBreakMarkersVisible);
    breaksButton->setMenu(breaksMenu);
    tableGuidesToggle_ = new QCheckBox(tr("显示表格辅助虚线"), layoutTools);
    tableGuidesToggle_->setObjectName("tableGuides");
    tableGuidesToggle_->setChecked(true);
    tableGuidesToggle_->setToolTip(tr("表格样式没有绘制网格线时，在编辑区用虚线辅助查看单元格边界；虚线不会导出或打印。"));
    connect(tableGuidesToggle_, &QCheckBox::toggled, editor_, &PagedEditor::setTableGuidesVisible);
    layoutRow->addWidget(breaksButton);
    layoutRow->addWidget(tableGuidesToggle_);
    layoutRow->addStretch();
    layout->addWidget(layoutTools);
    layoutTools->hide();
    connect(layoutTab, &QPushButton::toggled, layoutTools, &QWidget::setVisible);

    auto* pageTools = new QWidget(frame);
    pageTools->setObjectName("pageHeaderFooter");
    auto* pageToolsLayout = new QVBoxLayout(pageTools);
    pageToolsLayout->setContentsMargins(0, 0, 0, 0);
    pageToolsLayout->setSpacing(0);
    pageHeaderFooterPanel_ = new PageHeaderFooterPanel(pageTools);
    pageToolsLayout->addWidget(pageHeaderFooterPanel_);
    layout->addWidget(pageTools);
    pageTools->hide();
    connect(pageTab, &QPushButton::toggled, pageTools, &QWidget::setVisible);
    connect(pageTab, &QPushButton::toggled, this, [this](bool visible) {
        if (visible) {
            pageHeaderFooterPanel_->setCursorPosition(editor_->textCursor().selectionStart());
        }
    });
    connect(pageHeaderFooterPanel_, &PageHeaderFooterPanel::documentModified, this, [this] {
        editor_->document()->setModified(true);
        editor_->viewport()->update();
        updateTitle();
        reviewPane_->noteChanged();
    });

    auto* formatting = new QWidget(frame);
    formatting->setObjectName("styleGallery");
    auto* panel = new QHBoxLayout(formatting);
    panel->setContentsMargins(18, 4, 18, 4);
    auto* categories = new QFrame(formatting);
    categories->setObjectName("styleCategories");
    auto* categoryRow = new QHBoxLayout(categories);
    categoryRow->setContentsMargins(2, 2, 2, 2);
    categoryRow->setSpacing(2);
    auto* categoryGroup = new QButtonGroup(categories);
    paragraphStylesButton_ = new QPushButton(tr("段落"), categories);
    pictureStylesButton_ = new QPushButton(tr("图片"), categories);
    tableStylesButton_ = new QPushButton(tr("表格"), categories);
    paragraphStylesButton_->setObjectName("paragraphStyles");
    pictureStylesButton_->setObjectName("pictureStyles");
    tableStylesButton_->setObjectName("tableStyles");
    for (auto* button : {paragraphStylesButton_, pictureStylesButton_, tableStylesButton_}) {
        button->setCheckable(true);
        categoryGroup->addButton(button);
        categoryRow->addWidget(button);
    }
    paragraphStylesButton_->setChecked(true);
    panel->addWidget(categories);
    auto* strip = new QFrame(formatting);
    styleStrip_ = strip;
    strip->setObjectName("styleStrip");
    auto* gallery = new QHBoxLayout(strip);
    gallery->setContentsMargins(3, 3, 0, 3);
    gallery->setSpacing(2);
    panel->addWidget(strip);
    panel->addStretch();

    expandedStyles_ = new QFrame(frame);
    expandedStyles_->setObjectName("allStyles");
    expandedStyles_->hide();
    auto* popupLayout = new QVBoxLayout(expandedStyles_);
    popupLayout->setContentsMargins(4, 4, 4, 4);
    auto* styleList = new StyleCardList(expandedStyles_);
    styleList_ = styleList;
    styleList->setObjectName("styleList");
    popupLayout->addWidget(styleList);
    connect(styleList, &StyleCardList::cardMoved, this, [this](int from, int to) {
        auto order = visibleStyleIds_;
        order.move(from, to);
        auto& document = *editor_->document();
        if (galleryCategory_ == GalleryCategory::Picture) ImageStyles::setOrder(document, order);
        else if (galleryCategory_ == GalleryCategory::Table) TableStyles::setOrder(document, order);
        else NoteStyles::setStyleOrder(document, order);
        updateStyleGallery();
    });
    styleCards_ = new QButtonGroup(formatting);
    styleCards_->setExclusive(false);
    for (int index = 0; index < 3; ++index) {
        auto* card = createStyleCard(strip, {});
        card->setFixedHeight(38);
        gallery->addWidget(card);
        compactStyleCards_.append(card);
        connect(card, &QPushButton::clicked, this, [this, card] {
            applySelectedStyle(card->property("styleId").toInt());
        });
    }
    auto* more = new QToolButton(strip);
    moreStyles_ = more;
    more->setObjectName("moreStyles");
    more->setAccessibleName(tr("更多样式"));
    more->setToolTip(tr("更多样式"));
    more->setArrowType(Qt::DownArrow);
    more->setFixedSize(25, 38);
    gallery->addWidget(more);
    connect(more, &QToolButton::clicked, this, [this] {
        setStyleListExpanded(expandedStyles_->isHidden());
    });

    auto* createStyle = new QPushButton(tr("创建样式…"), expandedStyles_);
    createStyle->setObjectName("createStyle");
    connect(createStyle, &QPushButton::clicked, this, [this] {
        editStyle(-1);
    });
    modifyStyleButton_ = new QPushButton(tr("修改样式…"), expandedStyles_);
    modifyStyleButton_->setObjectName("modifyStyle");
    connect(modifyStyleButton_, &QPushButton::clicked, this, [this] { editStyle(selectedGalleryStyle()); });
    auto* clearStyle = new QPushButton(tr("清除样式"), expandedStyles_);
    clearStyleButton_ = clearStyle;
    clearStyle->setObjectName("clearStyle");
    connect(clearStyle, &QPushButton::clicked, this, [this] {
        if (galleryCategory_ == GalleryCategory::Picture) {
            ImageStyles::clear(DocumentImage::currentSelection(editor_->textCursor()));
            updateStyleGallery();
        } else if (galleryCategory_ == GalleryCategory::Table) {
            TableStyles::clearStyle(editor_->textCursor());
            updateStyleGallery();
        } else {
            NoteStyles::clearStyle(editor_->textCursor());
        }
    });
    auto* styleActions = new QHBoxLayout;
    styleActions->addWidget(createStyle);
    styleActions->addWidget(modifyStyleButton_);
    styleActions->addWidget(clearStyle);
    styleActions->addStretch();
    popupLayout->addLayout(styleActions);
    layout->addWidget(formatting);
    formatting->hide();
    connect(stylesTab, &QPushButton::toggled, formatting, &QWidget::setVisible);
    connect(stylesTab, &QPushButton::toggled, this, [this](bool visible) {
        if (!visible) {
            setStyleListExpanded(false);
        }
    });
    connect(styleCards_, &QButtonGroup::idClicked, this, &NotesWindow::applySelectedStyle);
    connect(paragraphStylesButton_, &QPushButton::clicked, this, [this] { setGalleryCategory(GalleryCategory::Paragraph); });
    connect(pictureStylesButton_, &QPushButton::clicked, this, [this] { setGalleryCategory(GalleryCategory::Picture); });
    connect(tableStylesButton_, &QPushButton::clicked, this, [this] { setGalleryCategory(GalleryCategory::Table); });
    qApp->installEventFilter(this);
    connect(qApp, &QApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state != Qt::ApplicationActive && !styleDialogActive_) {
            setStyleListExpanded(false);
        }
    });

    editor_->setObjectName("noteEditor");
    editor_->setAccessibleName(tr("笔记正文"));
    editor_->setPlaceholderText(tr("开始写作…"));
    editor_->setTabChangesFocus(false);
    editor_->setAcceptRichText(false);
    editor_->setTabStopDistance(32);
    paperView_ = new PaperView(editor_, frame);
    paperView_->setObjectName("writingArea");
    auto* reviewTools = new QWidget(frame);
    reviewTools->setObjectName("reviewTools");
    auto* reviewLayout = new QHBoxLayout(reviewTools);
    reviewLayout->setContentsMargins(18, 7, 18, 8);
    reviewLayout->setSpacing(9);
    auto addReviewGroup = [reviewLayout, reviewTools](const QString& title) {
        auto* panel = new QWidget(reviewTools);
        auto* group = new QVBoxLayout(panel);
        group->setContentsMargins(0, 0, 0, 0);
        group->setSpacing(3);
        auto* label = new QLabel(title, panel);
        label->setObjectName("reviewGroupLabel");
        group->addWidget(label);
        auto* row = new QHBoxLayout();
        row->setSpacing(4);
        group->addLayout(row);
        reviewLayout->addWidget(panel);
        return row;
    };
    auto addReviewChoice = [reviewTools](QHBoxLayout* row, QButtonGroup* group, const QString& text,
                                         const char* name, bool selected = false) {
        auto* button = new QPushButton(text, reviewTools);
        button->setObjectName(name);
        button->setCheckable(true);
        button->setChecked(selected);
        group->addButton(button);
        row->addWidget(button);
        return button;
    };

    auto* assistOptions = addReviewGroup(tr("审阅辅助"));
    paragraphHoverControl_ = new QFrame(reviewTools);
    paragraphHoverControl_->setObjectName("paragraphHoverControl");
    auto* hoverControlLayout = new QHBoxLayout(paragraphHoverControl_);
    hoverControlLayout->setContentsMargins(7, 3, 4, 3);
    hoverControlLayout->setSpacing(8);
    paragraphHoverEnabled_ = new QCheckBox(tr("段落悬停提示"), paragraphHoverControl_);
    paragraphHoverEnabled_->setObjectName("paragraphHoverEnabled");
    paragraphHoverEnabled_->setChecked(UserSettings::instance().paragraphHoverEnabled());
    paragraphHoverEnabled_->setToolTip(tr("鼠标移入段落时，使用对应样式色块标记段落范围"));
    paragraphHoverOptions_ = new QToolButton(paragraphHoverControl_);
    paragraphHoverOptions_->setObjectName("paragraphHoverOptions");
    paragraphHoverOptions_->setIcon(paletteIcon());
    paragraphHoverOptions_->setIconSize(QSize(20, 20));
    paragraphHoverOptions_->setToolButtonStyle(Qt::ToolButtonIconOnly);
    paragraphHoverOptions_->setCheckable(true);
    paragraphHoverOptions_->setFixedSize(30, 32);
    paragraphHoverOptions_->setAccessibleName(tr("查看或设置段落颜色"));
    paragraphHoverOptions_->setToolTip(tr("查看或设置段落颜色"));
    hoverControlLayout->addWidget(paragraphHoverEnabled_);
    hoverControlLayout->addWidget(paragraphHoverOptions_);
    assistOptions->addWidget(paragraphHoverControl_);

    auto* previewOptions = addReviewGroup(tr("预览"));
    auto* reviewChoices = new QButtonGroup(reviewTools);
    auto* editorOnly = addReviewChoice(previewOptions, reviewChoices, tr("仅编辑"), "reviewEditorOnly", true);
    auto* compare = addReviewChoice(previewOptions, reviewChoices, tr("并排预览"), "reviewCompare");
    auto* pdfOnly = addReviewChoice(previewOptions, reviewChoices, tr("仅看 PDF"), "reviewPdfOnly");
    previewOptions->addSpacing(5);
    auto* followEditor = new QCheckBox(tr("跟随编辑"), reviewTools);
    followEditor->setObjectName("reviewScrollSync");
    followEditor->setChecked(true);
    followEditor->setToolTip(tr("并排预览时，滚动任一侧会同步到同一页面位置"));
    previewOptions->addWidget(followEditor);

    auto* divider = new QFrame(reviewTools);
    divider->setObjectName("reviewDivider");
    divider->setFixedWidth(1);
    reviewLayout->addWidget(divider);
    auto* pageOptions = addReviewGroup(tr("页面浏览"));
    auto* pageModes = new QButtonGroup(reviewTools);
    auto* scrolledPages = addReviewChoice(pageOptions, pageModes, tr("连续滚动"), "reviewContinuous", true);
    addReviewChoice(pageOptions, pageModes, tr("单页翻页"), "reviewSinglePage");
    reviewLayout->addStretch();
    layout->addWidget(reviewTools);

    auto* workspace = new QWidget(frame);
    workspace->setObjectName("reviewWorkspace");
    reviewWorkspace_ = workspace;
    auto* columns = new QHBoxLayout(workspace);
    columns->setContentsMargins(0, 0, 0, 0);
    columns->setSpacing(5);
    auto makeModuleHandle = [this, workspace](const QString& objectName) {
        auto* handle = new QToolButton(workspace);
        handle->setObjectName(objectName);
        handle->setFixedSize(20, 46);
        handle->setCursor(Qt::PointingHandCursor);
        handle->setFocusPolicy(Qt::NoFocus);
        handle->setToolButtonStyle(Qt::ToolButtonTextOnly);
        return handle;
    };
    leftModuleHandle_ = makeModuleHandle(QStringLiteral("leftModuleHandle"));
    leftModuleHandle_->hide();
    leftModules_ = new ToolPaneDock(ToolPaneDock::Side::Left, workspace);
    columns->addWidget(leftModules_);
    auto* editorStack = new QStackedWidget(workspace);
    editorStack->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    editorStack->addWidget(paperView_);
    sourceEditor_ = new LatexSourceEditor(editorStack);
    sourceEditor_->setObjectName("latexEditor");
    sourceEditor_->setTabChangesFocus(false);
    editorStack->addWidget(sourceEditor_);
    columns->addWidget(editorStack, 1);
    reviewPane_ = new ReviewPane(*editor_, *sourceEditor_->document(), workspace);
    reviewPane_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    connect(paperView_, &PaperView::paperViewportChanged, reviewPane_, &ReviewPane::setEditorViewport);
    const auto zoomEditor = [this](int steps) {
        if (sourceMode_) {
            sourceEditor_->changeZoom(steps);
        } else {
            paperView_->changeZoom(steps);
        }
    };
    connect(reviewPane_, &ReviewPane::editorZoomRequested, this, zoomEditor);
    connect(reviewPane_, &ReviewPane::editorPanRequested, paperView_, &PaperView::panHorizontally);
    connect(sourceEditor_, &LatexSourceEditor::zoomChanged, reviewPane_, &ReviewPane::setSourceZoom);
    connect(sourceEditor_->verticalScrollBar(), &QScrollBar::valueChanged, reviewPane_, [this] {
        reviewPane_->setSourceLine(sourceEditor_->visibleLine());
    });
    connect(sourceEditor_, &QPlainTextEdit::cursorPositionChanged, reviewPane_, [this] {
        reviewPane_->setSourceLine(sourceEditor_->textCursor().blockNumber() + 1);
    });
    connect(pageModes, &QButtonGroup::buttonClicked, reviewPane_, [this, scrolledPages] {
        const auto mode = scrolledPages->isChecked() ? PageMode::Continuous : PageMode::SinglePage;
        paperView_->setPageMode(mode);
        reviewPane_->setPageMode(mode);
        updatePagePosition();
    });
    connect(reviewPane_, &ReviewPane::editorPageRequested, paperView_, &PaperView::showPage);
    connect(followEditor, &QCheckBox::toggled, reviewPane_, [this](bool enabled) {
        reviewPane_->setScrollSync(enabled && !sourceMode_);
    });
    const auto zoom = [this, editorOnly, pdfOnly, followEditor, zoomEditor](int steps) {
        if (!editorOnly->isChecked() && (!followEditor->isEnabled() || !followEditor->isChecked())) {
            const auto* focus = QApplication::focusWidget();
            if (pdfOnly->isChecked() || focus == reviewPane_ || reviewPane_->isAncestorOf(focus)
                || reviewPane_->pdfControls()->isAncestorOf(focus)) {
                reviewPane_->changeZoom(steps);
                return;
            }
        }
        zoomEditor(steps);
    };
    auto* zoomIn = new QAction(tr("放大"), this);
    auto* zoomOut = new QAction(tr("缩小"), this);
    connect(zoomIn, &QAction::triggered, this, [zoom] { zoom(1); });
    connect(zoomOut, &QAction::triggered, this, [zoom] { zoom(-1); });
    zoomIn->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_Plus), QKeySequence(Qt::CTRL | Qt::Key_Equal),
                          QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Equal)});
    zoomOut->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Minus));
    addAction(zoomIn);
    addAction(zoomOut);
    columns->addWidget(reviewPane_, 1);
    paragraphHoverPalette_ = new ParagraphHoverPalette(workspace);
    paragraphHoverPalette_->hide();
    rightModules_ = new ToolPaneDock(ToolPaneDock::Side::Right, workspace);
    columns->addWidget(rightModules_);
    rightModuleHandle_ = makeModuleHandle(QStringLiteral("rightModuleHandle"));
    rightModuleHandle_->hide();
    leftDockResize_ = new QFrame(workspace);
    leftDockResize_->setObjectName(QStringLiteral("leftDockResizeHandle"));
    leftDockResize_->setAttribute(Qt::WA_Hover, true);
    leftDockResize_->setCursor(Qt::SplitHCursor);
    leftDockResize_->hide();
    rightDockResize_ = new QFrame(workspace);
    rightDockResize_->setObjectName(QStringLiteral("rightDockResizeHandle"));
    rightDockResize_->setAttribute(Qt::WA_Hover, true);
    rightDockResize_->setCursor(Qt::SplitHCursor);
    rightDockResize_->hide();
    toolPanes_.append(paragraphHoverPalette_);
    connect(leftModuleHandle_, &QToolButton::clicked, this, [this] { toggleModuleDock(1); });
    connect(rightModuleHandle_, &QToolButton::clicked, this, [this] { toggleModuleDock(2); });
    connect(leftModules_, &ToolPaneDock::expandedChanged, this, [this](bool) {
        refreshModuleDockHandles();
    });
    connect(rightModules_, &ToolPaneDock::expandedChanged, this, [this](bool) {
        refreshModuleDockHandles();
    });
    paragraphHoverModuleSide_ = UserSettings::instance().moduleDockSide(paragraphHoverPalette_->moduleId());
    layout->addWidget(workspace, 1);
    reviewPane_->hide();
    reviewTools->hide();

    const auto updateCommands = [this, editorStack, undo, redo, breaksButton, insertBreaks, removeBreak, imageSettings] {
        const bool canEdit = !editorStack->isHidden();
        const bool canEditPage = canEdit && !sourceMode_;
        const auto* document = sourceMode_ ? sourceEditor_->document() : editor_->document();
        undo->setEnabled(canEdit && document->isUndoAvailable());
        redo->setEnabled(canEdit && document->isRedoAvailable());
        breaksButton->setEnabled(canEditPage);
        insertBreaks->setEnabled(canEditPage);
        removeBreak->setEnabled(canEditPage && PageBreak::instance().isBefore(editor_->textCursor().block()));
        imageSettings->setEnabled(canEditPage && !DocumentImage::currentSelection(editor_->textCursor()).isNull());
    };
    connect(editor_, &QTextEdit::undoAvailable, this, updateCommands);
    connect(editor_, &QTextEdit::redoAvailable, this, updateCommands);
    connect(editor_, &QTextEdit::cursorPositionChanged, this, updateCommands);
    connect(editor_, &QTextEdit::textChanged, this, updateCommands);
    connect(sourceEditor_, &QPlainTextEdit::undoAvailable, this, updateCommands);
    connect(sourceEditor_, &QPlainTextEdit::redoAvailable, this, updateCommands);
    const auto updateWorkspace = [=, this] {
        const bool comparing = compare->isChecked();
        const bool showEditor = !pdfOnly->isChecked();
        editorStack->setCurrentWidget(sourceMode_ ? static_cast<QWidget*>(sourceEditor_) : paperView_);
        editorStack->setVisible(showEditor);
        pagePosition_->setVisible(showEditor && !sourceMode_);
        editModes->setEnabled(showEditor);
        insertTab->setEnabled(showEditor && !sourceMode_);
        layoutTab->setEnabled(showEditor && !sourceMode_);
        pageTab->setEnabled(showEditor && !sourceMode_);
        stylesTab->setEnabled(showEditor && !sourceMode_);
        if (sourceMode_) {
            insertTab->setChecked(false);
            layoutTab->setChecked(false);
            pageTab->setChecked(false);
            stylesTab->setChecked(false);
        }
        followEditor->setEnabled(comparing && !sourceMode_);
        reviewPane_->setSourceEditing(sourceMode_, !sourceMode_ && followEditor->isChecked());
        reviewPane_->setComparing(comparing);
        reviewPane_->setActive(!editorOnly->isChecked());
        paragraphHoverPaletteAvailable_ = showEditor && !sourceMode_ && reviewTab->isChecked();
        paragraphHoverPaletteDockAvailable_ = showEditor && !sourceMode_;
        if (paragraphHoverPaletteDockAvailable_ && paragraphHoverModuleSide_ != 0) {
            paragraphHoverPaletteOpen_ = false;
            paragraphHoverFreeFloating_ = false;
        }
        leftModules_->setAvailable(paragraphHoverPaletteDockAvailable_);
        rightModules_->setAvailable(paragraphHoverPaletteDockAvailable_);
        clampModuleDockWidths();
        refreshModuleDockHandles();
        updateParagraphHoverPalette();
        updateCommands();
    };
    connect(reviewTab, &QPushButton::toggled, reviewTools, &QWidget::setVisible);
    connect(reviewTab, &QPushButton::clicked, this, [this](bool reviewing) {
        if (!reviewing) {
            focusEditor();
        }
    });
    connect(reviewChoices, &QButtonGroup::buttonClicked, this, updateWorkspace);
    connect(pageModes, &QButtonGroup::buttonClicked, this, updateWorkspace);
    connect(reviewTab, &QPushButton::toggled, this, updateWorkspace);
    connect(this, &NotesWindow::editorModeChanged, this, updateWorkspace);
    connect(pageModeButton_, &QPushButton::clicked, this, [this] { switchEditor(false); });
    connect(sourceModeButton_, &QPushButton::clicked, this, [this] { switchEditor(true); });
    connect(editor_, &QTextEdit::textChanged, this, [this] {
        if (!sourceMode_) {
            reviewPane_->noteChanged();
        }
    });
    connect(sourceEditor_, &QPlainTextEdit::textChanged, this, [this] {
        if (sourceMode_) {
            reviewPane_->noteChanged();
            updateCount();
        }
    });
    connect(sourceEditor_->document(), &QTextDocument::modificationChanged, this, &NotesWindow::updateTitle);

    auto* footer = new QWidget(frame);
    footer->setObjectName("footer");
    footer->setFixedHeight(34);
    auto* footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(26, 0, 26, 0);
    pagePosition_ = new QLabel(footer);
    pagePosition_->setObjectName("editorPagePosition");
    paragraphHoverColorIndicator_ = new QLabel(footer);
    paragraphHoverColorIndicator_->setObjectName("paragraphHoverStatusColor");
    paragraphHoverColorIndicator_->setFixedSize(15, 15);
    paragraphHoverColorIndicator_->hide();
    paragraphHoverStyleIndicator_ = new QLabel(footer);
    paragraphHoverStyleIndicator_->setObjectName("paragraphHoverStatusStyle");
    paragraphHoverStyleIndicator_->hide();
    characterCount_ = new QLabel(footer);
    footerLayout->addWidget(pagePosition_);
    footerLayout->addSpacing(9);
    footerLayout->addWidget(paragraphHoverColorIndicator_);
    footerLayout->addWidget(paragraphHoverStyleIndicator_);
    footerLayout->addStretch();
    footerLayout->addWidget(reviewPane_->pdfControls());
    footerLayout->addWidget(characterCount_);
    layout->addWidget(footer);
    connect(editor_, &QTextEdit::textChanged, this, &NotesWindow::updateCount);
    connect(editor_, &QTextEdit::textChanged, this, &NotesWindow::updateStyleGallery);
    connect(editor_, &QTextEdit::selectionChanged, this, &NotesWindow::updateStyleGallery);
    connect(editor_, &QTextEdit::cursorPositionChanged, this, &NotesWindow::updateStyleGallery);
    connect(editor_, &QTextEdit::cursorPositionChanged, this, &NotesWindow::updatePagePosition);
    connect(editor_, &QTextEdit::cursorPositionChanged, this, [this] {
        pageHeaderFooterPanel_->setCursorPosition(editor_->textCursor().selectionStart());
    });
    connect(editor_, &QTextEdit::textChanged, this, [this, pageTools] {
        if (pageTools->isVisible()) pageHeaderFooterPanel_->refresh();
    });
    connect(paragraphHoverEnabled_, &QCheckBox::toggled, this, [this](bool enabled) {
        UserSettings::instance().setParagraphHoverEnabled(enabled);
        editor_->setParagraphHoverEnabled(enabled);
    });
    connect(paragraphHoverOptions_, &QToolButton::clicked, this, &NotesWindow::toggleParagraphHoverPalette);
    connect(paragraphHoverPalette_, &ToolPane::dragStarted, this, [this](const QPoint& pos) {
        beginToolPaneDrag(paragraphHoverPalette_, pos);
    });
    connect(paragraphHoverPalette_, &ToolPane::dragMoved, this, &NotesWindow::moveToolPaneDrag);
    connect(paragraphHoverPalette_, &ToolPane::dragFinished, this, &NotesWindow::finishToolPaneDrag);
    connect(paragraphHoverPalette_, &ToolPane::menuRequested, this, [this](const QPoint& pos) {
        showToolPaneMenu(paragraphHoverPalette_, pos);
    });
    connect(paragraphHoverPalette_, &ParagraphHoverPalette::colorChanged, this, [this](int id, const QColor& color) {
        auto colors = NoteStyles::paragraphHoverColorOverrides(*editor_->document());
        colors.insert(id, color);
        NoteStyles::setParagraphHoverColorOverrides(*editor_->document(), colors);
        updateTitle();
        refreshParagraphHoverPalette();
    });
    connect(paragraphHoverPalette_, &ParagraphHoverPalette::colorResetRequested, this, [this](int id) {
        auto colors = NoteStyles::paragraphHoverColorOverrides(*editor_->document());
        colors.remove(id);
        NoteStyles::setParagraphHoverColorOverrides(*editor_->document(), colors);
        updateTitle();
        refreshParagraphHoverPalette();
    });
    connect(editor_, &PagedEditor::paragraphHoverChanged, this, [this](int id, const QColor& color) {
        paragraphHoverPalette_->setCurrentStyle(id);
        if (id < 0) {
            paragraphHoverStyleIndicator_->hide();
            paragraphHoverColorIndicator_->hide();
            return;
        }
        paragraphHoverStyleIndicator_->setText(tr("段落样式　%1").arg(paragraphStyleNames_.value(id, tr("正文"))));
        paragraphHoverColorIndicator_->setStyleSheet(QStringLiteral("background: %1; border: 1px solid #bdcec3; border-radius: 3px;")
            .arg(color.name(QColor::HexRgb)));
        paragraphHoverStyleIndicator_->show();
        paragraphHoverColorIndicator_->show();
    });
    connect(editor_->verticalScrollBar(), &QScrollBar::valueChanged, this, &NotesWindow::updatePagePosition);
    connect(editor_, &QTextEdit::textChanged, this, &NotesWindow::updatePagePosition, Qt::QueuedConnection);
    connect(editor_->document()->documentLayout(), &QAbstractTextDocumentLayout::pageCountChanged,
            this, &NotesWindow::updatePagePosition, Qt::QueuedConnection);

    setStyleSheet(QStringLiteral(R"css(
        QWidget { color: #253431; }
        QWidget#header { background: #f8faf8; border-bottom: 1px solid #e3e9e4; }
        QWidget#editModes { background: #eef3ef; border: 1px solid #dbe4de; border-radius: 7px; }
        QMenuBar#noteMenus { background: transparent; font-size: 13px; spacing: 4px; }
        QMenuBar#noteMenus::item {
            background: transparent; border-radius: 6px; padding: 6px 10px;
        }
        QMenuBar#noteMenus::item:selected { background: #eaf1ec; }
        QMenuBar#noteMenus::item:pressed { background: #dce9e0; }
        QMenu {
            background: #fffefa; color: #253431; border: 1px solid #dbe4de;
            padding: 4px; font-size: 13px;
        }
        QMenu::item { border-radius: 4px; padding: 7px 16px 7px 12px; }
        QMenu::item:selected { background: #eaf1ec; }
        QMenu::item:disabled { color: #77847e; }
        QMenu::separator { height: 1px; background: #e3e9e4; margin: 4px 7px; }
        QWidget#editModes QPushButton, QPushButton#insertTab, QPushButton#layoutTab, QPushButton#pageTab, QPushButton#stylesTab, QPushButton#reviewTab,
        QPushButton#createStyle, QPushButton#modifyStyle, QPushButton#clearStyle, QFrame#styleCategories QPushButton {
            background: transparent; border: 1px solid transparent;
            border-radius: 6px; padding: 5px 10px; font-size: 13px;
        }
        QWidget#editModes QPushButton:enabled:hover, QPushButton#insertTab:enabled:hover, QPushButton#layoutTab:enabled:hover, QPushButton#pageTab:enabled:hover,
        QPushButton#stylesTab:enabled:hover, QPushButton#reviewTab:hover,
        QPushButton#createStyle:hover, QPushButton#modifyStyle:hover, QPushButton#clearStyle:hover, QFrame#styleCategories QPushButton:hover {
            background: #eaf1ec;
        }
        QWidget#editModes QPushButton:checked, QPushButton#insertTab:checked, QPushButton#layoutTab:checked, QPushButton#pageTab:checked,
        QPushButton#stylesTab:checked, QPushButton#reviewTab:checked, QFrame#styleCategories QPushButton:checked {
            background: #deece4; color: #244b3f;
        }
        QFrame#styleCategories { background: #eef3ef; border: 1px solid #dbe4de; border-radius: 6px; }
        QPushButton#createStyle:disabled, QPushButton#modifyStyle:disabled, QPushButton#clearStyle:disabled { color: #77847e; }
        QWidget#editModes QPushButton:disabled, QPushButton#insertTab:disabled, QPushButton#layoutTab:disabled, QPushButton#pageTab:disabled,
        QPushButton#stylesTab:disabled { color: #77847e; }
        QWidget#editModes QPushButton:focus, QPushButton#insertTab:focus, QPushButton#layoutTab:focus, QPushButton#pageTab:focus,
        QPushButton#stylesTab:focus, QPushButton#reviewTab:focus, QPushButton#createStyle:focus, QPushButton#clearStyle:focus {
            border-color: #528475;
        }
        QWidget#layoutTools { background: #f8faf8; border-bottom: 1px solid #e3e9e4; }
        QWidget#pageHeaderFooter { background: #f8faf8; border-bottom: 1px solid #e3e9e4; }
        QLabel#pagePanelTitle { font-weight: 600; color: #253431; }
        QLabel#pagePanelLabel { color: #34443d; font-size: 12px; }
        QLabel#pagePanelHint { color: #6e7d74; font-size: 12px; }
        QLabel#footerLinkBadge {
            background: #eef3ef; color: #506962; border: 1px solid #c9d7cf;
            border-radius: 9px; padding: 2px 8px; font-size: 12px;
        }
        QLabel#footerLinkBadge[linked="true"] {
            background: #deece4; color: #244b3f; border-color: #8fb2a4; font-weight: 600;
        }
        QLabel#pagePanelZoneLabel { color: #34443d; font-size: 12px; font-weight: 600; }
        QToolButton#pageHelpButton, QToolButton#footerPresetButton {
            background: #fffefa; color: #285c4e; border: 1px solid #b8c9c0;
            border-radius: 9px; padding: 2px 9px; font-size: 12px;
        }
        QToolButton#footerPresetButton { border-radius: 5px; padding: 6px 10px; color: #253431; }
        QToolButton#pageHelpButton:hover, QToolButton#footerPresetButton:hover { background: #eaf1ec; }
        QToolButton#pageHelpButton::menu-indicator, QToolButton#footerPresetButton::menu-indicator { image: none; width: 0; }
        QMenu#footerHelpMenu, QMenu#footerPresetMenu { background: #fffefa; border: 1px solid #b8c9c0; padding: 2px; }
        QLabel#footerHelpLabel { background: #fffefa; color: #253431; }
        QPushButton#footerAlignLeft, QPushButton#footerAlignCenter, QPushButton#footerAlignRight {
            background: #fffefa; color: #253431; border: 1px solid #dbe4de;
            border-radius: 5px; padding: 4px 0; font-size: 12px;
        }
        QPushButton#footerAlignLeft:hover, QPushButton#footerAlignCenter:hover, QPushButton#footerAlignRight:hover {
            background: #eaf1ec;
        }
        QPushButton#footerAlignLeft:checked, QPushButton#footerAlignCenter:checked, QPushButton#footerAlignRight:checked {
            background: #deece4; border-color: #528475; color: #244b3f; font-weight: 600;
        }
        QPushButton#footerAlignLeft:focus, QPushButton#footerAlignCenter:focus, QPushButton#footerAlignRight:focus {
            border-color: #528475;
        }
        QTextEdit#footerExpressionEdit {
            background: #fffefa; color: #253431; border: 1px solid #c9d7cf; border-radius: 5px;
            padding: 8px 7px; font-family: "Cascadia Mono", "Consolas", "Microsoft YaHei UI";
            font-size: 13px; selection-background-color: #d8eae0; selection-color: #17352b;
        }
        QTextEdit#footerExpressionEdit[invalid="true"] { border-color: #c0564b; background: #fff7f5; }
        QLabel#footerStatus { color: #6e7d74; font-size: 12px; }
        QLabel#footerStatus[state="ok"] { color: #2e6b59; }
        QLabel#footerStatus[state="error"] { color: #b03d32; font-weight: 600; }
        QLabel#footerWordStatus {
            color: #2e6b59; font-size: 12px; border: 1px solid #c9d7cf; border-radius: 9px;
            padding: 1px 8px; background: #f1f7f3;
        }
        QLabel#footerWordStatus[state="warning"] {
            color: #8a5a18; background: #fff6e7; border-color: #e2c08e; font-weight: 600;
        }
        QLabel#footerWordStatus[state="error"] { color: #b03d32; background: #fff2ef; border-color: #e0b0aa; }
        QLabel#footerSummary { color: #506962; font-size: 12px; }
        QLabel#pageToolbarGroupLabel { color: #506962; font-size: 12px; }
        QFrame#pageToolbarDivider { background: #dbe4de; }
        QLabel#pageHeaderPlaceholder {
            background: #eef3ef; color: #6e7d74; border: 1px solid #dbe4de;
            border-radius: 6px; padding: 4px 12px; font-size: 13px;
        }
        QPushButton#footerSettingsButton, QPushButton#headerSettingsButton {
            background: #fffefa; color: #253431; border: 1px solid #b8cbc0;
            border-radius: 6px; padding: 4px 12px; font-size: 13px;
        }
        QPushButton#footerSettingsButton:hover, QPushButton#headerSettingsButton:hover { background: #eaf1ec; }
        QPushButton#footerSettingsButton:focus, QPushButton#headerSettingsButton:focus { border-color: #528475; }
        QDialog#footerSettingsDialog QComboBox, QDialog#footerSettingsDialog QSpinBox {
            background: #fffefa; color: #253431; border: 1px solid #c9d7cf;
            border-radius: 4px; padding: 3px 5px; font-size: 12px;
        }
        QDialog#footerSettingsDialog QSpinBox { padding-right: 22px; }
        QDialog#footerSettingsDialog QSpinBox::up-button, QDialog#footerSettingsDialog QSpinBox::down-button {
            subcontrol-origin: border;
            width: 20px;
            background: #f1f6f2;
            border-left: 1px solid #c9d7cf;
        }
        QDialog#footerSettingsDialog QSpinBox::up-button {
            subcontrol-position: top right;
            border-top-right-radius: 4px;
        }
        QDialog#footerSettingsDialog QSpinBox::down-button {
            subcontrol-position: bottom right;
            border-top: 1px solid #dbe4de;
            border-bottom-right-radius: 4px;
        }
        QDialog#footerSettingsDialog QSpinBox::up-button:hover,
        QDialog#footerSettingsDialog QSpinBox::down-button:hover { background: #e2eee7; }
        QDialog#footerSettingsDialog QSpinBox::up-arrow {
            image: url(:/styles/arrow-up.png);
            width: 8px; height: 8px;
        }
        QDialog#footerSettingsDialog QSpinBox::down-arrow {
            image: url(:/styles/arrow-down.png);
            width: 8px; height: 8px;
        }
        QDialog#footerSettingsDialog QComboBox::drop-down {
            subcontrol-origin: padding;
            subcontrol-position: top right;
            width: 20px;
            border-left: 1px solid #c9d7cf;
            background: #f1f6f2;
            border-top-right-radius: 4px;
            border-bottom-right-radius: 4px;
        }
        QDialog#footerSettingsDialog QComboBox::down-arrow {
            image: url(:/styles/arrow-down.png);
            width: 8px; height: 8px;
        }
        QDialog#footerSettingsDialog QPushButton#footerSettingsOk {
            background: #285c4e; color: #ffffff; border: 1px solid #285c4e;
            border-radius: 5px; padding: 5px 16px; font-size: 12px;
        }
        QDialog#footerSettingsDialog QPushButton#footerSettingsOk:hover { background: #336c5d; }
        QDialog#footerSettingsDialog QPushButton#footerSettingsOk:disabled { background: #c9d7cf; border-color: #c9d7cf; color: #ffffff; }
        QDialog#footerSettingsDialog QPushButton#footerSettingsCancel {
            background: #fffefa; color: #253431; border: 1px solid #c9d7cf;
            border-radius: 5px; padding: 5px 16px; font-size: 12px;
        }
        QDialog#footerSettingsDialog QPushButton#footerSettingsCancel:hover { background: #eaf1ec; }
        QComboBox#footerPresetCombo { min-height: 24px; }
        QPushButton#footerPresetButton {
            background: #fffefa; color: #253431; border: 1px solid #c9d7cf;
            border-radius: 4px; padding: 4px 10px; font-size: 12px; text-align: left;
        }
        QPushButton#footerPresetButton:hover { background: #eaf1ec; border-color: #9fb9aa; }
        QPushButton#footerPresetButton:focus { border-color: #528475; }
        QPushButton#footerPresetSave, QPushButton#footerPresetDelete {
            background: #fffefa; color: #253431; border: 1px solid #dbe4de;
            border-radius: 5px; padding: 4px 9px; font-size: 12px;
        }
        QPushButton#footerPresetSave:hover, QPushButton#footerPresetDelete:hover { background: #eaf1ec; }
        QPushButton#footerPresetDelete:disabled { color: #84918a; }
        QToolButton#footerHelpToggle {
            background: #fffefa; color: #285c4e; border: 1px solid #b8c9c0;
            border-radius: 9px; padding: 2px 9px; font-size: 12px;
        }
        QToolButton#footerHelpToggle:hover, QToolButton#footerHelpToggle:checked { background: #eaf1ec; }
        QDialog#pageScriptGuideDialog { background: #f8faf8; }
        QLabel#guideSidebarTitle { color: #253431; font-size: 16px; font-weight: 600; }
        QLabel#guideSidebarSubtitle { color: #6e7d74; font-size: 12px; }
        QListWidget#guideNav {
            background: #f1f6f2; color: #34443d; border: 1px solid #dbe4de;
            border-radius: 8px; padding: 5px; font-size: 13px; outline: 0;
        }
        QListWidget#guideNav::item { border-radius: 5px; padding: 7px 10px; }
        QListWidget#guideNav::item:hover { background: #e7f0ea; }
        QListWidget#guideNav::item:selected { background: #dcebe2; color: #1d5b4d; font-weight: 600; }
        QTextBrowser#guideDocument {
            background: #fffefa; color: #253431; border: 1px solid #dbe4de;
            border-radius: 8px; padding: 8px 14px; font-size: 13px;
            selection-background-color: #d8eae0; selection-color: #17352b;
        }
        QPushButton#guideCloseButton {
            background: #2d6454; color: #ffffff; border: 1px solid #2d6454;
            border-radius: 6px; padding: 5px 18px; font-size: 13px;
        }
        QPushButton#guideCloseButton:hover { background: #336c5d; }
        QFrame#expressionCompletionPopup {
            background: #fffefa; border: 1px solid #b8c9c0; border-radius: 6px;
        }
        QLabel#expressionCompletionHint {
            background: #f1f6f2; color: #506962; border: none; font-size: 12px;
        }
        QListWidget#expressionCompletionList {
            background: #fffefa; color: #253431; border: none; font-size: 13px;
            outline: 0; padding: 0px;
        }
        QListWidget#expressionCompletionList::item { border: none; padding: 0px; }
        QWidget#pageHeaderFooter QComboBox, QWidget#pageHeaderFooter QSpinBox,
        QDialog#footerSettingsDialog QComboBox, QDialog#footerSettingsDialog QSpinBox {
            background: #fffefa; color: #253431; border: 1px solid #c9d7cf;
            border-radius: 4px; padding: 3px 5px; font-size: 12px;
        }
        QWidget#pageHeaderFooter QComboBox:disabled, QWidget#pageHeaderFooter QSpinBox:disabled,
        QDialog#footerSettingsDialog QComboBox:disabled, QDialog#footerSettingsDialog QSpinBox:disabled { color: #8b9890; }
        QTextEdit#pageContentEdit {
            background: #fffefa; color: #253431; border: 1px solid #c9d7cf; border-radius: 5px;
            padding: 4px 6px; font-size: 13px;
            selection-background-color: #d8eae0; selection-color: #17352b;
        }
        QTextEdit#pageContentEdit[linked="true"] { background: #eef3ef; color: #506962; }
        QPushButton#pageFooterAlign, QPushButton#pageInsertField, QPushButton#pageFooterLinkAction {
            background: #fffefa; color: #253431; border: 1px solid #dbe4de;
            border-radius: 5px; padding: 4px 8px; font-size: 12px;
        }
        QPushButton#pageFooterAlign:hover, QPushButton#pageInsertField:hover,
        QPushButton#pageFooterLinkAction:hover { background: #eaf1ec; }
        QPushButton#pageFooterAlign:checked { background: #deece4; border-color: #528475; color: #244b3f; }
        QPushButton#pageFooterAlign:disabled, QPushButton#pageInsertField:disabled,
        QPushButton#pageFooterLinkAction:disabled { color: #84918a; }
        QPushButton#pageFooterAlign:focus, QPushButton#pageInsertField:focus,
        QPushButton#pageFooterLinkAction:focus { border-color: #528475; }
        QPushButton#layoutBreaks, QWidget#insertTools QPushButton {
            background: #fffefa; border: 1px solid #dbe4de;
            border-radius: 6px; padding: 6px 24px 6px 10px; font-size: 13px;
        }
        QPushButton#layoutBreaks:hover, QWidget#insertTools QPushButton:enabled:hover { background: #eaf1ec; }
        QPushButton#layoutBreaks:focus, QWidget#insertTools QPushButton:focus { border-color: #528475; }
        QWidget#insertTools QPushButton:disabled { color: #77847e; }
        QPushButton#layoutBreaks::menu-indicator {
            subcontrol-origin: padding; subcontrol-position: right center; right: 7px;
        }
        QWidget#styleGallery { background: #f8faf8; border-bottom: 1px solid #e3e9e4; }
        QFrame#styleStrip { background: #ffffff; border: 1px solid #dbe4de; border-radius: 6px; }
        QFrame#allStyles { background: #fffefa; border: 1px solid #b8c9c0; border-radius: 6px; }
        QWidget#styleGridContent { background: #f4f7f4; }
        QToolButton#moreStyles {
            background: #f8faf8; border: 0; border-left: 1px solid #dbe4de;
            border-top-right-radius: 5px; border-bottom-right-radius: 5px;
        }
        QToolButton#moreStyles:hover, QToolButton#moreStyles:pressed { background: #eaf1ec; }
        QToolButton#moreStyles:focus { border: 1px solid #528475; }
        QPushButton#styleCard { background: #ffffff; border: 1px solid #dbe4de; border-radius: 6px; }
        QFrame#styleStrip QPushButton#styleCard { border-color: transparent; }
        QPushButton#styleCard:hover { background: #f0f6f2; border-color: #819d8e; }
        QPushButton#styleCard:checked { background: #e5f1e9; border-color: #528475; }
        QPushButton#styleCard:focus { border: 2px solid #528475; }
        QFrame#styleStrip QPushButton#styleCard:focus { border-color: #528475; }
        QLabel#styleName { color: #506962; font-size: 12px; }
        QWidget#reviewTools { background: #f8faf8; border-bottom: 1px solid #e3e9e4; }
        QFrame#paragraphHoverControl { background: #ffffff; border: 1px solid #b8cbc0; border-radius: 5px; }
        QCheckBox#paragraphHoverEnabled { border: 0; padding: 2px 1px; font-size: 13px; }
        QToolButton#paragraphHoverOptions { background: transparent; border: 0; border-left: 1px solid #d8e2db; border-radius: 0 4px 4px 0; }
        QToolButton#paragraphHoverOptions:hover { background: #eaf1ec; }
        QToolButton#paragraphHoverOptions:checked { background: #e2eee7; }
        QFrame#paragraphHoverPalette { background: #fffefa; border: 1px solid #b8c9c0; border-radius: 8px; }
        QLabel#toolPaneTitle { font-size: 16px; font-weight: 600; }
        QLabel#paragraphHoverPaletteSection { color: #34443d; font-weight: 600; }
        QToolButton#toolPaneDragHandle { background: transparent; border: 1px solid transparent; border-radius: 6px; }
        QToolButton#toolPaneDragHandle:hover { background: #eaf1ec; border-color: #d7e4dc; }
        QLabel#paragraphHoverPaletteHint, QLabel#paragraphHoverPaletteFooter { color: #6e7d74; font-size: 12px; }
        QToolButton#paragraphHoverDockHelp { color: #587366; background: transparent; border: 1px solid #91a69a; border-radius: 10px; min-width: 20px; max-width: 20px; min-height: 20px; max-height: 20px; }
        QWidget#footer QLabel#paragraphHoverStatusStyle { color: #315f4e; font-size: 12px; }
        QLabel#reviewGroupLabel, QLabel#reviewPageIndicator { color: #506962; font-size: 12px; }
        QLabel#reviewGroupLabel:disabled { color: #77847e; }
        QFrame#reviewDivider { background: #dbe4de; }
        QWidget#reviewTools QPushButton, QPushButton#reviewRetry,
        QPushButton#reviewPreviousPage, QPushButton#reviewNextPage {
            background: transparent; border: 1px solid transparent;
            border-radius: 6px; padding: 5px 10px; font-size: 13px;
        }
        QWidget#reviewTools QPushButton:hover, QPushButton#reviewRetry:hover { background: #eaf1ec; }
        QWidget#reviewTools QPushButton { padding: 5px 7px; }
        QWidget#reviewTools QCheckBox { spacing: 3px; font-size: 13px; }
        QCheckBox#reviewScrollSync:disabled { color: #77847e; }
        QPushButton#reviewPreviousPage:hover, QPushButton#reviewNextPage:hover { background: #e3ede7; }
        QPushButton#reviewPreviousPage:disabled, QPushButton#reviewNextPage:disabled { color: #77847e; }
        QSpinBox#reviewPageNumber {
            background: #fffefa; color: #253431; border: 1px solid #c9d7cf;
            border-radius: 4px; padding: 3px 5px; min-width: 54px;
        }
        QWidget#reviewTools QPushButton:checked { background: #deece4; color: #244b3f; }
        QWidget#reviewTools QPushButton:disabled { color: #84918a; background: transparent; }
        QWidget#reviewTools QPushButton:focus, QPushButton#reviewRetry:focus { border-color: #528475; }
        QWidget#reviewPane { background: #f4f7f4; }
        QPdfView#reviewPdf { background: #eaf0ec; }
        QLabel#reviewPdfStatus { color: #506962; font-size: 12px; }
        QWidget#reviewWorkspace { background: #e3e9e4; }
        QFrame#toolPaneSnapLeft, QFrame#toolPaneSnapRight {
            background: rgba(82, 132, 117, 12%);
            border: 2px dashed #6c9b8b;
            border-radius: 8px;
        }
        QFrame#toolPaneSnapLeft[active="true"], QFrame#toolPaneSnapRight[active="true"] {
            background: rgba(82, 132, 117, 24%);
            border-color: #3f7c69;
        }
        QLabel#toolPaneSnapLabel {
            background: #fffefa; color: #285c4e; border: 1px solid #b8c9c0;
            border-radius: 11px; padding: 4px 10px; font-size: 12px; font-weight: 600;
        }
        QLabel#toolPaneCloseLabel {
            background: rgba(192, 57, 43, 92%); color: #ffffff;
            border-radius: 9px; padding: 2px 8px; font-size: 10px; font-weight: 600;
        }
        QLabel#toolPaneCloseDisc {
            background: #d64541; border: 2px solid rgba(255, 255, 255, 82%);
            border-radius: 27px; color: #ffffff; font-size: 26px;
        }
        QFrame#leftModuleDock, QFrame#rightModuleDock {
            background: #f3f7f4; border: 1px solid #e1ebe5; border-radius: 8px;
        }
        QScrollArea#leftModuleScroll, QScrollArea#rightModuleScroll,
        QScrollArea#leftModuleScroll > QWidget > QWidget,
        QScrollArea#rightModuleScroll > QWidget > QWidget { background: transparent; }
        QToolButton#leftModuleHandle, QToolButton#rightModuleHandle {
            background: #f3f7f4; color: #587366; border: 1px solid #cfe0d6;
            border-radius: 6px; font-size: 15px; font-weight: 600; padding: 0px;
        }
        QToolButton#leftModuleHandle:hover, QToolButton#rightModuleHandle:hover {
            background: #e7f0ea; color: #285c4e; border-color: #b8c9c0;
        }
        QFrame#leftDockResizeHandle, QFrame#rightDockResizeHandle { background: transparent; border: none; }
        QFrame#leftDockResizeHandle:hover, QFrame#rightDockResizeHandle:hover {
            background: rgba(82, 132, 117, 30%); border-radius: 3px;
        }
        QFrame#toolPaneDropIndicator { background: #528475; border: none; border-radius: 1px; }
        QPlainTextEdit#latexEditor {
            selection-background-color: #d8eae0; selection-color: #17352b;
        }
        QScrollBar:vertical { background: #fffefa; width: 11px; margin: 0 2px; }
        QScrollBar::handle:vertical { background: #cbd8d0; border-radius: 3px; min-height: 24px; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
        QPlainTextEdit#latexEditor QScrollBar:horizontal,
        QGraphicsView#writingArea QScrollBar:horizontal, QPdfView#reviewPdf QScrollBar:horizontal {
            background: #f4f7f4; height: 10px;
        }
        QPlainTextEdit#latexEditor QScrollBar::handle:horizontal,
        QGraphicsView#writingArea QScrollBar::handle:horizontal, QPdfView#reviewPdf QScrollBar::handle:horizontal {
            background: #cbd8d0; border-radius: 3px; min-width: 24px;
        }
        QPlainTextEdit#latexEditor QScrollBar::add-line:horizontal, QPlainTextEdit#latexEditor QScrollBar::sub-line:horizontal,
        QGraphicsView#writingArea QScrollBar::add-line:horizontal, QGraphicsView#writingArea QScrollBar::sub-line:horizontal,
        QPdfView#reviewPdf QScrollBar::add-line:horizontal, QPdfView#reviewPdf QScrollBar::sub-line:horizontal { width: 0; }
        QPlainTextEdit#latexEditor QScrollBar::add-page:horizontal, QPlainTextEdit#latexEditor QScrollBar::sub-page:horizontal,
        QGraphicsView#writingArea QScrollBar::add-page:horizontal, QGraphicsView#writingArea QScrollBar::sub-page:horizontal,
        QPdfView#reviewPdf QScrollBar::add-page:horizontal, QPdfView#reviewPdf QScrollBar::sub-page:horizontal { background: transparent; }
        QDialog { background: #f8faf8; }
        QDialog QPlainTextEdit, QDialog QComboBox, QDialog QSpinBox, QDialog QPushButton {
            background: #fffefa; color: #253431;
        }
        QWidget#footer { background: #f8faf8; border-top: 1px solid #e3e9e4; }
        QWidget#footer QLabel { color: #506962; font-size: 12px; }
        QMessageBox { background: #f8faf8; }
        QMessageBox QLabel { background: transparent; color: #253431; font-size: 14px; }
        QMessageBox QPushButton {
            background: #ffffff; color: #253431; border: 1px solid #c9d7cf;
            border-radius: 6px; padding: 5px 12px; min-width: 60px; min-height: 22px;
            font-size: 13px;
        }
        QMessageBox QPushButton:hover { background: #eaf1ec; }
        QMessageBox QPushButton:focus { border-color: #528475; }
        QMessageBox QPushButton:default {
            background: #285c4e; color: #ffffff; border-color: #285c4e;
        }
        QMessageBox QPushButton:default:hover { background: #336c5d; }
        QMessageBox QPushButton:default:focus { border-color: #528475; }
    )css"));

    createToolPaneOverlays();
    NoteStyles::loadJournal(*editor_->document());
    finishLoad({}, tr("未命名笔记"));
    editor_->setParagraphHoverEnabled(paragraphHoverEnabled_->isChecked());
    updateWorkspace();
}

NotesWindow::~NotesWindow()
{
    qApp->removeEventFilter(this);
}

void NotesWindow::createNote()
{
    if (confirmClose()) {
        wordNote_.reset();
        resources_.clear();
        entry_ = QStringLiteral("main.tex");
        NoteStyles::loadJournal(*editor_->document());
        finishLoad({}, tr("未命名笔记"));
    }
}

void NotesWindow::openNote()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("打开笔记"), path_,
        tr("可编辑文档 (*.medley *.docx *.tex *.txt *.zip);;MedleyStew 文档 (*.medley);;Word 文档 (*.docx);;LaTeX 项目 (*.zip);;LaTeX 笔记 (*.tex);;文本笔记 (*.txt)"));
    if (path.isEmpty() || !confirmClose()) {
        return;
    }

    const QFileInfo info(path);
    const auto extension = info.suffix().toLower();
    if (extension == QStringLiteral("zip")) {
        importLatexProject(path);
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, tr("无法打开笔记"), file.errorString());
        return;
    }
    const bool packaged = extension == QStringLiteral("medley");
    const QByteArray bytes = packaged ? file.read(MedleyFile::MaxArchiveSize + 1) : file.readAll();
    if (file.error() != QFileDevice::NoError) {
        QMessageBox::warning(this, tr("无法打开笔记"), file.errorString());
        return;
    }
    if (extension == QStringLiteral("docx")) {
        QString error;
        auto word = WordNote::open(bytes, *editor_->document(), error);
        if (!word) {
            QMessageBox::warning(this, tr("无法打开 Word 文档"), error);
            return;
        }
        wordNote_ = std::move(word);
        resources_ = wordNote_->imageResources();
        entry_ = QStringLiteral("main.tex");
        finishLoad(path, info.completeBaseName());
        if (wordNote_->hasUnmappedContent()) {
            QMessageBox::information(this, tr("已打开 Word 原稿"),
                tr("有些样式、页脚或对象目前只能保留在 Word 原稿中，编辑区只显示可识别的正文。"));
        }
        return;
    }
    if (packaged) {
        QString error;
        auto note = MedleyFile::open(bytes, error);
        if (!note) {
            QMessageBox::warning(this, tr("无法打开笔记"), error);
            return;
        }
        loadLatexDocument(std::move(*note), path, info.completeBaseName(), true);
        return;
    }
    QStringDecoder decoder(QStringDecoder::Utf8, QStringConverter::Flag::Stateless);
    const QString text = decoder.decode(bytes);
    if (decoder.hasError()) {
        QMessageBox::warning(this, tr("无法打开笔记"), tr("请选择 UTF-8 编码的文本文件。"));
        return;
    }
    if (extension == QStringLiteral("tex")) {
        loadLatexDocument(MedleyFile{text, {}}, path, info.completeBaseName(), false);
        return;
    }
    wordNote_.reset();
    resources_.clear();
    entry_ = QStringLiteral("main.tex");
    NoteStyles::loadJournal(*editor_->document(), text);
    finishLoad(path, info.completeBaseName());
}

void NotesWindow::openLatexFolder()
{
    const auto folder = QFileDialog::getExistingDirectory(this, tr("打开 LaTeX 文件夹"), QFileInfo(path_).absolutePath());
    if (!folder.isEmpty() && confirmClose()) {
        importLatexProject(folder);
    }
}

void NotesWindow::importLatexProject(const QString& path)
{
    QString error;
    auto files = LatexProject::read(path, error);
    const auto entries = files ? LatexProject::entryPoints(*files) : QStringList{};
    if (entries.isEmpty()) {
        QMessageBox::warning(this, tr("无法打开 LaTeX 项目"), files ? tr("项目中没有 .tex 文件。") : error);
        return;
    }
    auto entry = entries.first();
    if (entries.size() > 1) {
        bool accepted = false;
        entry = QInputDialog::getItem(this, tr("选择 LaTeX 入口"), tr("入口文件"), entries, 0, false, &accepted);
        if (!accepted) {
            return;
        }
    }
    auto note = MedleyFile::fromProject(std::move(*files), entry, error);
    if (!note) {
        QMessageBox::warning(this, tr("无法打开 LaTeX 项目"), error);
        return;
    }
    const QFileInfo origin(path);
    loadLatexDocument(std::move(*note), {}, origin.isDir() ? origin.fileName() : origin.completeBaseName(), true);
}

void NotesWindow::loadLatexDocument(MedleyFile note, const QString& path, const QString& name, bool preserveSource)
{
    std::unique_ptr<WordNote> original;
    if (note.wordOrigin) {
        QTextDocument scratch;
        QString error;
        original = WordNote::open(note.wordOrigin->document, scratch, error);
        if (!original) {
            QMessageBox::warning(this, tr("无法读取附带的 Word 原稿"), error);
            return;
        }
    }
    wordNote_ = std::move(original);
    resources_ = std::move(note.resources);
    entry_ = std::move(note.entry);
    QString upgradedSource;
    if (!NoteStyles::fromLatex(*editor_->document(), note.source, false, &upgradedSource, resources_)) {
        NoteStyles::loadPlainText(*editor_->document(), {});
        ImageStyles::restore(*editor_->document(), note.imageStyles);
        finishLoad(path, name, &note.source);
        return;
    }
    ImageStyles::restore(*editor_->document(), note.imageStyles);
    if (wordNote_) {
        if (!note.source.contains(QStringLiteral("% MedleyStew page setup "))
            && PageHeaderFooter::section(*editor_->document(), 0) == PageHeaderFooter::defaultSection()) {
            PageHeaderFooter::setSection(*editor_->document(), 0, PageHeaderFooter::blankSection());
        }
        wordNote_->restoreParagraphLinks(*editor_->document(), note.wordOrigin->paragraphLinks);
    }
    const auto generated = NoteStyles::toLatex(*editor_->document());
    const bool canShowPage = preserveSource ? generated == note.source : generated.trimmed() == upgradedSource.trimmed();
    finishLoad(path, name, canShowPage ? nullptr : &note.source);
}

bool NotesWindow::saveNote(bool choosePath)
{
    QString path = path_;
    auto extension = QFileInfo(path).suffix().toLower();
    const bool hasResources = !resources_.isEmpty() || entry_ != QStringLiteral("main.tex");
    const bool hasPictureStyles = !ImageStyles::snapshot(*editor_->document()).isEmpty();
    const bool hasParagraphHoverColors = !NoteStyles::paragraphHoverColorOverrides(*editor_->document()).isEmpty();
    const bool canSaveWord = wordNote_ && !hasPictureStyles && !hasParagraphHoverColors
        && !NoteStyles::hasCustomStyleOrder(*editor_->document())
        && !NoteStyles::hasTables(*editor_->document())
        && wordNote_->canPreservePageSetup(*editor_->document())
        && entry_ == QStringLiteral("main.tex");
    const bool canSaveInPlace = extension == QStringLiteral("medley")
        || (!hasResources && !hasPictureStyles && extension == QStringLiteral("tex"))
        || (canSaveWord && extension == QStringLiteral("docx"));
    if (choosePath || !canSaveInPlace) {
        const QString folder = path_.isEmpty() ? QString{} : QFileInfo(path_).absolutePath();
        const QString medleyFilter = tr("MedleyStew 文档 (*.medley)");
        const QString latexFilter = tr("LaTeX 笔记 (*.tex)");
        const QString wordFilter = tr("Word 原稿 (*.docx)");
        QStringList filters{medleyFilter};
        if (!hasResources && !hasPictureStyles) {
            filters.append(latexFilter);
        }
        if (canSaveWord) {
            if (extension == QStringLiteral("docx")) {
                filters.prepend(wordFilter);
            } else {
                filters.append(wordFilter);
            }
        }
        QFileDialog dialog(this, tr("保存笔记"), folder, filters.join(QStringLiteral(";;")));
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.selectFile(name_);
        if (dialog.exec() != QDialog::Accepted) {
            return false;
        }
        path = dialog.selectedFiles().first();
        if (QFileInfo(path).suffix().isEmpty()) {
            const auto filter = dialog.selectedNameFilter();
            path += filter == wordFilter ? QStringLiteral(".docx")
                  : filter == latexFilter ? QStringLiteral(".tex") : QStringLiteral(".medley");
        }
        extension = QFileInfo(path).suffix().toLower();
    }

    const bool saveWord = canSaveWord && extension == QStringLiteral("docx");
    const bool saveMedley = extension == QStringLiteral("medley");
    if (!saveMedley && !saveWord && (hasResources || hasPictureStyles || extension != QStringLiteral("tex"))) {
        QMessageBox::warning(this, tr("无法保存笔记"), hasResources || hasPictureStyles ? tr("含有资源或图片样式的文档请保存为 .medley。")
            : tr("请选择与保存格式对应的文件扩展名。"));
        return false;
    }
    QString error;
    if (!saveMedley && !saveWord && wordNote_ && wordNote_->hasUnmappedContent()) {
        QMessageBox::warning(this, tr("无法转换原稿"), tr("该原稿含有尚未映射的内容。请保存为 .medley 或 DOCX。"));
        return false;
    }
    if (saveWord && !applySourceToPage()) {
        return false;
    }
    if (saveMedley) {
        const bool onPage = applySourceToPage(false);
        MedleyFile note{latexForOutput(), resources_, entry_};
        note.imageStyles = ImageStyles::snapshot(*editor_->document());
        if (wordNote_) {
            auto links = onPage ? wordNote_->paragraphLinks(*editor_->document()) : QList<int>{};
            note.wordOrigin = MedleyWordOrigin{wordNote_->originalBytes(), std::move(links)};
        }
        if (!note.save(path, error)) {
            QMessageBox::warning(this, tr("无法保存笔记"), error);
            return false;
        }
    } else {
        const QByteArray bytes = saveWord ? wordNote_->save(*editor_->document(), error, resources_) : latexForOutput().toUtf8();
        QSaveFile file(path);
        if ((saveWord && bytes.isEmpty()) || !file.open(QIODevice::WriteOnly)
            || file.write(bytes) != bytes.size() || !file.commit()) {
            QMessageBox::warning(this, tr("无法保存笔记"), error.isEmpty() ? file.errorString() : error);
            return false;
        }
    }

    path_ = path;
    if (!saveWord && !saveMedley) {
        wordNote_.reset();
    }
    name_ = QFileInfo(path).completeBaseName();
    editor_->document()->setModified(false);
    sourceEditor_->document()->setModified(false);
    updateTitle();
    reviewPane_->noteSaved();
    return true;
}

void NotesWindow::insertImage()
{
    if (wordNote_ && wordNote_->hasUnmappedContent()) {
        QMessageBox::information(this, tr("暂时无法插入图片"),
            tr("该 Word 原稿含有尚未映射的内容，当前版本需以 DOCX 原格式保留原稿。"));
        return;
    }
    const auto path = QFileDialog::getOpenFileName(this, tr("插入图片"), QFileInfo(path_).absolutePath(),
        tr("图片 (*.png *.jpg *.jpeg)"));
    if (path.isEmpty()) {
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, tr("无法读取图片"), file.errorString());
        return;
    }
    const auto bytes = file.read(MedleyFile::MaxResourceSize + 1);
    if (file.error() != QFileDevice::NoError || bytes.size() > MedleyFile::MaxResourceSize) {
        QMessageBox::warning(this, tr("无法读取图片"), file.error() == QFileDevice::NoError
            ? tr("单张图片最大为 32 MB。") : file.errorString());
        return;
    }
    insertImageBytes(bytes);
}

void NotesWindow::pasteImage(const QMimeData* data)
{
    if (wordNote_ && wordNote_->hasUnmappedContent()) {
        QMessageBox::information(this, tr("暂时无法插入图片"),
            tr("该 Word 原稿含有尚未映射的内容，当前版本需以 DOCX 原格式保留原稿。"));
        return;
    }
    auto bytes = data->data(QStringLiteral("image/png"));
    if (bytes.isEmpty()) {
        bytes = data->data(QStringLiteral("image/jpeg"));
    }
    if (bytes.isEmpty()) {
        const auto image = qvariant_cast<QImage>(data->imageData());
        QBuffer output(&bytes);
        if (image.isNull() || qint64(image.width()) * image.height() > 40'000'000
            || !output.open(QIODevice::WriteOnly) || !image.save(&output, "PNG")) {
            QMessageBox::warning(this, tr("无法粘贴图片"), tr("无法读取剪贴板上的图片，最多支持 4000 万像素。"));
            return;
        }
    }
    insertImageBytes(bytes, data);
}

void NotesWindow::insertImageBytes(const QByteArray& bytes, const QMimeData* clipboard)
{
    if (bytes.size() > MedleyFile::MaxResourceSize) {
        QMessageBox::warning(this, tr("无法读取图片"), tr("单张图片最大为 32 MB。"));
        return;
    }
    QByteArray extension;
    const auto preview = DocumentImage::decode(bytes, &extension);
    if (preview.isNull()) {
        QMessageBox::warning(this, tr("无法读取图片"), tr("请选择有效的 PNG 或 JPEG 图片，最多 4000 万像素。"));
        return;
    }

    const auto copied = clipboard ? ImageClipboard::read(*clipboard) : std::nullopt;
    auto image = copied ? copied->image : DocumentImage{};
    image.path.clear();
    for (auto it = resources_.cbegin(); it != resources_.cend(); ++it) {
        if (it.key().startsWith(u"images/") && it.value() == bytes) {
            image.path = it.key();
            break;
        }
    }
    const bool newResource = image.path.isEmpty();
    auto updated = resources_;
    if (newResource) {
        for (int index = 1; ; ++index) {
            image.path = QStringLiteral("images/figure-%1.%2").arg(index).arg(QString::fromLatin1(extension));
            const auto collision = std::any_of(resources_.keyBegin(), resources_.keyEnd(), [&](const QString& key) {
                return key.compare(image.path, Qt::CaseInsensitive) == 0
                    || key.startsWith(image.path + u'/', Qt::CaseInsensitive);
            });
            if (!collision) {
                break;
            }
        }
        updated.insert(image.path, bytes);
        if (!MedleyFile::canStoreResources(updated, entry_)) {
            QMessageBox::warning(this, tr("无法插入图片"), tr("加入此图片会超出文档资源的大小或数量限制。"));
            return;
        }
    }
    if (newResource) {
        resources_ = std::move(updated);
        reviewPane_->addResource(image.path, bytes);
    }

    auto cursor = editor_->textCursor();
    if (!clipboard) cursor.clearSelection();
    auto* document = editor_->document();
    const int defaultId = ImageStyles::order(*document).value(0, ImageStyles::InlinePreset);
    auto layout = ImageStyles::library(*document).value(defaultId);
    if (copied) {
        layout.layout = image.wrapped ? ImageStyle::Wrap : image.independent ? ImageStyle::Paragraph : ImageStyle::Inline;
        layout.alignment = layout.layout == ImageStyle::Inline ? image.inlineAlignment : image.alignment;
        layout.spacing = image.spacing;
    } else {
        image.extent = DocumentImage::initialExtent(preview, cursor.blockFormat(), layout.layout == ImageStyle::Inline);
    }
    cursor.beginEditBlock();
    const int styleId = !copied ? defaultId : copied->preset ? ImageStyles::importStyle(*document, *copied->preset) : 0;
    const auto inserted = ImageStyles::insert(cursor, image, preview, layout, styleId);
    cursor.endEditBlock();
    editor_->setTextCursor(inserted);
    editor_->setFocus();
    editor_->ensureCursorVisible();
}

void NotesWindow::editImage()
{
    auto cursor = DocumentImage::currentSelection(editor_->textCursor());
    if (cursor.isNull()) return;
    const auto initial = ImageStyles::current(cursor);
    const auto updated = editPictureLayout(this, initial);
    if (!updated || *updated == initial) return;
    if (!ImageStyles::canApply(cursor, *updated)) {
        QMessageBox::information(this, tr("图片设置"), tr("四周型需要普通正文段落，每个段落可放一张环绕图片。"));
        return;
    }
    cursor.beginEditBlock();
    const auto selection = ImageStyles::applyLayout(cursor, *updated);
    cursor.endEditBlock();
    editor_->setTextCursor(selection);
    editor_->setFocus();
}

void NotesWindow::insertTable()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("插入表格"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* rowLayout = new QHBoxLayout;
    auto* rowLabel = new QLabel(tr("行数"), &dialog);
    auto* rows = new QSpinBox(&dialog);
    rows->setRange(1, 100);
    rows->setValue(3);
    auto* columnLabel = new QLabel(tr("列数"), &dialog);
    auto* columns = new QSpinBox(&dialog);
    columns->setRange(1, 50);
    columns->setValue(3);
    rowLayout->addWidget(rowLabel);
    rowLayout->addWidget(rows);
    rowLayout->addSpacing(12);
    rowLayout->addWidget(columnLabel);
    rowLayout->addWidget(columns);
    rowLayout->addStretch();
    layout->addLayout(rowLayout);
    auto* header = new QCheckBox(tr("首行作为表头"), &dialog);
    header->setChecked(true);
    layout->addWidget(header);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("插入"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    auto& document = *editor_->document();
    QTextCursor transaction(&document);
    transaction.beginEditBlock();
    const auto inserted = TableStyles::insert(document, editor_->textCursor(), rows->value(), columns->value(),
        header->isChecked(), TableStyles::defaultStyleId(document));
    transaction.endEditBlock();
    TableEdit::hideLayoutSpacers(document);
    editor_->setTextCursor(inserted);
    editor_->setFocus();
    updateStyleGallery();
}

void NotesWindow::performTableOperation(TableOperation operation)
{
    const auto target = TableEdit::apply(editor_->textCursor(), operation);
    editor_->setTextCursor(target);
    editor_->setFocus();
    updateStyleGallery();
}

void NotesWindow::exportWord(bool preserveOriginal)
{
    if (preserveOriginal && !wordNote_) {
        return;
    }
    if (!preserveOriginal && wordNote_ && wordNote_->hasUnmappedContent()) {
        QMessageBox::warning(this, tr("无法按模板导出"), tr("该原稿含有尚未映射的内容。请保存为原格式 DOCX。"));
        return;
    }
    if (!applySourceToPage()) {
        return;
    }
    const auto suggested = QFileInfo(path_).dir().filePath(name_ + QStringLiteral("-Word.docx"));
    auto path = QFileDialog::getSaveFileName(this, preserveOriginal ? tr("按原稿导出 DOCX") : tr("按模板导出 DOCX"),
        suggested, tr("Word 文档 (*.docx)"));
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().isEmpty()) {
        path += QStringLiteral(".docx");
    }
    if (QFileInfo(path).suffix().compare(QStringLiteral("docx"), Qt::CaseInsensitive) != 0) {
        QMessageBox::warning(this, tr("无法导出 Word 文档"), tr("请选择 .docx 文件扩展名。"));
        return;
    }
    if (!path_.isEmpty() && QFileInfo(path) == QFileInfo(path_)) {
        QMessageBox::warning(this, tr("无法导出 Word 文档"), tr("请选择新文件，以保留已打开的原稿。"));
        return;
    }
    QString error;
    const auto bytes = preserveOriginal ? wordNote_->save(*editor_->document(), error, resources_)
                                        : WordNote::exportWithTemplate(*editor_->document(), error, resources_);
    QSaveFile file(path);
    if (bytes.isEmpty() || !file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        QMessageBox::warning(this, tr("无法导出 Word 文档"), bytes.isEmpty() ? error : file.errorString());
    }
}

void NotesWindow::exportLatexProject(bool asZip)
{
    if (wordNote_ && wordNote_->hasUnmappedContent()) {
        QMessageBox::warning(this, tr("无法导出 LaTeX 项目"), tr("该原稿含有尚未映射的内容。请保存为原格式 DOCX。"));
        return;
    }
    const auto folder = path_.isEmpty() ? QString{} : QFileInfo(path_).absolutePath();
    QFileDialog destination(this, asZip ? tr("导出 LaTeX ZIP") : tr("导出 LaTeX 文件夹"), folder,
        asZip ? tr("ZIP 压缩包 (*.zip)") : QString{});
    destination.setAcceptMode(QFileDialog::AcceptSave);
    destination.selectFile(name_ + QStringLiteral("-LaTeX"));
    if (asZip) {
        destination.setDefaultSuffix(QStringLiteral("zip"));
    }
    if (destination.exec() != QDialog::Accepted) {
        return;
    }
    const auto path = destination.selectedFiles().first();
    if (asZip && QFileInfo(path).suffix().compare(u"zip", Qt::CaseInsensitive) != 0) {
        QMessageBox::warning(this, tr("无法导出 LaTeX 项目"), tr("请使用 .zip 文件扩展名。"));
        return;
    }
    QString error;
    const auto files = MedleyFile{latexForOutput(), resources_, entry_}.projectFiles(error);
    if (!files || !LatexProject::write(path, *files, asZip, error)) {
        QMessageBox::warning(this, tr("无法导出 LaTeX 项目"), error);
    }
}

void NotesWindow::exportPdf()
{
    const auto showError = [this](const QString& details, bool canRetry = false) {
        QDialog dialog(this);
        dialog.setObjectName("pdfExportError");
        dialog.setWindowTitle(tr("无法导出 PDF"));
        auto* layout = new QVBoxLayout(&dialog);
        auto* log = new QPlainTextEdit(&dialog);
        log->setReadOnly(true);
        log->setLineWrapMode(QPlainTextEdit::WidgetWidth);
        log->setPlainText(details);
        const auto errorStart = details.indexOf(QStringLiteral("\nerror:"));
        if (errorStart >= 0) {
            auto cursor = log->textCursor();
            const auto earlierLines = QStringView(details).first(errorStart + 1).count(u'\n');
            cursor.movePosition(QTextCursor::NextBlock, QTextCursor::MoveAnchor, int(earlierLines));
            log->setTextCursor(cursor);
        }
        layout->addWidget(log);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
        buttons->button(QDialogButtonBox::Close)->setText(tr("关闭"));
        auto* copy = buttons->addButton(tr("复制错误信息"), QDialogButtonBox::ActionRole);
        connect(copy, &QPushButton::clicked, &dialog, [log] { QApplication::clipboard()->setText(log->toPlainText()); });
        if (canRetry) {
            auto* retry = buttons->addButton(tr("重试覆盖"), QDialogButtonBox::AcceptRole);
            retry->setObjectName("retryPdfOverwrite");
            connect(retry, &QPushButton::clicked, &dialog, &QDialog::accept);
        }
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        layout->addWidget(buttons);
        dialog.resize(680, 360);
        QTimer::singleShot(0, log, &QPlainTextEdit::ensureCursorVisible);
        return dialog.exec() == QDialog::Accepted;
    };

    QFileDialog destination(this, tr("导出 PDF"), QFileInfo(path_).absolutePath(), tr("PDF 文件 (*.pdf)"));
    destination.setAcceptMode(QFileDialog::AcceptSave);
    destination.setDefaultSuffix(QStringLiteral("pdf"));
    destination.selectFile(name_ + QStringLiteral(".pdf"));
    if (destination.exec() != QDialog::Accepted) {
        return;
    }
    const auto outputPath = destination.selectedFiles().first();
    if (QFileInfo(outputPath).suffix().compare(QStringLiteral("pdf"), Qt::CaseInsensitive) != 0) {
        showError(tr("请使用 .pdf 文件扩展名。"));
        return;
    }

    QByteArray pdf;
    QString error;
    if (sourceMode_ || !NoteStyles::hasImages(*editor_->document())) {
        const auto source = latexForOutput().toUtf8();
        LatexCompiler compiler;
        QProgressDialog progress(tr("正在用 LaTeX 排版…"), tr("取消"), 0, 0, this);
        progress.setWindowTitle(tr("导出 PDF"));
        progress.setMinimumDuration(0);
        connect(&compiler, &LatexCompiler::ready, &progress, [&](const QByteArray& rendered) {
            pdf = rendered;
            progress.accept();
        });
        connect(&compiler, &LatexCompiler::failed, &progress, [&](LatexCompiler::Error, const QString& details) {
            error = details;
            progress.accept();
        });
        QTimer::singleShot(0, &progress, [&] { compiler.compile(source, LatexCompiler::Job::Export, resources_, entry_); });
        if (progress.exec() != QDialog::Accepted) {
            return;
        }
    } else {
        pdf = editor_->renderPdf();
    }
    if (pdf.isEmpty()) {
        showError(error);
        return;
    }
    const auto writePdf = [&]() -> QString {
        QSaveFile output(outputPath);
        if (!output.open(QIODevice::WriteOnly) || output.write(pdf) != pdf.size()) {
            return output.errorString();
        }
        return output.commit() ? QString{} : output.errorString();
    };
    do {
        const auto writeError = writePdf();
        if (writeError.isEmpty()) {
            return;
        }
        const bool heldOpen = isFileHeldOpen(outputPath);
        const auto detail = heldOpen
            ? tr("目标 PDF 正被其他程序占用。关闭打开此 PDF 的窗口后，可直接重试覆盖。")
            : tr("无法写入目标 PDF。");
        if (!showError(detail + QStringLiteral("\n\n") + outputPath + u'\n' + writeError, heldOpen)) {
            return;
        }
    } while (true);
}

bool NotesWindow::confirmClose()
{
    if (!isNoteModified()) {
        return true;
    }
    QMessageBox prompt(QMessageBox::Question, tr("保存更改"), {},
                       QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
    prompt.setTextFormat(Qt::PlainText);
    prompt.setText(tr("要保存「%1」中的更改吗？").arg(name_));
    prompt.button(QMessageBox::Save)->setText(tr("保存"));
    prompt.button(QMessageBox::Discard)->setText(tr("不保存"));
    prompt.button(QMessageBox::Cancel)->setText(tr("取消"));
    prompt.setDefaultButton(QMessageBox::Save);
    prompt.setEscapeButton(QMessageBox::Cancel);
    const int choice = prompt.exec();
    return choice == QMessageBox::Discard || (choice == QMessageBox::Save && saveNote());
}

void NotesWindow::finishLoad(const QString& path, const QString& name, const QString* rawSource)
{
    path_ = path;
    name_ = name;
    editor_->moveCursor(QTextCursor::Start);
    editor_->resetPageLayout();
    pageHeaderFooterPanel_->setDocument(editor_->document());
    editor_->document()->clearUndoRedoStacks();
    editor_->document()->setModified(false);
    sourceBase_.clear();
    sourceEditor_->setPlainText(rawSource ? *rawSource : QString{});
    loadedSource_ = rawSource ? *rawSource : QString{};
    loadedEditorText_ = rawSource ? sourceEditor_->document()->toRawText().replace(QChar::ParagraphSeparator, u'\n') : QString{};
    setEditorMode(rawSource != nullptr);
    restoreDockedModules();
    updateTitle();
    updateCount();
    updateStyleGallery();
    updatePagePosition();
    reviewPane_->reset(resources_, entry_);
    focusEditor();
}

QPushButton* NotesWindow::createStyleCard(QWidget* parent, const QString& label, bool numbered)
{
    auto* card = new QPushButton(parent);
    card->setObjectName("styleCard");
    card->setAccessibleName(label);
    card->setProperty("defaultName", label);
    card->setCheckable(true);
    card->setFixedSize(96, 54);
    auto* content = new QVBoxLayout(card);
    content->setContentsMargins(4, 3, 4, 4);
    content->setSpacing(0);
    auto* sample = new QLabel(numbered ? tr("1. 文") : tr("Aa 文"), card);
    sample->setObjectName("styleSample");
    sample->setAttribute(Qt::WA_TransparentForMouseEvents);
    sample->setAlignment(Qt::AlignCenter);
    auto* name = new QLabel(label, card);
    name->setObjectName("styleName");
    name->setAttribute(Qt::WA_TransparentForMouseEvents);
    name->setAlignment(Qt::AlignCenter);
    content->addWidget(sample, 1);
    content->addWidget(name);
    card->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(card, &QWidget::customContextMenuRequested, this, [this, card](const QPoint& point) {
        const int id = card->property("styleId").toInt();
        const auto position = card->mapToGlobal(point);
        const QScopedValueRollback editingStyle(styleDialogActive_, true);
        if (!visibleStyleIds_.contains(id)) return;
        QMenu menu(this);
        auto* modify = menu.addAction(tr("修改样式…"));
        if (menu.exec(position) == modify) editStyle(id);
    });
    return card;
}

void NotesWindow::editStyle(int id)
{
    if (galleryCategory_ == GalleryCategory::Picture) {
        editImageStyle(id);
        return;
    }
    if (galleryCategory_ == GalleryCategory::Table) {
        editTableStyle(id);
        return;
    }
    const QScopedValueRollback editingStyle(styleDialogActive_, true);
    auto& document = *editor_->document();
    QMap<int, QString> names;
    for (int visible : visibleStyleIds_) {
        names.insert(visible, styleCards_->button(visible)->accessibleName());
    }
    int count = 0;
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        count += NoteStyles::styleIdOf(block) == id;
    }
    if (const auto settings = editParagraphStyle(this, document, id, names, count)) {
        NoteStyles::saveStyle(document, id, *settings);
        updateStyleGallery();
    }
    if (expandedStyles_->isHidden()) {
        editor_->setFocus();
    }
}

void NotesWindow::editImageStyle(int id)
{
    const QScopedValueRollback editingStyle(styleDialogActive_, true);
    auto& document = *editor_->document();
    const auto styles = ImageStyles::library(document);
    auto image = DocumentImage::currentSelection(editor_->textCursor());
    const auto initial = id > 0 ? styles.value(id) : ImageStyles::current(image);
    if (const auto updated = editPictureStyle(this, initial, styles, id)) {
        if (id <= 0 && !image.isNull() && !ImageStyles::canApply(image, *updated)) {
            QMessageBox::information(this, tr("图片样式"), tr("四周型需要普通正文段落，每个段落可放一张环绕图片。"));
            return;
        }
        QTextCursor transaction(&document);
        transaction.beginEditBlock();
        const int saved = ImageStyles::save(document, id, *updated);
        if (!saved) {
            QMessageBox::information(this, tr("图片样式"), tr("样式库已满，或有图片所在段落无法应用该布局。"));
        } else if (id <= 0 && !image.isNull()) {
            editor_->setTextCursor(ImageStyles::apply(image, saved));
        }
        transaction.endEditBlock();
        updateStyleGallery();
    }
    if (expandedStyles_->isHidden()) editor_->setFocus();
}

void NotesWindow::editTableStyle(int id)
{
    const QScopedValueRollback editingStyle(styleDialogActive_, true);
    auto& document = *editor_->document();
    const auto styles = TableStyles::library(document);
    auto* table = editor_->textCursor().currentTable();
    TableStyle initial;
    if (id > 0 && styles.contains(id)) {
        initial = styles.value(id);
    } else {
        const int baseId = table ? TableStyles::styleIdOf(*table) : TableStyles::defaultStyleId(document);
        initial = TableStyles::style(document, baseId > 0 ? baseId : TableStyles::defaultStyleId(document));
        if (id <= 0) initial.name.clear();
    }
    QMap<int, QString> names;
    const auto paragraphStyles = NoteStyles::documentStyles(document);
    for (auto it = paragraphStyles.cbegin(); it != paragraphStyles.cend(); ++it) {
        const QString name = it.value().name.trimmed();
        if (!name.isEmpty()) names.insert(it.key(), name);
    }
    for (auto it = paragraphStyleNames_.cbegin(); it != paragraphStyleNames_.cend(); ++it) {
        if (!names.contains(it.key())) names.insert(it.key(), it.value());
    }
    names.insert(0, names.value(0, tr("正文")));
    names.insert(int(Style::TableBody), tr("表格文字"));
    names.insert(int(Style::TableHeader), tr("表头"));
    if (!names.contains(initial.headerParagraphStyleId)) {
        names.insert(initial.headerParagraphStyleId, tr("段落样式 %1").arg(initial.headerParagraphStyleId));
    }
    if (!names.contains(initial.bodyParagraphStyleId)) {
        names.insert(initial.bodyParagraphStyleId, tr("段落样式 %1").arg(initial.bodyParagraphStyleId));
    }
    QList<QPair<int, QString>> options;
    QMap<int, NoteStyles::StyleSettings> optionSettings;
    for (auto it = names.cbegin(); it != names.cend(); ++it) {
        options.append({it.key(), it.value()});
        optionSettings.insert(it.key(), NoteStyles::styleSettings(document, it.key()));
    }
    if (const auto updated = ::editTableStyle(this, initial, styles, id, options, optionSettings)) {
        QTextCursor transaction(&document);
        transaction.beginEditBlock();
        const int saved = TableStyles::save(document, id, *updated);
        if (saved > 0 && id <= 0 && table) {
            TableStyles::assignStyle(*table, saved);
        }
        transaction.endEditBlock();
        if (saved <= 0) {
            QMessageBox::information(this, tr("表格样式"), tr("样式库已满，无法保存新样式。"));
        }
        updateStyleGallery();
    }
    if (expandedStyles_->isHidden()) editor_->setFocus();
}

void NotesWindow::setGalleryCategory(GalleryCategory category)
{
    if (galleryCategory_ == category) return;
    galleryCategory_ = category;
    auto* button = category == GalleryCategory::Picture ? pictureStylesButton_
        : category == GalleryCategory::Table ? tableStylesButton_ : paragraphStylesButton_;
    button->setChecked(true);
    setStyleListExpanded(false);
    compactStyleOffset_ = 0;
    browsingCompactStyles_ = false;
    updateStyleGallery();
}

int NotesWindow::selectedGalleryStyle() const
{
    const auto cursor = editor_->textCursor();
    if (galleryCategory_ == GalleryCategory::Picture) {
        return ImageStyles::styleId(DocumentImage::currentSelection(cursor));
    }
    if (galleryCategory_ == GalleryCategory::Table) {
        auto* table = cursor.currentTable();
        return table ? TableStyles::styleIdOf(*table) : 0;
    }
    return NoteStyles::styleIdOf(editor_->document()->findBlock(cursor.selectionStart()));
}

void NotesWindow::switchEditor(bool source)
{
    if (source == sourceMode_) {
        focusEditor();
        return;
    }
    if (!source && !applySourceToPage()) {
        sourceModeButton_->setChecked(true);
        focusEditor();
        return;
    }
    if (source) {
        QList<int> paragraphLines;
        const auto generated = NoteStyles::toLatex(*editor_->document(), &paragraphLines);
        if (sourceBase_.isNull() || generated.trimmed() != sourceBase_.trimmed()) {
            sourceBase_ = generated;
            sourceEditor_->setPlainText(generated);
        }
        const int line = paragraphLines.value(editor_->textCursor().blockNumber(), 1);
        auto cursor = QTextCursor(sourceEditor_->document()->findBlockByNumber(line - 1));
        sourceEditor_->setTextCursor(cursor);
        sourceEditor_->centerCursor();
        reviewPane_->setSourceLine(line);
    }
    setEditorMode(source);
    focusEditor();
}

void NotesWindow::setEditorMode(bool source)
{
    sourceMode_ = source;
    (source ? sourceModeButton_ : pageModeButton_)->setChecked(true);
    emit editorModeChanged();
    updateTitle();
    updateCount();
}

bool NotesWindow::applySourceToPage(bool explainFailure)
{
    if (!sourceMode_) {
        return true;
    }
    const auto source = sourceText();
    if (!sourceBase_.isNull() && source == sourceBase_) {
        return true;
    }

    QTextDocument candidate;
    QList<int> paragraphLines;
    QString upgradedSource;
    if (!NoteStyles::fromLatex(candidate, source, false, &upgradedSource, resources_)
        || NoteStyles::toLatex(candidate, &paragraphLines).trimmed() != upgradedSource.trimmed()) {
        if (explainFailure) {
            QMessageBox::information(this, tr("保留 LaTeX 源码"),
                tr("当前源码包含页面编辑暂时无法保留的内容。仍可在 LaTeX 编辑中修改、预览 PDF 或保存为 .medley。"));
        }
        return false;
    }

    const bool modified = isNoteModified();
    auto& document = *editor_->document();
    const auto imageStyles = ImageStyles::snapshot(document);
    QTextCursor transaction(&document);
    transaction.beginEditBlock();
    if (wordNote_) {
        wordNote_->applyLatex(document, source, resources_);
    } else {
        NoteStyles::fromLatex(document, source, true, nullptr, resources_);
    }
    ImageStyles::restore(document, imageStyles);
    transaction.endEditBlock();
    sourceBase_ = source;
    document.setModified(modified);

    const int sourceLine = sourceEditor_->textCursor().blockNumber() + 1;
    const auto next = std::upper_bound(paragraphLines.cbegin(), paragraphLines.cend(), sourceLine);
    const int paragraph = qMax(0, int(next - paragraphLines.cbegin()) - 1);
    editor_->setTextCursor(QTextCursor(document.findBlockByNumber(paragraph)));
    editor_->ensureCursorVisible();
    return true;
}

bool NotesWindow::isNoteModified() const
{
    return editor_->document()->isModified() || (sourceMode_ && sourceEditor_->document()->isModified());
}

QString NotesWindow::sourceText() const
{
    const auto text = sourceEditor_->document()->toRawText().replace(QChar::ParagraphSeparator, u'\n');
    return !loadedSource_.isNull() && text == loadedEditorText_ ? loadedSource_ : text;
}

QString NotesWindow::latexForOutput() const
{
    return sourceMode_ ? sourceText() : NoteStyles::toLatex(*editor_->document());
}

void NotesWindow::focusEditor(Qt::FocusReason reason)
{
    if (sourceMode_ && sourceEditor_->isVisibleTo(this)) {
        sourceEditor_->setFocus(reason);
    } else if (!sourceMode_ && paperView_->isVisibleTo(this)) {
        paperView_->setFocus(reason);
        editor_->setFocus(reason);
    }
}

void NotesWindow::applySelectedStyle(int id)
{
    if (galleryCategory_ == GalleryCategory::Picture) {
        auto image = DocumentImage::currentSelection(editor_->textCursor());
        if (!image.isNull()) {
            editor_->setTextCursor(ImageStyles::apply(image, id));
            if (expandedStyles_->isHidden()) editor_->setFocus();
        }
        updateStyleGallery();
        return;
    }
    if (galleryCategory_ == GalleryCategory::Table) {
        auto cursor = editor_->textCursor();
        if (auto* table = cursor.currentTable()) {
            QTextCursor transaction(editor_->document());
            transaction.beginEditBlock();
            TableStyles::applyStyle(*table, id);
            transaction.endEditBlock();
            editor_->setTextCursor(cursor);
            if (expandedStyles_->isHidden()) editor_->setFocus();
        }
        updateStyleGallery();
        return;
    }
    auto cursor = editor_->textCursor();
    const auto style = NoteStyles::styleSettings(*editor_->document(), id).base;
    NoteStyles::applyStyle(cursor, style, {}, id);
    editor_->setTextCursor(cursor);
    if (expandedStyles_->isHidden() || !cursor.hasSelection()) {
        focusEditor(Qt::MouseFocusReason);
    }
    updateStyleGallery();
}

void NotesWindow::updateStyleGallery()
{
    const auto cursor = editor_->textCursor();
    GalleryCategory target = GalleryCategory::Paragraph;
    if (!DocumentImage::currentSelection(cursor).isNull()) {
        target = GalleryCategory::Picture;
    } else if (cursor.currentTable()) {
        target = GalleryCategory::Table;
    }
    if (styleTargetCategory_ != target) {
        styleTargetCategory_ = target;
        if (galleryCategory_ != target) {
            setGalleryCategory(target);
            return;
        }
    }
    auto block = editor_->document()->findBlock(cursor.selectionStart());
    const int selected = selectedGalleryStyle();
    bool mixed = false;
    if (galleryCategory_ == GalleryCategory::Paragraph && cursor.hasSelection()) {
        for (block = block.next(); block.isValid() && block.position() < cursor.selectionEnd(); block = block.next()) {
            if (NoteStyles::styleIdOf(block) != selected) {
                mixed = true;
                break;
            }
        }
    }
    auto paragraphStyles = NoteStyles::documentStyles(*editor_->document());
    auto galleryStyles = paragraphStyles;
    const auto pictureStyles = galleryCategory_ == GalleryCategory::Picture
        ? ImageStyles::library(*editor_->document()) : ImageStyles::Library{};
    const auto tableStyles = galleryCategory_ == GalleryCategory::Table
        ? TableStyles::library(*editor_->document()) : QMap<int, TableStyle>{};
    if (wordNote_) {
        galleryStyles.removeIf([this](auto entry) { return !wordNote_->isGalleryStyle(entry.key()); });
    }
    if (!wordNote_) {
        const auto addBuiltIn = [this, &paragraphStyles, &galleryStyles](int id) {
            static const QStringList names{tr("正文"), tr("标题"), tr("副标题"), tr("小标题"), tr("落款"),
                tr("编号清单"), tr("无间隔"), tr("标题 2"), tr("标题 3"), tr("标题 4"), tr("标题 5"),
                tr("标题 6"), tr("标题 7"), tr("标题 8"), tr("标题 9"), tr("引用"), tr("明显引用"), tr("列表段落"),
                tr("表格文字"), tr("表头")};
            if (id < 0 || id >= names.size() || paragraphStyles.contains(id)) return;
            auto setting = NoteStyles::styleSettings(*editor_->document(), id);
            setting.name = names.at(id);
            paragraphStyles.insert(id, setting);
            galleryStyles.insert(id, setting);
        };
        for (auto paragraph = editor_->document()->begin(); paragraph.isValid(); paragraph = paragraph.next()) {
            addBuiltIn(NoteStyles::styleIdOf(paragraph));
        }
        for (int id : NoteStyles::preferredStyleOrder(*editor_->document())) addBuiltIn(id);
        addBuiltIn(int(Style::Body));
    }
    paragraphStyleIds_ = NoteStyles::styleOrder(*editor_->document(), paragraphStyles);
    const bool journal = NoteStyles::usesJournalStyles(paragraphStyles);
    paragraphStyleNames_.clear();
    for (int id : paragraphStyleIds_) {
        paragraphStyleNames_.insert(id, NoteStyles::styleDisplayName(id, paragraphStyles.value(id), journal));
    }
    refreshParagraphHoverPalette();

    QList<int> availableIds;
    if (galleryCategory_ == GalleryCategory::Picture) {
        availableIds = ImageStyles::order(*editor_->document());
    } else if (galleryCategory_ == GalleryCategory::Table) {
        availableIds = TableStyles::order(*editor_->document());
    } else {
        availableIds = NoteStyles::styleOrder(*editor_->document(), galleryStyles);
    }
    for (auto* card : styleCards_->buttons()) {
        const int id = styleCards_->id(card);
        if (!availableIds.contains(id)) {
            styleCards_->removeButton(card);
            card->hide();
            card->deleteLater();
        }
    }
    for (int id : availableIds) {
        auto* card = styleCards_->button(id);
        if (!card) {
            card = createStyleCard(styleList_->widget(), {});
            card->setProperty("styleId", id);
            styleCards_->addButton(card, id);
        }
        card->setChecked(!mixed && id == selected);
        auto* sample = card->findChild<QLabel*>("styleSample");
        QString name;
        if (galleryCategory_ == GalleryCategory::Picture) {
            card->setEnabled(true);
            const auto& style = pictureStyles[id];
            name = style.name;
            sample->setPixmap(pictureStyleSample(style));
            sample->setStyleSheet({});
        } else if (galleryCategory_ == GalleryCategory::Table) {
            card->setEnabled(true);
            const auto& style = tableStyles[id];
            name = style.name;
            sample->setPixmap(tableStyleSample(style));
            sample->setStyleSheet({});
        } else {
            card->setEnabled(true);
            const auto& style = galleryStyles[id];
            name = NoteStyles::styleDisplayName(id, style, journal);
            auto font = NoteStyles::characterFormat(style).font();
            font.setPointSizeF(qMin(font.pointSizeF(), 22.0));
            sample->setFont(font);
            sample->setText(style.base == Style::Checklist ? tr("1. 文") : tr("Aa 文"));
            sample->setStyleSheet(QStringLiteral("color: %1").arg(style.color.name()));
        }
        card->setAccessibleName(name);
        card->setToolTip(id == availableIds.first() ? tr("%1（首项，用于无格式新内容）").arg(name) : name);
        auto* label = card->findChild<QLabel*>("styleName");
        label->setText(label->fontMetrics().elidedText(name, Qt::ElideRight, card->width() - 10));
    }
    modifyStyleButton_->setEnabled(availableIds.contains(selected));
    if (galleryCategory_ == GalleryCategory::Picture) {
        clearStyleButton_->setEnabled(pictureStyles.contains(selected));
    } else if (galleryCategory_ == GalleryCategory::Table) {
        clearStyleButton_->setEnabled(cursor.currentTable() != nullptr);
    } else {
        clearStyleButton_->setEnabled(true);
    }
    if (availableIds != visibleStyleIds_) {
        QList<QAbstractButton*> cards;
        for (int id : availableIds) cards.append(styleCards_->button(id));
        styleList_->setCards(cards);
        compactStyleOffset_ = 0;
        styleWheelRemainder_ = 0;
        browsingCompactStyles_ = false;
        visibleStyleIds_ = availableIds;
    }
    compactStyleOrder_ = availableIds;
    if (!mixed && !browsingCompactStyles_) {
        const qsizetype index = compactStyleOrder_.indexOf(selected);
        if (index >= compactStyleCards_.size()) {
            compactStyleOffset_ = int(index - compactStyleCards_.size() + 1);
        } else {
            compactStyleOffset_ = 0;
        }
    }
    updateCompactStyles();
    if (expandedStyles_->isVisible()) {
        positionExpandedStyles();
    }
}

void NotesWindow::updateCompactStyles()
{
    const auto image = galleryCategory_ == GalleryCategory::Picture
        ? DocumentImage::currentSelection(editor_->textCursor()) : QTextCursor{};
    const auto pictures = galleryCategory_ == GalleryCategory::Picture
        ? ImageStyles::library(*editor_->document()) : ImageStyles::Library{};
    for (int index = 0; index < compactStyleCards_.size(); ++index) {
        auto* card = compactStyleCards_.at(index);
        const int position = compactStyleOffset_ + index;
        card->setVisible(position < compactStyleOrder_.size());
        if (position >= compactStyleOrder_.size()) {
            continue;
        }
        const int id = compactStyleOrder_.at(position);
        const auto* original = styleCards_->button(id);
        const auto* originalSample = original->findChild<QLabel*>("styleSample");
        auto* quickSample = card->findChild<QLabel*>("styleSample");
        card->setProperty("styleId", id);
        card->setAccessibleName(original->accessibleName());
        card->setEnabled(galleryCategory_ != GalleryCategory::Picture || ImageStyles::canApply(image, pictures.value(id)));
        card->setChecked(original->isChecked());
        auto font = originalSample->font();
        font.setPointSizeF(qMin(font.pointSizeF(), 14.0));
        quickSample->setFont(font);
        if (galleryCategory_ == GalleryCategory::Picture || galleryCategory_ == GalleryCategory::Table) {
            quickSample->setPixmap(originalSample->pixmap().scaledToHeight(16, Qt::SmoothTransformation));
            quickSample->setStyleSheet({});
        } else {
            quickSample->setText(originalSample->text());
            quickSample->setStyleSheet(originalSample->styleSheet());
        }
        card->setToolTip(original->toolTip());
        card->findChild<QLabel*>("styleName")->setText(original->findChild<QLabel*>("styleName")->text());
    }
}

void NotesWindow::restoreDockedModules()
{
    for (auto* pane : toolPanes_) {
        const int side = UserSettings::instance().moduleDockSide(pane->moduleId());
        if (pane == paragraphHoverPalette_) {
            paragraphHoverModuleSide_ = side;
        }
        if (side == 1 || side == 2) placeDockedModule(pane, side);
    }
    refreshModuleDockHandles();
    updateParagraphHoverPalette();
}

void NotesWindow::placeDockedModule(ToolPane* pane, int side, int index)
{
    if (!pane) return;
    auto* target = side == 1 ? leftModules_ : (side == 2 ? rightModules_ : nullptr);
    if (leftModules_->contains(pane) && target != leftModules_) leftModules_->removePane(pane);
    if (rightModules_->contains(pane) && target != rightModules_) rightModules_->removePane(pane);
    if (!target) return;
    target->setExpanded(true);
    if (!target->contains(pane)) {
        target->insertPane(pane, index >= 0 ? index : target->paneCount());
    } else if (index >= 0) {
        const int current = target->indexOf(pane);
        if (current >= 0 && current != index) {
            target->movePane(pane, index - current);
        }
    }
    target->showPane(pane);
}

void NotesWindow::dockToolPane(ToolPane* pane, int side, int index)
{
    if (!pane || (side != 1 && side != 2)) return;
    if (!paragraphHoverPaletteDockAvailable_) return;
    if (pane == paragraphHoverPalette_) {
        paragraphHoverPaletteOpen_ = false;
        paragraphHoverFreeFloating_ = false;
        paragraphHoverPaletteDocked_ = true;
        setToolPaneDockSide(pane, side);
        placeDockedModule(pane, side, index);
        updateParagraphHoverPalette();
        return;
    }
    setToolPaneDockSide(pane, side);
    placeDockedModule(pane, side, index);
}

void NotesWindow::removeToolPaneFromDock(ToolPane* pane)
{
    if (!pane) return;
    if (pane == paragraphHoverPalette_) {
        closeParagraphHoverPalette();
        return;
    }
    if (leftModules_->contains(pane)) leftModules_->removePane(pane);
    if (rightModules_->contains(pane)) rightModules_->removePane(pane);
    setToolPaneDockSide(pane, 0);
    pane->hide();
}

void NotesWindow::setToolPaneDockSide(ToolPane* pane, int side)
{
    if (!pane) return;
    if (pane == paragraphHoverPalette_) {
        paragraphHoverModuleSide_ = side;
    }
    UserSettings::instance().setModuleDockSide(pane->moduleId(), side);
}

void NotesWindow::refreshModuleDockHandles()
{
    if (!leftModuleHandle_ || !rightModuleHandle_) return;
    const bool available = paragraphHoverPaletteDockAvailable_;
    leftModuleHandle_->setVisible(available && !leftModules_->isExpanded());
    rightModuleHandle_->setVisible(available && !rightModules_->isExpanded());
    leftModuleHandle_->setText(QStringLiteral("›"));
    leftModuleHandle_->setToolTip(tr("展开左侧模块栏"));
    leftModuleHandle_->setAccessibleName(leftModuleHandle_->toolTip());
    rightModuleHandle_->setText(QStringLiteral("‹"));
    rightModuleHandle_->setToolTip(tr("展开右侧模块栏"));
    rightModuleHandle_->setAccessibleName(rightModuleHandle_->toolTip());
    updateModuleDockOverlayGeometry();
}

void NotesWindow::updateModuleDockOverlayGeometry()
{
    if (!reviewWorkspace_ || !leftModules_ || !rightModules_
        || !leftModuleHandle_ || !rightModuleHandle_ || !leftDockResize_ || !rightDockResize_) {
        return;
    }
    if (auto* layout = reviewWorkspace_->layout()) layout->activate();
    const int top = 10;
    leftModuleHandle_->move(6, top);
    rightModuleHandle_->move(qMax(6, reviewWorkspace_->width() - 6 - rightModuleHandle_->width()), top);
    const bool available = paragraphHoverPaletteDockAvailable_;
    const auto placeResize = [&](int side) {
        auto* dock = side == 1 ? leftModules_ : rightModules_;
        auto* handle = side == 1 ? leftDockResize_ : rightDockResize_;
        const bool show = available && dock->isExpanded();
        handle->setVisible(show);
        if (!show) return;
        const QRect geometry = dock->geometry();
        const int x = side == 1 ? geometry.right() - 3 : geometry.left() - 4;
        handle->setGeometry(x, geometry.top() + 2, 7, qMax(0, geometry.height() - 4));
        handle->raise();
    };
    placeResize(1);
    placeResize(2);
    if (leftModuleHandle_->isVisible()) leftModuleHandle_->raise();
    if (rightModuleHandle_->isVisible()) rightModuleHandle_->raise();
}

void NotesWindow::setModuleDockWidth(int side, int desiredWidth, bool allowCollapse)
{
    auto* dock = side == 1 ? leftModules_ : rightModules_;
    auto* other = side == 1 ? rightModules_ : leftModules_;
    if (!dock || !reviewWorkspace_ || !dock->isVisible()) return;
    const int otherWidth = other && other->isVisible() ? other->width() : 0;
    const int mainMinimum = reviewPane_->isVisible() ? 560 : 420;
    const int available = reviewWorkspace_->width() - otherWidth - 15 - mainMinimum;
    const int maximum = qMax(210, qMin(440, available));
    const int width = allowCollapse
        ? qBound(0, desiredWidth, maximum)
        : qBound(210, desiredWidth, maximum);
    if (dock->width() != width) dock->setFixedWidth(width);
    updateModuleDockOverlayGeometry();
}

void NotesWindow::finishModuleDockResize()
{
    if (resizingDockSide_ == 0) return;
    const int side = resizingDockSide_;
    resizingDockSide_ = 0;
    if (reviewWorkspace_ && QWidget::mouseGrabber() == reviewWorkspace_) {
        reviewWorkspace_->releaseMouse();
    }
    auto* dock = side == 1 ? leftModules_ : rightModules_;
    if (!dock) return;
    if (dock->width() <= 120) {
        const int restore = qBound(210, resizeStartWidth_, 440);
        dock->setFixedWidth(restore);
        dock->setExpanded(false);
    } else {
        setModuleDockWidth(side, dock->width());
    }
    clampModuleDockWidths();
    refreshModuleDockHandles();
    updateModuleDockOverlayGeometry();
}

void NotesWindow::clampModuleDockWidths()
{
    if (!leftModules_ || !rightModules_ || syncingModuleDockWidths_) return;
    syncingModuleDockWidths_ = true;
    for (int pass = 0; pass < 2; ++pass) {
        if (leftModules_->isVisible()) setModuleDockWidth(1, leftModules_->width());
        if (rightModules_->isVisible()) setModuleDockWidth(2, rightModules_->width());
    }
    syncingModuleDockWidths_ = false;
    updateModuleDockOverlayGeometry();
}

void NotesWindow::toggleModuleDock(int side)
{
    auto* dock = side == 1 ? leftModules_ : rightModules_;
    if (!dock || !paragraphHoverPaletteDockAvailable_) return;
    dock->setExpanded(!dock->isExpanded());
    refreshModuleDockHandles();
}

void NotesWindow::showToolPaneMenu(ToolPane* pane, const QPoint& globalPos)
{
    if (!pane) return;
    ToolPaneDock* dock = leftModules_->contains(pane) ? leftModules_
        : (rightModules_->contains(pane) ? rightModules_ : nullptr);
    const int index = dock ? dock->indexOf(pane) : -1;
    const bool dockAvailable = paragraphHoverPaletteDockAvailable_;
    QMenu menu(this);
    menu.setObjectName(QStringLiteral("toolPaneMenu"));
    auto* moveLeft = menu.addAction(tr("移动到左侧"));
    moveLeft->setEnabled(dockAvailable && dock != leftModules_);
    auto* moveRight = menu.addAction(tr("移动到右侧"));
    moveRight->setEnabled(dockAvailable && dock != rightModules_);
    menu.addSeparator();
    auto* moveUp = menu.addAction(tr("向上移动一个位置"));
    moveUp->setEnabled(dock && index > 0);
    auto* moveDown = menu.addAction(tr("向下移动一个位置"));
    moveDown->setEnabled(dock && index >= 0 && index + 1 < dock->paneCount());
    menu.addSeparator();
    auto* remove = menu.addAction(tr("从侧边栏删除模块"));
    remove->setEnabled(dock != nullptr);
    QAction* selected = menu.exec(globalPos);
    if (selected == moveLeft) {
        dockToolPane(pane, 1);
    } else if (selected == moveRight) {
        dockToolPane(pane, 2);
    } else if (selected == moveUp) {
        if (dock) dock->movePane(pane, -1);
    } else if (selected == moveDown) {
        if (dock) dock->movePane(pane, 1);
    } else if (selected == remove) {
        removeToolPaneFromDock(pane);
    }
}

void NotesWindow::createToolPaneOverlays()
{
    const auto createSnap = [this](const QString& name, const QString& text) {
        auto* zone = new QFrame(centralWidget());
        zone->setObjectName(name);
        zone->setAttribute(Qt::WA_TransparentForMouseEvents);
        auto* layout = new QVBoxLayout(zone);
        layout->setContentsMargins(0, 14, 0, 0);
        layout->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
        auto* label = new QLabel(text, zone);
        label->setObjectName(QStringLiteral("toolPaneSnapLabel"));
        label->setAlignment(Qt::AlignCenter);
        layout->addWidget(label, 0, Qt::AlignHCenter);
        zone->hide();
        return zone;
    };
    toolPaneSnapLeft_ = createSnap(QStringLiteral("toolPaneSnapLeft"), tr("松手停靠到左侧"));
    toolPaneSnapRight_ = createSnap(QStringLiteral("toolPaneSnapRight"), tr("松手停靠到右侧"));

    auto* closeZone = new QWidget(centralWidget());
    closeZone->setObjectName(QStringLiteral("toolPaneCloseZone"));
    closeZone->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto* closeLayout = new QVBoxLayout(closeZone);
    closeLayout->setContentsMargins(0, 0, 0, 0);
    closeLayout->setSpacing(4);
    closeLayout->setAlignment(Qt::AlignCenter);
    auto* caption = new QLabel(tr("松手关闭"), closeZone);
    caption->setObjectName(QStringLiteral("toolPaneCloseLabel"));
    caption->setAlignment(Qt::AlignCenter);
    auto* disc = new QLabel(QStringLiteral("×"), closeZone);
    disc->setObjectName(QStringLiteral("toolPaneCloseDisc"));
    disc->setFixedSize(54, 54);
    disc->setAlignment(Qt::AlignCenter);
    closeLayout->addWidget(caption, 0, Qt::AlignHCenter);
    closeLayout->addWidget(disc, 0, Qt::AlignHCenter);
    closeZone->adjustSize();
    closeZone->hide();
    toolPaneCloseZone_ = closeZone;
}

QRect NotesWindow::toolPaneWorkspaceRect() const
{
    if (!reviewWorkspace_) return {};
    return QRect(reviewWorkspace_->mapTo(centralWidget(), QPoint(0, 0)), reviewWorkspace_->size());
}

void NotesWindow::updateToolPaneOverlayGeometry()
{
    if (!toolPaneSnapLeft_ || !toolPaneSnapRight_ || !toolPaneCloseZone_) return;
    const QRect area = toolPaneWorkspaceRect();
    if (!area.isValid()) return;
    const int snapWidth = 294;
    const QRect leftRect(area.left() + 8, area.top() + 8, snapWidth, qMax(0, area.height() - 16));
    const QRect rightRect(area.right() - 8 - snapWidth + 1, area.top() + 8, snapWidth, qMax(0, area.height() - 16));
    toolPaneSnapLeft_->setGeometry(leftRect);
    toolPaneSnapRight_->setGeometry(rightRect);
    toolPaneCloseZone_->adjustSize();
    toolPaneCloseZone_->move(area.right() - 14 - toolPaneCloseZone_->width() + 1,
                             area.bottom() - 12 - toolPaneCloseZone_->height() + 1);
}

void NotesWindow::beginToolPaneDrag(ToolPane* pane, const QPoint& globalPos)
{
    if (!pane) return;
    draggedPane_ = pane;
    dragOffset_ = globalPos - pane->mapToGlobal(QPoint(0, 0));
    dragSnapSide_ = 0;
    dragInsertIndex_ = -1;
    dragOverDock_ = false;
    dragCloseActive_ = false;
    leftModules_->hideDropIndicator();
    rightModules_->hideDropIndicator();
    if (pane == paragraphHoverPalette_) {
        paragraphHoverPaletteOpen_ = true;
        paragraphHoverFreeFloating_ = true;
        paragraphHoverPaletteDocked_ = false;
    }
    if (leftModules_->contains(pane)) leftModules_->removePane(pane);
    if (rightModules_->contains(pane)) rightModules_->removePane(pane);
    if (pane->parentWidget() != centralWidget()) {
        pane->hide();
        pane->setParent(centralWidget());
    }
    pane->show();
    pane->raise();
    if (reviewWorkspace_ && reviewWorkspace_->layout()) reviewWorkspace_->layout()->activate();

    const QRect area = toolPaneWorkspaceRect();
    const QPoint desired = centralWidget()->mapFromGlobal(globalPos - dragOffset_);
    const int maxX = qMax(area.left(), area.right() - pane->width() + 1);
    const int maxY = qMax(area.top(), area.bottom() - pane->height() + 1);
    const QPoint pos(qBound(area.left(), desired.x(), maxX), qBound(area.top(), desired.y(), maxY));
    pane->move(pos);
    if (pane == paragraphHoverPalette_) paragraphHoverFloatingPos_ = pos;

    const bool dockAllowed = paragraphHoverPaletteDockAvailable_;
    updateToolPaneOverlayGeometry();
    toolPaneSnapLeft_->setVisible(dockAllowed && !leftModules_->isVisible());
    toolPaneSnapRight_->setVisible(dockAllowed && !rightModules_->isVisible());
    setSnapZoneActive(toolPaneSnapLeft_, false);
    setSnapZoneActive(toolPaneSnapRight_, false);
    toolPaneCloseZone_->hide();
    if (toolPaneSnapLeft_->isVisible()) toolPaneSnapLeft_->raise();
    if (toolPaneSnapRight_->isVisible()) toolPaneSnapRight_->raise();
    QApplication::setOverrideCursor(Qt::ClosedHandCursor);
}

void NotesWindow::moveToolPaneDrag(const QPoint& globalPos)
{
    if (!draggedPane_) return;
    auto* pane = draggedPane_;
    updateToolPaneOverlayGeometry();
    const QRect area = toolPaneWorkspaceRect();
    const QPoint desired = centralWidget()->mapFromGlobal(globalPos - dragOffset_);
    const int maxX = qMax(area.left(), area.right() - pane->width() + 1);
    const int maxY = qMax(area.top(), area.bottom() - pane->height() + 1);
    const QPoint pos(qBound(area.left(), desired.x(), maxX), qBound(area.top(), desired.y(), maxY));
    pane->move(pos);
    if (pane == paragraphHoverPalette_) paragraphHoverFloatingPos_ = pos;

    const QRect workspaceGlobal(reviewWorkspace_->mapToGlobal(QPoint(0, 0)), reviewWorkspace_->size());
    const bool inClose = globalPos.x() >= workspaceGlobal.right() - 91
        && globalPos.y() >= workspaceGlobal.bottom() - 91;
    dragCloseActive_ = inClose;
    toolPaneCloseZone_->setVisible(inClose);
    if (inClose) toolPaneCloseZone_->raise();

    const bool dockAllowed = paragraphHoverPaletteDockAvailable_;
    int snapSide = 0;
    bool overDock = false;
    int insertIndex = -1;
    if (!inClose && dockAllowed) {
        const QRect leftDockGlobal(leftModules_->mapToGlobal(QPoint(0, 0)), leftModules_->size());
        const QRect rightDockGlobal(rightModules_->mapToGlobal(QPoint(0, 0)), rightModules_->size());
        const bool overLeft = leftModules_->isVisible() && leftDockGlobal.contains(globalPos);
        const bool overRight = rightModules_->isVisible() && rightDockGlobal.contains(globalPos);
        if (overLeft || overRight) {
            overDock = true;
            snapSide = overLeft ? 1 : 2;
            auto* targetDock = overLeft ? leftModules_ : rightModules_;
            auto* otherDock = overLeft ? rightModules_ : leftModules_;
            insertIndex = targetDock->insertionIndexAt(globalPos);
            otherDock->hideDropIndicator();
            targetDock->showDropIndicator(insertIndex);
        } else {
            leftModules_->hideDropIndicator();
            rightModules_->hideDropIndicator();
            const QPoint paneGlobal = pane->mapToGlobal(QPoint(0, 0));
            const bool nearLeft = !leftModules_->isVisible()
                && (globalPos.x() < workspaceGlobal.left() + 58
                    || paneGlobal.x() <= workspaceGlobal.left() + 24);
            const bool nearRight = !rightModules_->isVisible()
                && (globalPos.x() > workspaceGlobal.right() - 58
                    || paneGlobal.x() + pane->width() >= workspaceGlobal.right() - 24);
            if (nearLeft && !nearRight) snapSide = 1;
            else if (nearRight) snapSide = 2;
        }
    } else {
        leftModules_->hideDropIndicator();
        rightModules_->hideDropIndicator();
    }
    dragSnapSide_ = snapSide;
    dragOverDock_ = overDock;
    dragInsertIndex_ = overDock ? insertIndex : -1;
    setSnapZoneActive(toolPaneSnapLeft_, snapSide == 1 && !overDock);
    setSnapZoneActive(toolPaneSnapRight_, snapSide == 2 && !overDock);
    if (overDock || inClose) {
        toolPaneSnapLeft_->hide();
        toolPaneSnapRight_->hide();
    } else {
        toolPaneSnapLeft_->setVisible(dockAllowed && !leftModules_->isVisible());
        toolPaneSnapRight_->setVisible(dockAllowed && !rightModules_->isVisible());
        if (toolPaneSnapLeft_->isVisible()) toolPaneSnapLeft_->raise();
        if (toolPaneSnapRight_->isVisible()) toolPaneSnapRight_->raise();
    }
    if (inClose) toolPaneCloseZone_->raise();
}

void NotesWindow::finishToolPaneDrag(const QPoint& globalPos)
{
    if (!draggedPane_) return;
    moveToolPaneDrag(globalPos);
    ToolPane* pane = draggedPane_;
    const int snapSide = dragSnapSide_;
    const int insertIndex = dragInsertIndex_;
    const bool overDock = dragOverDock_;
    const bool close = dragCloseActive_;
    draggedPane_ = nullptr;
    dragSnapSide_ = 0;
    dragInsertIndex_ = -1;
    dragOverDock_ = false;
    dragCloseActive_ = false;
    endToolPaneDrag();

    if (pane == paragraphHoverPalette_) {
        if (close) {
            closeParagraphHoverPalette();
            return;
        }
        if (snapSide == 1 || snapSide == 2) {
            paragraphHoverPaletteOpen_ = false;
            paragraphHoverFreeFloating_ = false;
            paragraphHoverPaletteDocked_ = true;
            setToolPaneDockSide(pane, snapSide);
            placeDockedModule(pane, snapSide, overDock ? insertIndex : -1);
            updateParagraphHoverPalette();
            return;
        }
        setToolPaneDockSide(pane, 0);
        paragraphHoverPaletteOpen_ = true;
        paragraphHoverFreeFloating_ = true;
        updateParagraphHoverPalette();
        return;
    }

    if (leftModules_->contains(pane)) leftModules_->removePane(pane);
    if (rightModules_->contains(pane)) rightModules_->removePane(pane);
    pane->hide();
    pane->setParent(nullptr);
    if (close) {
        setToolPaneDockSide(pane, 0);
    } else if (snapSide == 1 || snapSide == 2) {
        setToolPaneDockSide(pane, snapSide);
        placeDockedModule(pane, snapSide, overDock ? insertIndex : -1);
    }
}

void NotesWindow::endToolPaneDrag()
{
    setSnapZoneActive(toolPaneSnapLeft_, false);
    setSnapZoneActive(toolPaneSnapRight_, false);
    if (toolPaneSnapLeft_) toolPaneSnapLeft_->hide();
    if (toolPaneSnapRight_) toolPaneSnapRight_->hide();
    if (toolPaneCloseZone_) toolPaneCloseZone_->hide();
    if (leftModules_) leftModules_->hideDropIndicator();
    if (rightModules_) rightModules_->hideDropIndicator();
    if (QApplication::overrideCursor()) QApplication::restoreOverrideCursor();
}

void NotesWindow::refreshParagraphHoverPalette()
{
    const auto overrides = NoteStyles::paragraphHoverColorOverrides(*editor_->document());
    QList<ParagraphHoverPalette::StyleEntry> entries;
    QMap<int, QColor> colors;
    for (int index = 0; index < paragraphStyleIds_.size(); ++index) {
        const int id = paragraphStyleIds_.at(index);
        const bool customized = overrides.contains(id);
        const QColor color = customized ? overrides.value(id) : NoteStyles::defaultParagraphHoverColor(index);
        entries.append({id, paragraphStyleNames_.value(id, tr("正文")), color, customized});
        colors.insert(id, color);
    }
    paragraphHoverPalette_->setStyles(entries);
    paragraphHoverPalette_->setCurrentStyle(editor_->paragraphHoverStyleId());
    editor_->setParagraphHoverColors(std::move(colors));
}

void NotesWindow::updateParagraphHoverPalette()
{
    if (draggedPane_ == paragraphHoverPalette_) return;
    if (!paragraphHoverPaletteAvailable_) paragraphHoverPaletteOpen_ = false;
    const bool shown = paragraphHoverPaletteOpen_
        || (paragraphHoverPaletteDocked_ && paragraphHoverPaletteDockAvailable_);
    paragraphHoverOptions_->setChecked(shown);
    paragraphHoverOptions_->setToolTip(paragraphHoverModuleSide_ != 0 ? tr("移回下拉面板")
        : paragraphHoverPaletteOpen_ ? tr("收起颜色设置") : tr("打开颜色设置"));

    if (paragraphHoverPaletteOpen_) {
        if (leftModules_->contains(paragraphHoverPalette_)) leftModules_->removePane(paragraphHoverPalette_);
        if (rightModules_->contains(paragraphHoverPalette_)) rightModules_->removePane(paragraphHoverPalette_);
        paragraphHoverPaletteDocked_ = false;
        if (paragraphHoverPalette_->parentWidget() != centralWidget()) {
            paragraphHoverPalette_->hide();
            paragraphHoverPalette_->setParent(centralWidget());
        }
        positionParagraphHoverPalette();
        paragraphHoverPalette_->show();
        paragraphHoverPalette_->raise();
        return;
    }

    const int side = paragraphHoverModuleSide_;
    if (side == 0) {
        if (leftModules_->contains(paragraphHoverPalette_)) leftModules_->removePane(paragraphHoverPalette_);
        if (rightModules_->contains(paragraphHoverPalette_)) rightModules_->removePane(paragraphHoverPalette_);
        paragraphHoverPalette_->hide();
        paragraphHoverFreeFloating_ = false;
        paragraphHoverPaletteDocked_ = false;
        if (paragraphHoverPalette_->parentWidget() != centralWidget()) paragraphHoverPalette_->setParent(centralWidget());
        return;
    }

    paragraphHoverFreeFloating_ = false;
    auto* target = side == 1 ? leftModules_ : rightModules_;
    auto* other = target == leftModules_ ? rightModules_ : leftModules_;
    if (other->contains(paragraphHoverPalette_)) other->removePane(paragraphHoverPalette_);
    target->setExpanded(true);
    if (!target->contains(paragraphHoverPalette_)) {
        paragraphHoverPalette_->hide();
        target->addPane(paragraphHoverPalette_);
    }
    paragraphHoverPalette_->setVisible(paragraphHoverPaletteDockAvailable_);
    paragraphHoverPaletteDocked_ = true;
}

void NotesWindow::toggleParagraphHoverPalette()
{
    if (paragraphHoverModuleSide_ != 0) {
        setToolPaneDockSide(paragraphHoverPalette_, 0);
        paragraphHoverPaletteOpen_ = paragraphHoverPaletteAvailable_;
        paragraphHoverFreeFloating_ = false;
    } else {
        if (!paragraphHoverPaletteAvailable_) return;
        paragraphHoverPaletteOpen_ = !paragraphHoverPaletteOpen_;
        paragraphHoverFreeFloating_ = false;
    }
    updateParagraphHoverPalette();
}

void NotesWindow::closeParagraphHoverPalette()
{
    paragraphHoverPaletteOpen_ = false;
    paragraphHoverFreeFloating_ = false;
    paragraphHoverPaletteDocked_ = false;
    setToolPaneDockSide(paragraphHoverPalette_, 0);
    updateParagraphHoverPalette();
}

void NotesWindow::positionParagraphHoverPalette()
{
    if (!paragraphHoverOptions_ || paragraphHoverPalette_->parentWidget() != centralWidget()) return;
    paragraphHoverPalette_->adjustSize();
    if (paragraphHoverFreeFloating_) {
        const QRect area = toolPaneWorkspaceRect();
        const int maxX = qMax(area.left(), area.right() - paragraphHoverPalette_->width() + 1);
        const int maxY = qMax(area.top(), area.bottom() - paragraphHoverPalette_->height() + 1);
        paragraphHoverPalette_->move(qBound(area.left(), paragraphHoverFloatingPos_.x(), maxX),
                                     qBound(area.top(), paragraphHoverFloatingPos_.y(), maxY));
        return;
    }
    const QPoint anchor = paragraphHoverControl_->mapTo(centralWidget(),
        QPoint(0, paragraphHoverControl_->height()));
    const int x = qBound(0, anchor.x(), qMax(0, centralWidget()->width() - paragraphHoverPalette_->width()));
    const int y = qBound(0, anchor.y(), qMax(0, centralWidget()->height() - paragraphHoverPalette_->height()));
    paragraphHoverPalette_->move(x, y);
}

void NotesWindow::positionExpandedStyles()
{
    const QPoint anchor = styleStrip_->mapTo(centralWidget(), QPoint(0, styleStrip_->height()));
    const int rows = (visibleStyleIds_.size() + StyleCardList::Columns - 1) / StyleCardList::Columns;
    const int wantedHeight = qMin(360, qMax(1, rows) * 54 + qMax(0, rows - 1) * StyleCardList::Spacing);
    styleList_->setFixedHeight(qMin(wantedHeight, qMax(54, centralWidget()->height() - anchor.y() - 44)));
    expandedStyles_->adjustSize();
    const int x = qBound(0, anchor.x(), qMax(0, centralWidget()->width() - expandedStyles_->width()));
    expandedStyles_->move(x, anchor.y());
    expandedStyles_->raise();
}

void NotesWindow::setStyleListExpanded(bool expanded)
{
    if (expanded) {
        positionExpandedStyles();
    }
    expandedStyles_->setVisible(expanded);
    moreStyles_->setArrowType(expanded ? Qt::UpArrow : Qt::DownArrow);
    const QString label = expanded ? tr("收起样式") : tr("更多样式");
    moreStyles_->setToolTip(label);
    moreStyles_->setAccessibleName(label);
}

void NotesWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);
    QTimer::singleShot(0, this, [this] {
        clampModuleDockWidths();
        refreshModuleDockHandles();
        updateModuleDockOverlayGeometry();
    });
}

bool NotesWindow::eventFilter(QObject* watched, QEvent* event)
{
    const auto type = event->type();
    if (resizingDockSide_ != 0
        && (type == QEvent::ApplicationDeactivate || type == QEvent::WindowDeactivate)) {
        finishModuleDockResize();
        return QMainWindow::eventFilter(watched, event);
    }
    if ((type == QEvent::MouseButtonPress || type == QEvent::MouseMove || type == QEvent::MouseButtonRelease)
        && (watched == leftDockResize_ || watched == rightDockResize_ || resizingDockSide_ != 0)) {
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (type == QEvent::MouseButtonPress && mouse->button() == Qt::LeftButton
            && (watched == leftDockResize_ || watched == rightDockResize_)) {
            resizingDockSide_ = watched == leftDockResize_ ? 1 : 2;
            resizeStartGlobalX_ = mouse->globalPosition().toPoint().x();
            auto* dock = resizingDockSide_ == 1 ? leftModules_ : rightModules_;
            resizeStartWidth_ = dock ? dock->width() : 0;
            if (reviewWorkspace_) reviewWorkspace_->grabMouse();
            return true;
        }
        if (resizingDockSide_ != 0 && type == QEvent::MouseMove) {
            if (!(mouse->buttons() & Qt::LeftButton)) {
                finishModuleDockResize();
                return true;
            }
            const int delta = mouse->globalPosition().toPoint().x() - resizeStartGlobalX_;
            setModuleDockWidth(resizingDockSide_,
                resizingDockSide_ == 1 ? resizeStartWidth_ + delta : resizeStartWidth_ - delta, true);
            return true;
        }
        if (resizingDockSide_ != 0 && type == QEvent::MouseButtonRelease
            && mouse->button() == Qt::LeftButton) {
            finishModuleDockResize();
            return true;
        }
    }
    if (type != QEvent::Wheel && type != QEvent::MouseButtonPress && type != QEvent::FocusIn
        && type != QEvent::KeyPress && type != QEvent::Resize && type != QEvent::MouseMove
        && type != QEvent::MouseButtonRelease) {
        return QMainWindow::eventFilter(watched, event);
    }
    auto* widget = qobject_cast<QWidget*>(watched);
    if (!widget) {
        return QMainWindow::eventFilter(watched, event);
    }

    if (!draggedPane_ && paragraphHoverPaletteOpen_ && !paragraphHoverPaletteDocked_) {
        if (type == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
            closeParagraphHoverPalette();
            paragraphHoverOptions_->setFocus();
            return true;
        }
        if (type == QEvent::MouseButtonPress && !QApplication::activeModalWidget()
            && !QApplication::activePopupWidget()) {
            const auto point = static_cast<QMouseEvent*>(event)->globalPosition().toPoint();
            const bool inside = widget == paragraphHoverPalette_ || paragraphHoverPalette_->isAncestorOf(widget)
                || widget == paragraphHoverControl_ || paragraphHoverControl_->isAncestorOf(widget);
            const bool overPalette = paragraphHoverPalette_->rect().contains(paragraphHoverPalette_->mapFromGlobal(point));
            const bool overControl = paragraphHoverControl_->rect().contains(paragraphHoverControl_->mapFromGlobal(point));
            if (!inside && !overPalette && !overControl) {
                closeParagraphHoverPalette();
            }
        } else if (type == QEvent::Resize && widget == centralWidget()) {
            positionParagraphHoverPalette();
        }
    }

    if (type == QEvent::Resize && widget == reviewWorkspace_) {
        clampModuleDockWidths();
        updateModuleDockOverlayGeometry();
    }

    const bool inStrip = widget == styleStrip_ || styleStrip_->isAncestorOf(widget);
    if (type == QEvent::Wheel && inStrip && expandedStyles_->isHidden()) {
        auto* wheel = static_cast<QWheelEvent*>(event);
        if (wheel->modifiers() == Qt::NoModifier && compactStyleOrder_.size() > compactStyleCards_.size()) {
            const bool pixels = !wheel->pixelDelta().isNull();
            if (pixels != styleWheelInPixels_ || wheel->phase() == Qt::ScrollBegin) {
                styleWheelRemainder_ = 0;
                styleWheelInPixels_ = pixels;
            }
            const auto delta = pixels ? wheel->pixelDelta() : wheel->angleDelta();
            const int threshold = pixels ? 40 : 120;
            styleWheelRemainder_ += delta.y() != 0 ? delta.y() : delta.x();
            const int steps = styleWheelRemainder_ / threshold;
            styleWheelRemainder_ %= threshold;
            if (steps != 0) {
                const int maximum = int(compactStyleOrder_.size() - compactStyleCards_.size());
                browsingCompactStyles_ = true;
                compactStyleOffset_ = qBound(0, compactStyleOffset_ - steps, maximum);
                updateCompactStyles();
            }
            if (wheel->phase() == Qt::ScrollEnd) {
                styleWheelRemainder_ = 0;
            }
            wheel->accept();
            return true;
        }
    }
    if (expandedStyles_->isVisible() && !styleDialogActive_) {
        const bool inside = inStrip || widget == expandedStyles_ || expandedStyles_->isAncestorOf(widget);
        if (type == QEvent::MouseButtonPress) {
            // A card can ignore a right press, so Qt also delivers it to its parents.
            const auto point = static_cast<QMouseEvent*>(event)->globalPosition().toPoint();
            const bool overStyles = widget->window() == this
                && (styleStrip_->rect().contains(styleStrip_->mapFromGlobal(point))
                    || expandedStyles_->rect().contains(expandedStyles_->mapFromGlobal(point)));
            if (!inside && !overStyles) {
                setStyleListExpanded(false);
            }
        } else if (!inside && type == QEvent::FocusIn) {
            const auto reason = static_cast<QFocusEvent*>(event)->reason();
            if (reason != Qt::MouseFocusReason && reason != Qt::PopupFocusReason && reason != Qt::ActiveWindowFocusReason) {
                setStyleListExpanded(false);
            }
        } else if (type == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
            if (styleList_->cancelDrag()) return true;
            setStyleListExpanded(false);
            moreStyles_->setFocus();
            return true;
        } else if (type == QEvent::Resize && widget == centralWidget()) {
            positionExpandedStyles();
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void NotesWindow::updateTitle()
{
    exportWordOriginal_->setVisible(bool(wordNote_));
    const auto productName = QCoreApplication::applicationName();
    setWindowTitle(path_.isEmpty() ? productName + "[*]"
                                  : tr("%1[*] · %2").arg(name_, productName));
    setWindowModified(isNoteModified());
}

void NotesWindow::updateCount()
{
    const auto characters = (sourceMode_ ? sourceText() : editor_->toPlainText()).toUcs4();
    qsizetype count = 0;
    for (const auto character : characters) {
        count += !QChar::isSpace(character);
    }
    characterCount_->setText(tr("%1 字符").arg(count));
}

void NotesWindow::showEditorContextMenu(const QPoint& globalPos)
{
    if (sourceMode_) {
        return;
    }
    const auto content = ImageSize::selectionContent(editor_->textCursor());
    if (content.hasImages() && !content.hasText()) {
        auto* menu = new ImageContextMenu(ImageSize::selectionState(editor_->textCursor()),
            editor_->document()->isUndoAvailable(), editor_->document()->isRedoAvailable(),
            !editor_->document()->isEmpty(), this);
        const auto updateMenu = [this, menu] {
            menu->setSizeState(ImageSize::selectionState(editor_->textCursor()));
            menu->setHistoryState(editor_->document()->isUndoAvailable(), editor_->document()->isRedoAvailable());
        };
        connect(menu, &ImageContextMenu::widthCommitted, this, [this, updateMenu](double centimetres, bool lockRatio) {
            const auto updated = ImageSize::resize(editor_->textCursor(), centimetres, std::nullopt, lockRatio);
            editor_->setTextCursor(updated);
            updateMenu();
        });
        connect(menu, &ImageContextMenu::heightCommitted, this, [this, updateMenu](double centimetres, bool lockRatio) {
            const auto updated = ImageSize::resize(editor_->textCursor(), std::nullopt, centimetres, lockRatio);
            editor_->setTextCursor(updated);
            updateMenu();
        });
        connect(menu, &ImageContextMenu::editActionRequested, this, [this](EditorMenuAction action) {
            performEditorMenuAction(action);
        });
        connect(menu, &ImageContextMenu::moreSettingsRequested, this, [this] {
            auto* window = new ImageToolWindow(ImageSize::selectionState(editor_->textCursor()), this);
            const auto updateWindow = [this, window] {
                window->setSizeState(ImageSize::selectionState(editor_->textCursor()));
            };
            connect(window, &ImageToolWindow::widthCommitted, this, [this, updateWindow](double centimetres, bool lockRatio) {
                editor_->setTextCursor(ImageSize::resize(editor_->textCursor(), centimetres, std::nullopt, lockRatio));
                updateWindow();
            });
            connect(window, &ImageToolWindow::heightCommitted, this, [this, updateWindow](double centimetres, bool lockRatio) {
                editor_->setTextCursor(ImageSize::resize(editor_->textCursor(), std::nullopt, centimetres, lockRatio));
                updateWindow();
            });
            connect(window, &QDialog::finished, this, [this] {
                QTimer::singleShot(0, editor_, [this] { editor_->setFocus(); });
            });
            window->show();
            window->raise();
            window->activateWindow();
        });
        menu->showAt(globalPos);
        return;
    }
    const bool inTable = editor_->textCursor().currentTable() != nullptr;
    auto* menu = new InlineContextMenu(NoteStyles::inlineFormatState(editor_->textCursor()),
        editor_->document()->isUndoAvailable(), editor_->document()->isRedoAvailable(),
        !editor_->document()->isEmpty(), inTable, this);

    connect(menu, &InlineContextMenu::inlinePropertyRequested, this, [this, menu](InlineProperty property) {
        auto cursor = editor_->textCursor();
        if (!cursor.hasSelection()) {
            return;
        }
        const auto state = NoteStyles::inlineFormatState(cursor);
        bool active = false;
        switch (property) {
        case InlineProperty::Bold:
            active = state.bold == InlineFormatState::Toggle::On;
            break;
        case InlineProperty::Italic:
            active = state.italic == InlineFormatState::Toggle::On;
            break;
        case InlineProperty::Underline:
            active = state.underline == InlineFormatState::Toggle::On;
            break;
        case InlineProperty::Strike:
            active = state.strike == InlineFormatState::Toggle::On;
            break;
        case InlineProperty::Superscript:
            active = state.vertical == InlineFormatState::Vertical::Superscript;
            break;
        case InlineProperty::Subscript:
            active = state.vertical == InlineFormatState::Vertical::Subscript;
            break;
        }
        cursor = NoteStyles::transformInlineOverrides(cursor, [property, active](InlineOverride& overrides) {
            switch (property) {
            case InlineProperty::Bold:
                overrides.bold = !active;
                break;
            case InlineProperty::Italic:
                overrides.italic = !active;
                break;
            case InlineProperty::Underline:
                overrides.underline = !active;
                break;
            case InlineProperty::Strike:
                overrides.strike = !active;
                break;
            case InlineProperty::Superscript:
                overrides.vertical = active ? InlineOverride::Vertical::Normal : InlineOverride::Vertical::Superscript;
                break;
            case InlineProperty::Subscript:
                overrides.vertical = active ? InlineOverride::Vertical::Normal : InlineOverride::Vertical::Subscript;
                break;
            }
        });
        editor_->setTextCursor(cursor);
        menu->setFormatState(NoteStyles::inlineFormatState(editor_->textCursor()));
        menu->setHistoryState(editor_->document()->isUndoAvailable(), editor_->document()->isRedoAvailable());
    });

    const auto applyColor = [this, menu](bool background, const QColor& color) {
        auto cursor = NoteStyles::transformInlineOverrides(editor_->textCursor(), [background, color](InlineOverride& overrides) {
            if (background) {
                overrides.background = color.isValid() ? color : QColor();
            } else {
                overrides.color = color.isValid() ? color : QColor();
            }
        });
        editor_->setTextCursor(cursor);
        menu->setFormatState(NoteStyles::inlineFormatState(editor_->textCursor()));
        menu->setHistoryState(editor_->document()->isUndoAvailable(), editor_->document()->isRedoAvailable());
    };
    connect(menu, &InlineContextMenu::textColorRequested, this, [applyColor](const QColor& color) {
        applyColor(false, color);
    });
    connect(menu, &InlineContextMenu::backgroundColorRequested, this, [applyColor](const QColor& color) {
        applyColor(true, color);
    });
    connect(menu, &InlineContextMenu::clearFormattingRequested, this, [this, menu] {
        auto cursor = NoteStyles::clearInlineOverrides(editor_->textCursor());
        editor_->setTextCursor(cursor);
        menu->setFormatState(NoteStyles::inlineFormatState(editor_->textCursor()));
        menu->setHistoryState(editor_->document()->isUndoAvailable(), editor_->document()->isRedoAvailable());
    });
    connect(menu, &InlineContextMenu::editActionRequested, this, [this](EditorMenuAction action) {
        performEditorMenuAction(action);
    });
    connect(menu, &InlineContextMenu::tableOperationRequested, this, [this](TableOperation operation) {
        performTableOperation(operation);
    });
    menu->showAt(globalPos);
}

void NotesWindow::performEditorMenuAction(EditorMenuAction action)
{
    switch (action) {
    case EditorMenuAction::Undo:
        editor_->undo();
        break;
    case EditorMenuAction::Redo:
        editor_->redo();
        break;
    case EditorMenuAction::Cut:
        editor_->cut();
        break;
    case EditorMenuAction::Copy:
        editor_->copy();
        break;
    case EditorMenuAction::Paste:
        editor_->paste();
        break;
    case EditorMenuAction::Delete: {
        auto cursor = editor_->textCursor();
        if (cursor.hasSelection()) {
            cursor.removeSelectedText();
            editor_->setTextCursor(cursor);
        }
        break;
    }
    case EditorMenuAction::SelectAll:
        editor_->selectAll();
        break;
    }
    if (action == EditorMenuAction::Cut || action == EditorMenuAction::Paste || action == EditorMenuAction::Delete) {
        TableEdit::hideLayoutSpacers(*editor_->document());
    }
    QTimer::singleShot(0, editor_, [this] { editor_->setFocus(); });
}

void NotesWindow::updatePagePosition()
{
    const int page = editor_->visiblePage();
    const int count = qMax(1, editor_->document()->pageCount());
    pagePosition_->setText(tr("第 %1 页，共 %2 页").arg(page).arg(count));
    reviewPane_->setEditorPageInfo(page - 1, count);
}

void NotesWindow::closeEvent(QCloseEvent* event)
{
    event->setAccepted(confirmClose());
}
