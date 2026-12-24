#pragma once

#include <QKeySequence>
#include <QList>
#include <QString>
#include <QTextCursor>

#include <span>

class QTextBlock;
class QPainterPath;

class DocumentBreak
{
public:
    static constexpr int MarkerSize = 20;
    virtual ~DocumentBreak() = default;

    static std::span<const DocumentBreak* const> available();

    virtual QString label() const = 0;
    virtual const QPainterPath& markerShape() const = 0;
    virtual QStringView latexCommand() const = 0;
    virtual QList<QKeySequence> shortcuts() const = 0;
    virtual bool isBefore(const QTextBlock& block) const = 0;
    virtual void setBefore(QTextCursor cursor, bool enabled) const = 0;
    virtual QTextCursor insert(QTextCursor cursor) const = 0;
};

class PageBreak final : public DocumentBreak
{
public:
    static const PageBreak& instance();

    QString label() const override;
    const QPainterPath& markerShape() const override;
    QStringView latexCommand() const override;
    QList<QKeySequence> shortcuts() const override;
    bool isBefore(const QTextBlock& block) const override;
    void setBefore(QTextCursor cursor, bool enabled) const override;
    QTextCursor insert(QTextCursor cursor) const override;
};

class SectionBreak final : public DocumentBreak
{
public:
    static const SectionBreak& instance();

    QString label() const override;
    const QPainterPath& markerShape() const override;
    QStringView latexCommand() const override;
    QList<QKeySequence> shortcuts() const override;
    bool isBefore(const QTextBlock& block) const override;
    void setBefore(QTextCursor cursor, bool enabled) const override;
    QTextCursor insert(QTextCursor cursor) const override;
};
