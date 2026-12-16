Qt Application
==============

The Qt application provides the graphical user interface and runtime
infrastructure of Fluvel Set.

It is responsible for user interaction, session management, camera and
image workflows, and integration with the underlying Fluvel IP image
processing library.

Source layout
-------------

The sources of the application (``src/app``) are organized in two ways.
What every session shares is organized by technical layer; what belongs to
one session only is organized by feature. The image session is the base of
the application, not a feature: it is the window that opens at start, it
uses the shared layers and it opens the other sessions. The folder
``features/image/`` is not this session: the QML user interface has no widgets
window, so its image view and the model of this view are kept there. The
controller (``ImageController``) and the processing are the same for both.

.. list-table::
   :header-rows: 1
   :widths: 24 76

   * - Folder
     - Content
   * - ``core/``
     - Application core: the controllers of the image session and the
       shared ones (capture, mask comparison), the workers, the settings,
       the recording, the display layers and the utilities (files, stores,
       thread pool).
   * - ``ui/components/``
     - Reusable widgets and behaviors of the viewers (zoom, pan, drag and
       drop, full screen...).
   * - ``ui/windows/``
     - The windows and dialogs of the image session, and the ones shared by
       the sessions (preferences, about, mask comparison base).
   * - ``interop/``
     - Adapters between the Qt types and the Fluvel IP types (QImage,
       QColor, QPointF).
   * - ``media/``
     - Video export, with FFmpeg as backend.
   * - ``features/image/``
     - Only what the QML user interface adds for the image session: its model
       and its page. The image session itself stays in the shared layers
       (``core/``, ``ui/``).
   * - ``features/video/``
     - The video session: video files and camera, their sources, their
       controller and their window.
   * - ``features/volume/``
     - The volume session: volume formats and DICOM, the volume and its
       processing, the controller, the views and the window.

The application has a second user interface, written in QML with Kirigami,
used on Android and iOS (``FLUVEL_ENABLE_QML_UI``). It has the video and the
image sessions, and replaces the windows only: the controllers are the same.
Its components are in ``ui/qml/`` and in the ``qml/`` folder of each feature,
and a model (``VideoSessionModel``, ``ImageSessionModel``) connects them to the
controller of the session.
Its C++ classes are described in :doc:`app_qml`.

The dependencies go in one direction only:

- **A feature depends on the shared layers, never the reverse.** What two
  sessions need goes down into a shared layer (for example the per-file
  stores and the thread pool helper).
- **A feature does not depend on another feature.**
- **The image session opens the features.** Its window creates the video and
  volume windows, and gives a feature to the core when the core needs it:
  DICOM images are read by the volume session, and the image window gives
  this reader to ``ImageController`` (see ``ImageController::setDicomReader()``).

One exception is accepted: the drag and drop behavior and the About dialog
ask the video session which video formats can be read
(``media_format_utils``), to accept the dropped videos and to list the
formats. Both only do it when the video files are built
(``FLUVEL_ENABLE_MEDIA_SOURCE``).

Architecture
------------

Fluvel Set follows a mixed MVC/MVP architecture. The controllers drive the
session (sources, threads, workers, settings) and also play the role of
presenter: they turn the results of the algorithm into what the view
displays. The view is passive and the windows only connect the components
together. The algorithm itself, in Fluvel IP, does not depend on Qt.

.. raw:: html

   <div style="text-align:center;">
     <a href="../../_static/architecture_layers.svg" target="_blank">
       <img src="../../_static/architecture_layers.svg"
            style="max-width:420px; width:100%; height:auto;">
     </a>
   </div>

Threads and data flow
---------------------

Every long computation of the application runs outside the GUI thread, and
every thread follows the same producer/consumer scheme: a producer hands data
to a consumer that lives in another thread, and the two never wait for each
other, except where this is wanted. What changes from one case to another is
the answer to a single question: **what happens when the consumer is slower
than the producer?** The data can be dropped, the producer can wait, or the
data can be stored.

.. list-table::
   :header-rows: 1
   :widths: 18 24 58

   * - Case
     - Producer -> consumer
     - If the consumer is slower
   * - Video session
     - video source -> processing thread
     - **Drop**: only the latest frame is kept, the older ones are lost, so
       the latency stays bounded.
   * - Image session
     - worker -> display
     - **Wait**: the worker does not compute a new frame until the controller
       has acknowledged the previous one (back-pressure).
   * - Volume session
     - worker -> display
     - **Wait** as in the image session, for the contour of each frame. The
       inside of the contour is **dropped** to one every 200 ms while the
       contour runs, and only sent when the 3D view shows it. In the projection
       view, the images are **latest wins** and the shell of the segmentation
       is **dropped** to one every 100 ms.
   * - Reading a volume or a mask, writing a mask
     - GUI thread -> thread of the pool
     - **One at a time**: a new reading during a reading is ignored; the
       reading in progress can be cancelled.
   * - Settings preview
     - window -> worker
     - **Latest wins**: only the latest request is computed. Each request has
       a number, and an answer that no longer matches the last request is
       ignored.
   * - Recording
     - GUI thread -> encoder thread
     - **Store**: the buffer keeps the frames in memory and spills them to
       disk when its limit is reached, so no frame is lost.
   * - Snapshot
     - GUI thread -> writer thread
     - **Bounded queue**: the files are written one at a time, in order.

The sections below detail each case. In all of them, the data crosses the
thread boundary either by a queued signal (the value is copied or shared as
read-only), or by a small structure protected by a mutex.

Video session
-------------

Commands go from the window to the algorithm. Frames go the other way: the
video source delivers a frame, the processing thread keeps only the latest
one, runs the filters and the active contour within a time budget, and the
controller prepares the display data for the viewer.

The video source is any implementation of the ``VideoSource`` interface (a
camera, a media file or a stream today). The controller creates the sources
that are built in the application and drives them only through that
interface: it starts and stops them, and reacts to their errors, to the end of
the media and to the interruptions of the frame flow without knowing which one
is active. A new kind of source needs a ``VideoSource`` and a panel for the
video window, and no change to the controller.

The colored frames show where each component runs. The interface, the
controller and the viewer live in the GUI thread. The video source belongs to
the Qt Multimedia backend, which delivers frames from its own threads. The
processing thread runs the algorithm. A dashed arrow that crosses a frame is
a signal delivered across threads: the receiver handles it later, in its own
thread.

.. raw:: html

   <div style="text-align:center;">
     <a href="../../_static/video_session_sequence.svg" target="_blank">
       <img src="../../_static/video_session_sequence.svg"
            style="max-width:760px; width:100%; height:auto;">
     </a>
   </div>

Image session
-------------

The image worker lives in its own thread. The controller only posts commands
to it, so the interface never waits for the filters or for the contour
iterations. In interactive mode the worker is paced by the clock: every 16 ms
(about 60 frames per second, computation included) it computes 10 iterations
and publishes the contour, so the evolution stays visible even on small images
that would converge in a few milliseconds. It never computes ahead of the
display: the controller acknowledges each frame it has consumed. When one
iteration takes longer than a frame, the worker simply runs as fast as it can.
In converge mode the worker runs at full speed, without pacing, and publishes
only the final result. When a new image is loaded, the image without filters is
displayed until the worker returns the processed one. Each initialization has
a number, and an image that belongs to an older one, still on its way, is
ignored, so it can never replace the current image.

.. raw:: html

   <div style="text-align:center;">
     <a href="../../_static/image_session_sequence.svg" target="_blank">
       <img src="../../_static/image_session_sequence.svg"
            style="max-width:700px; width:100%; height:auto;">
     </a>
   </div>

Volume session
--------------

The volume session is the most complex one: a volume is made of millions of
voxels of a type known only when the file is read, it is shown in three slice
views, a projection and a 3D view, each in the radiological convention whatever
the orientation of the file, and its segmentation runs in 3D. The code is cut
along these concerns, so that each part has one role.

Layers
~~~~~~

.. raw:: html

   <div style="text-align:center;">
     <a href="../../_static/volume_layers.svg" target="_blank">
       <img src="../../_static/volume_layers.svg"
            style="max-width:760px; width:100%; height:auto;">
     </a>
   </div>

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Part
     - Role
   * - Fluvel IP (``volume_owner``, ``volume_display``, ``volume_rendering``,
       ``volume_filters``, ``volume_noise``, active contour)
     - **The algorithms**, written once as templates on the voxel type, with no
       Qt.
   * - ``AnyVolume``
     - **The data**: voxels of any type (shared, never changed, so that threads
       read them at the same time), the spacing, and **their statistics**,
       computed once when the volume is built (range of the values, range worth
       showing, histogram, window shown by default). ``visit()`` reaches the
       typed voxels.
   * - ``VolumeGeometry``
     - **Where the volume lies** relative to the patient: orientation and
       origin. It is kept beside the volume, so that the orientation can change
       without a new volume.
   * - ``volume_processing``
     - **New volumes** from a volume: downscale (mean or maximum), noise,
       filters, axial slab. ``volume_preprocess`` chains them before the
       segmentation.
   * - ``volume_drawing``
     - **The images of the views**, from the volume and its orientation:
       slices and the mapping between their pixels and the voxels, projections
       and what goes over them (planes, shell of the segmentation), the 3D
       texture.
   * - ``volume_loader``, ``dicom_loader``, ``volume_formats``,
       ``volume_writer``
     - **Files**: reading a volume with its geometry, writing a mask with the
       geometry of its volume.
   * - ``raw_volume_store``, ``volume_geometry_store``, ``volume_store_fields``
       (on ``PerFileStore``)
     - **Choices remembered per file**: the parameters of a raw file, the
       orientation and the spacing chosen for a file or a folder.
   * - ``VolumeController``
     - **The state of the session**, with no widget: the volume loaded and the
       one shown, the geometry and the choices of the user, the loading, the
       segmentation, the export.
   * - ``VolumeProcessingWorker``
     - **The segmentation** in its own thread.
   * - ``VolumeWindow`` and the views
     - **The view**: the window connects the controller to the views and the
       panels; the views draw what they receive, through ``volume_drawing``.

Loading
~~~~~~~

The files are read in a thread of the pool (``QPromise``, ``QFuture``,
``QFutureWatcher``, all in Qt Core), so the interface stays responsive on a
large volume. The controller reports the start, the progress and the end; the
window shows a progress dialog after a moment, whose Cancel stops the reading
at its next slice, and keeps the volume of the session. One loading runs at a
time. A folder is looked through in the pool too (the headers of a long DICOM
series take a while), then, when several series can be opened, the choice is
asked in the GUI thread before the series is read.

The orientation and the spacing come from the file. When the file gives none,
the volume is shown as stored, with a spacing of 1 along each axis. The user
can change them in the display panel at any time: the volume is the same, only
how it lies changes. The choice is remembered for the file or the folder and
replaces what the file gives the next time it is opened; a raw file keeps them
with its other parameters. A DICOM series never gets a remembered choice: its
geometry is part of the standard and reliable.

.. raw:: html

   <div style="text-align:center;">
     <a href="../../_static/volume_loading_sequence.svg" target="_blank">
       <img src="../../_static/volume_loading_sequence.svg"
            style="max-width:760px; width:100%; height:auto;">
     </a>
   </div>

Segmentation
~~~~~~~~~~~~

The volume worker follows the same principle as the image worker. It lives in
its own thread, the controller only posts commands to it, and the 3D active
contour starts from the default ellipsoid of the volume (or the one chosen in
the settings), on the volume prepared for it (downscaled, with noise,
filtered). In interactive mode it publishes at most one frame every 16 ms and
never computes ahead of the display: the controller acknowledges each frame.
In converge mode it runs at full speed and publishes only the final result.
Each initialization has a number, so a result that belongs to a previous
volume is ignored.

A frame carries the two boundaries of the contour (Lin and Lout), as in the
image and video sessions, not the level set: they are a few voxels thick, much
smaller than the volume. The inside of the contour (one byte per voxel), which
the 3D view draws and a mask is written from, is sent only when it is needed:
each time the contour stops (initial contour, pause, step, end of the run), and
while it runs at most every 200 ms if the 3D view is shown.

The export of a mask asks the worker for the inside of the current state, so a
mask written while the contour runs is the one of that moment. At the end of a
run the worker keeps the inside of the end, since the contour starts again from
the initial one. The inside is then brought to the size of the volume and
written in a thread of the pool. An export whose volume was replaced meanwhile
is refused.

.. raw:: html

   <div style="text-align:center;">
     <a href="../../_static/volume_session_sequence.svg" target="_blank">
       <img src="../../_static/volume_session_sequence.svg"
            style="max-width:760px; width:100%; height:auto;">
     </a>
   </div>

Display
~~~~~~~

The views get the volume and its orientation, and draw through
``volume_drawing``.

* **Slices**: each view shows the slice of the shared cursor, with the
  boundaries of the contour over it. While the contour runs, a new contour
  comes at each frame: the view picks the points of its slice out of the
  boundaries when it draws. When the contour stops, the view sorts the points
  by slice once, so that moving through the slices only goes through the
  points of the slice shown.
* **Projection (MIP view)**: the projection (maximum intensity, depth, local
  maximum or surface) is computed in a thread of its own, so the window stays
  responsive while the volume is turned: a fast and coarse image is shown
  during the movement and the full one when the mouse is released, and the
  image of a direction that is no longer current is cancelled. The
  segmentation is drawn over it as a shell with its own depth buffer, from the
  points of the boundaries of the last contour only: one every 100 ms while
  the contour runs, the others are dropped, and nothing is computed while the
  shell is hidden.
* **3D view**: the volume is a 3D texture on the graphics card, and the inside
  of the contour a second one, drawn as a lit surface over the projection.
* **Intensity window**: a choice of the user, kept when the same volume is shown
  otherwise (another spacing, the volume prepared for the segmentation); a new
  volume starts with its default window.

Settings preview
----------------

The settings dialog shows a preview of the image after the downscale and the
filters. Computing it can take a while on a large image, so the controller does
not do it itself: it sends a numbered request to a preview worker that lives in
its own thread, and the dialog shows that the result is awaited. If several
requests arrive while one is running (for example while a slider is dragged),
only the latest is computed. The worker answers with the images and the
duration of the filters, and the controller ignores an answer that is already
outdated. Editing the initial shape needs no computation of this kind and stays
in the GUI thread. When a new image arrives, it is shown without filters until
its first preview is ready, instead of the previous image.

.. raw:: html

   <div style="text-align:center;">
     <a href="../../_static/settings_session_sequence.svg" target="_blank">
       <img src="../../_static/settings_session_sequence.svg"
            style="max-width:760px; width:100%; height:auto;">
     </a>
   </div>

DICOM
-----

DICOM is read with GDCM, an optional dependency (``FLUVEL_ENABLE_DICOM``): a
build without it still opens everything else and says so in the About dialog.
The reading is made for volumes. A folder is checked for DICOM first, then its
images are grouped by series: a single series opens at once, several series
open a dialog to choose one. A file can also be opened on its own (a single
image or a multi-frame file). The slices are put in order along the normal of
the images, the spacing and the orientation come from the position and
orientation tags (converted from the patient coordinates of DICOM, LPS, to the
RAS convention of the volumes), and the rescale slope and intercept are
applied, so that a CT keeps its Hounsfield units. Only grayscale images are
supported, and a series that holds several volumes is refused.

The image session also opens a DICOM file, as a reduced mode: DICOM is made for
volumes, and a 2D image rarely needs more. There is no windowing and no 16-bit
display. The image is brought to 8 bits with the default window of a volume (the
values between the 1st and the 99th percentile are spread over the 256 gray
levels, the others are clipped), so that the useful part of the signal fills the
dynamic of the screen and a few very bright or very dark pixels do not squeeze it.
An 8-bit image is kept as it is, and for a multi-frame file only the first
frame is shown. The image reuses the volume loader: it is the first slice of a
volume made of one image.

Mask comparison
---------------

The windows that compare two masks, one for the volumes and one for the images,
share a base class, which is the view, and a controller,
``MaskComparisonController``, which holds the two masks. The controller reads a
mask file in a thread of the pool, with a progress dialog shown by the window
when it lasts and a Cancel that stops it, one reading at a time; the format is
the one of the reader that each window gives it (volumes or images). It keeps
a mask only when it has the same grid as the other one (size, spacing,
orientation, origin), and otherwise tells the window why, which says it in its
own words. The measures (overlap and distances) can take a while on large
masks, so they are computed in a thread of the pool too: the button stays
disabled until they end, closing the window stops them, and a result that no
longer matches the masks (another mask has been opened meanwhile) is dropped.
The image window also draws the two masks one over the other in three colors.
The masks come from the snapshots (see Snapshot) or from other tools.

Recording
---------

Recording is handled by the capture controller, independently of the video
session: it only receives the frames that the window gives it, so it can be
reused with other sources. The window draws the contour layers on the
displayed image before submitting it, so the recorded video shows what the
user sees.

The frames go through a buffer protected by a mutex: the GUI thread pushes
them and a dedicated recorder thread pops and encodes them with FFmpeg. The
buffer keeps frames in memory and spills them to disk when its limit is
reached. When the recording stops, the recorder thread first drains the
buffer, then closes the file and, if requested, converts the segments to
standard MP4. Its signals reach the controller in the GUI thread.

.. raw:: html

   <div style="text-align:center;">
     <a href="../../_static/recording_sequence.svg" target="_blank">
       <img src="../../_static/recording_sequence.svg"
            style="max-width:900px; width:100%; height:auto;">
     </a>
   </div>

Snapshot
--------

A snapshot is simpler. The window copies the displayed image, draws the
contour layers on the copy and gives it to the capture controller. The
controller puts it in a small bounded queue, and a dedicated thread writes the
files one at a time, so saving never blocks the interface. The result, a file
name or an error, comes back to the controller and is shown to the user.

When the preferences ask for the segmentation mask too, the contour drawn on
the image and the mask must come from the same iteration, while the algorithm
keeps running. The window therefore does not draw the contour it displays: it
asks the algorithm for the segmentation. The worker answers between two
iterations (the video thread between two frames, so also when the video is
paused) with the mask, computed from the sign of the level set, and the
contours of that same state, and the window draws these contours on the image.
The writer thread saves the image in the chosen format and the mask next to it
as a lossless PNG. The image worker keeps the result of the last finished run:
it re-initializes its contour right after the end of a run, so its level set is
no longer the result.

.. raw:: html

   <div style="text-align:center;">
     <a href="../../_static/snapshot_sequence.svg" target="_blank">
       <img src="../../_static/snapshot_sequence.svg"
            style="max-width:900px; width:100%; height:auto;">
     </a>
   </div>

Configuration
-------------

Settings do not follow the data path. They are stored in the
``ApplicationSettings`` singleton, which emits a signal when they change, and
three listeners react independently:

* the **controller** forwards the processing settings to the thread or worker
  (they are applied from the next frame) and restyles the current layers, so
  a display change is visible immediately, even when the video is paused;
* the **window** applies the view settings (mirror, smoothing, brightness,
  contrast, auto-contrast, minimap, overlay) directly to the viewer, without
  going through the controller. The viewer only hands its images to a
  ``DisplayAdjuster``, which prepares the copy drawn on screen and keeps the
  original untouched;
* the **window** also refreshes its own widgets;
* the **capture controller** keeps its own copy of the snapshot and recording
  preferences. It never reads the singleton: the window gives it the values at
  start-up and whenever they change, and each snapshot request carries a copy
  of them.

The controllers do not know the singleton either. It is the window that
connects its signals to their slots, so a controller can be used with any
source of settings.

.. raw:: html

   <div style="text-align:center;">
     <a href="../../_static/config_flow.svg" target="_blank">
       <img src="../../_static/config_flow.svg"
            style="max-width:620px; width:100%; height:auto;">
     </a>
   </div>

Settings dialogs
~~~~~~~~~~~~~~~~

The session dialogs (image and video) never read or write the singleton. A
dialog receives its configuration once, when it is created, and keeps two
copies: the *committed* one, which is what the application uses, and the
*edited* one, which follows the widgets while the dialog is open.

* **OK** copies the edited configuration to the committed one and emits a
  signal. The window connects that signal to the setter of
  ``ApplicationSettings``, which then notifies the controllers.
* **Cancel** restores the edited configuration from the committed one and
  refreshes every widget, so the dialog always shows the configuration that is
  really applied when it is opened again.

The dialog keeps its own copy, and nothing refreshes it afterwards. This is
correct as long as the dialog is the only code that changes these settings,
which is the case today: the only writers of the session settings are the two
windows, and each of them only forwards the signal of its own dialog. If a new
path starts to modify them (loading a preset, resetting the settings, another
window), the owner of the dialog must give it the new configuration, otherwise
the dialog would show and later commit a stale copy.

The preferences dialog (language, snapshots, video recording, recording buffer)
follows the same user-visible behavior, with a different mechanism. It is a
single global dialog with no owning window to relay its values, so it reads and
writes ``ApplicationSettings`` itself.

* **Opening** the dialog reloads every widget from the application settings, so
  it always shows what is really applied. Opening it again while it is already
  visible keeps the pending edits.
* **OK** writes the values to the singleton, which notifies the windows, and
  saves them to disk.
* **Cancel** (or closing the window) writes nothing. The edits are discarded
  by the reload of the next opening.
* **Restore Defaults** fills the widgets with the factory values, like the
  same button of the session dialogs. Nothing is applied until OK, and Cancel
  discards it. The default folders depend on the platform (standard pictures
  and movies locations given by Qt), so they come from
  ``ApplicationSettings::defaultSnapshotPreferences()`` and
  ``defaultVideoRecordingPreferences()``, which the loading of the settings
  also uses. The language goes back to *System*, which, as any language change,
  takes effect after a restart.

Reloading at each opening replaces the *committed*/*edited* copies: there is no
second copy that could become stale, so the limit described above does not
apply to this dialog.

.. toctree::
   :maxdepth: 2

   ui/index
   app_qml
   app_core
   app_media
   app_interop
