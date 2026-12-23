#pragma once

#include <QFrame>
#include <QList>

class QScrollArea;
class QVBoxLayout;
class QWidget;

class SideModuleDock final : public QFrame
{
    Q_OBJECT

public:
    enum class Side { Left, Right };

    explicit SideModuleDock(Side side, QWidget* parent = nullptr);

    Side side() const;
    bool contains(const QWidget* module) const;
    void addModule(QWidget* module);
    void removeModule(QWidget* module);
    void setAvailable(bool available);
    void showModule(QWidget* module);

private:
    Side side_;
    QScrollArea* scroll_ = nullptr;
    QWidget* content_ = nullptr;
    QVBoxLayout* modules_ = nullptr;
    QList<QWidget*> items_;
    bool available_ = false;
};
