#pragma once

#include <QTextCursor>

#include <optional>

struct SelectionContent {
    int images = 0;
    int textCharacters = 0;

    bool hasImages() const { return images > 0; }
    bool hasText() const { return textCharacters > 0; }
};

struct ImageSizeState {
    int imageCount = 0;
    bool uniform = false;
    qreal widthCm = 0;
    qreal heightCm = 0;

    bool hasImages() const { return imageCount > 0; }
};

namespace ImageSize {

SelectionContent selectionContent(const QTextCursor& cursor);
ImageSizeState selectionState(const QTextCursor& cursor);
QTextCursor resize(QTextCursor cursor, std::optional<qreal> widthCm, std::optional<qreal> heightCm, bool lockRatio);

}
