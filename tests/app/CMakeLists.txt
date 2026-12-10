# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

# C++ tests of the application (QtTest), built with -DFLUVEL_BUILD_TESTS=ON and run by ctest.
#
# Each test builds the few sources of the application it needs, so that it does not depend on
# the windows. A test of a feature is only built when the feature is (the volume session, the
# media source).
#
# Run them: scripts/test_app.sh, or ctest --test-dir <build directory> --output-on-failure.

find_package(Qt6 REQUIRED COMPONENTS Core Test)

set(APP_DIR ${FLUVEL_ROOT_DIR}/src/app)

# fluvel_add_app_test(<name> SOURCES <application sources> [LIBRARIES <libraries>])
#
# Builds tests/app/<name>.cpp with the given sources of the application into an executable,
# and registers it for ctest.
function(fluvel_add_app_test name)
    cmake_parse_arguments(ARG "" "" "SOURCES;LIBRARIES" ${ARGN})

    qt_add_executable(${name} ${name}.cpp ${ARG_SOURCES})

    set_target_properties(${name} PROPERTIES AUTOMOC ON)

    target_include_directories(${name} PRIVATE
        ${APP_DIR}/core
        ${APP_DIR}/features/volume
        ${APP_DIR}/features/video
    )

    target_link_libraries(${name} PRIVATE Qt6::Core Qt6::Test ${ARG_LIBRARIES})

    add_test(NAME ${name} COMMAND ${name})

    # No display is needed: the tests that use Qt GUI classes run without one too.
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

fluvel_add_app_test(test_per_file_store
    SOURCES
        ${APP_DIR}/core/per_file_store.cpp
)

fluvel_add_app_test(test_mask_comparison_controller
    SOURCES
        ${APP_DIR}/core/mask_comparison_controller.cpp
    LIBRARIES
        fluvel::image_processing
)

if(FLUVEL_ENABLE_VOLUME_SESSION)
    fluvel_add_app_test(test_volume_stores
        SOURCES
            ${APP_DIR}/core/per_file_store.cpp
            ${APP_DIR}/features/volume/any_volume.cpp
            ${APP_DIR}/features/volume/raw_volume_store.cpp
            ${APP_DIR}/features/volume/volume_geometry_store.cpp
            ${APP_DIR}/features/volume/volume_store_fields.cpp
        LIBRARIES
            fluvel::image_processing
    )
endif()

if(FLUVEL_ENABLE_MEDIA_SOURCE)
    fluvel_add_app_test(test_media_resume_store
        SOURCES
            ${APP_DIR}/core/per_file_store.cpp
            ${APP_DIR}/features/video/media_resume_store.cpp
    )
endif()
