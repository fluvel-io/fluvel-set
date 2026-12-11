# syntax=docker/dockerfile:1

FROM ubuntu:26.04

ENV DEBIAN_FRONTEND=noninteractive

# =========================
# BUILD ARGS (cache control)
# =========================
ARG QT_VERSION=6.11.3
ARG LINUXDEPLOY_VERSION=1-alpha-20251107-1
ARG LINUXDEPLOY_PLUGIN_QT_VERSION=1-alpha-20250213-1

# =========================
# SYSTEM DEPENDENCIES (stable layer)
# =========================
RUN apt update && apt install -y \
    build-essential \
    cmake \
    ninja-build \
    pkg-config \
    ccache \
    clang \
    git \
    curl \
    wget \
    file \
    rsync \
    python3 \
    python3-pip \
    flatpak \
    flatpak-builder \
    libgl1-mesa-dev \
    libglu1-mesa-dev \
    libglib2.0-0 \
    libxkbcommon0 \
    libxkbcommon-dev \
    zlib1g-dev \
    libxkbcommon-x11-0 \
    libxcb1 \
    libxcb-util1 \
    libxcb-cursor0 \
    libxcb-icccm4 \
    libxcb-keysyms1 \
    libxcb-render-util0 \
    libxcb-image0 \
    libxcb-xinerama0 \
    libxcb-shape0 \
    libxcb-randr0 \
    libxrandr2 \
    libpulse0 \
    libdbus-1-3 \
    libx11-6 \
    libxext6 \
    libxrender1 \
    libxi6 \
    libxfixes3 \
    libxcomposite1 \
    libxcursor1 \
    libxdamage1 \
    libxtst6 \
    libsm6 \
    libice6 \
    libfontconfig1 \
    libfreetype6 \
    libegl1 \
    libwayland-client0 \
    libgtk-3-0t64 \
    \
    libavformat-dev \
    libavcodec-dev \
    libavutil-dev \
    libswscale-dev \
    \
    libgdcm-dev \
    libgdcm-tools \
    \
    && rm -rf /var/lib/apt/lists/*

# =========================
# FLATPAK (separate cache layer)
# =========================
RUN flatpak remote-add --if-not-exists flathub https://flathub.org/repo/flathub.flatpakrepo && \
    flatpak install -y flathub org.kde.Platform//6.11 && \
    flatpak install -y flathub org.kde.Sdk//6.11

# =========================
# PYTHON + AQT
# =========================
RUN pip install --no-cache-dir aqtinstall --break-system-packages

# =========================
# INSTALL QT (heavy layer → must be stable)
# =========================
ENV QT_DIR=/opt/Qt

RUN python3 -m aqt install-qt linux desktop ${QT_VERSION} linux_gcc_64 \
    -O ${QT_DIR} \
    -m qtmultimedia qtshadertools

ENV QT_ROOT=${QT_DIR}/${QT_VERSION}/gcc_64
ENV PATH="${QT_ROOT}/bin:${PATH}"
ENV CMAKE_PREFIX_PATH="${QT_ROOT}/lib/cmake"
ENV Qt6_DIR="${QT_ROOT}/lib/cmake/Qt6"

ENV PATH="/usr/lib/ccache:${PATH}"
ENV CCACHE_MAXSIZE=1G

# =========================
# LINUXDEPLOY (stable cache)
# =========================
RUN mkdir -p /opt/tools && \
    wget -O /opt/tools/linuxdeploy.AppImage \
      https://github.com/linuxdeploy/linuxdeploy/releases/download/${LINUXDEPLOY_VERSION}/linuxdeploy-x86_64.AppImage && \
    wget -O /opt/tools/linuxdeploy-plugin-qt \
      https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/${LINUXDEPLOY_PLUGIN_QT_VERSION}/linuxdeploy-plugin-qt-x86_64.AppImage && \
    chmod +x /opt/tools/*

ENV LINUXDEPLOY_PLUGIN_PATH=/opt/tools

# =========================
# WORKDIR
# =========================
WORKDIR /workspace
