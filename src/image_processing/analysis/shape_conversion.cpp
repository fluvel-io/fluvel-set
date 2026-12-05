// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "shape_conversion.hpp"

namespace fluvel_ip
{

Shape contourToShape(const ContourPoints& contour)
{
    Shape shape;
    shape.reserve(contour.size());

    for (const auto& point : contour)
    {
        shape.pushBack(toPoint2D(point));
    }

    return shape;
}

void contourToShape(const ContourPoints& contour, Shape& shape)
{
    shape.clear();

    shape.reserve(contour.size());

    for (const auto& point : contour)
    {
        shape.pushBack(toPoint2D(point));
    }
}

} // namespace fluvel_ip