#pragma once

#include "document/image_styles.h"

class QMimeData;

struct ImageClipboard final {
    DocumentImage image;
    std::optional<ImageStyle> preset;

    static void write(QMimeData& data, const QTextCursor& selection);
    static std::optional<ImageClipboard> read(const QMimeData& data);
};
