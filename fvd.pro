#-------------------------------------------------
#
#    FVD++, an advanced coaster design tool for NoLimits
#    Copyright (C) 2012-2015, Stephan "Lenny" Alt <alt.stephan@web.de>
#
#    This program is free software: you can redistribute it and/or modify
#    it under the terms of the GNU General Public License as published by
#    the Free Software Foundation, either version 3 of the License, or
#    (at your option) any later version.
#
#    This program is distributed in the hope that it will be useful,
#    but WITHOUT ANY WARRANTY; without even the implied warranty of
#    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
#    GNU General Public License for more details.
#
#    You should have received a copy of the GNU General Public License
#    along with this program. If not, see <http://www.gnu.org/licenses/>.
#
#-------------------------------------------------


# DEPENDENCIES
#
# QT 6.7 or newer, with the Qt Shader Tools module
#    The 3D view renders with Vulkan through QRhiWidget. It needs a Vulkan
#    driver at runtime; macOS (no native Vulkan) has no 3D view for now.
#
# Bundled in deps/, nothing to install:
# glm 0.9.5.4 (MIT)              - the math code relies on this version's behaviour
# lib3ds 2.0 / 20080909 (LGPL)   - 3DS export; distributions only ship the older 1.3 API
# cgltf 1.15 (MIT)               - custom track style meshes
#
# Installers: packaging/linux/install.sh, packaging/freebsd/install.sh,
# packaging/windows/build-installer.ps1 (Inno Setup wizard).

!versionAtLeast(QT_VERSION, 6.7.0) {
    error("FVD++ needs Qt 6.7 or newer (QRhiWidget)")
}

CONFIG	+= qt c++17
QT       += core gui widgets printsupport shadertools
# QRhi and QShaderBaker headers (rhi/*.h) are only on the include path via the
# -private modules, as documented for qmake builds.
QT       += gui-private shadertools-private

#CONFIG += exceptions \
#          rtti

TARGET = FVD

INCLUDEPATH += src src/ui src/renderer src/core
INCLUDEPATH += deps/cgltf deps/glm deps/lib3ds

# lib3ds is compiled in as plain C
DEFINES += LIB3DS_STATIC
SOURCES += $$files(deps/lib3ds/*.c)
HEADERS += deps/lib3ds/lib3ds.h deps/lib3ds/lib3ds_impl.h
TEMPLATE = app

SOURCES += src/main.cpp\
    src/core/undohandler.cpp \
    src/core/undoaction.cpp \
    src/core/trackhandler.cpp \
    src/core/track.cpp \
    src/core/subfunction.cpp \
    src/core/smoothhandler.cpp \
    src/core/sectionhandler.cpp \
    src/core/section.cpp \
    src/core/secstraight.cpp \
    src/core/secgeometric.cpp \
    src/core/secforced.cpp \
    src/core/seccurved.cpp \
    src/core/secbezier.cpp \
    src/core/saver.cpp \
    src/core/nolimitsimporter.cpp \
    src/core/mnode.cpp \
    src/core/function.cpp \
    src/core/exportfuncs.cpp \
    src/core/trackstyle.cpp \
    src/osx/common.cpp \
    src/renderer/trackmesh.cpp \
    src/renderer/glviewwidget.cpp \
    src/ui/transitionwidget.cpp \
    src/ui/trackwidget.cpp \
    src/ui/trackproperties.cpp \
    src/ui/smoothui.cpp \
    src/ui/qcustomplot.cpp \
    src/ui/projectwidget.cpp \
    src/ui/optionsmenu.cpp \
    src/ui/theme.cpp \
    src/ui/objectexporter.cpp \
    src/ui/mytreewidget.cpp \
    src/ui/myqdoublespinbox.cpp \
    src/ui/mainwindow.cpp \
    src/ui/importui.cpp \
    src/ui/graphwidget.cpp \
    src/ui/graphhandler.cpp \
    src/ui/exportui.cpp \
    src/ui/draglabel.cpp \
    src/ui/conversionpanel.cpp \
    src/core/secnlcsv.cpp

HEADERS  += src/core/undohandler.h \
    src/core/undoaction.h \
    src/core/trackhandler.h \
    src/core/track.h \
    src/core/subfunction.h \
    src/core/smoothhandler.h \
    src/core/sectionhandler.h \
    src/core/section.h \
    src/core/secstraight.h \
    src/core/secgeometric.h \
    src/core/secforced.h \
    src/core/seccurved.h \
    src/core/secbezier.h \
    src/core/saver.h \
    src/core/nolimitsimporter.h \
    src/core/mnode.h \
    src/core/function.h \
    src/core/exportfuncs.h \
    src/core/trackstyle.h \
    deps/cgltf/cgltf.h \
    src/osx/common.h \
    src/renderer/trackmesh.h \
    src/renderer/glviewwidget.h \
    src/ui/transitionwidget.h \
    src/ui/trackwidget.h \
    src/ui/trackproperties.h \
    src/ui/smoothui.h \
    src/ui/qcustomplot.h \
    src/ui/projectwidget.h \
    src/ui/optionsmenu.h \
    src/ui/theme.h \
    src/ui/objectexporter.h \
    src/ui/mytreewidget.h \
    src/ui/myqdoublespinbox.h \
    src/ui/mainwindow.h \
    src/ui/importui.h \
    src/ui/graphwidget.h \
    src/ui/graphhandler.h \
    src/ui/exportui.h \
    src/ui/draglabel.h \
    src/ui/conversionpanel.h \
    src/lenassert.h \
    src/core/secnlcsv.h

FORMS    += src/ui/transitionwidget.ui \
    src/ui/trackwidget.ui \
    src/ui/trackproperties.ui \
    src/ui/smoothui.ui \
    src/ui/projectwidget.ui \
    src/ui/optionsmenu.ui \
    src/ui/objectexporter.ui \
    src/ui/mainwindow.ui \
    src/ui/importui.ui \
    src/ui/graphwidget.ui \
    src/ui/exportui.ui \
    src/ui/conversionpanel.ui

win32 {
    RC_ICONS = resources/icons/fvd.ico
}

unix:!macx {
    # make install (used by packaging/linux and packaging/freebsd)
    isEmpty(PREFIX): PREFIX = /usr/local
    target.path = $$PREFIX/lib/fvd
    INSTALLS += target
}

macx {
    ICON = resources/icons/fvd.icns
    QMAKE_INFO_PLIST = packaging/macos/Info.plist

    LIBS += -framework Foundation -framework Cocoa

    QMAKE_CXXFLAGS_RELEASE += -O2

    OBJECTIVE_SOURCES += \
        src/osx/Document.mm \
        src/osx/MainDelagate.mm \
        src/osx/NSApplicationMain.mm

    HEADERS += \
        src/osx/Document.h \
        src/osx/MainDelagate.h \
        src/osx/NSApplicationMain.h

    SOURCES +=  \
        src/osx/Init.cpp
}

RESOURCES += \
    resources/resources.qrc \
    resources/track_styles.qrc

OTHER_FILES += \
    $$files(resources/shaders/*) \
    README.md \
    docs/readme-original.txt

# BUILD OUTPUT
#
# Build out of the source tree, in build/ (ignored by git):
#    scripts/build.ps1            (Windows, MinGW)
#    sh scripts/build.sh          (Linux, FreeBSD, macOS)
# or by hand: mkdir -p build/release && cd build/release && qmake ../../fvd.pro && make
equals(OUT_PWD, $$PWD) {
    warning("In-source build: generated files will land next to the sources. Build in build/ instead (see scripts/).")
}
MOC_DIR = $$OUT_PWD/gen/moc
UI_DIR  = $$OUT_PWD/gen/ui
RCC_DIR = $$OUT_PWD/gen/rcc
