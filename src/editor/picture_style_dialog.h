#pragma once

#include "document/image_styles.h"

#include <optional>

class QWidget;

std::optional<ImageStyle> editPictureStyle(QWidget* parent, const ImageStyle& initial,
    const ImageStyles::Library& existing, int id);
std::optional<ImageStyle> editPictureLayout(QWidget* parent, const ImageStyle& initial);
