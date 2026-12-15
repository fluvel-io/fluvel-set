# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

cmake_minimum_required(VERSION 3.22)

if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    set(QT_CREATOR_SKIP_CONAN_SETUP ON)
endif()

project(FluvelSet VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

message(STATUS "C++ compiler: ${CMAKE_CXX_COMPILER}")
message(STATUS "C++ compiler ID: ${CMAKE_CXX_COMPILER_ID}")
message(STATUS "C++ compiler version: ${CMAKE_CXX_COMPILER_VERSION}")

# =========================
# Default build products
# Modify if needed
# =========================

set(FLUVEL_DEFAULT_BUILD_APP ON)
set(FLUVEL_DEFAULT_BUILD_BIND OFF)

# =========================
# Local development defaults
# Modify here if needed
# =========================

set(FLUVEL_LOCAL_DEFAULT_CCACHE OFF)
set(FLUVEL_LOCAL_DEFAULT_UNITY OFF)

set(FLUVEL_LOCAL_DEFAULT_ASAN OFF)
set(FLUVEL_LOCAL_DEFAULT_TSAN OFF)

# ON to develop the QML user interface on the desktop (Kirigami, no volume session)
set(FLUVEL_LOCAL_DEFAULT_QML_UI OFF)

# =========================
# Optional features
# (video sources, volume session, export, viewer)
# =========================

option(FLUVEL_ENABLE_CAMERA_SOURCE
       "Enable camera video source"
       ON)

option(FLUVEL_ENABLE_MEDIA_SOURCE
       "Enable media video source"
       ON)

option(FLUVEL_ENABLE_VOLUME_SESSION
       "Enable the volume session (3D images such as MRI or CT: slices, projection)"
       ON)

option(FLUVEL_ENABLE_DICOM
       "Enable the DICOM reading in the volume session (needs GDCM, disabled automatically when \
it is not found)"
       ON)

option(FLUVEL_ENABLE_VOLUME_RENDERING_3D
       "Enable the 3D rendering of a volume (needs Qt GuiPrivate and Qt Shader Tools, \
disabled automatically when they are not found)"
       ON)

option(FLUVEL_ENABLE_VIDEO_EXPORT
       "Enable the video export (needs FFmpeg, disabled automatically when it is not found)"
       ON)

option(FLUVEL_ENABLE_GPU_VIEWER
       "Draw the image of the widgets user interface with the graphics card (Qt OpenGLWidgets), \
when asked for at run time with FLUVEL_GPU_VIEWER=1 (an essay: off by default)"
       ON)

# =========================
# Tests
# =========================

option(FLUVEL_BUILD_TESTS
       "Build the C++ tests of the application (QtTest, run by ctest; see tests/app)"
       OFF)

include(cmake/fluvel_platforms.cmake)
include(cmake/fluvel_build_config.cmake)

# =========================
# User interface
# =========================

# The QML user interface (Kirigami) has the video and the image sessions, not the volume
# one, for now. It is the default on
# Android and iOS; the desktop builds the widgets one, in the CI and in the packages, unless
# FLUVEL_LOCAL_DEFAULT_QML_UI asks for the QML one, to develop it. An explicit value
# (-DFLUVEL_ENABLE_QML_UI=..., or the CMake settings of Qt Creator) always wins.
if(FLUVEL_PLATFORM_MOBILE)
    set(FLUVEL_DEFAULT_QML_UI ON)
elseif(FLUVEL_IS_CI)
    set(FLUVEL_DEFAULT_QML_UI OFF)
else()
    set(FLUVEL_DEFAULT_QML_UI ${FLUVEL_LOCAL_DEFAULT_QML_UI})
endif()

option(FLUVEL_ENABLE_QML_UI
       "Build the QML user interface (Kirigami, video and image sessions) instead of the widgets one"
       ${FLUVEL_DEFAULT_QML_UI})

# The QML user interface has no volume session: it is switched off (the option variable is
# overridden for the rest of the configuration).
if(FLUVEL_ENABLE_QML_UI AND FLUVEL_ENABLE_VOLUME_SESSION)
    message(STATUS "QML user interface: the volume session is not available, it is disabled")
    set(FLUVEL_ENABLE_VOLUME_SESSION OFF)
endif()

option(FLUVEL_REQUIRE_OPTIONAL_DEPENDENCIES
       "Fail the configuration when a wanted optional dependency (Qt Multimedia, FFmpeg, QRhi, zlib, \
GDCM) is missing, instead of disabling its feature with a warning (used by the CI and the releases)"
       ${FLUVEL_IS_CI})

include(cmake/fluvel_target_config.cmake)


set(FLUVEL_ROOT_DIR
    ${PROJECT_SOURCE_DIR}
)

set(FLUVEL_RESOURCES_DIR
    ${FLUVEL_ROOT_DIR}/resources
)

set(FLUVEL_TRANSLATIONS_DIR
    ${FLUVEL_ROOT_DIR}/translations
)

set(FLUVEL_PACKAGING_DIR
    ${FLUVEL_ROOT_DIR}/packaging
)

set(LIB_TARGET_NAME fluvel_ip)
set(APP_TARGET_NAME fluvel_app)
set(PYTHON_TARGET_NAME fluvel_py)

# =========================
# Modules
# =========================

add_subdirectory(src/image_processing)

if(FLUVEL_BUILD_APP)

    include(cmake/fluvel_optional.cmake)

    set(FLUVEL_USE_VIDEO_EXPORT OFF)

    if(FLUVEL_ENABLE_VIDEO_EXPORT)
        include(cmake/fluvel_ffmpeg.cmake)
    endif()

    include(cmake/fluvel_qt.cmake)
    set(CMAKE_AUTOMOC_VERBOSE ON)
    add_subdirectory(src/app)

    if(FLUVEL_BUILD_TESTS)
        enable_testing()
        add_subdirectory(tests/app)
    endif()
endif()

message(STATUS
    "Video export: requested=${FLUVEL_ENABLE_VIDEO_EXPORT}, enabled=${FLUVEL_USE_VIDEO_EXPORT}"
)

if(FLUVEL_BUILD_BIND)
    include(cmake/fluvel_python.cmake)
    add_subdirectory(src/bindings)
endif()

# =========================
# Packaging
# =========================

if(FLUVEL_BUILD_APP)
    include(cmake/fluvel_package.cmake)
endif()