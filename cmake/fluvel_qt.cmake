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
    Svg
    LinguistTools
)

# The QML user interface does not use Qt Widgets, the widgets one does.
if(FLUVEL_ENABLE_QML_UI)
    list(APPEND QT_COMPONENTS
        Qml
        Quick
        QuickControls2
    )
else()
    list(APPEND QT_COMPONENTS Widgets)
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

    # Development on the desktop: the QML modules are found at run time, by the QML engine,
    # in the qml folder of the Qt that runs the application. When Kirigami comes from the
    # distribution while the kit is another Qt (the one of the Qt installer), its QML module
    # is elsewhere. That folder is then:
    # - added to QML_IMPORT_PATH, which the QML editor of Qt Creator reads (a value set by
    #   hand is kept, the folder is added to it);
    # - given to the application (FLUVEL_DEV_QML_IMPORT_DIR), which adds it to the import
    #   path of its QML engine: a CMake variable does not reach the running application.
    # A package uses the Qt that its Kirigami was built with: neither is done.
    set(FLUVEL_DEV_QML_IMPORT_DIR "")

    if(FLUVEL_PLATFORM_DESKTOP)
        set(FLUVEL_KIT_QML_DIR "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_QML}")

        find_path(FLUVEL_KIRIGAMI_QML_DIR
            NAMES org/kde/kirigami/qmldir
            HINTS "${FLUVEL_KIT_QML_DIR}"
            PATHS
                "/usr/lib/${CMAKE_LIBRARY_ARCHITECTURE}/qt6/qml"
                /usr/lib/qt6/qml
                /usr/lib64/qt6/qml
                /usr/local/lib/qt6/qml
            NO_DEFAULT_PATH
        )
        mark_as_advanced(FLUVEL_KIRIGAMI_QML_DIR)

        if(NOT FLUVEL_KIRIGAMI_QML_DIR)
            message(WARNING
                "The QML module of Kirigami was not found: set the environment variable "
                "QML_IMPORT_PATH of the run to the qml folder that holds org/kde/kirigami, or "
                "the application will not start.")
        elseif(NOT FLUVEL_KIRIGAMI_QML_DIR STREQUAL FLUVEL_KIT_QML_DIR)
            set(FLUVEL_QML_IMPORT_PATH ${QML_IMPORT_PATH})

            if(NOT FLUVEL_KIRIGAMI_QML_DIR IN_LIST FLUVEL_QML_IMPORT_PATH)
                list(APPEND FLUVEL_QML_IMPORT_PATH "${FLUVEL_KIRIGAMI_QML_DIR}")
                set(QML_IMPORT_PATH "${FLUVEL_QML_IMPORT_PATH}" CACHE STRING
                    "Folders of the QML modules, for the QML editor of Qt Creator" FORCE)
            endif()

            set(FLUVEL_DEV_QML_IMPORT_DIR "${FLUVEL_KIRIGAMI_QML_DIR}")

            message(STATUS "QML import path for Kirigami: ${FLUVEL_KIRIGAMI_QML_DIR}")
        endif()
    endif()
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
