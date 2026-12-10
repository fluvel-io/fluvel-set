// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_store_fields.hpp"

#include <cmath>

namespace fluvel::volume_store_fields
{

namespace
{

// The names are those of the INI files written so far: they must not change.
constexpr auto kXToRightKey = "x_to_right";
constexpr auto kYToAnteriorKey = "y_to_anterior";
constexpr auto kZToSuperiorKey = "z_to_superior";
constexpr auto kSpacingXKey = "spacing_x";
constexpr auto kSpacingYKey = "spacing_y";
constexpr auto kSpacingZKey = "spacing_z";

/// A number read from an entry: nothing when it is missing or not a number.
std::optional<double> number(const QVariantMap& values, const char* name)
{
    const auto it = values.constFind(QLatin1String(name));

    if (it == values.cend())
        return std::nullopt;

    bool ok = false;
    const double value = it.value().toDouble(&ok);

    return ok ? std::optional<double>(value) : std::nullopt;
}

} // namespace

void writeOrientation(QVariantMap& values, const VolumeOrientation& orientation)
{
    values.insert(kXToRightKey, orientation.xToRight);
    values.insert(kYToAnteriorKey, orientation.yToAnterior);
    values.insert(kZToSuperiorKey, orientation.zToSuperior);
}

std::optional<VolumeOrientation> readOrientation(const QVariantMap& values)
{
    // The three axes are written together: the first one tells whether there is an orientation.
    if (!values.contains(kXToRightKey))
        return std::nullopt;

    return VolumeOrientation{values.value(kXToRightKey).toBool(),
                             values.value(kYToAnteriorKey).toBool(),
                             values.value(kZToSuperiorKey).toBool()};
}

QStringList orientationNames()
{
    return {kXToRightKey, kYToAnteriorKey, kZToSuperiorKey};
}

void writeSpacing(QVariantMap& values, const fluvel_ip::VoxelSpacing& spacing)
{
    values.insert(kSpacingXKey, spacing.x);
    values.insert(kSpacingYKey, spacing.y);
    values.insert(kSpacingZKey, spacing.z);
}

bool hasSpacing(const QVariantMap& values)
{
    return values.contains(kSpacingXKey) || values.contains(kSpacingYKey) ||
           values.contains(kSpacingZKey);
}

std::optional<fluvel_ip::VoxelSpacing> readSpacing(const QVariantMap& values)
{
    const auto x = number(values, kSpacingXKey);
    const auto y = number(values, kSpacingYKey);
    const auto z = number(values, kSpacingZKey);

    if (!x || !y || !z)
        return std::nullopt;

    // An entry edited by hand could hold a spacing that means nothing.
    const auto valid = [](double s)
    {
        return std::isfinite(s) && s > 0.0;
    };

    if (!valid(*x) || !valid(*y) || !valid(*z))
        return std::nullopt;

    return fluvel_ip::VoxelSpacing{*x, *y, *z};
}

QStringList spacingNames()
{
    return {kSpacingXKey, kSpacingYKey, kSpacingZKey};
}

} // namespace fluvel::volume_store_fields
