#pragma once

#include "page_navigation.h"
#include "view_zoom.h"
#include "image_selection.h"
#include "paragraph_hover_highlight.h"
#include "document/project_files.h"

#include <QGraphicsView>
#include <QColor>
#include <QMap>
#include <QTextEdit>

class QContextMenuEvent;
class QShowEvent;
class QGraphicsProxyWidget;
class DocumentBreak;
class TableToolBar;

class PagedEditor final : public QTextEdit
{
    Q_OBJECT

public:
    explicit PagedEditor(const ProjectFiles& imageResources);

    int paperWidth() const;
    int pageStride() const;
    int visiblePage() const;
    void setPageMode(PageMode mode);
    void showPage(int page, bool startAtBottom = false);
    void resetPageLayout();
    QByteArray renderPdf() const;
    void setBreakMarkersVisible(bool visible);
    void setTableGuidesVisible(bool visible);
    bool tableGuidesVisible() const;
    void setParagraphHoverEnabled(bool enabled);
    void setParagraphHoverColors(QMap<int, QColor> colors);
    int paragraphHoverStyleId() const;
    QString breakMarkerLabelAt(const QPointF& position, QRect& bounds) const;

signals:
    void imagePasted(const QMimeData* data);
    void paragraphHoverChanged(int styleId, const QColor& color);
    void editorContextMenuRequested(const QPoint& globalPos);

protected:
    bool viewportEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    bool canInsertFromMimeData(const QMimeData* source) const override;
    void insertFromMimeData(const QMimeData* source) override;
    QMimeData* createMimeDataFromSelection() const override;

private:
    struct BreakMarker {
        QRectF bounds;
        const DocumentBreak* type;
    };

    void applyPageSize();
    void extendPageScrollRange();
    void revealCursorPage();
    void updateParagraphHover(const QPoint& position);
    void updateTableToolBar();
    void paintTableGuides(QPainter& painter) const;
    QTextBlock firstBlockNear(int documentY) const;
    QPointF mousePositionOnPage(const QPointF& position) const;
    QTextCursor fixLayoutSpacerCursor(const QTextCursor& cursor, const QTextCursor& previous,
        const QPoint* mousePos = nullptr) const;
    void redirectLayoutSpacerCursor(const QTextCursor& previous, const QPoint* mousePos = nullptr);
    QList<BreakMarker> visibleBreakMarkers(int scrollOffset) const;
    int paperWidth_;
    int paperHeight_;
    qreal margin_;
    qreal firstBaseline_;
    PageMode pageMode_ = PageMode::Continuous;
    int page_ = 0;
    bool showBreakMarkers_ = false;
    bool showTableGuides_ = true;
    bool normalizingSpacer_ = false;
    const ProjectFiles& imageResources_;
    TableToolBar* tableToolBar_ = nullptr;
    ImageSelection imageSelection_;
    ParagraphHoverHighlight paragraphHover_;
};

class PaperView final : public QGraphicsView
{
    Q_OBJECT

public:
    explicit PaperView(PagedEditor* editor, QWidget* parent = nullptr);
    void changeZoom(int steps);
    void panHorizontally(int pixels);
    void setPageMode(PageMode mode);
    void showPage(int page, bool startAtBottom);

signals:
    void paperViewportChanged(qreal fitScale, qreal scale, const QPoint& offset, int visibleHeight, int zoomSteps);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void fitPaper(bool keepPosition = false);
    void reportViewport();
    PagedEditor* editor_;
    QGraphicsProxyWidget* proxy_;
    qreal fitScale_ = 1.0;
    int zoomSteps_ = 0;
    bool fitting_ = false;
    PageMode pageMode_ = PageMode::Continuous;
    int wheelTurnDelta_ = 0;
    ViewZoom::WheelInput wheelInput_;
};
