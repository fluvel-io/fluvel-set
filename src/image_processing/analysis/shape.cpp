// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "shape.hpp"
#include "fluvel_math.hpp"

#include <algorithm>
#include <cassert>

namespace fluvel_ip
{

void Shape::reserve(size_t elemAllocSize)
{
    points_.reserve(elemAllocSize);
}

void Shape::clear()
{
    points_.clear();
}

void Shape::pushBack(int x, int y)
{
    points_.emplace_back(x, y);
}

void Shape::pushBack(const Point2D_i& p)
{
    points_.push_back(p);
}

void Shape::swap(Shape& other) noexcept
{
    std::swap(points_, other.points_);
}

void Shape::shufflePoints()
{
    std::ranges::shuffle(points_, rng_);
}

bool Shape::isValid() const
{
    return !points_.empty();
}

float Shape::gridDiagonal(int gridWidth, int gridHeight)
{
    assert(gridWidth >= 0);
    assert(gridHeight >= 0);

    Point2D_i topLeft{0, 0};
    Point2D_i bottomRight{gridWidth - 1, gridHeight - 1};

    return math::euclideanDistance(topLeft, bottomRight);
}

} // namespace fluvel_ip
