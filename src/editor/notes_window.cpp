#include "notes_window.h"

#include "paged_editor.h"
#include "document/note_styles.h"
#include "document/word_note.h"
#include "style_dialog.h"
#include "latex/latex_compiler.h"
#include "review/review_pane.h"

#include <QAbstractTextDocumentLayout>
#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressDialog>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollBar>
#include <QSpinBox>
#include <QStringDecoder>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>

using NoteStyles::Style;

NotesWindow::NotesWindow(QWidget* parent)
    : QMainWindow(parent), editor_(new PagedEditor)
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

    auto* layoutTab = new QPushButton(tr("布局"), header);
    layoutTab->setObjectName("layoutTab");
    layoutTab->setCheckable(true);
    auto* stylesTab = new QPushButton(tr("样式"), header);
    stylesTab->setObjectName("stylesTab");
    stylesTab->setCheckable(true);
    auto* reviewTab = new QPushButton(tr("审阅"), header);
    reviewTab->setObjectName("reviewTab");
    reviewTab->setCheckable(true);
    auto* toolTabs = new QButtonGroup(header);
    toolTabs->setExclusive(false);
    toolTabs->addButton(layoutTab);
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
    editStatus_ = new QLabel(header);
    editStatus_->setObjectName("editStatus");
    editStatus_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    headerLayout->addWidget(menus, 0, Qt::AlignLeft | Qt::AlignVCenter);
    headerLayout->addWidget(layoutTab, 0, Qt::AlignVCenter);
    headerLayout->addWidget(stylesTab, 0, Qt::AlignVCenter);
    headerLayout->addWidget(reviewTab, 0, Qt::AlignVCenter);
    headerLayout->addStretch();
    headerLayout->addWidget(editStatus_);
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
    fileMenu->addSeparator();
    addCommand(fileMenu, tr("保存"), QKeySequence::Save, [this] { saveNote(); });
    addCommand(fileMenu, tr("另存为"), QKeySequence::SaveAs, [this] { saveNote(true); });
    fileMenu->addSeparator();
    fileMenu->addAction(tr("按模板导出 DOCX…"), this, &NotesWindow::exportWord);
    fileMenu->addAction(tr("导出 PDF…"), this, &NotesWindow::exportPdf);
    auto* undo = addCommand(editMenu, tr("撤销"), QKeySequence::Undo, [this] { editor_->undo(); });
    auto* redo = addCommand(editMenu, tr("重做"), QKeySequence::Redo, [this] { editor_->redo(); });
    undo->setEnabled(false);
    redo->setEnabled(false);
    editMenu->addSeparator();
    auto* editSource = editMenu->addAction(tr("编辑 LaTeX 源码…"), this, &NotesWindow::editLatex);
    auto* removeBreak = editMenu->addAction(tr("移除段前分页符"), this, [this] {
        NoteStyles::setPageBreak(editor_->textCursor(), false);
        editor_->setFocus();
    });
    connect(editor_->document(), &QTextDocument::modificationChanged, this, &NotesWindow::updateTitle);

    auto* layoutTools = new QWidget(frame);
    layoutTools->setObjectName("layoutTools");
    auto* layoutRow = new QHBoxLayout(layoutTools);
    layoutRow->setContentsMargins(24, 12, 24, 12);
    auto* breaksButton = new QPushButton(tr("分隔符"), layoutTools);
    breaksButton->setObjectName("layoutBreaks");
    auto* breaksMenu = new QMenu(breaksButton);
    auto* insertBreak = breaksMenu->addAction(tr("分页符"), this, [this] {
        editor_->setTextCursor(NoteStyles::insertPageBreak(editor_->textCursor()));
        editor_->setFocus();
        editor_->ensureCursorVisible();
    });
    insertBreak->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_Return), QKeySequence(Qt::CTRL | Qt::Key_Enter)});
    insertBreak->setShortcutVisibleInContextMenu(true);
    addAction(insertBreak);
    breaksButton->setMenu(breaksMenu);
    layoutRow->addWidget(breaksButton);
    layoutRow->addStretch();
    layout->addWidget(layoutTools);
    layoutTools->hide();
    connect(layoutTab, &QPushButton::toggled, layoutTools, &QWidget::setVisible);

    auto* formatting = new QWidget(frame);
    formatting->setObjectName("styleGallery");
    auto* panel = new QHBoxLayout(formatting);
    panel->setContentsMargins(24, 8, 24, 8);
    auto* strip = new QFrame(formatting);
    strip->setObjectName("styleStrip");
    auto* gallery = new QHBoxLayout(strip);
    gallery->setContentsMargins(3, 3, 0, 3);
    gallery->setSpacing(2);
    panel->addWidget(strip);
    panel->addStretch();

    styleMenu_ = new QMenu(strip);
    styleMenu_->setObjectName("allStyles");
    styleMenu_->setAttribute(Qt::WA_NoMouseReplay);
    auto* menuContents = new QWidget(styleMenu_);
    auto* popupLayout = new QVBoxLayout(menuContents);
    popupLayout->setContentsMargins(4, 4, 4, 4);
    styleGrid_ = new QGridLayout;
    styleGrid_->setSpacing(4);
    popupLayout->addLayout(styleGrid_);
    auto* menuAction = new QWidgetAction(styleMenu_);
    menuAction->setDefaultWidget(menuContents);
    styleMenu_->addAction(menuAction);
    styleCards_ = new QButtonGroup(formatting);
    styleCards_->setExclusive(false);
    auto addStyleCard = [&](Style style, const QString& label) {
        auto* card = createStyleCard(menuContents, label, style == Style::Checklist);
        card->setProperty("styleId", int(style));
        styleCards_->addButton(card, int(style));
    };
    addStyleCard(Style::Body, tr("正文"));
    addStyleCard(Style::Title, tr("标题"));
    addStyleCard(Style::Subtitle, tr("副标题"));
    addStyleCard(Style::Heading, tr("小标题"));
    addStyleCard(Style::Note, tr("落款"));
    addStyleCard(Style::Checklist, tr("编号清单"));
    addStyleCard(Style::NoSpacing, tr("无间隔"));
    for (int level = 2; level <= 9; ++level) {
        addStyleCard(static_cast<Style>(int(Style::Heading2) + level - 2), tr("标题 %1").arg(level));
    }
    addStyleCard(Style::Quote, tr("引用"));
    addStyleCard(Style::IntenseQuote, tr("明显引用"));
    addStyleCard(Style::ListParagraph, tr("列表段落"));
    for (int index = 0; index < 3; ++index) {
        auto* card = createStyleCard(strip, {});
        gallery->addWidget(card);
        compactStyleCards_.append(card);
        connect(card, &QPushButton::clicked, this, [this, card] {
            applySelectedStyle(card->property("styleId").toInt());
        });
    }
    auto* more = new QToolButton(strip);
    more->setObjectName("moreStyles");
    more->setAccessibleName(tr("更多样式"));
    more->setToolTip(tr("更多样式"));
    more->setArrowType(Qt::DownArrow);
    more->setFixedSize(27, 54);
    gallery->addWidget(more);
    connect(more, &QToolButton::clicked, this, [this, strip] {
        styleMenu_->popup(strip->mapToGlobal(strip->rect().bottomLeft() + QPoint(0, 1)));
    });

    auto* createStyle = new QPushButton(tr("创建样式…"), menuContents);
    createStyle->setObjectName("createStyle");
    connect(createStyle, &QPushButton::clicked, this, [this] {
        editStyle(-1);
    });
    auto* clearStyle = new QPushButton(tr("清除样式"), menuContents);
    clearStyle->setObjectName("clearStyle");
    connect(clearStyle, &QPushButton::clicked, this, [this] {
        styleMenu_->hide();
        NoteStyles::clearStyle(editor_->textCursor(), wordNote_ ? wordNote_->styleForApplication(Style::Body) : QString{});
        editor_->setFocus();
    });
    auto* styleActions = new QHBoxLayout;
    styleActions->addWidget(createStyle);
    styleActions->addWidget(clearStyle);
    styleActions->addStretch();
    popupLayout->addLayout(styleActions);
    layout->addWidget(formatting);
    formatting->hide();
    connect(stylesTab, &QPushButton::toggled, formatting, &QWidget::setVisible);
    connect(stylesTab, &QPushButton::toggled, this, [this](bool visible) {
        if (!visible) {
            styleMenu_->hide();
        }
    });
    connect(styleCards_, &QButtonGroup::idClicked, this, &NotesWindow::applySelectedStyle);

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

    auto* previewOptions = addReviewGroup(tr("预览"));
    auto* reviewChoices = new QButtonGroup(reviewTools);
    auto* sourceReview = addReviewChoice(previewOptions, reviewChoices, tr("LaTeX 源码"), "reviewShowSource");
    addReviewChoice(previewOptions, reviewChoices, tr("PDF 渲染"), "reviewShowPdf", true);
    previewOptions->addSpacing(5);
    auto* compare = new QCheckBox(tr("并排对比"), reviewTools);
    compare->setObjectName("reviewCompare");
    compare->setChecked(true);
    previewOptions->addWidget(compare);
    auto* followEditor = new QCheckBox(tr("跟随编辑"), reviewTools);
    followEditor->setObjectName("reviewScrollSync");
    followEditor->setChecked(true);
    followEditor->setToolTip(tr("滚动左侧编辑区时，右侧预览跟随到对应位置"));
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
    auto* returnToEditor = new QPushButton(tr("返回编辑"), reviewTools);
    returnToEditor->setObjectName("returnToEditor");
    reviewLayout->addWidget(returnToEditor, 0, Qt::AlignBottom);
    layout->addWidget(reviewTools);

    auto* workspace = new QWidget(frame);
    workspace->setObjectName("reviewWorkspace");
    auto* columns = new QHBoxLayout(workspace);
    columns->setContentsMargins(0, 0, 0, 0);
    columns->setSpacing(5);
    paperView_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    columns->addWidget(paperView_, 1);
    reviewPane_ = new ReviewPane(*editor_->document(), workspace);
    reviewPane_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    connect(paperView_, &PaperView::paperViewportChanged, reviewPane_, &ReviewPane::setEditorViewport);
    connect(reviewPane_, &ReviewPane::editorZoomRequested, paperView_, &PaperView::changeZoom);
    connect(reviewPane_, &ReviewPane::editorPanRequested, paperView_, &PaperView::panHorizontally);
    connect(reviewChoices, &QButtonGroup::buttonClicked, reviewPane_, [this, sourceReview] {
        const bool source = sourceReview->isChecked();
        reviewPane_->setView(source ? ReviewPane::View::Source : ReviewPane::View::Pdf);
    });
    connect(pageModes, &QButtonGroup::buttonClicked, reviewPane_, [this, scrolledPages] {
        const auto mode = scrolledPages->isChecked() ? PageMode::Continuous : PageMode::SinglePage;
        paperView_->setPageMode(mode);
        reviewPane_->setPageMode(mode);
        updatePagePosition();
    });
    connect(reviewPane_, &ReviewPane::editorPageRequested, paperView_, &PaperView::showPage);
    connect(followEditor, &QCheckBox::toggled, reviewPane_, &ReviewPane::setScrollSync);
    const auto zoom = [this, compare, followEditor, reviewTab](int steps) {
        if (reviewTab->isChecked()) {
            if (compare->isChecked() && followEditor->isChecked()) {
                paperView_->changeZoom(steps);
                return;
            }
            const auto* focus = QApplication::focusWidget();
            if (!compare->isChecked() || focus == reviewPane_ || reviewPane_->isAncestorOf(focus)
                || reviewPane_->pdfControls()->isAncestorOf(focus)) {
                reviewPane_->changeZoom(steps);
                return;
            }
        }
        paperView_->changeZoom(steps);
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
    layout->addWidget(workspace, 1);
    reviewPane_->hide();
    reviewTools->hide();

    const auto updateCommands = [this, reviewTab, compare, undo, redo, editSource, insertBreak, removeBreak] {
        const bool canEdit = !reviewTab->isChecked() || compare->isChecked();
        undo->setEnabled(canEdit && editor_->document()->isUndoAvailable());
        redo->setEnabled(canEdit && editor_->document()->isRedoAvailable());
        editSource->setEnabled(canEdit);
        insertBreak->setEnabled(canEdit);
        removeBreak->setEnabled(canEdit && NoteStyles::hasPageBreak(editor_->textCursor().block()));
    };
    connect(editor_, &QTextEdit::undoAvailable, this, updateCommands);
    connect(editor_, &QTextEdit::redoAvailable, this, updateCommands);
    connect(editor_, &QTextEdit::cursorPositionChanged, this, updateCommands);
    connect(editor_, &QTextEdit::textChanged, this, updateCommands);
    const auto updateWorkspace = [=, this] {
        const bool reviewing = reviewTab->isChecked();
        const bool comparing = reviewing && compare->isChecked();
        reviewTools->setVisible(reviewing);
        paperView_->setVisible(!reviewing || comparing);
        pagePosition_->setVisible(!reviewing || comparing);
        followEditor->setEnabled(comparing);
        reviewPane_->setComparing(comparing);
        reviewPane_->setActive(reviewing);
        updateCommands();
    };
    connect(reviewTab, &QPushButton::toggled, this, [this, updateWorkspace](bool reviewing) {
        updateWorkspace();
        if (!reviewing) {
            editor_->setFocus();
        }
    });
    connect(compare, &QCheckBox::toggled, this, updateWorkspace);
    connect(returnToEditor, &QPushButton::clicked, this, [reviewTab] { reviewTab->setChecked(false); });
    connect(editor_, &QTextEdit::textChanged, reviewPane_, &ReviewPane::noteChanged);

    auto* footer = new QWidget(frame);
    footer->setObjectName("footer");
    footer->setFixedHeight(34);
    auto* footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(26, 0, 26, 0);
    pagePosition_ = new QLabel(footer);
    pagePosition_->setObjectName("editorPagePosition");
    characterCount_ = new QLabel(footer);
    footerLayout->addWidget(pagePosition_);
    footerLayout->addStretch();
    footerLayout->addWidget(reviewPane_->pdfControls());
    footerLayout->addWidget(characterCount_);
    layout->addWidget(footer);
    connect(editor_, &QTextEdit::textChanged, this, &NotesWindow::updateCount);
    connect(editor_, &QTextEdit::textChanged, this, &NotesWindow::updateStyleGallery);
    connect(editor_, &QTextEdit::selectionChanged, this, &NotesWindow::updateStyleGallery);
    connect(editor_, &QTextEdit::cursorPositionChanged, this, &NotesWindow::updateStyleGallery);
    connect(editor_, &QTextEdit::cursorPositionChanged, this, &NotesWindow::updatePagePosition);
    connect(editor_->verticalScrollBar(), &QScrollBar::valueChanged, this, &NotesWindow::updatePagePosition);
    connect(editor_, &QTextEdit::textChanged, this, &NotesWindow::updatePagePosition, Qt::QueuedConnection);
    connect(editor_->document()->documentLayout(), &QAbstractTextDocumentLayout::pageCountChanged,
            this, &NotesWindow::updatePagePosition, Qt::QueuedConnection);

    setStyleSheet(QStringLiteral(R"css(
        QWidget { color: #253431; }
        QWidget#header { background: #f8faf8; border-bottom: 1px solid #e3e9e4; }
        QLabel#editStatus { color: #506962; font-size: 12px; }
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
        QPushButton#layoutTab, QPushButton#stylesTab, QPushButton#reviewTab, QPushButton#returnToEditor,
        QPushButton#createStyle, QPushButton#clearStyle {
            background: transparent; border: 1px solid transparent;
            border-radius: 6px; padding: 5px 10px; font-size: 13px;
        }
        QPushButton#layoutTab:hover, QPushButton#stylesTab:hover, QPushButton#reviewTab:hover,
        QPushButton#returnToEditor:hover, QPushButton#createStyle:hover, QPushButton#clearStyle:hover {
            background: #eaf1ec;
        }
        QPushButton#layoutTab:checked, QPushButton#stylesTab:checked, QPushButton#reviewTab:checked {
            background: #deece4; color: #244b3f;
        }
        QPushButton#layoutTab:focus, QPushButton#stylesTab:focus, QPushButton#reviewTab:focus,
        QPushButton#returnToEditor:focus, QPushButton#createStyle:focus, QPushButton#clearStyle:focus {
            border-color: #528475;
        }
        QWidget#layoutTools { background: #f8faf8; border-bottom: 1px solid #e3e9e4; }
        QPushButton#layoutBreaks {
            background: #fffefa; border: 1px solid #dbe4de;
            border-radius: 6px; padding: 6px 24px 6px 10px; font-size: 13px;
        }
        QPushButton#layoutBreaks:hover { background: #eaf1ec; }
        QPushButton#layoutBreaks:focus { border-color: #528475; }
        QPushButton#layoutBreaks::menu-indicator {
            subcontrol-origin: padding; subcontrol-position: right center; right: 7px;
        }
        QWidget#styleGallery { background: #f8faf8; border-bottom: 1px solid #e3e9e4; }
        QFrame#styleStrip { background: #ffffff; border: 1px solid #dbe4de; border-radius: 6px; }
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
        QPushButton#reviewPreviousPage:hover, QPushButton#reviewNextPage:hover { background: #e3ede7; }
        QPushButton#reviewPreviousPage:disabled, QPushButton#reviewNextPage:disabled { color: #77847e; }
        QSpinBox#reviewPageNumber {
            background: #fffefa; color: #253431; border: 1px solid #c9d7cf;
            border-radius: 4px; padding: 3px 5px; min-width: 54px;
        }
        QWidget#reviewTools QPushButton:checked { background: #deece4; color: #244b3f; }
        QWidget#reviewTools QPushButton:disabled { color: #84918a; background: transparent; }
        QWidget#reviewTools QPushButton:focus, QPushButton#reviewRetry:focus { border-color: #528475; }
        QWidget#reviewPdfPanel { background: #f4f7f4; }
        QPdfView#reviewPdf { background: #eaf0ec; }
        QLabel#reviewPdfStatus { color: #506962; font-size: 12px; }
        QWidget#reviewWorkspace { background: #e3e9e4; }
        QPlainTextEdit#reviewSource {
            background: #f4f7f4; color: #22342e;
            selection-background-color: #d8eae0; selection-color: #17352b;
        }
        QScrollBar:vertical { background: #fffefa; width: 11px; margin: 0 2px; }
        QScrollBar::handle:vertical { background: #cbd8d0; border-radius: 3px; min-height: 24px; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
        QGraphicsView#writingArea QScrollBar:horizontal, QPdfView#reviewPdf QScrollBar:horizontal {
            background: #f4f7f4; height: 10px;
        }
        QGraphicsView#writingArea QScrollBar::handle:horizontal, QPdfView#reviewPdf QScrollBar::handle:horizontal {
            background: #cbd8d0; border-radius: 3px; min-width: 24px;
        }
        QGraphicsView#writingArea QScrollBar::add-line:horizontal, QGraphicsView#writingArea QScrollBar::sub-line:horizontal,
        QPdfView#reviewPdf QScrollBar::add-line:horizontal, QPdfView#reviewPdf QScrollBar::sub-line:horizontal { width: 0; }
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

    if (NoteStyles::loadExample(*editor_->document())) {
        finishLoad({}, tr("文档归档记录"));
    } else {
        createNote();
    }
}

NotesWindow::~NotesWindow() = default;

void NotesWindow::createNote()
{
    if (confirmClose()) {
        wordNote_.reset();
        NoteStyles::loadPlainText(*editor_->document(), {});
        finishLoad({}, tr("未命名笔记"));
    }
}

void NotesWindow::openNote()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("打开笔记"), path_,
        tr("可编辑文档 (*.docx *.tex *.txt);;Word 文档 (*.docx);;LaTeX 笔记 (*.tex);;文本笔记 (*.txt)"));
    if (path.isEmpty() || !confirmClose()) {
        return;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, tr("无法打开笔记"), file.errorString());
        return;
    }
    const QByteArray bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        QMessageBox::warning(this, tr("无法打开笔记"), file.errorString());
        return;
    }
    const QFileInfo info(path);
    if (info.suffix().compare(QStringLiteral("docx"), Qt::CaseInsensitive) == 0) {
        QString error;
        auto word = WordNote::open(bytes, *editor_->document(), error);
        if (!word) {
            QMessageBox::warning(this, tr("无法打开 Word 文档"), error);
            return;
        }
        wordNote_ = std::move(word);
        finishLoad(path, info.completeBaseName());
        if (wordNote_->hasUnmappedContent()) {
            QMessageBox::information(this, tr("已打开 Word 原稿"),
                tr("有些样式或对象目前只能保留在 Word 原稿中，编辑区只显示可识别的正文。"));
        }
        return;
    }
    QStringDecoder decoder(QStringDecoder::Utf8, QStringConverter::Flag::Stateless);
    const QString text = decoder.decode(bytes);
    if (decoder.hasError()) {
        QMessageBox::warning(this, tr("无法打开笔记"), tr("请选择 UTF-8 编码的文本文件。"));
        return;
    }

    if (info.suffix().compare(QStringLiteral("tex"), Qt::CaseInsensitive) == 0) {
        if (!NoteStyles::fromLatex(*editor_->document(), text)) {
            QMessageBox::warning(this, tr("无法打开笔记"), tr("请选择该版本 MedleyStew 保存的 LaTeX 笔记。"));
            return;
        }
    } else {
        NoteStyles::loadPlainText(*editor_->document(), text);
    }
    wordNote_.reset();
    finishLoad(path, info.completeBaseName());
}

bool NotesWindow::saveNote(bool choosePath)
{
    QString path = path_;
    bool saveWord = wordNote_ && QFileInfo(path).suffix().compare(QStringLiteral("docx"), Qt::CaseInsensitive) == 0;
    if (choosePath || (!saveWord && QFileInfo(path).suffix().compare(QStringLiteral("tex"), Qt::CaseInsensitive) != 0)) {
        const QString folder = path_.isEmpty() ? QString{} : QFileInfo(path_).absolutePath();
        const QString latexFilter = tr("LaTeX 笔记 (*.tex)");
        const QString wordFilter = tr("Word 原稿 (*.docx)");
        QFileDialog dialog(this, tr("保存笔记"), folder, saveWord ? wordFilter + QStringLiteral(";;") + latexFilter : latexFilter);
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.selectFile(name_);
        if (dialog.exec() != QDialog::Accepted) {
            return false;
        }
        path = dialog.selectedFiles().first();
        if (QFileInfo(path).suffix().isEmpty()) {
            path += dialog.selectedNameFilter() == wordFilter ? QStringLiteral(".docx") : QStringLiteral(".tex");
        }
        saveWord = wordNote_ && QFileInfo(path).suffix().compare(QStringLiteral("docx"), Qt::CaseInsensitive) == 0;
        if (!saveWord && QFileInfo(path).suffix().compare(QStringLiteral("tex"), Qt::CaseInsensitive) != 0) {
            QMessageBox::warning(this, tr("无法保存笔记"), tr("请选择与保存格式对应的文件扩展名。"));
            return false;
        }
    }

    QString error;
    if (!saveWord && wordNote_ && wordNote_->hasUnmappedContent()) {
        QMessageBox::warning(this, tr("无法另存为 LaTeX"), tr("该原稿含有尚未映射的内容。请保存为原格式 DOCX。"));
        return false;
    }
    const QByteArray bytes = saveWord ? wordNote_->save(*editor_->document(), error)
                                      : NoteStyles::toLatex(*editor_->document()).toUtf8();
    if (bytes.isEmpty()) {
        QMessageBox::warning(this, tr("无法保存笔记"), error);
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        QMessageBox::warning(this, tr("无法保存笔记"), file.errorString());
        return false;
    }

    path_ = path;
    if (!saveWord) {
        wordNote_.reset();
    }
    name_ = QFileInfo(path).completeBaseName();
    editor_->document()->setModified(false);
    updateTitle();
    reviewPane_->noteSaved();
    return true;
}

void NotesWindow::exportWord()
{
    if (wordNote_ && wordNote_->hasUnmappedContent()) {
        QMessageBox::warning(this, tr("无法按模板导出"), tr("该原稿含有尚未映射的内容。请保存为原格式 DOCX。"));
        return;
    }
    const auto suggested = QFileInfo(path_).dir().filePath(name_ + QStringLiteral("-Word.docx"));
    auto path = QFileDialog::getSaveFileName(this, tr("按模板导出 DOCX"), suggested, tr("Word 文档 (*.docx)"));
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
    const auto bytes = WordNote::exportWithTemplate(*editor_->document(), error);
    QSaveFile file(path);
    if (bytes.isEmpty() || !file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        QMessageBox::warning(this, tr("无法导出 Word 文档"), bytes.isEmpty() ? error : file.errorString());
    }
}

void NotesWindow::exportPdf()
{
    QFileDialog destination(this, tr("导出 PDF"), QFileInfo(path_).absolutePath(), tr("PDF 文件 (*.pdf)"));
    destination.setAcceptMode(QFileDialog::AcceptSave);
    destination.setDefaultSuffix(QStringLiteral("pdf"));
    destination.selectFile(name_ + QStringLiteral(".pdf"));
    if (destination.exec() != QDialog::Accepted) {
        return;
    }
    const auto outputPath = destination.selectedFiles().first();
    if (QFileInfo(outputPath).suffix().compare(QStringLiteral("pdf"), Qt::CaseInsensitive) != 0) {
        QMessageBox::warning(this, tr("无法导出 PDF"), tr("请使用 .pdf 文件扩展名。"));
        return;
    }

    const auto source = NoteStyles::toLatex(*editor_->document()).toUtf8();
    QByteArray pdf;
    QString error;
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
    QTimer::singleShot(0, &progress, [&] { compiler.compile(source, LatexCompiler::Job::Export); });
    if (progress.exec() != QDialog::Accepted) {
        return;
    }
    if (pdf.isEmpty()) {
        QMessageBox::warning(this, tr("无法导出 PDF"), error);
        return;
    }
    QSaveFile output(outputPath);
    if (!output.open(QIODevice::WriteOnly) || output.write(pdf) != pdf.size() || !output.commit()) {
        QMessageBox::warning(this, tr("无法导出 PDF"), output.errorString());
    }
}

bool NotesWindow::confirmClose()
{
    if (!editor_->document()->isModified()) {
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

void NotesWindow::finishLoad(const QString& path, const QString& name)
{
    path_ = path;
    name_ = name;
    editor_->moveCursor(QTextCursor::Start);
    editor_->resetPageLayout();
    editor_->document()->clearUndoRedoStacks();
    editor_->document()->setModified(false);
    updateTitle();
    updateCount();
    updateStyleGallery();
    updatePagePosition();
    reviewPane_->reset();
    if (paperView_->isVisibleTo(this)) {
        editor_->setFocus();
    }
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
        styleMenu_->hide();
        QMenu menu(this);
        auto* modify = menu.addAction(tr("修改样式…"));
        if (menu.exec(position) == modify) {
            editStyle(id);
        }
    });
    return card;
}

void NotesWindow::editStyle(int id)
{
    styleMenu_->hide();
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
    editor_->setFocus();
}

void NotesWindow::editLatex()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("LaTeX 源码"));
    dialog.resize(760, 570);
    auto* layout = new QVBoxLayout(&dialog);
    auto* source = new QPlainTextEdit(&dialog);
    const auto original = NoteStyles::toLatex(*editor_->document());
    source->setPlainText(original);
    source->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    layout->addWidget(source);
    auto cursor = source->document()->find(QStringLiteral("\\begin{document}"));
    cursor.movePosition(QTextCursor::NextBlock);
    source->setTextCursor(cursor);
    auto* buttons = new QDialogButtonBox(&dialog);
    auto* apply = buttons->addButton(tr("应用到笔记"), QDialogButtonBox::AcceptRole);
    buttons->addButton(tr("关闭"), QDialogButtonBox::RejectRole);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(apply, &QPushButton::clicked, &dialog, [&] {
        const auto revised = source->toPlainText();
        if (revised != original && !NoteStyles::fromLatex(*editor_->document(), revised, true)) {
            QMessageBox::warning(&dialog, tr("无法应用源码"), tr("请保留模板定义，并使用笔记支持的段落命令。"));
            return;
        }
        dialog.accept();
    });
    layout->addWidget(buttons);
    dialog.exec();
}

void NotesWindow::applySelectedStyle(int id)
{
    styleMenu_->hide();
    auto cursor = editor_->textCursor();
    const auto style = NoteStyles::styleSettings(*editor_->document(), id).base;
    NoteStyles::applyStyle(cursor, style, wordNote_ ? wordNote_->styleForApplication(style) : QString{}, id);
    editor_->setTextCursor(cursor);
    editor_->setFocus();
    updateStyleGallery();
}

void NotesWindow::updateStyleGallery()
{
    const auto cursor = editor_->textCursor();
    auto block = editor_->document()->findBlock(cursor.selectionStart());
    const int selected = NoteStyles::styleIdOf(block);
    bool mixed = false;
    if (cursor.hasSelection()) {
        for (block = block.next(); block.isValid() && block.position() < cursor.selectionEnd(); block = block.next()) {
            if (NoteStyles::styleIdOf(block) != selected) {
                mixed = true;
                break;
            }
        }
    }
    const auto styles = NoteStyles::documentStyles(*editor_->document());
    for (auto* card : styleCards_->buttons()) {
        const int id = styleCards_->id(card);
        if (id > int(Style::ListParagraph) && !styles.contains(id)) {
            styleCards_->removeButton(card);
            card->hide();
            card->deleteLater();
        }
    }
    for (auto it = styles.cbegin(); it != styles.cend(); ++it) {
        if (!styleCards_->button(it.key())) {
            auto* card = createStyleCard(styleGrid_->parentWidget(), it->name, it->base == Style::Checklist);
            card->setProperty("styleId", it.key());
            styleCards_->addButton(card, it.key());
        }
    }
    QList<int> availableIds;
    for (auto* card : styleCards_->buttons()) {
        const int id = styleCards_->id(card);
        const auto found = styles.constFind(id);
        const auto cardStyle = found == styles.cend() ? static_cast<Style>(id) : found->base;
        const bool available = !wordNote_ || cardStyle == Style::Body || wordNote_->containsStyle(cardStyle) || id == selected || found != styles.cend();
        card->setChecked(!mixed && id == selected);
        if (available) {
            availableIds.append(id);
            auto* sample = card->findChild<QLabel*>("styleSample");
            const auto format = found == styles.cend()
                ? NoteStyles::previewFormat(cardStyle, NoteStyles::headingStyle(*editor_->document()))
                : NoteStyles::characterFormat(found.value());
            auto font = format.font();
            font.setPointSizeF(qMin(font.pointSizeF(), 22.0));
            sample->setFont(font);
            sample->setStyleSheet(QStringLiteral("color: %1").arg(format.foreground().color().name()));
            if (found != styles.cend()) {
                card->setAccessibleName(found->name);
            } else if (id == int(Style::Heading)) {
                card->setAccessibleName(wordNote_ && wordNote_->styleForApplication(Style::Heading) == u"Heading1" ? tr("标题 1") : tr("小标题"));
            } else {
                card->setAccessibleName(card->property("defaultName").toString());
            }
            card->setToolTip(card->accessibleName());
            auto* label = card->findChild<QLabel*>("styleName");
            label->setText(label->fontMetrics().elidedText(card->accessibleName(), Qt::ElideRight, card->width() - 10));
        }
    }
    if (availableIds != visibleStyleIds_) {
        for (auto* card : styleCards_->buttons()) {
            styleGrid_->removeWidget(card);
            card->hide();
        }
        for (int index = 0; index < availableIds.size(); ++index) {
            auto* card = styleCards_->button(availableIds.at(index));
            styleGrid_->addWidget(card, index / 4, index % 4);
            card->show();
        }
        visibleStyleIds_ = availableIds;
    }
    QList<int> quickIds;
    for (const auto common : {Style::Body, Style::Heading, Style::Title}) {
        if (availableIds.contains(static_cast<int>(common))) {
            quickIds.append(static_cast<int>(common));
        }
    }
    for (int id : availableIds) {
        if (quickIds.size() == compactStyleCards_.size()) {
            break;
        }
        if (!quickIds.contains(id)) {
            quickIds.append(id);
        }
    }
    if (!mixed && !quickIds.isEmpty() && availableIds.contains(selected) && !quickIds.contains(selected)) {
        quickIds.last() = selected;
    }
    for (int index = 0; index < compactStyleCards_.size(); ++index) {
        auto* card = compactStyleCards_.at(index);
        card->setVisible(index < quickIds.size());
        if (index >= quickIds.size()) {
            continue;
        }
        const int id = quickIds.at(index);
        const auto* original = styleCards_->button(id);
        const auto* originalSample = original->findChild<QLabel*>("styleSample");
        auto* quickSample = card->findChild<QLabel*>("styleSample");
        card->setProperty("styleId", id);
        card->setAccessibleName(original->accessibleName());
        card->setChecked(original->isChecked());
        quickSample->setFont(originalSample->font());
        quickSample->setText(originalSample->text());
        quickSample->setStyleSheet(originalSample->styleSheet());
        card->setToolTip(original->accessibleName());
        card->findChild<QLabel*>("styleName")->setText(original->findChild<QLabel*>("styleName")->text());
    }
}

void NotesWindow::updateTitle()
{
    const auto productName = QCoreApplication::applicationName();
    setWindowTitle(path_.isEmpty() ? productName + "[*]"
                                  : tr("%1[*] · %2").arg(name_, productName));
    const bool modified = editor_->document()->isModified();
    setWindowModified(modified);
    editStatus_->setText(modified ? tr("有未保存更改") : path_.isEmpty() ? QString{} : tr("已保存"));
}

void NotesWindow::updateCount()
{
    const auto characters = editor_->toPlainText().toUcs4();
    qsizetype count = 0;
    for (const auto character : characters) {
        count += !QChar::isSpace(character);
    }
    characterCount_->setText(tr("%1 字符").arg(count));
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
