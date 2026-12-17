Coverage
========

What is tested automatically, and what is not. Use it to choose what to test by
hand: the first table says what the automatic tests already check, the second
what is left, with the checks to do.

The tests are described in :doc:`index`, and each one in :doc:`catalogue`.

What the automatic tests cover
------------------------------

.. list-table::
   :header-rows: 1
   :widths: 24 46 30

   * - Feature
     - What is checked automatically
     - Where
   * - Active contour (the algorithm)
     - The region and the order of the points of 30 cases, against reference
       results; that each case ends on a region that is not trivial; that the
       variants (parameters) change the result; that two runs give the same
       result; the layouts of the images, the order of the colour channels, an
       initial mask; the arguments that are refused; tiny images and extreme
       parameters. The library has no C++ tests of its own: it is tested through
       the bindings.
     - ``tests/python/test_active_contour_reference.py``,
       ``test_bindings.py``, ``test_small_images.py``
   * - Filters, morphology, noise
     - The mean, the median, the dilation and the erosion against a brute-force
       version, on regular images and up to the borders, and on images a bit
       smaller than, as large as and larger than the window (the filters change
       their implementation with the radius and the size of the image), long
       images, and widths around the 16 columns of a tile of the dilation; the
       opening, the closing, the top-hats and the gradient the same way; the
       anisotropic diffusion against a NumPy version of its scheme (both
       conduction functions), its sum of intensities, and that a strong edge is
       kept and a weak one smoothed; the constant and the one-pixel images; that
       the input is not modified; each channel filtered like a gray image; the
       noise, with a seed or without. The mean may differ by one level from the
       mean of its window (it is rounded between its two passes).
     - ``test_bindings.py``, ``test_small_images.py``
   * - Comparison of masks
     - The measures (exact values on known shapes, empty masks, the arguments
       that are refused); in the application, the reading of two masks, the
       reasons why they do not match, the cancel of a reading.
     - ``test_bindings.py``, ``tests/app/test_mask_comparison_controller.cpp``
   * - Python package
     - The version and the commit that the module reports; that the computation
       releases the GIL; the same tests on each wheel built for the release.
     - ``test_bindings.py``, ``wheels.yml``
   * - Examples
     - That every script of ``examples/`` runs to the end and shows an image;
       for the workflow example, its CSV report and its mask and overlay files.
       Also with the sanitizers.
     - ``tests/python/test_examples.py``
   * - Memory errors in the bindings
     - AddressSanitizer and UndefinedBehaviorSanitizer on all the Python tests
       (an error stops the run). The leaks of the code of Fluvel are checked by
       the last test of the run, which fails with the place of the allocation;
       it is skipped without the sanitizers.
     - ``asan-bindings.yml`` (by hand), ``tests/python/test_leaks.py``
   * - Memory errors in the application tests
     - AddressSanitizer and UndefinedBehaviorSanitizer on the C++ tests of the
       application (an error stops the run). The leaks of the code of Fluvel
       are a step of their own, which fails with the place of the allocation;
       the leaks of Qt are ignored.
     - ``asan-app.yml`` (by hand)
   * - Volume session, the logic
     - The loading of a file (events, errors, cancel, one loading at a time), of
       a folder of images, the raw parameters and the choice remembered for a
       file, the export of a mask; the stores of orientation, spacing and raw
       parameters (what is kept, what is refused).
     - ``tests/app/test_volume_controller.cpp``, ``test_volume_stores.cpp``
   * - Reading of the volume formats
     - Every file of ``tests/volume_formats`` (MetaImage, NRRD, detached header,
       compressed, floats, 8 bits) gives the same volume: size, spacing,
       orientation, origin and voxels; the files that are refused (missing,
       unknown extension, no data file, truncated, compressed without zlib);
       NIfTI files written by the test (types, scaling, doubles, orientation
       from the sform, gzip, truncated). Every series of ``tests/dicom``: the
       three sagittal series and the multi-frame files hold the same voxels
       whatever the compression; the rescale slope and intercept (floats and a
       note); a series with its files in any order is put in order of position;
       slices without position follow their numbers; 8-bit series; a folder
       with two series; single images, also as an 8-bit image; the series and
       files that are refused (colour, truncated, not DICOM). The DICOM tests
       are skipped without GDCM, the compressed ones without zlib: read the
       skipped list.
     - ``tests/app/test_volume_formats.cpp``
   * - Computation threads, image and volume
     - The commands that the interface sends to the worker (initialize, pause,
       step, restart, converge, result, cancel) and what comes back: the
       signals and their generation, that only the latest of several
       initializations is run, that a step is one iteration, that nothing
       moves in pause, that the worker never computes ahead of the interface
       (acknowledgement of each frame), that converge sends no frame on the
       way, that the result of a run is kept until the next run, that the
       inside of a volume is only sent while it runs when someone draws it,
       the volumes that cannot be segmented, and that the worker can be
       destroyed while it runs. Small images and volumes, long waits: the
       tests do not depend on the speed of the machine. No test checks the
       speed of a run.
     - ``tests/app/test_image_processing_worker.cpp``,
       ``test_volume_processing_worker.cpp``
   * - Video processing thread
     - That a frame comes back with its timestamp and its stream; that only the
       latest frame is kept when the thread is slower than the source; a frame
       that cannot be read; the preprocessed or the source image and the
       downscale; the answer to the request for the result, also without any new
       frame (paused video); a new size of frame; a change of configuration
       while frames come in; the stop. The frames are made by the test.
     - ``tests/app/test_video_processing_thread.cpp``
   * - Video recorder
     - The states and the signals of a recording; that every frame is encoded in
       order and that the frames sent after the stop are refused; the errors
       (a file that cannot be opened, a frame that cannot be encoded, a file
       that cannot be closed, an invalid frame, a change of size); the buffer
       between the camera and the encoder (full: the recording stops, or the
       oldest frames are discarded; frames that wait on disk come back intact);
       the statistics; the circular mode (segments, old ones removed, a new
       segment when the size changes, a segment that cannot be opened); the
       conversion to standard MP4 (once, at the end, only when asked, a failure
       is a warning); the destruction while it records. The encoder is a fake:
       what FFmpeg writes is not tested.
     - ``tests/app/test_video_recorder_worker.cpp``,
       ``fake_video_exporter.cpp``
   * - Snapshot and preview threads
     - The snapshot thread: the name of the files (base name, timestamp, format,
       never overwriting a file), the mask saved next to the image as a PNG, the
       errors (folder that does not exist, format that cannot be written), the
       order, the limit of the queue, the end with requests waiting. The
       previews of the downscale and of the filters (image and volume): the id of
       the answer, only the latest request is run, a missing or unsupported
       image, the size after the downscale, and for a volume that the slice
       computed on a slab is the one of the filters run on the whole volume.
     - ``tests/app/test_snapshot_worker.cpp``,
       ``test_image_preview_worker.cpp``, ``test_volume_preview_worker.cpp``
   * - Image controller
     - The loading of an image (path, files that do not exist or are not images,
       damaged files, extension that does not match the format, more than 8 bits,
       image given directly); DICOM through a reader given by the test (its
       errors and its warnings); the image displayed according to the downscale
       and the background; the effect of the filters; a change of configuration
       (the contour is cleared, the worker starts again; nothing starts without an
       image or an initial contour); the contour styled for the display and its
       scale; the commands (step, pause, restart, convergence), the segmentation
       and its size, the acknowledgement of the frames. The text of the
       diagnostics is not tested.
     - ``tests/app/test_image_controller.cpp``
   * - Video controller
     - With a source made by the test: the start (a source that is refused, that
       cannot start, a second start); the stream established after the frames and
       the duration of the watchdog, not before; invalid frames and frames after
       the stop; the loss of the stream; a pause that is not a loss, and the
       return of the stream after it; the timeout of the startup; the errors and
       the end of the source; the frames, the contour, the statistics, the
       segmentation (size, scale) and the layers restyled when the settings change.
       The text of the statistics, the camera and media sources are not tested.
     - ``tests/app/test_video_controller.cpp``
   * - Snapshot and recording controllers
     - The snapshots: the state of the stream, the request passed to the window,
       the name and the format of the file taken from the preferences (copied
       when the snapshot is queued), the mask next to the image, a null image, a
       folder that cannot be written, a full queue. The recordings, with a fake
       exporter: the name and the extension from the preferences (codec, circular
       mode, timestamp), the frames accepted only while recording, the states and
       the signals relayed (started, finalized, warning, error, conversion,
       statistics), the conversion and the buffer settings that reach the
       recorder, the end of a recording when the stream goes away, and the
       automatic recordings (on a new stream, on request, a request that waits for
       the end of the previous recording, and that is cancelled).
     - ``tests/app/test_snapshot_controller.cpp``,
       ``test_recording_controller.cpp``
   * - Stream watchdog
     - When the detection of a lost stream is armed (a number of frames and a
       duration, both needed, limits included); the timeout without frame; a
       frame that moves it away; no report while it stabilizes; the age of the
       last frame; the reset.
     - ``tests/app/test_stream_watchdog.cpp``
   * - Settings kept for a file
     - The keys, the entries, what is kept and what is dropped (oldest entries,
       empty values).
     - ``tests/app/test_per_file_store.cpp``
   * - Resume of a media
     - When a media is worth resuming, where it resumes, when it is forgotten (a
       modified file, the end of the media), and that the user and the password of
       a stream address do not make another media.
     - ``tests/app/test_media_resume_store.cpp``
   * - Builds
     - That the application compiles with each feature off, and the packages and
       the mobile apps build.
     - ``build-configurations.yml`` and the release workflows

What has no automatic test
--------------------------

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Not covered
     - Note
   * - The windows and the user interface, widgets and QML
     - No test opens a window or runs a QML page: the image, video and volume
       sessions, the fullscreen and maximized bars, the run buttons, the display
       and the settings panels, the dialogs.
   * - The viewer
     - Zoom, pan, the contour drawn at any zoom, the overlay of statistics, the
       mirror, fullscreen.
   * - Video
     - Camera, media files, network streams and their history, the encoding itself (FFmpeg: codecs, files that play), the hardware
       decoding, the performance.
   * - Volume views and 3D
     - Slices, the cursor, the maximized view, the 3D rendering.
   * - Translations
     - Nothing checks that the strings are translated or that a translation
       fits in its widget.
   * - Mobile
     - The Android and iOS apps are built, not started: permissions (camera,
       gallery), rotation, the keyboard.
   * - Packages
     - The Flatpak, the deb and the AppImage are built, not started.

Checks to do by hand
--------------------

For each change that touches one of these areas, and before a release. Running
the application with ``scripts/run_asan.sh`` (and ``--ui qml`` for the QML
interface) also finds memory errors while doing so; ``scripts/run_tsan.sh`` is
for what runs in several threads (video, camera, the worker of the contour).

Image session
^^^^^^^^^^^^^

* Open an image (file, drag and drop; the gallery on a phone).
* **Start**, **Pause**, **Resume**, **Step** (hold it down: it repeats),
  **Converge**, **Restart**. The buttons are disabled while the session
  prepares, and the texts and icons follow the state. The same in the fullscreen
  bar.
* The algorithm settings, the pre-processing (downscale), the initial contour.
* The display: the colours and the thickness of the contour, no gap in the
  contour at any zoom, the overlay of statistics, fullscreen.
* The mirror setting is not offered for a still image.
* The histogram and the comparison of masks.

Video session
^^^^^^^^^^^^^

* Each source: camera (and the camera switch), media file, network stream (the
  history of the recent streams in the QML interface).
* The mirror: only for the camera; **Auto**, **On** and **Off** on a phone; no
  notification when the source changes.
* Recording, snapshot, export; the resume of a media at the place it stopped.
* A long run, with the sanitizers: no growth of memory, no crash on stop.

Volume session (widgets interface)
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

* Load a file of each format (NRRD, MetaImage, NIfTI, DICOM, raw with its
  dialog) and a folder of images or a DICOM series.
* The run buttons, in the control bar and in the bar of a maximized view.
* Orientation and spacing, the slices and the cursor, the 3D view, the export of
  the mask.

Both interfaces
^^^^^^^^^^^^^^^

* The settings are kept and applied again at the next start.
* Change the language: the texts fit in their buttons.
* **How it works** and **About** open, with the right credits.

Packages and phones
^^^^^^^^^^^^^^^^^^^

* Start the Flatpak, the deb and the AppImage, and open an image and a video.
* On Android and iOS: the permissions, rotation, and the camera.
