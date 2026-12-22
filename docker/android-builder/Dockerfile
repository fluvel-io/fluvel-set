# Image which builds the Android application with Craft: SDK, NDK and host tools of Qt.
#
# Copy of the image of KDE, android-qt611/Dockerfile of
# https://invent.kde.org/sysadmin/ci-images (December 2026). The servers of KDE refuse the runners
# of GitHub (403), for the image as well as for the sources: the only change is that Qt and the
# KDE Frameworks are cloned from their mirrors on GitHub. Keep the rest the same, as the binary
# packages of Craft are built in that environment.
#
# Built by .github/workflows/docker-android.yml when this file changes.

FROM ubuntu:26.04
# inspired by rabits/qt which we use for the gcc toolkit

ARG QT_VERSION=6.11.2
ARG QT_TAG=v${QT_VERSION}
ARG NDK_VERSION=30.0.16248370
ARG SDK_PLATFORM=android-36
ARG SDK_BUILD_TOOLS=36.0.0
ARG MIN_NDK_PLATFORM=android-28
ARG SDK_PACKAGES="platform-tools"
ARG CMAKE_VERSION=3.30.5

ENV DEBIAN_FRONTEND noninteractive
ENV ANDROID_HOME /opt/android-sdk
ENV ANDROID_SDK_ROOT ${ANDROID_HOME}
ENV ANDROID_NDK_ROOT /opt/android-sdk/ndk/${NDK_VERSION}
ENV ANDROID_NDK_HOST linux-x86_64
ENV ANDROID_NDK_PLATFORM ${MIN_NDK_PLATFORM}
ENV ANDROID_API_VERSION ${SDK_PLATFORM}
ENV ANDROID_BUILD_TOOLS_REVISION ${SDK_BUILD_TOOLS}
ENV PATH ${QT_PATH}/bin:${ANDROID_HOME}/cmdline-tools/latest/bin:${ANDROID_HOME}/tools:${ANDROID_HOME}/platform-tools:${PATH}
ENV ANDROID_NDK $ANDROID_NDK_ROOT

ENV STANDALONE_EXTRA="--stl=libc++"

RUN apt update && apt full-upgrade -y && apt install -y --no-install-recommends \
    # Basic setup dependencies
    ## unzip - unpack source code archives
    unzip \
    ## git - manage git repositoroes
    git \
    ## locales - useful to set utf-8
    locales \
    ## sudo - sudo usage
    sudo \
    ## curl etc. - download source code archives
    curl \
    openssh-client \
    ca-certificates \
    # Basic build dependencies
    ## make, openjdk-11-jdk - basic build requirements
    make \
    openjdk-17-jdk \
    build-essential \
    ninja-build \
    # Other build dependencies
    # (Craft at this time is only used to build (runtime) dependencies for the target platform)
    gettext \
    ## rdfind - used to reduce the size of Android NDK
    rdfind \
    ## gperf - needed to build KCodecs
    gperf \
    ## bison, flex - needed to build KOSMIndoorMap
    bison \
    flex \
    # liblame/ffmpeg/mpv
    nasm \
    # The android tooling also consists of some python scrips, namely generate-fastlane-metadata.py
    # Install the needed python packages for that
    python3 \
    python3-xdg \
    python3-requests \
    python3-yaml \
    python3-lxml \
    # Craft dependencies
    p7zip-full \
    zstd \
    python3-pip \
    python3-venv \
    meson \
    # Craft cache upload; client-server communication of ci-notary-service
    python3-paramiko \
    # There are some (build) dependencies of Craft blueprints that don't (cross) compile for Android, but on the host.
    # Craft at this point isn't set up to produce both host and target binaries, so we need host tools in the image.
    ## autoconf, automak and libtool - required to build several things
    autoconf automake libtool libltdl-dev \
    ## TODO: STILL NEEDED?
    # autoconf-archive \
    ## autopoint - required to build texinfo
    autopoint \
    ## pkg-config - required to build several things (QtBase among others)
    pkg-config \
    # Finally configure and cleanup things
    && apt-get -qq clean \
    && locale-gen en_US.UTF-8 && dpkg-reconfigure locales \
    && update-alternatives --install /usr/bin/python python /usr/bin/python3 10

# Install components needed by Gitlab CI
RUN pip install --break-system-packages python-gitlab packaging

##########################

RUN chmod a+w /opt/

# Cleanup pre-existing ubuntu account
RUN userdel ubuntu && rm -rf /home/ubuntu/

# Add group & user
RUN groupadd -r user && useradd --create-home --uid 1000 -o --gid user user && echo 'user ALL=NOPASSWD: ALL' > /etc/sudoers.d/user

# Setup folders for developers/Craft to use
RUN mkdir -p /mnt
RUN chown user:user /mnt

USER user
WORKDIR /home/user
ENV HOME /home/user
ENV LANG=en_US.UTF-8
ENV LANGUAGE=en_US.UTF-8
ENV LC_ALL=en_US.UTF-8

##########################

# Download & unpack Android SDK
ENV JAVA_HOME /usr/lib/jvm/java-17-openjdk-amd64
RUN curl -Lo /tmp/sdk-tools.zip 'https://dl.google.com/android/repository/commandlinetools-linux-16111833_latest.zip' \
    && mkdir -p /opt/android-sdk/cmdline-tools \
    && unzip -q /tmp/sdk-tools.zip -d /opt/android-sdk/cmdline-tools \
    && mv /opt/android-sdk/cmdline-tools/cmdline-tools /opt/android-sdk/cmdline-tools/latest \
    && rm -f /tmp/sdk-tools.zip \
    && sdkmanager "platforms;${SDK_PLATFORM}" "build-tools;${SDK_BUILD_TOOLS}" "ndk;${NDK_VERSION}" ${SDK_PACKAGES}

# Compile Native Tooling
RUN mkdir /opt/nativetooling

RUN mkdir -p /opt/cmake \
    && curl -Lo /tmp/cmake.sh https://github.com/Kitware/CMake/releases/download/v${CMAKE_VERSION}/cmake-${CMAKE_VERSION}-linux-x86_64.sh \
    && bash /tmp/cmake.sh --skip-license --prefix=/opt/cmake --exclude-subdir \
    && rm /tmp/cmake.sh
ENV PATH="/opt/cmake/bin:${PATH}"

RUN cd && git clone https://github.com/qt/qtbase.git --single-branch --branch ${QT_TAG} \
    && cd qtbase \
    && ./configure -prefix /opt/nativetooling -opensource -confirm-license -no-opengl -release -optimize-size -nomake tests -nomake examples \
    && cmake --build . --parallel `nproc` \
    && cmake --install . \
    && rm -rf ~/qtbase

## QtShaderTools is needed on the host to cross-compile QtShaderTools for the target platform
RUN cd && git clone https://github.com/qt/qtshadertools.git --single-branch --branch ${QT_TAG} \
    && cd qtshadertools \
    && cmake . -DCMAKE_INSTALL_PREFIX=/opt/nativetooling -DCMAKE_PREFIX_PATH=/opt/nativetooling \
    && cmake --build . --parallel `nproc` \
    && cmake --install . \
    && rm -rf ~/qtshadertools

## QtQml Needed for native tooling (ki18n) and its own host tooling
# QT_FEATURE_qml_animation is the magic switch to disable QtQuick (which we don't need)
RUN cd && git clone https://github.com/qt/qtdeclarative.git --single-branch --branch ${QT_TAG} \
    && cd qtdeclarative \
    && cmake . -DCMAKE_INSTALL_PREFIX=/opt/nativetooling -DCMAKE_PREFIX_PATH=/opt/nativetooling -DQT_FEATURE_qml_animation=OFF \
    && cmake --build . --parallel `nproc` \
    && cmake --install . \
    && rm -rf ~/qtdeclarative


## QtTools is needed on the host to cross-compile QtTools for the target platform
RUN cd && git clone https://github.com/qt/qttools.git --recurse-submodules --single-branch --branch ${QT_TAG} \
    && cd qttools \
    && cmake . -DCMAKE_INSTALL_PREFIX=/opt/nativetooling -DCMAKE_PREFIX_PATH=/opt/nativetooling -DFEATURE_assistant=ON -DFEATURE_designer=OFF \
    && cmake --build . --parallel `nproc` \
    && cmake --install . \
    && rm -rf ~/qttools

## QtRemoteObjects is needed on the host to cross-compile QtRemoteObjects for the target platform
RUN cd && git clone https://github.com/qt/qtremoteobjects.git --single-branch --branch ${QT_TAG} \
    && cd qtremoteobjects \
    && cmake . -DCMAKE_INSTALL_PREFIX=/opt/nativetooling -DCMAKE_PREFIX_PATH=/opt/nativetooling \
    && cmake --build . --parallel `nproc` \
    && cmake --install . \
    && rm -rf ~/qtremoteobjects

## must be set after the Qt 6 host build, otherwise configure fails there
ENV QT_HOST_PATH /opt/nativetooling

## Install Rust, required for some projects
RUN curl https://sh.rustup.rs | sh -s -- -y --target aarch64-linux-android
RUN /home/user/.cargo/bin/rustup target add x86_64-linux-android

##########################

ENV PERSIST=0
ARG KDE_CMAKE_HOST_ARGS=""

## extra-cmake-modules we can use the KF6 version for KF5-Qt6 and KF6 frameworks
RUN git clone https://github.com/KDE/extra-cmake-modules \
    && cmake -B ecm-build -S extra-cmake-modules -DCMAKE_INSTALL_PREFIX=/opt/nativetooling -DBUILD_WITH_QT6=ON \
    && cmake --build ecm-build --target install \
    && rm -r extra-cmake-modules && rm -r ecm-build

## compile kf6 tooling
RUN git clone https://github.com/KDE/kconfig \
    && rm -rf kconfig/poqm \
    && cmake -B kconfig-build -S kconfig -DCMAKE_INSTALL_PREFIX=/opt/nativetooling6 -DCMAKE_PREFIX_PATH=/opt/nativetooling -DBUILD_SHARED_LIBS=OFF -DBUILD_TESTING=OFF -DKCONFIG_USE_DBUS=OFF -DKCONFIG_USE_GUI=OFF -DKCONFIG_USE_QML=OFF ${KDE_CMAKE_HOST_ARGS} \
    && cmake --build kconfig-build -t install \
    && rm -r kconfig && rm -r kconfig-build

# needs to be after building qt, otherwise it breaks weirdly
ENV QMAKESPEC android-clang
ENV PERSIST=1
