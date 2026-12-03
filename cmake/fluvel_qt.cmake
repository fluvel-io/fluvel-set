# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

if(NOT FLUVEL_BUILD_APP)
    return()
endif()

# =========================
# Qt configuration
# =========================

set(QT_COMPONENTS
    Core
    Gui
    Multimedia
    MultimediaWidgets
    Widgets
    Svg
    LinguistTools
)

if(FLUVEL_USE_QML)
    list(APPEND QT_COMPONENTS
        Qml
        Quick
    )
endif()

find_package(Qt6 6.7 REQUIRED COMPONENTS ${QT_COMPONENTS})

# The 3D rendering of a volume is an optional part of the volume session. It relies on QRhi
# (Qt GuiPrivate) and on the Qt Shader Tools: when the option is ON but one of them is missing,
# the rendering is switched off instead of failing the configuration.
set(FLUVEL_USE_VOLUME_RENDERING_3D OFF)

if(FLUVEL_ENABLE_VOLUME_SESSION AND FLUVEL_ENABLE_VOLUME_RENDERING_3D)
    find_package(Qt6 6.7 QUIET OPTIONAL_COMPONENTS GuiPrivate ShaderTools)

    if(TARGET Qt6::GuiPrivate AND TARGET Qt6::ShaderTools AND COMMAND qt_add_shaders)
        set(FLUVEL_USE_VOLUME_RENDERING_3D ON)
    else()
        fluvel_optional_missing(
            "Qt GuiPrivate or Qt Shader Tools was not found: the 3D rendering of volumes is "
            "disabled.")
    endif()
endif()

message(STATUS "Volume session: ${FLUVEL_ENABLE_VOLUME_SESSION}")
message(STATUS "Volume 3D rendering: ${FLUVEL_USE_VOLUME_RENDERING_3D}")

if(COMMAND qt_policy)
    qt_policy(SET QTP0002 NEW)
endif()
