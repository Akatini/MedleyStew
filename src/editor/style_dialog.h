#pragma once

#include "document/note_styles.h"

class QWidget;

std::optional<NoteStyles::StyleSettings> editParagraphStyle(
    QWidget* parent, const QTextDocument& document, int id, const QMap<int, QString>& names, int paragraphCount);
