QML User Interface
==================

The QML user interface (Kirigami) is built with ``FLUVEL_ENABLE_QML_UI``. It
has the video and the image sessions, and replaces the windows only: the
controllers are the same as those of the widgets user interface, and Qt
Widgets is not linked with it.

The pages are written in QML. The C++ classes below connect them to the
sessions: a model for each session turns the state of its controller into
properties and actions, and the other classes give QML what it cannot do by
itself.


Application
-----------

.. doxygenfile:: video_qml_app.hpp


Session Models
--------------

A session model is the presenter of a session: the page binds to its
properties and calls its actions, the controller does the work.

.. doxygenfile:: video_session_model.hpp

.. doxygenfile:: video_settings_model.hpp

.. doxygenfile:: video_display_model.hpp

.. doxygenfile:: image_session_model.hpp


Components for QML
------------------

.. doxygenfile:: frame_view_item.hpp

.. doxygenfile:: about_model.hpp

.. doxygenfile:: camera_permission.hpp

.. doxygenfile:: gallery.hpp
