Application Core
================

The Application Core module contains the controllers, runtime services
and shared infrastructure used by the Qt application.

It coordinates image and video processing workflows, manages application
settings, provides diagnostic and utility facilities, and acts as the
bridge between the user interface and the underlying Fluvel IP library.

The module includes controllers, processing workers, configuration management,
video processing infrastructure, recording components and shared utilities
used throughout the application.

Controllers
-----------

.. doxygenfile:: image_controller.hpp

.. doxygenfile:: image_settings_controller.hpp

.. doxygenfile:: video_controller.hpp

.. doxygenfile:: volume_controller.hpp

.. doxygenfile:: snapshot_controller.hpp

.. doxygenfile:: recording_controller.hpp

.. doxygenfile:: mask_comparison_controller.hpp


Execution
---------

.. doxygenfile:: processing_worker_types.hpp

.. doxygenfile:: image_processing_worker.hpp

.. doxygenfile:: volume_processing_worker.hpp

.. doxygenfile:: image_preview_worker.hpp

.. doxygenfile:: volume_preview_worker.hpp

.. doxygenfile:: video_processing_thread.hpp

.. doxygenfile:: video_recorder_worker.hpp

.. doxygenfile:: snapshot_worker.hpp


Configuration
-------------

.. doxygenfile:: application_settings.hpp

.. doxygenfile:: application_settings_types.hpp


Display
-------

The colors and the adjustments applied to what the viewer draws. They only
change the screen: the images given to the algorithms, the pixel values read
under the cursor and the exported files are never modified.

.. doxygenfile:: color_palette.hpp

.. doxygenfile:: display_adjustment.hpp


Video Sources
-------------

.. doxygenfile:: video_source.hpp

.. doxygenfile:: camera_video_source.hpp

.. doxygenfile:: media_video_source.hpp

.. doxygenfile:: media_resume_store.hpp


Video Processing
----------------

.. doxygenfile:: video_types.hpp

.. doxygenfile:: camera_format_utils.hpp

.. doxygenfile:: video_format_utils.hpp

.. doxygenfile:: media_format_utils.hpp

.. doxygenfile:: frame_rendering_utils.hpp

.. doxygenfile:: frame_pipeline.hpp

.. doxygenfile:: frame_clock.hpp

.. doxygenfile:: streaming_stats.hpp

.. doxygenfile:: frame_stats_collector.hpp


Display Layers
--------------

.. doxygenfile:: point_layer.hpp

.. doxygenfile:: contour_layers.hpp


Recording
---------

.. doxygenfile:: recording_types.hpp

.. doxygenfile:: recording_session.hpp

.. doxygenfile:: recording_buffer_settings.hpp

.. doxygenfile:: video_frame_header.hpp

.. doxygenfile:: video_frame_buffer.hpp

.. doxygenfile:: video_frame_spool.hpp


Image Editing
-------------

.. doxygenfile:: phi_editor.hpp

.. doxygenfile:: phi_view_model.hpp

.. doxygenfile:: shape_type.hpp


Volumes
-------

.. doxygenfile:: any_volume.hpp

.. doxygenfile:: volume_processing.hpp

.. doxygenfile:: volume_drawing.hpp

.. doxygenfile:: volume_geometry.hpp

.. doxygenfile:: volume_contour.hpp

.. doxygenfile:: volume_formats.hpp

.. doxygenfile:: volume_axes.hpp

.. doxygenfile:: volume_loader.hpp

.. doxygenfile:: dicom_loader.hpp

.. doxygenfile:: volume_writer.hpp

.. doxygenfile:: raw_volume_store.hpp

.. doxygenfile:: volume_geometry_store.hpp

.. doxygenfile:: volume_store_fields.hpp

.. doxygenfile:: volume_preprocess.hpp


Utilities
---------

.. doxygenfile:: image_debug.hpp

.. doxygenfile:: qimage_utils.hpp

.. doxygenfile:: file_utils.hpp

.. doxygenfile:: image_file_reader.hpp

.. doxygenfile:: dicom_file.hpp

.. doxygenfile:: per_file_store.hpp

.. doxygenfile:: run_in_pool.hpp

.. doxygenfile:: qcolor_utils.hpp

.. doxygenfile:: device_id_utils.hpp

.. doxygenfile:: time_utils.hpp

.. doxygenfile:: stream_watchdog.hpp


Localization
------------

.. doxygenfile:: translator.hpp

