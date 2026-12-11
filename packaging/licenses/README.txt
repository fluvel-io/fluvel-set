Fluvel Set - Licenses
=====================

Fluvel Set is free software, under the CeCILL 2.1 license: see fluvel-set/.

This folder also holds the licenses of the libraries distributed with this
package: one folder per library, with the license files of the version that is
distributed. These folders are made when the package is built, from the
package manager that provided the libraries: Conan for Windows, Ubuntu for the
AppImage, Homebrew for macOS. A Flatpak takes Qt and FFmpeg from its runtime,
whose licenses come with the runtime.

The versions of Qt and of FFmpeg are given in the About dialog of Fluvel Set.


Qt
--

License: GNU LGPL version 3 (see qt/).
Sources: https://download.qt.io/archive/qt/


FFmpeg, x264 and x265
---------------------

FFmpeg is built with x264 and x265: the three are distributed under the GNU
GPL version 2 or later (see the folders of ffmpeg, x264 and x265, or of the
libav* libraries).

Complete sources of the distributed versions:

  FFmpeg  https://ffmpeg.org/releases/
  x264    https://code.videolan.org/videolan/x264
  x265    https://downloads.videolan.org/videolan/x265/

For the AppImage and for macOS, FFmpeg and its libraries are the ones of
Ubuntu and of Homebrew, with their sources (in the AppImage, the licenses that
the copyright files of Ubuntu name as files of /usr/share/common-licenses are
in common-licenses/):

  Ubuntu    https://packages.ubuntu.com (source package "ffmpeg")
  Homebrew  https://formulae.brew.sh/formula/ffmpeg


Other libraries
---------------

The other libraries (GDCM, codecs, compression, fonts...) are under
permissive licenses (BSD, MIT, zlib...), whose texts are in their folders.
