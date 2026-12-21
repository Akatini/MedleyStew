#pragma once

#include "page_navigation.h"
#include "view_zoom.h"

#include <QGraphicsView>
#include <QTextEdit>

class QGraphicsProxyWidget;
class DocumentBreak;

class PagedEditor final : public QTextEdit
{
public:
    PagedEditor();

    int paperWidth() const;
    int pageStride() const;
    int visiblePage() const;
    void setPageMode(PageMode mode);
    void showPage(int page, bool startAtBottom = false);
    void resetPageLayout();
    void setBreakMarkersVisible(bool visible);
    QString breakMarkerLabelAt(const QPointF& position, QRect& bounds) const;

protected:
    bool viewportEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void insertFromMimeData(const QMimeData* source) override;

private:
    struct BreakMarker {
        QRectF bounds;
        const DocumentBreak* type;
    };

    void applyPageSize();
    void extendPageScrollRange();
    void revealCursorPage();
    QTextBlock firstBlockNear(int documentY) const;
    QPointF mousePositionOnPage(const QPointF& position) const;
    QList<BreakMarker> visibleBreakMarkers(int scrollOffset) const;
    int paperWidth_;
    int paperHeight_;
    qreal margin_;
    qreal firstBaseline_;
    PageMode pageMode_ = PageMode::Continuous;
    int page_ = 0;
    bool showBreakMarkers_ = false;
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
