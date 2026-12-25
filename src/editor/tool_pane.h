#pragma once

#include <QFrame>
#include <QPoint>
#include <QString>

class QToolButton;
class QVBoxLayout;

class ToolPane : public QFrame
{
    Q_OBJECT

public:
    explicit ToolPane(const QString& moduleId, const QString& title, QWidget* parent = nullptr);

    QString moduleId() const;

signals:
    void dragStarted(const QPoint& globalPos);
    void dragMoved(const QPoint& globalPos);
    void dragFinished(const QPoint& globalPos);
    void menuRequested(const QPoint& globalPos);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    QVBoxLayout* contentLayout() const;

private:
    QString moduleId_;
    QVBoxLayout* content_ = nullptr;
    QToolButton* dragHandle_ = nullptr;
    bool pressed_ = false;
    bool dragging_ = false;
    QPoint pressGlobal_;
    QPoint lastGlobal_;
};
