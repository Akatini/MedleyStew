#pragma once

#include "document/project_files.h"

#include <QList>
#include <QMap>
#include <QMainWindow>
#include <QPoint>
#include <QRect>
#include <QString>
#include <memory>

class QButtonGroup;
class QCheckBox;
class QAction;
class QCloseEvent;
class QShowEvent;
class QFrame;
class QLabel;
class QMimeData;
class LatexSourceEditor;
class MedleyFile;
class PagedEditor;
class PageHeaderFooterPanel;
class ParagraphHoverPalette;
class PaperView;
class QPushButton;
class ReviewPane;
class ToolPane;
class ToolPaneDock;
enum class EditorMenuAction;
enum class TableOperation;
class QToolButton;
class StyleCardList;
class WordNote;

class NotesWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit NotesWindow(QWidget* parent = nullptr);
    ~NotesWindow() override;

signals:
    void editorModeChanged();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    void createNote();
    void openNote();
    void openLatexFolder();
    void importLatexProject(const QString& path);
    void loadLatexDocument(MedleyFile note, const QString& path, const QString& name, bool preserveSource);
    bool saveNote(bool choosePath = false);
    void insertImage();
    void pasteImage(const QMimeData* data);
    void insertImageBytes(const QByteArray& bytes, const QMimeData* clipboard = nullptr);
    void editImage();
    void exportWord(bool preserveOriginal);
    void exportLatexProject(bool asZip);
    void exportPdf();
    bool confirmClose();
    void finishLoad(const QString& path, const QString& name, const QString* rawSource = nullptr);
    enum class GalleryCategory { Paragraph, Picture, Table };
    void editStyle(int id);
    void editImageStyle(int id);
    void editTableStyle(int id);
    void setGalleryCategory(GalleryCategory category);
    void insertTable();
    void performTableOperation(TableOperation operation);
    int selectedGalleryStyle() const;
    QPushButton* createStyleCard(QWidget* parent, const QString& label, bool numbered = false);
    void switchEditor(bool source);
    void setEditorMode(bool source);
    bool applySourceToPage(bool explainFailure = true);
    bool isNoteModified() const;
    QString sourceText() const;
    QString latexForOutput() const;
    void focusEditor(Qt::FocusReason reason = Qt::OtherFocusReason);
    void applySelectedStyle(int id);
    void updateTitle();
    void updateCount();
    void updateStyleGallery();
    void updateCompactStyles();
    void positionExpandedStyles();
    void setStyleListExpanded(bool expanded);
    void restoreDockedModules();
    void placeDockedModule(ToolPane* pane, int side, int index = -1);
    void dockToolPane(ToolPane* pane, int side, int index = -1);
    void removeToolPaneFromDock(ToolPane* pane);
    void setToolPaneDockSide(ToolPane* pane, int side);
    void refreshModuleDockHandles();
    void updateModuleDockOverlayGeometry();
    void setModuleDockWidth(int side, int desiredWidth, bool allowCollapse = false);
    void finishModuleDockResize();
    void clampModuleDockWidths();
    void toggleModuleDock(int side);
    void showToolPaneMenu(ToolPane* pane, const QPoint& globalPos);
    void createToolPaneOverlays();
    QRect toolPaneWorkspaceRect() const;
    void updateToolPaneOverlayGeometry();
    void beginToolPaneDrag(ToolPane* pane, const QPoint& globalPos);
    void moveToolPaneDrag(const QPoint& globalPos);
    void finishToolPaneDrag(const QPoint& globalPos);
    void endToolPaneDrag();
    void refreshParagraphHoverPalette();
    void updateParagraphHoverPalette();
    void toggleParagraphHoverPalette();
    void closeParagraphHoverPalette();
    void positionParagraphHoverPalette();
    void showEditorContextMenu(const QPoint& globalPos);
    void performEditorMenuAction(EditorMenuAction action);
    void updatePagePosition();

    ProjectFiles resources_;
    PagedEditor* editor_;
    PageHeaderFooterPanel* pageHeaderFooterPanel_ = nullptr;
    LatexSourceEditor* sourceEditor_ = nullptr;
    PaperView* paperView_ = nullptr;
    ReviewPane* reviewPane_ = nullptr;
    QButtonGroup* styleCards_ = nullptr;
    QFrame* styleStrip_ = nullptr;
    QFrame* expandedStyles_ = nullptr;
    QFrame* paragraphHoverControl_ = nullptr;
    ParagraphHoverPalette* paragraphHoverPalette_ = nullptr;
    QWidget* reviewWorkspace_ = nullptr;
    ToolPaneDock* leftModules_ = nullptr;
    ToolPaneDock* rightModules_ = nullptr;
    QToolButton* leftModuleHandle_ = nullptr;
    QToolButton* rightModuleHandle_ = nullptr;
    QFrame* leftDockResize_ = nullptr;
    QFrame* rightDockResize_ = nullptr;
    QList<ToolPane*> toolPanes_;
    StyleCardList* styleList_ = nullptr;
    QToolButton* moreStyles_ = nullptr;
    QList<QPushButton*> compactStyleCards_;
    QList<int> visibleStyleIds_;
    QList<int> compactStyleOrder_;
    int compactStyleOffset_ = 0;
    int styleWheelRemainder_ = 0;
    bool styleWheelInPixels_ = false;
    bool browsingCompactStyles_ = false;
    bool styleDialogActive_ = false;
    QWidget* toolPaneSnapLeft_ = nullptr;
    QWidget* toolPaneSnapRight_ = nullptr;
    QWidget* toolPaneCloseZone_ = nullptr;
    bool paragraphHoverPaletteOpen_ = false;
    bool paragraphHoverPaletteAvailable_ = false;
    bool paragraphHoverPaletteDockAvailable_ = false;
    bool paragraphHoverPaletteDocked_ = false;
    bool paragraphHoverFreeFloating_ = false;
    QPoint paragraphHoverFloatingPos_;
    int paragraphHoverModuleSide_ = 0;
    ToolPane* draggedPane_ = nullptr;
    QPoint dragOffset_;
    int dragSnapSide_ = 0;
    int dragInsertIndex_ = -1;
    bool dragOverDock_ = false;
    bool dragCloseActive_ = false;
    int resizingDockSide_ = 0;
    int resizeStartWidth_ = 0;
    int resizeStartGlobalX_ = 0;
    bool syncingModuleDockWidths_ = false;
    QPushButton* pageModeButton_ = nullptr;
    QPushButton* paragraphStylesButton_ = nullptr;
    QPushButton* pictureStylesButton_ = nullptr;
    QPushButton* tableStylesButton_ = nullptr;
    QPushButton* modifyStyleButton_ = nullptr;
    QPushButton* clearStyleButton_ = nullptr;
    QCheckBox* paragraphHoverEnabled_ = nullptr;
    QCheckBox* tableGuidesToggle_ = nullptr;
    QToolButton* paragraphHoverOptions_ = nullptr;
    QLabel* paragraphHoverColorIndicator_ = nullptr;
    QLabel* paragraphHoverStyleIndicator_ = nullptr;
    QList<int> paragraphStyleIds_;
    QMap<int, QString> paragraphStyleNames_;
    GalleryCategory galleryCategory_ = GalleryCategory::Paragraph;
    GalleryCategory styleTargetCategory_ = GalleryCategory::Paragraph;
    QPushButton* sourceModeButton_ = nullptr;
    QLabel* characterCount_ = nullptr;
    QLabel* pagePosition_ = nullptr;
    QAction* exportWordOriginal_ = nullptr;
    QString path_;
    QString name_;
    // Source text already represented by the page document.
    QString sourceBase_;
    QString loadedSource_;
    QString loadedEditorText_;
    bool sourceMode_ = false;
    QString entry_ = QStringLiteral("main.tex");
    std::unique_ptr<WordNote> wordNote_;
};
