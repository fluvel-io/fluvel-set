Tests
=====

This section tells what is tested automatically, how to run it, and what is
left to test by hand.

* :doc:`coverage` : what each feature has as automatic tests, and the checks to
  do by hand for the rest.
* :doc:`catalogue` : every automated test, written as a sentence (generated from
  the sources of the tests).

The test suites
---------------

.. list-table::
   :header-rows: 1
   :widths: 20 30 25 25

   * - Suite
     - What it checks
     - Run it locally
     - Run by the CI
   * - Python bindings
       (``tests/python``)
     - The processing library through its Python module: the active contour
       against reference results, the filters (also on tiny images and around
       the sizes where they change implementation, against a brute-force
       version), the anisotropic diffusion (against a NumPy version of its
       scheme), the noise, the contours, the comparison of masks, the checks of
       the arguments. And the scripts of ``examples/``, run as they are.
     - ``scripts/test_bindings.sh``
     - ``test-bindings.yml`` (Debug, asserts on), called by the stable
       workflow: a failing test blocks the release. ``wheels.yml`` runs the
       same tests on each wheel it builds (without the examples, which need
       OpenCV).
   * - Python bindings with sanitizers
     - The same tests, with AddressSanitizer and UndefinedBehaviorSanitizer,
       and the leak detection: the last test (``test_leaks.py``) fails when
       there is a leak in the code of Fluvel. The leaks of Python and NumPy are
       filtered out (``.github/scripts/check-asan-logs.py``).
     - ``pip wheel . -Ccmake.define.ENABLE_ASAN=ON``, as in the workflow
     - ``asan-bindings.yml``, started by hand.
   * - Application
       (``tests/app``)
     - The logic of the application that has no window: the stores that keep
       the settings of a file or a volume, the controllers of the volume and of
       the comparison of masks, the resume of a media.
     - ``scripts/test_app.sh``
     - ``test-app.yml`` (Debug), called by the stable workflow: a failing test
       blocks the release. It can also be started by hand.
   * - Application with sanitizers
       (``tests/app``)
     - The same tests, with AddressSanitizer and UndefinedBehaviorSanitizer
       (an error stops the run). The leaks of the code of Fluvel are a step of
       their own, which fails with the place of the allocation; the leaks of Qt
       are filtered out (``.github/scripts/check-asan-logs.py``).
     - ``scripts/test_app.sh`` with ``FLUVEL_TEST_CMAKE_ARGS=-DENABLE_ASAN=ON``
     - ``asan-app.yml``, started by hand.
   * - Build configurations
     - That the application compiles with each feature switched off, and with
       the QML interface on the desktop. Nothing is run.
     - ``cmake -DFLUVEL_ENABLE_...=OFF``
     - ``build-configurations.yml``, started by hand.
   * - Packages and mobile builds
     - That the Flatpak, the deb, the AppImage, the Windows and macOS builds,
       the APK and the iOS app build. The result is not started.
     - ``scripts/build_*.sh``
     - ``latest.yml`` and ``stable.yml`` (releases), the Android and iOS
       workflows (by hand).

The tests do not run on every push: they run for a release, or when started by
hand from the Actions page of the repository.

Checks that are not in the CI
-----------------------------

* The static analysis, ``scripts/run_clang_tidy.sh`` and
  ``scripts/run_clazy.sh``, in two passes (the widgets and the QML interfaces).
* The sanitizers on the application, to use while testing by hand:
  ``scripts/build_asan.sh`` then ``scripts/run_asan.sh`` (AddressSanitizer,
  LeakSanitizer, UndefinedBehaviorSanitizer), and ``build_tsan.sh`` then
  ``run_tsan.sh`` (ThreadSanitizer). ``--ui qml`` selects the QML interface, in a
  build folder of its own. ``--no-suppressions`` runs without the files that
  hide known noise, to see what they hide.

Reading the result of a run
---------------------------

A green mark does not say what was tested. Each test workflow writes a summary
on the page of its run: the totals, a table by test file or test class, what
failed, and what was **skipped** (a skipped test did not check anything: read
that list), then the list of the tests of each file. The reports (JUnit XML)
are kept for seven days as the artifacts ``test-results-*`` of the run. The
summary is written by ``.github/scripts/test-summary.py``.

Test data
---------

``tests/dicom`` (synthetic DICOM series and files, with their generator) and
``tests/volume_formats`` (the same volume in each volume format) hold the data
to test the reading of volumes. They come from the "MRHead" sample of 3D Slicer.
Each folder has a ``README.md`` that tells what every file is for.

.. toctree::
   :hidden:

   coverage
   catalogue
