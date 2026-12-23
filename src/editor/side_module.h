#pragma once

#include <QFrame>

class QVBoxLayout;

class SideModule : public QFrame
{
    Q_OBJECT

public:
    explicit SideModule(const QString& title, QWidget* parent = nullptr);

signals:
    void closeRequested();

protected:
    QVBoxLayout* contentLayout() const;

private:
    QVBoxLayout* content_ = nullptr;
};
