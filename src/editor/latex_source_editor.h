#pragma once

#include "view_zoom.h"

#include <QPlainTextEdit>

class LatexSourceEditor final : public QPlainTextEdit
{
    Q_OBJECT

public:
    explicit LatexSourceEditor(QWidget* parent = nullptr);
    void changeZoom(int steps);
    int zoomSteps() const;
    int visibleLine() const;

signals:
    void zoomChanged(int steps);

protected:
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    class Gutter;
    void layoutGutter();

    Gutter* gutter_;
    int zoomSteps_ = 0;
    ViewZoom::WheelInput wheelInput_;
};
