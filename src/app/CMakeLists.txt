# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

set(APP_DIR ${CMAKE_CURRENT_SOURCE_DIR})

set(UI_WIN_DIR ${APP_DIR}/ui/windows)
set(UI_COMP_DIR ${APP_DIR}/ui/components)
set(UI_QML_DIR ${APP_DIR}/ui/qml)
set(CORE_DIR ${APP_DIR}/core)
set(INTEROP_DIR ${APP_DIR}/interop)
set(MEDIA_DIR ${APP_DIR}/media)
set(FFMPEG_DIR ${MEDIA_DIR}/ffmpeg)
set(VOLUME_DIR ${APP_DIR}/features/volume)
set(VIDEO_DIR ${APP_DIR}/features/video)

set(app_src
    ${APP_DIR}/main.cpp

    ${APP_DIR}/translator.cpp
    ${APP_DIR}/translator.hpp

    ${UI_COMP_DIR}/volume_plane_style.hpp

    ${UI_COMP_DIR}/icon_loader.cpp
    ${UI_COMP_DIR}/icon_loader.hpp

    ${CORE_DIR}/image_controller.cpp
    ${CORE_DIR}/image_controller.hpp

    ${CORE_DIR}/capture_controller.cpp
    ${CORE_DIR}/capture_controller.hpp

    ${CORE_DIR}/recording_controller.cpp
    ${CORE_DIR}/recording_controller.hpp

    ${CORE_DIR}/snapshot_controller.cpp
    ${CORE_DIR}/snapshot_controller.hpp

    ${CORE_DIR}/recording_controller.cpp
    ${CORE_DIR}/recording_controller.hpp

    ${CORE_DIR}/snapshot_controller.cpp
    ${CORE_DIR}/snapshot_controller.hpp

    ${CORE_DIR}/image_processing_worker.cpp
    ${CORE_DIR}/image_processing_worker.hpp
    ${CORE_DIR}/processing_worker_types.hpp

    ${CORE_DIR}/frame_pipeline.hpp
    ${CORE_DIR}/point_layer.hpp

    ${CORE_DIR}/contour_layers.cpp
    ${CORE_DIR}/contour_layers.hpp

    ${CORE_DIR}/frame_clock.cpp
    ${CORE_DIR}/frame_clock.hpp

    ${CORE_DIR}/application_settings.cpp
    ${CORE_DIR}/application_settings.hpp

    ${CORE_DIR}/application_settings_types.hpp

    ${CORE_DIR}/color_palette.hpp

    ${CORE_DIR}/display_adjustment.cpp
    ${CORE_DIR}/display_adjustment.hpp

    ${CORE_DIR}/streaming_stats.hpp

    ${CORE_DIR}/image_debug.cpp
    ${CORE_DIR}/image_debug.hpp

    ${CORE_DIR}/qimage_utils.cpp
    ${CORE_DIR}/qimage_utils.hpp

    ${CORE_DIR}/file_utils.cpp
    ${CORE_DIR}/file_utils.hpp

    ${CORE_DIR}/dicom_file.cpp
    ${CORE_DIR}/dicom_file.hpp

    ${CORE_DIR}/image_file_reader.hpp

    ${CORE_DIR}/per_file_store.cpp
    ${CORE_DIR}/per_file_store.hpp

    ${CORE_DIR}/time_utils.cpp
    ${CORE_DIR}/time_utils.hpp

    ${CORE_DIR}/frame_rendering_utils.cpp
    ${CORE_DIR}/frame_rendering_utils.hpp

    ${CORE_DIR}/video_recorder_worker.cpp
    ${CORE_DIR}/video_recorder_worker.hpp

    ${CORE_DIR}/snapshot_worker.cpp
    ${CORE_DIR}/snapshot_worker.hpp

    ${CORE_DIR}/video_frame_buffer.cpp
    ${CORE_DIR}/video_frame_buffer.hpp

    ${CORE_DIR}/video_frame_spool.cpp
    ${CORE_DIR}/video_frame_spool.hpp

    ${CORE_DIR}/recording_session.cpp
    ${CORE_DIR}/recording_session.hpp

    ${CORE_DIR}/video_frame_header.hpp

    ${CORE_DIR}/recording_types.hpp

    ${CORE_DIR}/recording_buffer_settings.hpp

    ${MEDIA_DIR}/video_export_settings.hpp
    ${MEDIA_DIR}/video_exporter_backend.hpp

    ${MEDIA_DIR}/video_exporter.cpp
    ${MEDIA_DIR}/video_exporter.hpp

    ${MEDIA_DIR}/video_exporter_utils.cpp
    ${MEDIA_DIR}/video_exporter_utils.hpp

    ${INTEROP_DIR}/image_adapters.hpp
    ${INTEROP_DIR}/color_adapters.hpp
    ${INTEROP_DIR}/contour_adapters.hpp
)

set(app_core_widgets_only_src
    ${UI_COMP_DIR}/image_viewer_interaction.hpp
    ${UI_COMP_DIR}/interaction_set.cpp
    ${UI_COMP_DIR}/interaction_set.hpp
    ${UI_COMP_DIR}/image_viewer_behavior.hpp
    ${UI_COMP_DIR}/image_viewer_listener.hpp
    ${UI_COMP_DIR}/ui_appearance.hpp
    ${UI_COMP_DIR}/ui_theme.hpp
    ${UI_COMP_DIR}/slider_style.hpp
    ${UI_COMP_DIR}/animated_types.hpp
    ${UI_COMP_DIR}/frame_throttle.cpp
    ${UI_COMP_DIR}/frame_throttle.hpp
    ${UI_COMP_DIR}/capture_stats_utils.cpp
    ${UI_COMP_DIR}/capture_stats_utils.hpp
    ${UI_COMP_DIR}/shape_morph.cpp
    ${UI_COMP_DIR}/shape_morph.hpp
    ${CORE_DIR}/image_preview_worker.cpp
    ${CORE_DIR}/image_preview_worker.hpp
    ${CORE_DIR}/image_settings_controller.cpp
    ${CORE_DIR}/image_settings_controller.hpp
    ${CORE_DIR}/phi_editor.cpp
    ${CORE_DIR}/phi_editor.hpp
    ${CORE_DIR}/phi_view_model.cpp
    ${CORE_DIR}/phi_view_model.hpp
    ${CORE_DIR}/shape_type.hpp
    ${CORE_DIR}/run_in_pool.hpp
    ${CORE_DIR}/mask_comparison_controller.cpp
    ${CORE_DIR}/mask_comparison_controller.hpp
    ${CORE_DIR}/qcolor_utils.cpp
    ${CORE_DIR}/qcolor_utils.hpp
    ${CORE_DIR}/device_id_utils.hpp
)

set(app_widgets_src
    ${UI_WIN_DIR}/image_window.cpp
    ${UI_WIN_DIR}/image_window.hpp
    ${UI_WIN_DIR}/histogram_window.cpp
    ${UI_WIN_DIR}/histogram_window.hpp
    ${UI_WIN_DIR}/image_mask_comparison_window.cpp
    ${UI_WIN_DIR}/image_mask_comparison_window.hpp
    ${UI_WIN_DIR}/mask_comparison_window_base.cpp
    ${UI_WIN_DIR}/mask_comparison_window_base.hpp
    ${UI_COMP_DIR}/range_slider.cpp
    ${UI_COMP_DIR}/range_slider.hpp
    ${UI_COMP_DIR}/recent_files_menu.cpp
    ${UI_COMP_DIR}/recent_files_menu.hpp
    ${UI_COMP_DIR}/contrast_control.cpp
    ${UI_COMP_DIR}/contrast_control.hpp
    ${UI_COMP_DIR}/histogram_strip.cpp
    ${UI_COMP_DIR}/histogram_strip.hpp
    ${UI_WIN_DIR}/settings_dialog.cpp
    ${UI_WIN_DIR}/settings_dialog.hpp
    ${UI_WIN_DIR}/preferences_dialog.cpp
    ${UI_WIN_DIR}/preferences_dialog.hpp
    ${UI_WIN_DIR}/about_dialog.cpp
    ${UI_WIN_DIR}/about_dialog.hpp
    ${UI_COMP_DIR}/algo_settings_widget.cpp
    ${UI_COMP_DIR}/algo_settings_widget.hpp
    ${UI_COMP_DIR}/display_settings_widget.cpp
    ${UI_COMP_DIR}/display_settings_widget.hpp
    ${UI_COMP_DIR}/mask_overlay_widget.cpp
    ${UI_COMP_DIR}/mask_overlay_widget.hpp
    ${UI_COMP_DIR}/histogram_widget.cpp
    ${UI_COMP_DIR}/histogram_widget.hpp
    ${UI_COMP_DIR}/color_selector_widget.cpp
    ${UI_COMP_DIR}/color_selector_widget.hpp
    ${UI_COMP_DIR}/kernel_size_spinbox.cpp
    ${UI_COMP_DIR}/kernel_size_spinbox.hpp
    ${UI_COMP_DIR}/image_viewer_widget.cpp
    ${UI_COMP_DIR}/image_viewer_widget.hpp
    ${UI_COMP_DIR}/mini_map_widget.cpp
    ${UI_COMP_DIR}/mini_map_widget.hpp
    ${UI_COMP_DIR}/fullscreen_behavior.cpp
    ${UI_COMP_DIR}/fullscreen_behavior.hpp
    ${UI_COMP_DIR}/autofit_behavior.cpp
    ${UI_COMP_DIR}/autofit_behavior.hpp
    ${UI_COMP_DIR}/compass_overlay.cpp
    ${UI_COMP_DIR}/compass_overlay.hpp
    ${UI_COMP_DIR}/drag_behavior.hpp
    ${UI_COMP_DIR}/pan_behavior.cpp
    ${UI_COMP_DIR}/pan_behavior.hpp
    ${UI_COMP_DIR}/color_picker_behavior.cpp
    ${UI_COMP_DIR}/color_picker_behavior.hpp
    ${UI_COMP_DIR}/pixel_info_behavior.cpp
    ${UI_COMP_DIR}/pixel_info_behavior.hpp
    ${UI_COMP_DIR}/drag_drop_behavior.cpp
    ${UI_COMP_DIR}/drag_drop_behavior.hpp
    ${UI_COMP_DIR}/initialization_behavior.cpp
    ${UI_COMP_DIR}/initialization_behavior.hpp
    ${UI_COMP_DIR}/pixel_info_overlay.cpp
    ${UI_COMP_DIR}/pixel_info_overlay.hpp
    ${UI_COMP_DIR}/contour_point_item.cpp
    ${UI_COMP_DIR}/contour_point_item.hpp
    ${UI_COMP_DIR}/overlay_text_item.cpp
    ${UI_COMP_DIR}/overlay_text_item.hpp
    ${UI_COMP_DIR}/right_panel_toggle_button.cpp
    ${UI_COMP_DIR}/right_panel_toggle_button.hpp
    ${UI_COMP_DIR}/jump_slider.cpp
    ${UI_COMP_DIR}/jump_slider.hpp
    ${UI_COMP_DIR}/styled_slider.cpp
    ${UI_COMP_DIR}/styled_slider.hpp
    ${UI_COMP_DIR}/fullscreen_image_control_bar.cpp
    ${UI_COMP_DIR}/fullscreen_image_control_bar.hpp
    ${UI_COMP_DIR}/run_controls.cpp
    ${UI_COMP_DIR}/run_controls.hpp
    ${UI_COMP_DIR}/animated_tab_widget.cpp
    ${UI_COMP_DIR}/animated_tab_widget.hpp
    ${UI_COMP_DIR}/clickable_label.cpp
    ${UI_COMP_DIR}/clickable_label.hpp
    ${UI_COMP_DIR}/qt_utils.cpp
    ${UI_COMP_DIR}/qt_utils.hpp
    ${UI_COMP_DIR}/font_scale.hpp
    ${UI_COMP_DIR}/styled_tool_button.cpp
    ${UI_COMP_DIR}/styled_tool_button.hpp
    ${UI_COMP_DIR}/animated_icon.cpp
    ${UI_COMP_DIR}/animated_icon.hpp
    ${UI_COMP_DIR}/animated_push_button.hpp
    ${UI_COMP_DIR}/animated_push_button.cpp
    ${UI_COMP_DIR}/scale_animation.cpp
    ${UI_COMP_DIR}/scale_animation.hpp
    ${UI_COMP_DIR}/checked_animation.cpp
    ${UI_COMP_DIR}/checked_animation.hpp
    ${UI_COMP_DIR}/hud_overlay_controller.cpp
    ${UI_COMP_DIR}/hud_overlay_controller.hpp
    ${UI_COMP_DIR}/configuration_actions_widget.cpp
    ${UI_COMP_DIR}/configuration_actions_widget.hpp
    ${UI_COMP_DIR}/capture_controls_widget.cpp
    ${UI_COMP_DIR}/capture_controls_widget.hpp
    ${UI_COMP_DIR}/dialog_utils.cpp
    ${UI_COMP_DIR}/dialog_utils.hpp
    ${UI_COMP_DIR}/capture_status_presenter.cpp
    ${UI_COMP_DIR}/capture_status_presenter.hpp
    ${UI_COMP_DIR}/morph_button.cpp
    ${UI_COMP_DIR}/morph_button.hpp
)

if(FLUVEL_ENABLE_VOLUME_SESSION)
    list(APPEND app_src
        ${VOLUME_DIR}/dicom_loader.cpp
        ${VOLUME_DIR}/dicom_loader.hpp
        ${VOLUME_DIR}/volume_algo_settings_widget.cpp
        ${VOLUME_DIR}/volume_algo_settings_widget.hpp
        ${VOLUME_DIR}/volume_axes.hpp
        ${VOLUME_DIR}/volume_cursor.cpp
        ${VOLUME_DIR}/volume_cursor.hpp
        ${VOLUME_DIR}/volume_display_widget.cpp
        ${VOLUME_DIR}/volume_display_widget.hpp
        ${VOLUME_DIR}/volume_init_settings_widget.cpp
        ${VOLUME_DIR}/volume_init_settings_widget.hpp
        ${VOLUME_DIR}/volume_palette.cpp
        ${VOLUME_DIR}/volume_palette.hpp
        ${VOLUME_DIR}/volume_projection_view.cpp
        ${VOLUME_DIR}/volume_projection_view.hpp
        ${VOLUME_DIR}/volume_slice_view.cpp
        ${VOLUME_DIR}/volume_preprocess.cpp
        ${VOLUME_DIR}/volume_preprocess.hpp
        ${VOLUME_DIR}/volume_preprocess_widget.cpp
        ${VOLUME_DIR}/volume_preprocess_widget.hpp
        ${VOLUME_DIR}/volume_settings_dialog.cpp
        ${VOLUME_DIR}/volume_settings_dialog.hpp
        ${VOLUME_DIR}/volume_slice_view.hpp
        ${VOLUME_DIR}/raw_volume_store.cpp
        ${VOLUME_DIR}/raw_volume_store.hpp
        ${VOLUME_DIR}/volume_window.cpp
        ${VOLUME_DIR}/volume_window.hpp
        ${VOLUME_DIR}/volume_preview_worker.cpp
        ${VOLUME_DIR}/volume_preview_worker.hpp
        ${VOLUME_DIR}/volume_processing_worker.cpp
        ${VOLUME_DIR}/volume_processing_worker.hpp
        ${VOLUME_DIR}/volume_contour.hpp
        ${VOLUME_DIR}/any_volume.cpp
        ${VOLUME_DIR}/any_volume.hpp
        ${VOLUME_DIR}/volume_drawing.cpp
        ${VOLUME_DIR}/volume_drawing.hpp
        ${VOLUME_DIR}/volume_processing.cpp
        ${VOLUME_DIR}/volume_processing.hpp
        ${VOLUME_DIR}/volume_geometry.hpp
        ${VOLUME_DIR}/volume_controller.cpp
        ${VOLUME_DIR}/volume_controller.hpp
        ${VOLUME_DIR}/volume_geometry_store.cpp
        ${VOLUME_DIR}/volume_geometry_store.hpp
        ${VOLUME_DIR}/volume_store_fields.cpp
        ${VOLUME_DIR}/volume_store_fields.hpp
        ${VOLUME_DIR}/volume_formats.cpp
        ${VOLUME_DIR}/volume_formats.hpp
        ${VOLUME_DIR}/volume_loader.cpp
        ${VOLUME_DIR}/volume_loader.hpp
        ${VOLUME_DIR}/volume_writer.cpp
        ${VOLUME_DIR}/volume_writer.hpp
    )

    list(APPEND app_widgets_src
        ${VOLUME_DIR}/dicom_series_dialog.cpp
        ${VOLUME_DIR}/dicom_series_dialog.hpp
        ${VOLUME_DIR}/raw_volume_dialog.cpp
        ${VOLUME_DIR}/raw_volume_dialog.hpp
        ${VOLUME_DIR}/orientation_fields.cpp
        ${VOLUME_DIR}/orientation_fields.hpp
        ${VOLUME_DIR}/mask_comparison_window.cpp
        ${VOLUME_DIR}/mask_comparison_window.hpp
        ${VOLUME_DIR}/focused_view_controls.cpp
        ${VOLUME_DIR}/focused_view_controls.hpp
    )
endif()

if(FLUVEL_ENABLE_CAMERA_SOURCE)
    list(APPEND app_src
        ${VIDEO_DIR}/camera_video_source.cpp
        ${VIDEO_DIR}/camera_video_source.hpp
    )

    list(APPEND app_widgets_src
        ${VIDEO_DIR}/camera_source_panel.cpp
        ${VIDEO_DIR}/camera_source_panel.hpp
    )
endif()

if(FLUVEL_ENABLE_MEDIA_SOURCE)
    list(APPEND app_src
        ${VIDEO_DIR}/media_format_utils.cpp
        ${VIDEO_DIR}/media_format_utils.hpp
        ${VIDEO_DIR}/media_resume_store.cpp
        ${VIDEO_DIR}/media_resume_store.hpp
        ${VIDEO_DIR}/media_video_source.cpp
        ${VIDEO_DIR}/media_video_source.hpp
    )

    list(APPEND app_widgets_src
        ${VIDEO_DIR}/media_source_panel.cpp
        ${VIDEO_DIR}/media_source_panel.hpp
    )
endif()

# The video session (common part of the sources). It is the only part of the application that
# uses Qt Multimedia.
if(FLUVEL_ENABLE_CAMERA_SOURCE OR FLUVEL_ENABLE_MEDIA_SOURCE)
    list(APPEND app_src
        ${VIDEO_DIR}/video_controller.cpp
        ${VIDEO_DIR}/video_controller.hpp
        ${VIDEO_DIR}/stream_watchdog.cpp
        ${VIDEO_DIR}/stream_watchdog.hpp
        ${VIDEO_DIR}/video_types.cpp
        ${VIDEO_DIR}/video_types.hpp
        ${VIDEO_DIR}/video_source.hpp
        ${VIDEO_DIR}/video_processing_thread.cpp
        ${VIDEO_DIR}/video_processing_thread.hpp
        ${VIDEO_DIR}/frame_stats_collector.cpp
        ${VIDEO_DIR}/frame_stats_collector.hpp
        ${VIDEO_DIR}/camera_format_utils.cpp
        ${VIDEO_DIR}/camera_format_utils.hpp
        ${VIDEO_DIR}/video_format_utils.cpp
        ${VIDEO_DIR}/video_format_utils.hpp
    )

    list(APPEND app_core_widgets_only_src
        ${VIDEO_DIR}/video_source_panel.hpp
    )

    list(APPEND app_widgets_src
        ${VIDEO_DIR}/resume_prompt_widget.cpp
        ${VIDEO_DIR}/resume_prompt_widget.hpp
        ${VIDEO_DIR}/video_window.cpp
        ${VIDEO_DIR}/video_window.hpp
        ${VIDEO_DIR}/video_settings_dialog.cpp
        ${VIDEO_DIR}/video_settings_dialog.hpp
        ${VIDEO_DIR}/timeline_slider.cpp
        ${VIDEO_DIR}/timeline_slider.hpp
        ${VIDEO_DIR}/audio_volume_slider.cpp
        ${VIDEO_DIR}/audio_volume_slider.hpp
        ${VIDEO_DIR}/fullscreen_video_control_bar.cpp
        ${VIDEO_DIR}/fullscreen_video_control_bar.hpp
        ${VIDEO_DIR}/audio_volume_controller.cpp
        ${VIDEO_DIR}/audio_volume_controller.hpp
        ${VIDEO_DIR}/video_shortcut_manager.cpp
        ${VIDEO_DIR}/video_shortcut_manager.hpp
    )
endif()

if(FLUVEL_USE_VIDEO_EXPORT)

    list(APPEND app_src
        ${FFMPEG_DIR}/ffmpeg_video_exporter.cpp
        ${FFMPEG_DIR}/ffmpeg_video_exporter.hpp

        ${FFMPEG_DIR}/ffmpeg_codec_utils.cpp
        ${FFMPEG_DIR}/ffmpeg_codec_utils.hpp

        ${FFMPEG_DIR}/ffmpeg_utils.cpp
        ${FFMPEG_DIR}/ffmpeg_utils.hpp

        ${FFMPEG_DIR}/ffmpeg_remux.cpp
        ${FFMPEG_DIR}/ffmpeg_remux.hpp
    )

endif()

# Not built with the QML user interface, which does not link Qt Widgets:
# - app_widgets_src: the sources that depend on Qt Widgets (windows, dialogs, widgets);
# - app_core_widgets_only_src: the sources of the core that only the widgets user interface uses
#   (the contour editing, the previews, the comparison of masks, ...), without a dependency on
#   Qt Widgets.
if(NOT FLUVEL_ENABLE_QML_UI)
    list(APPEND app_src ${app_widgets_src} ${app_core_widgets_only_src})
endif()

qt_add_executable(${APP_TARGET_NAME}
    ${app_src})

if(FLUVEL_PLATFORM_LINUX)
    set(FLUVEL_OUTPUT_NAME "fluvel-set")
else()
    set(FLUVEL_OUTPUT_NAME "FluvelSet")
endif()

set_target_properties(${APP_TARGET_NAME} PROPERTIES
    AUTOMOC ON
    AUTORCC ON
    AUTOUIC ON
    OUTPUT_NAME ${FLUVEL_OUTPUT_NAME}
)

# Set here and not with the packaging: Qt reads the Info.plist when it finalizes the target,
# at the end of this file, to link the permission plugins.
if(FLUVEL_PLATFORM_IOS)
    set_target_properties(${APP_TARGET_NAME} PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST "${FLUVEL_PACKAGING_DIR}/ios/Info.plist.in"
        MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.fluvel-io.fluvelset"
        MACOSX_BUNDLE_BUNDLE_NAME "Fluvel Set"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    )

    # The icons, copied into the bundle (see CFBundleIcons in the Info.plist).
    file(GLOB FLUVEL_IOS_ICONS CONFIGURE_DEPENDS "${FLUVEL_PACKAGING_DIR}/ios/icons/*.png")
    target_sources(${APP_TARGET_NAME} PRIVATE ${FLUVEL_IOS_ICONS})
    set_property(TARGET ${APP_TARGET_NAME} APPEND PROPERTY RESOURCE ${FLUVEL_IOS_ICONS})

    # The snapshots go to the photo library.
    if(FLUVEL_ENABLE_QML_UI)
        target_sources(${APP_TARGET_NAME} PRIVATE ${UI_QML_DIR}/gallery_ios.mm)
        set_source_files_properties(${UI_QML_DIR}/gallery_ios.mm PROPERTIES
            COMPILE_OPTIONS -fobjc-arc)
        target_link_libraries(${APP_TARGET_NAME} PRIVATE "-framework Photos")
    endif()

    # The media backend of Qt Multimedia is static and needs the FFmpeg frameworks of Qt.
    if(FLUVEL_ENABLE_CAMERA_SOURCE OR FLUVEL_ENABLE_MEDIA_SOURCE)
        qt_add_ios_ffmpeg_libraries(${APP_TARGET_NAME})
        # Only Xcode embeds them: with another generator, they are copied by the
        # caller (see the iOS workflow), where the application looks for them.
        set_property(TARGET ${APP_TARGET_NAME} APPEND PROPERTY
            BUILD_RPATH "@executable_path/Frameworks")
    endif()
endif()

# --- QML user interface (Kirigami): the video session ---
if(FLUVEL_ENABLE_QML_UI)
    target_sources(${APP_TARGET_NAME} PRIVATE
        ${VIDEO_DIR}/video_qml_app.cpp
        ${VIDEO_DIR}/video_qml_app.hpp
        ${UI_QML_DIR}/camera_permission.cpp
        ${UI_QML_DIR}/camera_permission.hpp
        ${UI_QML_DIR}/gallery.cpp
        ${UI_QML_DIR}/gallery.hpp
    )

    qt_add_qml_module(${APP_TARGET_NAME}
        URI FluvelSet
        VERSION 1.0
        RESOURCE_PREFIX /qt/qml
        # The C++ types that QML sees: FrameView and the singletons of the video session.
        SOURCES
            ${UI_QML_DIR}/frame_view_item.cpp
            ${UI_QML_DIR}/frame_view_item.hpp
            ${UI_QML_DIR}/about_model.cpp
            ${UI_QML_DIR}/about_model.hpp
            ${VIDEO_DIR}/video_session_model.cpp
            ${VIDEO_DIR}/video_session_model.hpp
            ${VIDEO_DIR}/video_settings_model.cpp
            ${VIDEO_DIR}/video_settings_model.hpp
            ${VIDEO_DIR}/video_display_model.cpp
            ${VIDEO_DIR}/video_display_model.hpp
            features/image/image_session_model.cpp
            features/image/image_session_model.hpp
        # Paths relative to this folder, as Qt recommends: they are also the paths of the
        # files in the resources of the module.
        QML_FILES
            features/video/qml/Main.qml
            features/video/qml/VideoPage.qml
            features/video/qml/SettingsPage.qml
            features/video/qml/DisplayPanel.qml
            features/video/qml/RoundIconButton.qml
            features/video/qml/StartStopIcon.qml
            features/video/qml/FlipIcon.qml
            features/video/qml/AboutPanel.qml
            features/video/qml/HowItWorksPanel.qml
            features/video/qml/GestureView.qml
            features/image/qml/ImagePage.qml
    )

    # The drawings of the "How it works" slides.
    set(FLUVEL_MOBILE_FIGURES_DIR "${PROJECT_SOURCE_DIR}/assets/figures/mobile")
    file(GLOB FLUVEL_MOBILE_FIGURES CONFIGURE_DEPENDS "${FLUVEL_MOBILE_FIGURES_DIR}/*.svg")
    qt_add_resources(${APP_TARGET_NAME} fluvel_mobile_figures
        PREFIX /figures
        BASE "${FLUVEL_MOBILE_FIGURES_DIR}"
        FILES ${FLUVEL_MOBILE_FIGURES}
    )

    target_include_directories(${APP_TARGET_NAME} PRIVATE
        ${UI_QML_DIR}
        ${APP_DIR}/features/image
    )

    target_link_libraries(${APP_TARGET_NAME} PRIVATE
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
        KF6::Kirigami
    )

    # On Android, the Kirigami QML module is installed with the other dependencies.
    if(FLUVEL_PLATFORM_ANDROID)
        set_property(TARGET ${APP_TARGET_NAME} APPEND PROPERTY
            QT_QML_IMPORT_PATH "${CMAKE_INSTALL_PREFIX}/lib/qml")
    endif()

    # On iOS, Qt and Kirigami are static: the plugins of the QML modules are linked into the
    # application. They are found by scanning the imports, in the folder of Kirigami too.
    if(FLUVEL_PLATFORM_IOS)
        get_filename_component(FLUVEL_KIRIGAMI_QML_PREFIX "${KF6Kirigami_DIR}/../../qml" ABSOLUTE)
        set_property(TARGET ${APP_TARGET_NAME} APPEND PROPERTY
            QT_QML_IMPORT_PATH "${FLUVEL_KIRIGAMI_QML_PREFIX}")
    endif()
endif()

# --- Translations (.ts -> .qm, embedded under :/i18n) ---
qt_add_translations(${APP_TARGET_NAME}
    TS_FILES ${FLUVEL_TRANSLATIONS_DIR}/fluvel_fr.ts
             ${FLUVEL_TRANSLATIONS_DIR}/fluvel_es.ts
             ${FLUVEL_TRANSLATIONS_DIR}/fluvel_de.ts
             ${FLUVEL_TRANSLATIONS_DIR}/fluvel_zh_CN.ts
             ${FLUVEL_TRANSLATIONS_DIR}/fluvel_pt_BR.ts
             ${FLUVEL_TRANSLATIONS_DIR}/fluvel_pt_PT.ts
             ${FLUVEL_TRANSLATIONS_DIR}/fluvel_it.ts
             ${FLUVEL_TRANSLATIONS_DIR}/fluvel_ru.ts
             ${FLUVEL_TRANSLATIONS_DIR}/fluvel_ja.ts
             ${FLUVEL_TRANSLATIONS_DIR}/fluvel_ko.ts
             ${FLUVEL_TRANSLATIONS_DIR}/fluvel_pl.ts
             ${FLUVEL_TRANSLATIONS_DIR}/fluvel_nl.ts
             ${FLUVEL_TRANSLATIONS_DIR}/fluvel_tr.ts
             ${FLUVEL_TRANSLATIONS_DIR}/fluvel_id.ts
             ${FLUVEL_TRANSLATIONS_DIR}/fluvel_vi.ts
)

set(APP_RESOURCES
    ${FLUVEL_RESOURCES_DIR}/icons/app/fluvel.svg
    ${FLUVEL_RESOURCES_DIR}/icons/app/fluvel-16.png
    ${FLUVEL_RESOURCES_DIR}/icons/app/fluvel-22.png
    ${FLUVEL_RESOURCES_DIR}/icons/app/fluvel-32.png
    ${FLUVEL_RESOURCES_DIR}/icons/app/fluvel-48.png
    ${FLUVEL_RESOURCES_DIR}/icons/app/fluvel-64.png
    ${FLUVEL_RESOURCES_DIR}/icons/app/fluvel-128.png
    ${FLUVEL_RESOURCES_DIR}/icons/app/fluvel-256.png


    ${FLUVEL_RESOURCES_DIR}/icons/actions/image-session-symbolic.svg
    ${FLUVEL_RESOURCES_DIR}/icons/actions/volume-session-symbolic.svg
    ${FLUVEL_RESOURCES_DIR}/icons/actions/application-exit-symbolic.svg

    ${FLUVEL_RESOURCES_DIR}/icons/actions/edit-clear-history-symbolic.svg

    ${FLUVEL_RESOURCES_DIR}/icons/actions/measure-symbolic.svg
    ${FLUVEL_RESOURCES_DIR}/icons/actions/histogram-symbolic.svg
    ${FLUVEL_RESOURCES_DIR}/icons/actions/settings-symbolic.svg
    ${FLUVEL_RESOURCES_DIR}/icons/actions/language-symbolic.svg
    ${FLUVEL_RESOURCES_DIR}/icons/actions/help-about-symbolic.svg

    ${FLUVEL_RESOURCES_DIR}/icons/actions/go-next-symbolic.svg

    ${FLUVEL_RESOURCES_DIR}/icons/actions/camera-video-symbolic.svg
    ${FLUVEL_RESOURCES_DIR}/icons/actions/camera-switch-symbolic.svg
    ${FLUVEL_RESOURCES_DIR}/icons/actions/camera-photo-symbolic.svg
    ${FLUVEL_RESOURCES_DIR}/icons/actions/color-picker-symbolic.svg
    ${FLUVEL_RESOURCES_DIR}/icons/actions/view-visible-symbolic.svg
    ${FLUVEL_RESOURCES_DIR}/icons/actions/globe-symbolic.svg
    ${FLUVEL_RESOURCES_DIR}/icons/actions/smooth_rendering-symbolic.svg


    ${FLUVEL_RESOURCES_DIR}/icons/file/document-open-recent-symbolic.svg
    ${FLUVEL_RESOURCES_DIR}/icons/file/document-open-symbolic.svg
    ${FLUVEL_RESOURCES_DIR}/icons/file/document-save-as-symbolic.svg
    ${FLUVEL_RESOURCES_DIR}/icons/file/folder-symbolic.svg
    ${FLUVEL_RESOURCES_DIR}/icons/file/video-symbolic.svg

    ${FLUVEL_RESOURCES_DIR}/icons/media/media-playback-pause-symbolic.svg
    ${FLUVEL_RESOURCES_DIR}/icons/media/media-playback-start-symbolic.svg
    ${FLUVEL_RESOURCES_DIR}/icons/media/media-playback-stop-symbolic.svg
    ${FLUVEL_RESOURCES_DIR}/icons/media/media-playlist-repeat-symbolic.svg
    ${FLUVEL_RESOURCES_DIR}/icons/media/media-seek-forward-symbolic.svg

    ${FLUVEL_RESOURCES_DIR}/icons/view/sidebar-right-hide.svg
    ${FLUVEL_RESOURCES_DIR}/icons/view/sidebar-right-show.svg
    ${FLUVEL_RESOURCES_DIR}/icons/view/mirror-symbolic.svg

    ${FLUVEL_RESOURCES_DIR}/icons/status/check-symbolic.svg
    ${FLUVEL_RESOURCES_DIR}/icons/status/audio-volume-muted.svg
    ${FLUVEL_RESOURCES_DIR}/icons/status/audio-volume-low.svg
    ${FLUVEL_RESOURCES_DIR}/icons/status/audio-volume-medium.svg
    ${FLUVEL_RESOURCES_DIR}/icons/status/audio-volume-high.svg

    ${FLUVEL_RESOURCES_DIR}/licenses/Licence_CeCILL_V2.1-en.txt
    ${FLUVEL_RESOURCES_DIR}/licenses/Licence_CeCILL_V2.1-fr.txt
    ${FLUVEL_RESOURCES_DIR}/licenses/LGPL-3.0.txt
)

foreach(res ${APP_RESOURCES})
    file(RELATIVE_PATH rel_path ${FLUVEL_RESOURCES_DIR} ${res})
    set_source_files_properties(
        ${res}
        PROPERTIES QT_RESOURCE_ALIAS ${rel_path}
    )
endforeach()

qt_add_resources(${APP_TARGET_NAME} app_resources
    PREFIX "/"
    FILES ${APP_RESOURCES}
)

if(FLUVEL_ENABLE_VOLUME_SESSION)
    # Demo volume of the volume window. Stored uncompressed (no zlib needed to read it) and
    # compressed by rcc: the default threshold of rcc is too strict for this file.
    set(DEMO_VOLUME ${FLUVEL_RESOURCES_DIR}/data/MRHead.nrrd)
    set_source_files_properties(${DEMO_VOLUME} PROPERTIES QT_RESOURCE_ALIAS data/MRHead.nrrd)

    qt_add_resources(${APP_TARGET_NAME} demo_resources
        PREFIX "/"
        OPTIONS --threshold 50
        FILES ${DEMO_VOLUME}
    )
endif()

target_include_directories(${APP_TARGET_NAME} PRIVATE
    ${CORE_DIR}
    ${UI_COMP_DIR}
    ${UI_WIN_DIR}
    ${INTEROP_DIR}
    ${MEDIA_DIR}
    ${VOLUME_DIR}
    ${VIDEO_DIR}
)

if(FLUVEL_USE_VIDEO_EXPORT)

    target_include_directories(${APP_TARGET_NAME} PRIVATE
            ${FFMPEG_DIR}
        )

        if(WIN32)
            target_link_libraries(${APP_TARGET_NAME} PRIVATE
                ffmpeg::ffmpeg
            )
        else()
            target_link_libraries(${APP_TARGET_NAME} PRIVATE
                PkgConfig::FFMPEG
            )
        endif()

endif()

if(FLUVEL_ENABLE_VOLUME_SESSION)
    # zlib is optional: it is only needed to read the compressed (gzip) NRRD and MetaImage volumes.
    find_package(ZLIB QUIET)

    if(ZLIB_FOUND)
        target_compile_definitions(${APP_TARGET_NAME} PRIVATE FLUVEL_HAS_ZLIB)
        target_link_libraries(${APP_TARGET_NAME} PRIVATE ZLIB::ZLIB)
    else()
        fluvel_optional_missing(
            "zlib was not found: the compressed (gzip) NRRD and MetaImage volumes cannot be read.")
    endif()

    message(STATUS "zlib (compressed NRRD and MetaImage volumes): ${ZLIB_FOUND}")

    if(FLUVEL_ENABLE_DICOM)
        # GDCM reads the DICOM series and files (including the JPEG 2000 and lossless JPEG ones).
        # Its configuration file comes from the system package or from the Conan recipe.
        find_package(GDCM CONFIG QUIET)

        if(GDCM_FOUND AND TARGET gdcmMSFF)
            target_compile_definitions(${APP_TARGET_NAME} PRIVATE FLUVEL_ENABLE_DICOM)
            target_link_libraries(${APP_TARGET_NAME} PRIVATE gdcmMSFF)

            if(GDCM_INCLUDE_DIRS)
                target_include_directories(${APP_TARGET_NAME} SYSTEM PRIVATE ${GDCM_INCLUDE_DIRS})
            endif()

            set(FLUVEL_GDCM_FOUND TRUE)
        else()
            set(FLUVEL_GDCM_FOUND FALSE)
            fluvel_optional_missing(
                "GDCM was not found: the DICOM images and series cannot be read.")
        endif()

        message(STATUS "GDCM (DICOM images and series): ${FLUVEL_GDCM_FOUND}")
    endif()
endif()

fluvel_configure_target(${APP_TARGET_NAME})

set(APP_QT_LIBS
    Qt6::Core
    Qt6::Gui
    Qt6::Svg
)

# The QML user interface only needs Qt Gui: Qt Widgets is linked for the widgets one.
if(NOT FLUVEL_ENABLE_QML_UI)
    list(APPEND APP_QT_LIBS Qt6::Widgets)
endif()

if(FLUVEL_ENABLE_CAMERA_SOURCE OR FLUVEL_ENABLE_MEDIA_SOURCE)
    list(APPEND APP_QT_LIBS
        Qt6::Multimedia
    )
endif()

target_link_libraries(${APP_TARGET_NAME} PRIVATE
    ${APP_QT_LIBS}
    fluvel::image_processing
)

# 3D view of a volume: QRhi (Qt GuiPrivate) and shaders compiled to the format of each graphics
# API of Qt. Only built when FLUVEL_USE_VOLUME_RENDERING_3D is ON (see cmake/fluvel_qt.cmake).
if(FLUVEL_USE_VOLUME_RENDERING_3D)
    target_sources(${APP_TARGET_NAME} PRIVATE
        ${VOLUME_DIR}/volume_3d_panel.cpp
        ${VOLUME_DIR}/volume_3d_panel.hpp
        ${VOLUME_DIR}/volume_3d_view.cpp
        ${VOLUME_DIR}/volume_3d_view.hpp
    )

    target_link_libraries(${APP_TARGET_NAME} PRIVATE Qt6::GuiPrivate)

    qt_add_shaders(${APP_TARGET_NAME} "volume_shaders"
        PREFIX "/shaders"
        BASE ${VOLUME_DIR}/shaders
        GLSL "300 es,330"
        HLSL 50
        MSL 12
        FILES
            ${VOLUME_DIR}/shaders/mip.vert
            ${VOLUME_DIR}/shaders/mip.frag
    )
endif()

include(${FLUVEL_ROOT_DIR}/cmake/fluvel_compile_definitions.cmake)
include(${FLUVEL_ROOT_DIR}/cmake/fluvel_build_info.cmake)
