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
    Widgets
    Svg
    LinguistTools
)

if(FLUVEL_ENABLE_QML_UI)
    list(APPEND QT_COMPONENTS
        Qml
        Quick
        QuickControls2
    )
endif()

find_package(Qt6 6.7 REQUIRED COMPONENTS ${QT_COMPONENTS})

# Qt Multimedia is only needed by the video session (camera and media sources). The video export
# goes through FFmpeg and does not need it. When it is missing, both video sources are switched
# off (the option variables are overridden for the rest of the configuration).
if(FLUVEL_ENABLE_CAMERA_SOURCE OR FLUVEL_ENABLE_MEDIA_SOURCE)
    find_package(Qt6 6.7 QUIET OPTIONAL_COMPONENTS Multimedia)

    if(NOT TARGET Qt6::Multimedia)
        fluvel_optional_missing(
            "Qt Multimedia was not found: the video session (camera and media sources) is "
            "disabled.")
        set(FLUVEL_ENABLE_CAMERA_SOURCE OFF)
        set(FLUVEL_ENABLE_MEDIA_SOURCE OFF)
    endif()
endif()

message(STATUS "Video session: camera=${FLUVEL_ENABLE_CAMERA_SOURCE}, media=${FLUVEL_ENABLE_MEDIA_SOURCE}")

# The QML user interface shows the video session, with the Kirigami components of KDE.
if(FLUVEL_ENABLE_QML_UI)
    if(NOT FLUVEL_ENABLE_CAMERA_SOURCE AND NOT FLUVEL_ENABLE_MEDIA_SOURCE)
        message(FATAL_ERROR
            "The QML user interface needs the video session: enable the camera or the media "
            "source (they need Qt Multimedia).")
    endif()

    find_package(KF6Kirigami REQUIRED)
endif()

message(STATUS "QML user interface: ${FLUVEL_ENABLE_QML_UI}")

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
