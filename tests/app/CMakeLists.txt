# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

# C++ tests of the application (QtTest), built with -DFLUVEL_BUILD_TESTS=ON and run by ctest.
#
# Each test builds the few sources of the application it needs, so that it does not depend on
# the windows. A test of a feature is only built when the feature is (the volume session, the
# media source).
#
# Run them: scripts/test_app.sh, or ctest --test-dir <build directory> --output-on-failure.

find_package(Qt6 REQUIRED COMPONENTS Core Gui Test)

set(APP_DIR ${FLUVEL_ROOT_DIR}/src/app)

# fluvel_add_app_test(<name> SOURCES <application sources> [LIBRARIES <libraries>]
#                     [DEFINITIONS <definitions>] [INCLUDES <directories>])
#
# Builds tests/app/<name>.cpp with the given sources of the application into an executable,
# and registers it for ctest.
function(fluvel_add_app_test name)
    cmake_parse_arguments(ARG "" "" "SOURCES;LIBRARIES;DEFINITIONS;INCLUDES" ${ARGN})

    qt_add_executable(${name} ${name}.cpp ${ARG_SOURCES})

    set_target_properties(${name} PROPERTIES AUTOMOC ON)

    target_include_directories(${name} PRIVATE
        ${APP_DIR}/core
        ${APP_DIR}/features/volume
        ${APP_DIR}/features/video
        ${APP_DIR}/interop
        ${APP_DIR}/media
    )

    if(ARG_INCLUDES)
        target_include_directories(${name} SYSTEM PRIVATE ${ARG_INCLUDES})
    endif()

    target_compile_definitions(${name} PRIVATE ${ARG_DEFINITIONS})
    target_link_libraries(${name} PRIVATE Qt6::Core Qt6::Test ${ARG_LIBRARIES})

    # The result is also written as a JUnit report (one test case per test function and data row),
    # which the CI turns into a summary of what was tested. The text stays on the standard output.
    add_test(NAME ${name} COMMAND ${name}
        -o -,txt
        -o ${CMAKE_CURRENT_BINARY_DIR}/${name}.xml,junitxml)

    # No display is needed: the tests that use Qt GUI classes run without one too.
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

fluvel_add_app_test(test_per_file_store
    SOURCES
        ${APP_DIR}/core/per_file_store.cpp
)

fluvel_add_app_test(test_image_processing_worker
    SOURCES
        ${APP_DIR}/core/image_processing_worker.cpp
        ${APP_DIR}/core/qimage_utils.cpp
    LIBRARIES
        fluvel::image_processing
        Qt6::Gui
    DEFINITIONS
        FLUVEL_USE_QT
)

fluvel_add_app_test(test_snapshot_worker
    SOURCES
        ${APP_DIR}/core/snapshot_worker.cpp
        ${APP_DIR}/core/file_utils.cpp
    LIBRARIES
        fluvel::image_processing
        Qt6::Gui
)

fluvel_add_app_test(test_snapshot_controller
    SOURCES
        ${APP_DIR}/core/snapshot_controller.cpp
        ${APP_DIR}/core/snapshot_worker.cpp
        ${APP_DIR}/core/file_utils.cpp
    LIBRARIES
        fluvel::image_processing
        Qt6::Gui
)

fluvel_add_app_test(test_image_preview_worker
    SOURCES
        ${APP_DIR}/core/image_preview_worker.cpp
        ${APP_DIR}/core/qimage_utils.cpp
    LIBRARIES
        fluvel::image_processing
        Qt6::Gui
    DEFINITIONS
        FLUVEL_USE_QT
)

# The controller of the image session, with the real worker. DICOM is read by a reader that the
# test gives, so only the detection of the files (dicom_file.cpp) is compiled in.
fluvel_add_app_test(test_image_controller
    SOURCES
        ${APP_DIR}/core/contour_layers.cpp
        ${APP_DIR}/core/dicom_file.cpp
        ${APP_DIR}/core/file_utils.cpp
        ${APP_DIR}/core/image_controller.cpp
        ${APP_DIR}/core/image_processing_worker.cpp
        ${APP_DIR}/core/qimage_utils.cpp
    LIBRARIES
        fluvel::image_processing
        Qt6::Gui
    DEFINITIONS
        FLUVEL_USE_QT
        FLUVEL_ENABLE_DICOM
)

# The recorder of the video session, with a fake exporter in place of video_exporter.cpp (the
# encoding is FFmpeg's, not tested here): see tests/app/fake_video_exporter.hpp.
fluvel_add_app_test(test_video_recorder_worker
    SOURCES
        ${APP_DIR}/core/frame_clock.cpp
        ${APP_DIR}/core/recording_session.cpp
        ${APP_DIR}/core/video_frame_buffer.cpp
        ${APP_DIR}/core/video_frame_spool.cpp
        ${APP_DIR}/core/video_recorder_worker.cpp
        ${APP_DIR}/media/video_exporter_utils.cpp
        fake_video_exporter.cpp
    LIBRARIES
        fluvel::image_processing
        Qt6::Gui
    INCLUDES
        ${APP_DIR}/media
)

# The recording controller, with the same fake exporter.
fluvel_add_app_test(test_recording_controller
    SOURCES
        ${APP_DIR}/core/file_utils.cpp
        ${APP_DIR}/core/frame_clock.cpp
        ${APP_DIR}/core/recording_controller.cpp
        ${APP_DIR}/core/recording_session.cpp
        ${APP_DIR}/core/video_frame_buffer.cpp
        ${APP_DIR}/core/video_frame_spool.cpp
        ${APP_DIR}/core/video_recorder_worker.cpp
        ${APP_DIR}/media/video_exporter_utils.cpp
        fake_video_exporter.cpp
    LIBRARIES
        fluvel::image_processing
        Qt6::Gui
    DEFINITIONS
        FLUVEL_ENABLE_VIDEO_EXPORT
    INCLUDES
        ${APP_DIR}/media
)

# Not tied to Qt: the times are given by the test.
fluvel_add_app_test(test_stream_watchdog
    SOURCES
        ${APP_DIR}/features/video/stream_watchdog.cpp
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

if(FLUVEL_ENABLE_VOLUME_SESSION)
    # The same optional readers as the application (see src/app/CMakeLists.txt): the compressed
    # volumes with zlib, DICOM with GDCM.
    set(VOLUME_TEST_DEFINITIONS FLUVEL_USE_QT
        FLUVEL_TEST_DICOM_DIR="${FLUVEL_ROOT_DIR}/tests/dicom")
    set(VOLUME_TEST_LIBRARIES fluvel::image_processing Qt6::Gui)
    set(VOLUME_TEST_INCLUDES "")

    find_package(ZLIB QUIET)

    if(ZLIB_FOUND)
        list(APPEND VOLUME_TEST_DEFINITIONS FLUVEL_HAS_ZLIB)
        list(APPEND VOLUME_TEST_LIBRARIES ZLIB::ZLIB)
    endif()

    if(FLUVEL_ENABLE_DICOM)
        find_package(GDCM CONFIG QUIET)

        if(GDCM_FOUND AND TARGET gdcmMSFF)
            list(APPEND VOLUME_TEST_DEFINITIONS FLUVEL_ENABLE_DICOM)
            list(APPEND VOLUME_TEST_LIBRARIES gdcmMSFF)

            if(GDCM_INCLUDE_DIRS)
                list(APPEND VOLUME_TEST_INCLUDES ${GDCM_INCLUDE_DIRS})
            endif()
        endif()
    endif()

    # The loaders read the sample files of tests/volume_formats and tests/dicom.
    fluvel_add_app_test(test_volume_formats
        SOURCES
            ${APP_DIR}/core/dicom_file.cpp
            ${APP_DIR}/core/file_utils.cpp
            ${APP_DIR}/features/volume/any_volume.cpp
            ${APP_DIR}/features/volume/dicom_loader.cpp
            ${APP_DIR}/features/volume/volume_drawing.cpp
            ${APP_DIR}/features/volume/volume_formats.cpp
            ${APP_DIR}/features/volume/volume_loader.cpp
        LIBRARIES
            ${VOLUME_TEST_LIBRARIES}
        DEFINITIONS
            ${VOLUME_TEST_DEFINITIONS}
            FLUVEL_TEST_FORMATS_DIR="${FLUVEL_ROOT_DIR}/tests/volume_formats"
        INCLUDES
            ${VOLUME_TEST_INCLUDES}
    )

    fluvel_add_app_test(test_volume_processing_worker
        SOURCES
            ${APP_DIR}/features/volume/any_volume.cpp
            ${APP_DIR}/features/volume/volume_preprocess.cpp
            ${APP_DIR}/features/volume/volume_processing.cpp
            ${APP_DIR}/features/volume/volume_processing_worker.cpp
        LIBRARIES
            fluvel::image_processing
            Qt6::Gui
        DEFINITIONS
            FLUVEL_USE_QT
    )

    fluvel_add_app_test(test_volume_preview_worker
        SOURCES
            ${APP_DIR}/features/volume/any_volume.cpp
            ${APP_DIR}/features/volume/volume_drawing.cpp
            ${APP_DIR}/features/volume/volume_preprocess.cpp
            ${APP_DIR}/features/volume/volume_processing.cpp
            ${APP_DIR}/features/volume/volume_preview_worker.cpp
        LIBRARIES
            fluvel::image_processing
            Qt6::Gui
        DEFINITIONS
            FLUVEL_USE_QT
    )

    fluvel_add_app_test(test_volume_controller
        SOURCES
            ${APP_DIR}/core/dicom_file.cpp
            ${APP_DIR}/core/file_utils.cpp
            ${APP_DIR}/core/per_file_store.cpp
            ${APP_DIR}/features/volume/any_volume.cpp
            ${APP_DIR}/features/volume/dicom_loader.cpp
            ${APP_DIR}/features/volume/volume_drawing.cpp
            ${APP_DIR}/features/volume/raw_volume_store.cpp
            ${APP_DIR}/features/volume/volume_controller.cpp
            ${APP_DIR}/features/volume/volume_formats.cpp
            ${APP_DIR}/features/volume/volume_geometry_store.cpp
            ${APP_DIR}/features/volume/volume_loader.cpp
            ${APP_DIR}/features/volume/volume_preprocess.cpp
            ${APP_DIR}/features/volume/volume_processing.cpp
            ${APP_DIR}/features/volume/volume_processing_worker.cpp
            ${APP_DIR}/features/volume/volume_store_fields.cpp
            ${APP_DIR}/features/volume/volume_writer.cpp
        LIBRARIES
            ${VOLUME_TEST_LIBRARIES}
        DEFINITIONS
            ${VOLUME_TEST_DEFINITIONS}
        INCLUDES
            ${VOLUME_TEST_INCLUDES}
    )
endif()

# The thread of the video session: the frames are QVideoFrame (Qt Multimedia), made by the test.
if(FLUVEL_ENABLE_CAMERA_SOURCE OR FLUVEL_ENABLE_MEDIA_SOURCE)
    find_package(Qt6 REQUIRED COMPONENTS Multimedia)

    fluvel_add_app_test(test_video_processing_thread
        SOURCES
            ${APP_DIR}/core/frame_clock.cpp
            ${APP_DIR}/core/qimage_utils.cpp
            ${APP_DIR}/features/video/video_processing_thread.cpp
        LIBRARIES
            fluvel::image_processing
            Qt6::Gui
            Qt6::Multimedia
        DEFINITIONS
            FLUVEL_USE_QT
    )

    # The controller of the video session, with a source made by the test (a fake one added with
    # addSource()): the camera and the media sources of the application are not built here.
    fluvel_add_app_test(test_video_controller
        SOURCES
            ${APP_DIR}/core/contour_layers.cpp
            ${APP_DIR}/core/frame_clock.cpp
            ${APP_DIR}/core/qimage_utils.cpp
            ${APP_DIR}/features/video/camera_format_utils.cpp
            ${APP_DIR}/features/video/frame_stats_collector.cpp
            ${APP_DIR}/features/video/stream_watchdog.cpp
            ${APP_DIR}/features/video/video_controller.cpp
            ${APP_DIR}/features/video/video_processing_thread.cpp
            ${APP_DIR}/features/video/video_format_utils.cpp
            ${APP_DIR}/features/video/video_source.hpp
            ${APP_DIR}/features/video/video_types.cpp
        LIBRARIES
            fluvel::image_processing
            Qt6::Gui
            Qt6::Multimedia
        DEFINITIONS
            FLUVEL_USE_QT
    )
endif()

if(FLUVEL_ENABLE_MEDIA_SOURCE)
    fluvel_add_app_test(test_media_resume_store
        SOURCES
            ${APP_DIR}/core/per_file_store.cpp
            ${APP_DIR}/features/video/media_resume_store.cpp
    )
endif()
