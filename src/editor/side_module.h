#pragma once

#include <QFrame>

class QVBoxLayout;
class QToolButton;

class SideModule : public QFrame
{
    Q_OBJECT

public:
    explicit SideModule(const QString& title, QWidget* parent = nullptr);

    void setDockedSide(int side);
    void setPlacementAvailable(bool available);

signals:
    void closeRequested();
    void placementToggleRequested();
    void placementSideRequested(int side);

protected:
    QVBoxLayout* contentLayout() const;

private:
    QVBoxLayout* content_ = nullptr;
    QToolButton* placement_ = nullptr;
    QToolButton* placementMenu_ = nullptr;
    int dockedSide_ = 0;
    bool placementAvailable_ = false;
};
