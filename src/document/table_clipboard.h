#pragma once

#include "table_content.h"

#include <optional>

class QMimeData;

class TableClipboard final
{
public:
    static std::optional<TableData> read(const QMimeData& data);

private:
    static std::optional<TableData> fromHtml(const QString& html);
    static std::optional<TableData> fromTsv(const QString& text);
};
