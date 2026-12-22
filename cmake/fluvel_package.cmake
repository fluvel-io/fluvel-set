# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

# =========================================================
# Fluvel Set Packaging
# =========================================================

# ---------------------------------------------------------
# Common package metadata
# ---------------------------------------------------------

set(CPACK_PACKAGE_NAME "fluvel-set")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})

set(CPACK_PACKAGE_DESCRIPTION_SUMMARY
    "Real-time computer vision and image analysis for research"
)

# =========================================================
# Linux
# =========================================================

if(FLUVEL_PLATFORM_LINUX)

    include(GNUInstallDirs)

    # =====================================================
    # Linux install directories (FHS)
    # =====================================================

    set(LINUX_INSTALL_DESKTOPDIR
        ${CMAKE_INSTALL_DATADIR}/applications
    )

    set(LINUX_INSTALL_METAINFO_DIR
        ${CMAKE_INSTALL_DATADIR}/metainfo
    )

    set(LINUX_INSTALL_ICONS_DIR
        ${CMAKE_INSTALL_DATADIR}/icons/hicolor
    )

    # =====================================================
    # Executable
    # =====================================================

    install(TARGETS ${APP_TARGET_NAME}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    )

    # =====================================================
    # Desktop entry
    # =====================================================

    install(FILES
        ${FLUVEL_PACKAGING_DIR}/linux/io.github.fluvel_io.fluvel-set.desktop
        DESTINATION ${LINUX_INSTALL_DESKTOPDIR}
    )

    # =====================================================
    # AppStream metadata
    # =====================================================

    string(TIMESTAMP FLUVEL_RELEASE_DATE "%Y-%m-%d")

    configure_file(
        ${FLUVEL_PACKAGING_DIR}/linux/io.github.fluvel_io.fluvel-set.metainfo.xml.in
        ${CMAKE_CURRENT_BINARY_DIR}/io.github.fluvel_io.fluvel-set.metainfo.xml
        @ONLY
    )

    install(FILES
        ${CMAKE_CURRENT_BINARY_DIR}/io.github.fluvel_io.fluvel-set.metainfo.xml
        DESTINATION ${LINUX_INSTALL_METAINFO_DIR}
    )

    # =====================================================
    # Scalable SVG icon
    # =====================================================

    install(FILES
        ${FLUVEL_PACKAGING_DIR}/linux/io.github.fluvel_io.fluvel-set.svg
        DESTINATION ${LINUX_INSTALL_ICONS_DIR}/scalable/apps
    )

    # =====================================================
    # PNG icons
    # =====================================================

    install(FILES
        ${FLUVEL_RESOURCES_DIR}/icons/app/fluvel-32.png
        DESTINATION ${LINUX_INSTALL_ICONS_DIR}/32x32/apps
        RENAME io.github.fluvel_io.fluvel-set.png
    )

    install(FILES
        ${FLUVEL_RESOURCES_DIR}/icons/app/fluvel-48.png
        DESTINATION ${LINUX_INSTALL_ICONS_DIR}/48x48/apps
        RENAME io.github.fluvel_io.fluvel-set.png
    )

    install(FILES
        ${FLUVEL_RESOURCES_DIR}/icons/app/fluvel-64.png
        DESTINATION ${LINUX_INSTALL_ICONS_DIR}/64x64/apps
        RENAME io.github.fluvel_io.fluvel-set.png
    )

    install(FILES
        ${FLUVEL_RESOURCES_DIR}/icons/app/fluvel-128.png
        DESTINATION ${LINUX_INSTALL_ICONS_DIR}/128x128/apps
        RENAME io.github.fluvel_io.fluvel-set.png
    )

    install(FILES
        ${FLUVEL_RESOURCES_DIR}/icons/app/fluvel-256.png
        DESTINATION ${LINUX_INSTALL_ICONS_DIR}/256x256/apps
        RENAME io.github.fluvel_io.fluvel-set.png
    )

    # =====================================================
    # License
    # =====================================================

    install(FILES
        ${FLUVEL_RESOURCES_DIR}/licenses/Licence_CeCILL_V2.1-en.txt
        ${FLUVEL_RESOURCES_DIR}/licenses/Licence_CeCILL_V2.1-fr.txt
        DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/fluvel-set
    )

    # =====================================================
    # Debian package (cpack, see scripts/build_deb.sh)
    # =====================================================

    if(NOT CPACK_GENERATOR)
        set(CPACK_GENERATOR "DEB")
    endif()

    set(CPACK_PACKAGE_CONTACT "Fabien Bessy <fabien.bessy@gmail.com>")
    set(CPACK_PACKAGE_HOMEPAGE_URL "https://fluvel-io.github.io/fluvel-set/")
    set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")

    set(CPACK_DEBIAN_PACKAGE_SECTION "science")
    set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)

    # A development build (dev-<commit>) is older than the release of the same number:
    # 0.1.0~dev<commit>, as "~" sorts before everything in the versions of Debian, even
    # before the end of the version. A release keeps the number of the project.
    if(FLUVEL_BUILD_VERSION MATCHES "^dev-([0-9A-Za-z]+)$")
        set(CPACK_DEBIAN_PACKAGE_VERSION "${PROJECT_VERSION}~dev${CMAKE_MATCH_1}")
    endif()

    # The dependencies are the packages of the libraries the executable is
    # linked to, found by dpkg-shlibdeps: the package is made for the
    # distribution it is built on, with its Qt.
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)

endif()

# =========================================================
# Windows
# =========================================================

if(FLUVEL_PLATFORM_WINDOWS)

    set(app_icon_resource_windows_in
        ${FLUVEL_RESOURCES_DIR}/platforms/windows/Fluvel.rc.in
    )

    set(FLUVEL_VERSION ${PROJECT_VERSION})

    string(REPLACE "." "," FLUVEL_VERSION_COMMA "${PROJECT_VERSION},0")

    set(FLUVEL_ICON_PATH
        "${FLUVEL_RESOURCES_DIR}/platforms/windows/Fluvel.ico"
    )

    if(DEFINED FLUVEL_GIT_COMMIT)
        string(SUBSTRING "${FLUVEL_GIT_COMMIT}" 0 7
               FLUVEL_GIT_COMMIT_SHORT)
    else()
        set(FLUVEL_GIT_COMMIT_SHORT "unknown")
    endif()

    file(TO_CMAKE_PATH "${FLUVEL_ICON_PATH}" FLUVEL_ICON_PATH)

    configure_file(
        ${app_icon_resource_windows_in}
        ${CMAKE_CURRENT_BINARY_DIR}/Fluvel.rc
        @ONLY
    )

    target_sources(${APP_TARGET_NAME} PRIVATE
        ${CMAKE_CURRENT_BINARY_DIR}/Fluvel.rc
    )

    set_target_properties(${APP_TARGET_NAME} PROPERTIES
        WIN32_EXECUTABLE TRUE
    )

endif()

# =========================================================
# macOS
# =========================================================

if(FLUVEL_PLATFORM_MACOS)

    # The deployment target itself is passed on the command line (it must be
    # known before project()). Here we only reuse it for Info.plist.
    if(CMAKE_OSX_DEPLOYMENT_TARGET)
        set(FLUVEL_MACOS_MIN_VERSION "${CMAKE_OSX_DEPLOYMENT_TARGET}")
    else()
        set(FLUVEL_MACOS_MIN_VERSION "14.0")
    endif()

    set(MACOSX_BUNDLE_ICON_FILE Fluvel.icns)

    set(app_icon_macos
        ${FLUVEL_PACKAGING_DIR}/macos/Fluvel.icns
    )

    set_source_files_properties(${app_icon_macos} PROPERTIES
        MACOSX_PACKAGE_LOCATION "Resources"
    )

    target_sources(${APP_TARGET_NAME} PRIVATE ${app_icon_macos})

    set_target_properties(${APP_TARGET_NAME} PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_BUNDLE_NAME "Fluvel Set"
    )

    set(FLUVEL_VERSION ${PROJECT_VERSION})

    configure_file(
        ${FLUVEL_PACKAGING_DIR}/macos/Info.plist.in
        ${CMAKE_CURRENT_BINARY_DIR}/Info.plist
        @ONLY
    )

    set_target_properties(${APP_TARGET_NAME} PROPERTIES
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_BINARY_DIR}/Info.plist"
    )

    message(STATUS "Using plist: ${CMAKE_CURRENT_BINARY_DIR}/Info.plist")

    install(TARGETS ${APP_TARGET_NAME}
        BUNDLE DESTINATION .
    )

endif()

# =========================================================
# Android
# =========================================================

if(FLUVEL_PLATFORM_ANDROID)

    message(STATUS "Android packaging handled by Qt")

    # Google Play asks new applications and updates to target Android 16 (API level 36) or higher.
    set(FLUVEL_ANDROID_TARGET_SDK 36)

    # --- Android packaging ---
    set_target_properties(${APP_TARGET_NAME} PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR ${FLUVEL_PACKAGING_DIR}/android
        QT_ANDROID_PACKAGE_NAME "io.github.fluvel_io.fluvelset"
        # Libraries compressed in the APK and extracted at installation. Gradle refuses the
        # manifest attribute android:extractNativeLibs; this property exists from Qt 6.11.
        QT_ANDROID_LEGACY_PACKAGING TRUE
        QT_ANDROID_TARGET_SDK_VERSION ${FLUVEL_ANDROID_TARGET_SDK}

        # --- Options possibles ---
        # QT_ANDROID_APP_NAME ${APP_TARGET_NAME}
        # QT_ANDROID_APP_LIB_NAME ${APP_TARGET_NAME}
        # QT_ANDROID_GUI TRUE
        # QT_ANDROID_DEPLOYMENT_SETTINGS_FILE
        # ${CMAKE_CURRENT_BINARY_DIR}/android-${APP_TARGET_NAME}-deployment-settings.json
        # OUTPUT_NAME "fluvel"
    )

    # Given by the CI: the Play Store wants a greater number for each upload. 1 without it.
    if(FLUVEL_ANDROID_VERSION_CODE)
        set_target_properties(${APP_TARGET_NAME} PROPERTIES
            QT_ANDROID_VERSION_CODE ${FLUVEL_ANDROID_VERSION_CODE}
        )
    endif()

    # Craft runs "ninja install" after the build: without any rule, that target does not
    # exist. The APK itself is already built by Qt.
    include(GNUInstallDirs)

    install(TARGETS ${APP_TARGET_NAME}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    )

endif()

# =========================================================
# CPack
# =========================================================

if(FLUVEL_PLATFORM_LINUX)
    include(CPack)
endif()