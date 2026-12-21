#pragma once

#include <QtGlobal>
#include <cmath>

namespace ViewZoom {

inline int boundedSteps(int steps)
{
    return qBound(-4, steps, 8);
}

inline qreal factor(int steps)
{
    return std::pow(1.2, steps);
}

}
