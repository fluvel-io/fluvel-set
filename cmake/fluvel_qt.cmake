# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

if(NOT FLUVEL_BUILD_APP)
    return()
endif()

# =========================
# Qt configuration
# =========================

set(QT_COMPONENTS
    Core
    Gui
    GuiPrivate
    Multimedia
    MultimediaWidgets
    Widgets
    Svg
    ShaderTools
    LinguistTools
)

if(FLUVEL_USE_QML)
    list(APPEND QT_COMPONENTS
        Qml
        Quick
    )
endif()

find_package(Qt6 6.7 REQUIRED COMPONENTS ${QT_COMPONENTS})

if(COMMAND qt_policy)
    qt_policy(SET QTP0002 NEW)
endif()
