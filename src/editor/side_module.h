#pragma once

#include <QFrame>
#include <QString>

class QVBoxLayout;
class QToolButton;

class SideModule : public QFrame
{
    Q_OBJECT

public:
    explicit SideModule(const QString& moduleId, const QString& title, QWidget* parent = nullptr);

    QString moduleId() const;
    void setDockedSide(int side);
    void setPlacementAvailable(bool available);

signals:
    void closeRequested();
    void placementToggleRequested();

protected:
    QVBoxLayout* contentLayout() const;

private:
    QString moduleId_;
    QVBoxLayout* content_ = nullptr;
    QToolButton* placement_ = nullptr;
    int dockedSide_ = 0;
    bool placementAvailable_ = false;
};
