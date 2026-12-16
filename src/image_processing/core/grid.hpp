// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "neighborhood.hpp"
#include "point.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <vector>

namespace fluvel_ip
{

/**
 * @brief Generic grid container with N dimensions, stored contiguously.
 *
 * Provides a lightweight abstraction over a contiguous 1D buffer, with
 * N-dimensional indexing utilities and bounds checking (via assertions).
 *
 * The axis 0 (x) varies fastest in memory, then the axis 1 (y), then the
 * axis 2 (z): the offset of (x, y) is y * width + x and the offset of (x, y, z) is
 * (z * height + y) * width + x.
 *
 * Coordinates and sizes are given either as separate integers, at(x, y), or as
 * an Offset<N>, at({x, y}).
 *
 * @tparam T Element type.
 * @tparam N Number of dimensions (at least 2).
 */
template <typename T, int N>
class Grid
{
    static_assert(N >= 2, "A grid has at least 2 dimensions");

    /// True if the types are N values convertible to int.
    template <typename... Ints>
    static constexpr bool kAreCoordinates =
        sizeof...(Ints) == static_cast<std::size_t>(N) && (std::convertible_to<Ints, int> && ...);

public:
    /// Default constructor.
    Grid() = default;

    /// Creates a grid with the given size along each axis.
    explicit Grid(const Offset<N>& size)
        : size_(size)
        , data_(count(size))
    {
    }

    /// Creates a grid with the given size along each axis, e.g. Grid(width, height).
    template <typename... Ints>
        requires(kAreCoordinates<Ints...>)
    Grid(Ints... sizes)
        : Grid(Offset<N>{static_cast<int>(sizes)...})
    {
    }

    //! Grid methods

    /// Size along the axis x.
    [[nodiscard]]
    int width() const noexcept
    {
        return size_[0];
    }

    /// Size along the axis y.
    [[nodiscard]]
    int height() const noexcept
    {
        return size_[1];
    }

    /// Size along the axis z.
    [[nodiscard]]
    int depth() const noexcept
        requires(N >= 3)
    {
        return size_[2];
    }

    /// Size along each axis.
    [[nodiscard]]
    const Offset<N>& extents() const noexcept
    {
        return size_;
    }

    T& at(const Offset<N>& coordinates)
    {
        assert(valid(coordinates));
        return data_[offset(coordinates)];
    }

    const T& at(const Offset<N>& coordinates) const
    {
        assert(valid(coordinates));
        return data_[offset(coordinates)];
    }

    // at(), valid() and offset() are written out for 2 and 3 dimensions (the cases used in the
    // inner loops): the generic version loops over the axes, which gives the same result.
    T& at(int x, int y)
        requires(N == 2)
    {
        assert(x >= 0 && x < size_[0] && y >= 0 && y < size_[1]);
        return data_[static_cast<size_t>(y) * static_cast<size_t>(size_[0]) +
                     static_cast<size_t>(x)];
    }

    const T& at(int x, int y) const
        requires(N == 2)
    {
        assert(x >= 0 && x < size_[0] && y >= 0 && y < size_[1]);
        return data_[static_cast<size_t>(y) * static_cast<size_t>(size_[0]) +
                     static_cast<size_t>(x)];
    }

    T& at(int x, int y, int z)
        requires(N == 3)
    {
        assert(valid(x, y, z));
        return data_[(static_cast<size_t>(z) * static_cast<size_t>(size_[1]) +
                      static_cast<size_t>(y)) *
                         static_cast<size_t>(size_[0]) +
                     static_cast<size_t>(x)];
    }

    const T& at(int x, int y, int z) const
        requires(N == 3)
    {
        assert(valid(x, y, z));
        return data_[(static_cast<size_t>(z) * static_cast<size_t>(size_[1]) +
                      static_cast<size_t>(y)) *
                         static_cast<size_t>(size_[0]) +
                     static_cast<size_t>(x)];
    }

    template <typename... Ints>
        requires(kAreCoordinates<Ints...>)
    T& at(Ints... coordinates)
    {
        return at(Offset<N>{static_cast<int>(coordinates)...});
    }

    template <typename... Ints>
        requires(kAreCoordinates<Ints...>)
    const T& at(Ints... coordinates) const
    {
        return at(Offset<N>{static_cast<int>(coordinates)...});
    }

    //! Wrappers of std::vector<T>

    T& operator[](size_t offset) noexcept
    {
        return data_[offset];
    }

    const T& operator[](size_t offset) const noexcept
    {
        return data_[offset];
    }

    [[nodiscard]]
    bool empty() const noexcept
    {
        return data_.empty();
    }

    [[nodiscard]]
    size_t size() const noexcept
    {
        return data_.size();
    }

    T* data() noexcept
    {
        return data_.data();
    }

    const T* data() const noexcept
    {
        return data_.data();
    }

    //! Iterators (range-based for support)

    auto begin() noexcept
    {
        return data_.begin();
    }

    auto end() noexcept
    {
        return data_.end();
    }

    auto begin() const noexcept
    {
        return data_.begin();
    }

    auto end() const noexcept
    {
        return data_.end();
    }

    void fill(const T& value = T{})
    {
        std::fill(data_.begin(), data_.end(), value);
    }

    void clear()
    {
        data_.clear();
    }

    void resize(const Offset<N>& size)
    {
        size_ = size;

        data_.resize(count(size_));
    }

    template <typename... Ints>
        requires(kAreCoordinates<Ints...>)
    void resize(Ints... sizes)
    {
        resize(Offset<N>{static_cast<int>(sizes)...});
    }

    /**
     * @brief Convert linear offset to N-dimensional coordinates.
     *
     * @param offset Linear index.
     * @return Corresponding coordinates.
     */
    Offset<N> coordinates(size_t offset) const noexcept
    {
        Offset<N> result{};

        for (std::size_t axis = 0; axis + 1 < static_cast<std::size_t>(N); ++axis)
        {
            const size_t extent = static_cast<size_t>(size_[axis]);

            result[axis] = static_cast<int>(offset % extent);
            offset /= extent;
        }

        result[static_cast<std::size_t>(N) - 1] = static_cast<int>(offset);

        return result;
    }

    /**
     * @brief Convert linear offset to 2D coordinates.
     *
     * @param offset Linear index.
     * @return Corresponding (x, y) coordinate.
     */
    Point2D_i coord(size_t offset) const noexcept
        requires(N == 2)
    {
        const Offset<2> c = coordinates(offset);

        return {c[0], c[1]};
    }

    /**
     * @brief Convert N-dimensional coordinates to linear offset.
     *
     * @param coordinates Coordinates of the element.
     * @return Linear index.
     */
    size_t offset(const Offset<N>& coordinates) const noexcept
    {
        // NOLINTBEGIN(bugprone-branch-clone): the branches of "if constexpr" are not clones; in an
        // instantiation, the ones that are not taken are empty.
        // The 2D and 3D cases are written out: they are the ones used in the inner loops.
        if constexpr (N == 2)
        {
            return static_cast<size_t>(coordinates[1]) * static_cast<size_t>(size_[0]) +
                   static_cast<size_t>(coordinates[0]);
        }
        else if constexpr (N == 3)
        {
            return (static_cast<size_t>(coordinates[2]) * static_cast<size_t>(size_[1]) +
                    static_cast<size_t>(coordinates[1])) *
                       static_cast<size_t>(size_[0]) +
                   static_cast<size_t>(coordinates[0]);
        }
        else
        {
            size_t result = 0;

            for (std::size_t axis = static_cast<std::size_t>(N); axis-- > 0;)
            {
                result = result * static_cast<size_t>(size_[axis]) +
                         static_cast<size_t>(coordinates[axis]);
            }

            return result;
        }
        // NOLINTEND(bugprone-branch-clone)
    }

    template <typename... Ints>
        requires(kAreCoordinates<Ints...>)
    size_t offset(Ints... coordinates) const noexcept
    {
        return offset(Offset<N>{static_cast<int>(coordinates)...});
    }

    /**
     * @brief Check if coordinates are inside the grid.
     */
    bool valid(const Offset<N>& coordinates) const noexcept
    {
        // NOLINTBEGIN(bugprone-branch-clone): the branches of "if constexpr" are not clones; in an
        // instantiation, the ones that are not taken are empty.
        // The 2D and 3D cases are written out, like in offset().
        if constexpr (N == 2)
        {
            return coordinates[0] >= 0 && coordinates[0] < size_[0] && coordinates[1] >= 0 &&
                   coordinates[1] < size_[1];
        }
        else if constexpr (N == 3)
        {
            return coordinates[0] >= 0 && coordinates[0] < size_[0] && coordinates[1] >= 0 &&
                   coordinates[1] < size_[1] && coordinates[2] >= 0 && coordinates[2] < size_[2];
        }
        else
        {
            for (std::size_t axis = 0; axis < static_cast<std::size_t>(N); ++axis)
            {
                if (coordinates[axis] < 0 || coordinates[axis] >= size_[axis])
                {
                    return false;
                }
            }

            return true;
        }
        // NOLINTEND(bugprone-branch-clone)
    }

    bool valid(int x, int y) const noexcept
        requires(N == 2)
    {
        return x >= 0 && x < size_[0] && y >= 0 && y < size_[1];
    }

    bool valid(int x, int y, int z) const noexcept
        requires(N == 3)
    {
        return x >= 0 && x < size_[0] && y >= 0 && y < size_[1] && z >= 0 && z < size_[2];
    }

    template <typename... Ints>
        requires(kAreCoordinates<Ints...>)
    bool valid(Ints... coordinates) const noexcept
    {
        return valid(Offset<N>{static_cast<int>(coordinates)...});
    }

    /**
     * @brief Check if a point is inside the grid.
     */
    bool valid(const Point2D<int>& p) const noexcept
        requires(N == 2)
    {
        return valid(p.x, p.y);
    }

    /**
     * @brief Check if a linear offset is valid.
     */
    bool valid(int offset) const noexcept
    {
        return offset >= 0 && static_cast<size_t>(offset) < size();
    }

    /**
     * @brief Get pointer to the beginning of a row.
     *
     * @param y Row index.
     * @return Pointer to row data.
     */
    const T* row(int y) const
        requires(N == 2)
    {
        assert(y >= 0);
        assert(y < size_[1]);

        return data() + static_cast<size_t>(y) * static_cast<size_t>(size_[0]);
    }

private:
    /// Number of elements of a grid of the given size.
    static size_t count(const Offset<N>& size) noexcept
    {
        size_t result = 1;

        for (const int extent : size)
        {
            result *= static_cast<size_t>(extent);
        }

        return result;
    }

    /// Size along each axis.
    Offset<N> size_{};

    /// Contiguous storage (axis 0 varies fastest).
    std::vector<T> data_{};
};

/// Grid of 2 dimensions, stored in row-major order.
template <typename T>
using Grid2D = Grid<T, 2>;

/// Grid of 3 dimensions, stored slice by slice.
template <typename T>
using Grid3D = Grid<T, 3>;

} // namespace fluvel_ip
