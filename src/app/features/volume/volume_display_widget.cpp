// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_display_widget.hpp"

#include "color_adapters.hpp"
#include "color_selector_widget.hpp"

#include <QGroupBox>
#include <QVBoxLayout>

namespace fluvel
{

namespace
{

/// A group box with a check box (the boundary is shown) around a color selector.
QGroupBox* makeBoundaryGroup(const QString& title, const QString& toolTip, bool visible,
                             ColorSelectorWidget* selector)
{
    auto* layout = new QVBoxLayout;
    layout->addWidget(selector);
    layout->setContentsMargins(0, 0, 0, 0);

    auto* group = new QGroupBox(title);
    group->setLayout(layout);
    group->setCheckable(true);
    group->setChecked(visible);
    group->setFlat(true);
    group->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    group->setToolTip(toolTip);

    return group;
}

} // namespace

VolumeDisplayWidget::VolumeDisplayWidget(const DisplayConfig& config, QWidget* parent)
    : QWidget(parent)
    , config_(config)
{
    auto* outerSelector = new ColorSelectorWidget(this, toQColor(config_.contour.outerColor));
    auto* innerSelector = new ColorSelectorWidget(this, toQColor(config_.contour.innerColor));

    auto* outerGroup = makeBoundaryGroup(
        tr("Outer Contour"),
        tr("Boundary just outside the segmented region. Also the color of the surface in the "
           "projection."),
        config_.contour.outerVisible, outerSelector);

    auto* innerGroup =
        makeBoundaryGroup(tr("Inner Contour"), tr("Boundary just inside the segmented region."),
                          config_.contour.innerVisible, innerSelector);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(outerGroup);
    layout->addWidget(innerGroup);
    layout->addStretch();

    connect(outerGroup, &QGroupBox::toggled, this,
            [this](bool checked)
            {
                config_.contour.outerVisible = checked;
                emit displayConfigChanged(config_);
            });

    connect(outerSelector, &ColorSelectorWidget::colorSelected, this,
            [this](const QColor& color)
            {
                config_.contour.outerColor = toRgbUc(color);
                emit displayConfigChanged(config_);
            });

    connect(innerGroup, &QGroupBox::toggled, this,
            [this](bool checked)
            {
                config_.contour.innerVisible = checked;
                emit displayConfigChanged(config_);
            });

    connect(innerSelector, &ColorSelectorWidget::colorSelected, this,
            [this](const QColor& color)
            {
                config_.contour.innerColor = toRgbUc(color);
                emit displayConfigChanged(config_);
            });
}

} // namespace fluvel
