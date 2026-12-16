<p align="center">
  <img src="assets/logo/fluvel.svg" width="96">
</p>

<h1 align="center" style="color:#6b6fcf;">
  Fluvel Set
</h1>

<p align="center">
  <strong>
    Level-set segmentation of images, real-time video and 3D volumes
  </strong>
</p>

<p align="center">
  Modern C++ framework for active contour algorithms,
  real-time visualization and reproducible experimentation.
</p>

<p align="center">

  <img src="https://img.shields.io/badge/license-CeCILL--2.1-6b6fcf">

  <img src="https://img.shields.io/badge/C%2B%2B-23-6b6fcf">

  <img src="https://img.shields.io/badge/Qt-6-4fc98a">

</p>

---

# Demo

## Real-time tracking

<p align="center">
  <img src="assets/gifs/phone_tracking.gif" width="900">
</p>

<p align="center">
  <a href="assets/videos/phone_tracking.webm">
    Open full video
  </a>
</p>

## MRI contour evolution

<p align="center">
  <img src="assets/gifs/mri_segmentation.gif" width="900">
</p>

<p align="center">
  <a href="assets/videos/mri_segmentation.webm">
    Open full video
  </a>
</p>

## 🚀 Install

### Desktop application

Latest builds for Windows, macOS and Linux (with per-platform instructions) are
available on the [download page](https://fluvel-io.github.io/fluvel-set/).

On Linux, three packages are provided:

- **Flatpak** (recommended): runs on any distribution that supports Flatpak.
- **AppImage**: built on Ubuntu 26.04, it uses the host's C and C++ libraries,
  so it needs a distribution at least as recent (Ubuntu 26.04, or a distribution
  of 2026 or later). On older systems, use the Flatpak.
- **Debian package** (`.deb`): built for Ubuntu 26.04, it takes Qt and the other
  libraries from the distribution. Install it with
  `sudo apt install ./fluvel-set_*.deb`.

### Android

The APK, for 64-bit ARM phones and tablets, is on the same
[download page](https://fluvel-io.github.io/fluvel-set/). It is not on the Play
Store: download it on the device, open it, and allow your browser or your file
manager to install unknown apps when Android asks. To upgrade, install the new
APK over the old one.

### Python package

The package segments still 2D images, to automate the processing of image collections.
Video and 3D volumes are only handled by the desktop application.

Pre-built wheels (Linux x86_64 with glibc 2.34 or newer, Windows x64, macOS 13+) are attached to the
[latest-python release](https://github.com/fluvel-io/fluvel-set/releases/tag/latest-python):

```bash
python3 -m venv .venv && source .venv/bin/activate   # Windows: .venv\Scripts\activate
pip install fluvel-set --find-links https://github.com/fluvel-io/fluvel-set/releases/expanded_assets/latest-python
pip install "fluvel-set[examples]"   # adds OpenCV, used by the scripts of examples/
```

The wheels of a stable version are attached to its release: replace `latest-python` by the
tag of the version (for example `v1.0.0`) in the `--find-links` address.

Then:

```python
import fluvel
```

From a clone of the repository, `pip install .` builds the package from source
(a C++23 compiler and CMake ≥ 3.22 are required).

---

## 📚 Documentation

The [documentation site](https://fluvel-io.github.io/fluvel-set/docs/) is generated from the
source code of the `release` branch, again at each change of the code or of the documentation:
it follows the latest development version. The branch and the commit it was generated from are
given at the bottom of each page.

The documentation of another commit is generated locally, from a clone of the repository at
that commit (see [Build from a given commit](#build-from-a-given-commit)):

```bash
scripts/generate_docs.sh
```

---

## ✨ Features

- Region-based active contour evolution
- Images, real-time video and 3D volumes
- Preprocessing and quantitative evaluation (Dice, Jaccard, Hausdorff distance, HD95, ASSD)
- Modular architecture for feature extensions
- Qt-based visualization interface
- Reproducible builds (CMake, Flatpak, AppImage)

---

## 🧠 Overview

Fluvel Set is a segmentation platform for images, real-time video and 3D volumes,
focused on region-based active contour methods. It can follow the contour evolution
step by step, which makes it suited to research as well as to teaching.

The project emphasizes:

- Modern C++ architecture
- Real-time experimentation
- Separation between processing engine and UI
- Reusable image processing components
- Reproducible scientific workflows

The processing core does not depend on Qt.
Qt is used only for visualization and interaction.

---

## 🏗️ Architecture

The project is organized into:

```text
fluvel-set/
├── src/                           # Source code
│   ├── app/                       # Desktop/mobile Qt application
│   │   ├── ui/                    # Windows, reusable widgets and QML components
│   │   ├── core/                  # Application logic and orchestration
│   │   ├── features/              # Sessions of the application
│   │   │   ├── image/             # QML view of the image session (its logic is in core/)
│   │   │   ├── video/             # Video session: camera and media sources
│   │   │   └── volume/            # Volume session: 3D images (MRI, CT, DICOM)
│   │   ├── media/                 # Video export (FFmpeg)
│   │   └── interop/               # Application integration and adapters
│   │
│   ├── bindings/                  # Language and scripting integrations
│   │   └── python/                # Python bindings (pybind11)
│   │
│   └── image_processing/          # Image processing library
│       ├── filtering/             # Filtering, denoising and preprocessing
│       ├── segmentation/          # Active contours and segmentation models
│       ├── analysis/              # Shape analysis and image metrics
│       └── core/                  # Shared processing infrastructure
│
├── examples/                      # Python examples demonstrating Fluvel IP features
│   ├── filtering/                 # Image filtering examples and experiments
│   ├── segmentation/              # Active contour segmentation examples
│   ├── workflow/                  # Complete processing pipeline examples
│   ├── resources/                 # Shared datasets and images used by examples
│   └── utils.py                   # Shared utilities used across examples
│
├── tests/                         # Automated tests (see the "Tests" section of the documentation)
│   ├── python/                    # pytest suite: the bindings and the scripts of examples/
│   ├── app/                       # QtTest programs of the application
│   ├── dicom/                     # Synthetic DICOM series and files (with their generator)
│   └── volume_formats/            # The same volume in each volume format (NRRD, MetaImage)
│
├── resources/                     # Icons and application assets
├── translations/                  # Application translations (.ts, .qm)
│
├── scripts/                       # Development, packaging and utility scripts
│                                  # Includes local testing and maintenance helpers
│
├── docs/                          # Documentation configuration and assets
├── web/                           # Project homepage and download portal
│
├── cmake/                         # Shared CMake modules and configuration
├── packaging/                     # Flatpak, AppImage and distribution files
│
├── .github/                       # CI workflows, releases and automation
│
└── CMakeLists.txt                 # Main build configuration
```

### Main modules

- **fluvel_app** — Qt desktop application (user interface and orchestration)
- **fluvel_ip** — Image processing and segmentation library (C++)
- **fluvel_bindings** — Python bindings for Fluvel IP (pybind11/C++)

---

Fluvel follows a hybrid architecture:

- **Technical organization** for application layers (UI, integration and execution flow)
- **Functional organization** for image processing modules (filtering, segmentation and analysis)

Build, release and deployment automation are intentionally kept outside the source tree and are handled through repository workflows and helper scripts.

## 🛠️ Build

### Requirements

#### Core library

- CMake ≥ 3.22
- C++23 compiler (tested with Clang, GCC and MSVC)

#### Desktop application

Additional dependencies:

- Qt6 (Core, Gui, Widgets, Svg, LinguistTools),
  Qt 6.7 or later (required for `QIcon::ThemeIcon`), tested with Qt 6.9 and 6.11

Optional (see [Build options](#build-options)):

- Qt Multimedia, for the video session (camera and media sources).
- Qt GuiPrivate and Qt Shader Tools (QRhi), for the 3D rendering of a volume.
  On Linux, GuiPrivate also needs `libxkbcommon` development files.
- zlib, to read the compressed (gzip) NRRD and MetaImage volumes.
- GDCM (3.0 or later, BSD-3-Clause), to read DICOM images and series. It is found with its
  CMake configuration file (`libgdcm-dev` on Debian and Ubuntu, `gdcm` with Homebrew), and
  through Conan on Windows.
- FFmpeg development libraries (`libavformat`, `libavcodec`, `libavutil`,
  `libswscale`), to record and export videos.
  FFmpeg is found with pkg-config on Linux and macOS, and through Conan
  on Windows.

#### Python bindings

Additional dependencies:

- Python ≥ 3.11
- pybind11
- NumPy ≥ 1.23

Optional (examples only):

- OpenCV

#### Python tools

The Python packages used to develop Fluvel Set (Sphinx for the documentation,
pybind11, NumPy and pytest for the bindings, OpenCV for the examples) are listed
by group in the `[dependency-groups]` table of `pyproject.toml`. Each group has
its own virtual environment, `.venv-<group>` at the root of the repository,
which the scripts create when it is missing and make again when the version of
`python3` changed:

```bash
scripts/setup_venv.sh docs        # or bindings, examples
scripts/generate_docs.sh          # uses .venv-docs
scripts/test_bindings.sh          # uses .venv-bindings
```

Only `python3` and its `venv` module are needed (`python3-venv` on Debian and Ubuntu).

#### Qt in the scripts

The scripts that need Qt (`test_app.sh`, `update_translations.sh`, `run_clang_tidy.sh`,
`run_clazy.sh`, the packaging and sanitizer builds) use the most recent Qt of the online
installer in `~/Qt` (for example `~/Qt/6.11.2/gcc_64`), then the Qt found in `PATH`.
Another one is given with the option `--qt` or the variable `QT_PATH`:

```bash
scripts/test_app.sh --qt ~/Qt/6.10.1/gcc_64
QT_PATH=/opt/Qt/6.11.2/gcc_64 scripts/update_translations.sh
```

#### Linux packages

The Linux packages are made by scripts, which the workflows also run (in the Qt builder
image); locally they run on the machine itself, without Docker:

```bash
scripts/build_flatpak.sh             # dist/FluvelSet-linux.flatpak (--install to install it)
scripts/build_appimage.sh            # dist/FluvelSet-linux.AppImage
scripts/build_deb.sh                 # dist/fluvel-set_<version>_amd64.deb
```

The Flatpak is built in the KDE runtime, so a local one is the same as the published one.
The AppImage takes the C and C++ libraries of the host: it needs a distribution at least as
recent as the one it is built on. The `.deb` is built with the Qt of the distribution, for the
version of Debian or Ubuntu it is built on. The header of each script lists what it needs.
To make a `.deb` without installing the development packages it needs, run the
*Build Debian Package* workflow by hand (Actions tab): it runs `build_deb.sh` in an Ubuntu
26.04 container and gives the package, for Ubuntu 26.04, as an artifact.

---

### Build from a given commit

Every build of Fluvel Set records the commit it was built from:

- the desktop application, in its About dialog (*Git commit*); the latest builds also
  give it at the bottom of the [download page](https://fluvel-io.github.io/fluvel-set/);
- the Python package, in `fluvel.__commit__`;
- the documentation, at the bottom of each page.

To build the same code, clone the repository at that commit and follow the README of the
clone:

```bash
git clone https://github.com/fluvel-io/fluvel-set.git
cd fluvel-set
git checkout <commit>
```

The instructions, scripts and requirements can change from one commit to another: those of
the commit checked out are the ones that apply.

---

### Build desktop application

```bash
cmake -S . -B build \
    -DFLUVEL_BUILD_APP=ON \
    -DFLUVEL_BUILD_BIND=OFF

cmake --build build
./build/src/app/fluvel-set
```

---

### Build options

The features of the desktop application can be switched off to get a smaller application.
They are all `ON` by default.

| Option | Feature when `ON` | Needs |
|---|---|---|
| `FLUVEL_ENABLE_CAMERA_SOURCE` | Camera video source | Qt Multimedia |
| `FLUVEL_ENABLE_MEDIA_SOURCE` | Media source: video file or network stream (HTTP, HLS, RTSP) | Qt Multimedia |
| `FLUVEL_ENABLE_VOLUME_SESSION` | Volume session (slices, projection) | zlib, for the compressed volumes only |
| `FLUVEL_ENABLE_DICOM` | DICOM reading in the volume session | GDCM, and the volume session |
| `FLUVEL_ENABLE_VOLUME_RENDERING_3D` | 3D rendering of a volume | Qt GuiPrivate, Qt Shader Tools, and the volume session |
| `FLUVEL_ENABLE_VIDEO_EXPORT` | Video recording and export | FFmpeg |

A feature that is switched `ON` but whose library is not found is **disabled with a
CMake warning**, so that the project still builds on a minimal setup (for example in
Qt Creator). Without zlib, the volume session is still built, but the compressed (gzip)
NRRD and MetaImage volumes cannot be read.

The video session is built as soon as one of the two video sources is `ON`. It is the only
part of the application that uses Qt Multimedia: with both sources `OFF`, Qt Multimedia is
not needed at all, and the video export (FFmpeg) still works in the other sessions.

`FLUVEL_ENABLE_QML_UI` builds a QML user interface made with the Kirigami components of KDE
(`KF6Kirigami`), in place of the widgets one. It is `ON` by default on Android and iOS, and
`OFF` on the desktop, where it can be switched on to develop it: with
`FLUVEL_LOCAL_DEFAULT_QML_UI` at the top of `CMakeLists.txt`, like the other local development
defaults (never used by the CI), or with an explicit value. The Linux packaging scripts always
build the widgets one. It has the video
session and the image session, but not the volume session, which is switched off with it. Qt Widgets
is neither built nor linked with it: the windows and the widgets stay in the widgets user
interface only.
When the Kirigami of the
distribution is used with another Qt (the one of the Qt installer), CMake finds the folder of
its QML module: the application adds it to its QML import path, and `QML_IMPORT_PATH` gives
it to the QML editor of Qt Creator.

`FLUVEL_REQUIRE_OPTIONAL_DEPENDENCIES` turns this warning into a configuration error.
It is `ON` when the `CI` environment variable is set, and is passed explicitly by the
repository workflows, which always build the complete application: a missing library
makes the build fail instead of silently removing a feature.

```bash
cmake -S . -B build \
    -DFLUVEL_BUILD_APP=ON \
    -DFLUVEL_ENABLE_VOLUME_RENDERING_3D=OFF \
    -DFLUVEL_ENABLE_VIDEO_EXPORT=OFF
```

---

### Build Python bindings

```bash
cmake -S . -B build \
    -DFLUVEL_BUILD_APP=OFF \
    -DFLUVEL_BUILD_BIND=ON

cmake --build build
```

Generated module:

```text
build/python/fluvel.*
```

Run an example, with NumPy and OpenCV from the environment of the examples:

```bash
scripts/setup_venv.sh examples
PYTHONPATH=build/python .venv-examples/bin/python examples/filtering/showcase.py
```

The module is built for the Python found by CMake, which must have the same version as
`python3` (pass `-DPython_EXECUTABLE=...` to choose it).

Image conventions of the Python functions:

- Images are `uint8` NumPy arrays of shape `(H, W)`, `(H, W, 3)` or `(H, W, 4)`.
  Other types (`float`, `uint16`, ...) are refused with an explicit error.
- Color channels are in **BGR** order by default, like OpenCV. For an RGB image
  (Pillow, matplotlib, scikit-image, ...), pass
  `channel_order=fluvel.ChannelOrder.RGB`: the image is read in place, without
  being copied. The order only matters for color segmentation (`active_contour`),
  and only when the per-channel weights are not all equal or when the color space
  is not RGB: with the default settings, the result is the same either way.
- Results have the same shape as the input image.
- Segmentation results provide the contour points and the region mask (`result.mask`).
- `compare_masks(mask_a, mask_b)` compares two masks of the same size (uint8, a pixel is
  inside when it is not 0), for example `result.mask` and a reference. It returns Dice,
  Jaccard, the areas, and the exact Hausdorff distance, HD95 and ASSD between the contours,
  in pixels and in absolute coordinates, like MONAI or MedPy. The application gives the same
  values in its *Compare masks* window. The quantile is taken in each direction (nearest
  rank) and the larger value is kept.

Build the bindings in Debug and run the tests, in `build-bindings/` with the Python of
`.venv-bindings`:

```bash
scripts/test_bindings.sh
```

---

### Build everything

```bash
cmake -S . -B build \
    -DFLUVEL_BUILD_APP=ON \
    -DFLUVEL_BUILD_BIND=ON

cmake --build build
```

---

### Application tests

The C++ tests of the application (QtTest, in `tests/app`) are built with
`-DFLUVEL_BUILD_TESTS=ON` and run by ctest. This script builds them in Debug, without the
application, and runs them:

```bash
scripts/test_app.sh
```

---

## 🧪 Test data

The sample data to test the reading of volumes is in `tests/dicom` and `tests/volume_formats`. It holds no patient data and
comes from the "MRHead" sample data of 3D Slicer (see `resources/data/MRHead.README.md`), which
can be used without any restriction. Please cite [3D Slicer](https://www.slicer.org) when using
it. These files are not covered by the license of Fluvel Set.

| Folder | Content |
|---|---|
| `tests/dicom` | Synthetic DICOM series and files (about 12 MB): sagittal and axial series, uncompressed or compressed (JPEG 2000, lossless JPEG), 8 and 16 bits, rescale slope and intercept, series without position, a folder with two series, multi-frame files, single images, and files that must be refused (RGB, truncated, not DICOM). The three `mr_sagittal_*` series and the multi-frame files hold exactly the same voxels, so the loaded volumes can be compared with each other. |
| `tests/volume_formats` | The same MRHead volume (130 x 256 x 256) written in each volume format: raw data with a MetaImage header (`.mhd` + `.raw`) or a detached NRRD header (`.nhdr` + `.raw`), MetaImage (`.mha`, uncompressed and compressed), NRRD in 8 bits and in 32-bit floats (gzip). The compressed ones need zlib. |

Each folder has a `README.md` that tells what every file tests. The DICOM data is made by
`tests/dicom/generate.py` (deterministic, from `resources/data/MRHead.nrrd`).

---

## 📜 License

Fluvel is licensed under the CeCILL 2.1 license
(CEA · CNRS · INRIA).

The icons of the interface come, for most of them, from the [Breeze icon theme](https://invent.kde.org/frameworks/breeze-icons)
of KDE, under the LGPL 3 or later (see `resources/icons/README.md`).

CeCILL is a French free software license compatible with the GNU GPL,
widely used in research and academic software.

[CeCILL 2.1 License](https://cecill.info/licences/Licence_CeCILL_V2.1-en.html)
