#pragma once

#include "document/table_styles.h"

#include <QList>
#include <QMap>
#include <QPair>
#include <QString>

#include <optional>

class QWidget;

std::optional<TableStyle> editTableStyle(QWidget* parent, const TableStyle& initial,
    const QMap<int, TableStyle>& existing, int id,
    const QList<QPair<int, QString>>& paragraphStyles,
    const QMap<int, NoteStyles::StyleSettings>& paragraphStyleSettings = {});
