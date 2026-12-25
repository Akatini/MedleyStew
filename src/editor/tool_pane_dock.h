#pragma once

#include <QFrame>
#include <QList>
#include <QPoint>

class QScrollArea;
class QVBoxLayout;
class ToolPane;

class ToolPaneDock final : public QFrame
{
    Q_OBJECT

public:
    enum class Side { Left, Right };

    explicit ToolPaneDock(Side side, QWidget* parent = nullptr);

    Side side() const;
    bool contains(const ToolPane* pane) const;
    bool isExpanded() const;
    bool isAvailable() const;
    QList<ToolPane*> panes() const;
    int paneCount() const;
    int indexOf(const ToolPane* pane) const;

    void addPane(ToolPane* pane);
    void insertPane(ToolPane* pane, int index);
    void removePane(ToolPane* pane);
    bool movePane(ToolPane* pane, int delta);
    void setAvailable(bool available);
    void setExpanded(bool expanded);
    void showPane(ToolPane* pane);

    int insertionIndexAt(const QPoint& globalPos) const;
    void showDropIndicator(int index);
    void hideDropIndicator();

signals:
    void expandedChanged(bool expanded);

private:
    void reorderLayout();
    void updateVisibility();

    Side side_;
    QScrollArea* scroll_ = nullptr;
    QWidget* content_ = nullptr;
    QVBoxLayout* panesLayout_ = nullptr;
    QFrame* dropIndicator_ = nullptr;
    QList<ToolPane*> panes_;
    bool available_ = false;
    bool expanded_ = false;
};
