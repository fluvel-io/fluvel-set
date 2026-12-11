# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

target_compile_definitions(${APP_TARGET_NAME} PRIVATE

    $<$<BOOL:${FLUVEL_PLATFORM_DESKTOP}>:
        FLUVEL_PLATFORM_DESKTOP>

    $<$<BOOL:${FLUVEL_PLATFORM_MOBILE}>:
        FLUVEL_PLATFORM_MOBILE>

    $<$<BOOL:${FLUVEL_PLATFORM_WINDOWS}>:
        FLUVEL_PLATFORM_WINDOWS>

    $<$<BOOL:${FLUVEL_PLATFORM_LINUX}>:
        FLUVEL_PLATFORM_LINUX>

    $<$<BOOL:${FLUVEL_PLATFORM_MACOS}>:
        FLUVEL_PLATFORM_MACOS>

    $<$<BOOL:${FLUVEL_PLATFORM_ANDROID}>:
        FLUVEL_PLATFORM_ANDROID>

    $<$<BOOL:${FLUVEL_PLATFORM_IOS}>:
        FLUVEL_PLATFORM_IOS>
)

if(OpenCV_FOUND)
    target_compile_definitions(${APP_TARGET_NAME} PRIVATE
        FLUVEL_USE_OPENCV)
endif()

if(Qt6_FOUND)
    target_compile_definitions(${APP_TARGET_NAME} PRIVATE
        FLUVEL_USE_QT)
endif()

if(FLUVEL_ENABLE_CAMERA_SOURCE)
    target_compile_definitions(${APP_TARGET_NAME} PRIVATE
        FLUVEL_ENABLE_CAMERA_SOURCE)
endif()

if(FLUVEL_ENABLE_MEDIA_SOURCE)
    target_compile_definitions(${APP_TARGET_NAME} PRIVATE
        FLUVEL_ENABLE_MEDIA_SOURCE)
endif()

if(FLUVEL_ENABLE_VOLUME_SESSION)
    target_compile_definitions(${APP_TARGET_NAME} PRIVATE
        FLUVEL_ENABLE_VOLUME_SESSION)
endif()

if(FLUVEL_USE_VOLUME_RENDERING_3D)
    target_compile_definitions(${APP_TARGET_NAME} PRIVATE
        FLUVEL_ENABLE_VOLUME_RENDERING_3D)
endif()

if(FLUVEL_USE_VIDEO_EXPORT)
    target_compile_definitions(${APP_TARGET_NAME} PRIVATE
        FLUVEL_ENABLE_VIDEO_EXPORT)
endif()

if(FLUVEL_ENABLE_QML_UI)
    target_compile_definitions(${APP_TARGET_NAME} PRIVATE
        FLUVEL_ENABLE_QML_UI)

    # Development on the desktop only: the folder of the QML module of Kirigami, when it is
    # not in the Qt of the kit (see fluvel_qt.cmake).
    if(FLUVEL_DEV_QML_IMPORT_DIR)
        target_compile_definitions(${APP_TARGET_NAME} PRIVATE
            FLUVEL_DEV_QML_IMPORT_DIR="${FLUVEL_DEV_QML_IMPORT_DIR}")
    endif()
endif()

if(ENABLE_ASAN)
    target_compile_definitions(${APP_TARGET_NAME} PRIVATE
        FLUVEL_ASAN)
else()
    target_compile_definitions(${APP_TARGET_NAME} PRIVATE
        $<$<CONFIG:Debug>:FLUVEL_DEBUG>
    )
endif()
