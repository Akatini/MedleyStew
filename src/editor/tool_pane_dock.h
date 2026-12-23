#pragma once

#include <QFrame>
#include <QList>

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
    void addPane(ToolPane* pane);
    void removePane(ToolPane* pane);
    void setAvailable(bool available);
    void showPane(ToolPane* pane);

private:
    Side side_;
    QScrollArea* scroll_ = nullptr;
    QWidget* content_ = nullptr;
    QVBoxLayout* panesLayout_ = nullptr;
    QList<ToolPane*> panes_;
    bool available_ = false;
};
