#pragma once

#include <QGraphicsView>
#include <QTextEdit>

class QGraphicsProxyWidget;

class PagedEditor final : public QTextEdit
{
public:
    PagedEditor();

    int paperWidth() const;
    int pageStride() const;
    int visiblePage() const;
    void resetPageLayout();

protected:
    void resizeEvent(QResizeEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void insertFromMimeData(const QMimeData* source) override;

private:
    void applyPageSize();
    void extendPageScrollRange();
    int paperWidth_;
    int paperHeight_;
    qreal margin_;
    qreal firstBaseline_;
};

class PaperView final : public QGraphicsView
{
public:
    explicit PaperView(PagedEditor* editor, QWidget* parent = nullptr);
    void setPreviewPaperSize(const QSize& size);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void fitPaper();
    PagedEditor* editor_;
    QGraphicsProxyWidget* proxy_;
    QSize previewPaperSize_;
};
