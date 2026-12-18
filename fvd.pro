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
# Bundled in 3rdparty/, nothing to install:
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
QT       += core gui widgets printsupport shadertools network
# QRhi and QShaderBaker headers (rhi/*.h) are only on the include path via the
# -private modules, as documented for qmake builds.
QT       += gui-private shadertools-private

#CONFIG += exceptions \
#          rtti

TARGET = FVD

INCLUDEPATH += "./ui/" "./renderer/" "./core/"
INCLUDEPATH += "./3rdparty/cgltf/" "./3rdparty/glm/" "./3rdparty/lib3ds/"

# lib3ds is compiled in as plain C
DEFINES += LIB3DS_STATIC
SOURCES += $$files(3rdparty/lib3ds/*.c)
HEADERS += 3rdparty/lib3ds/lib3ds.h 3rdparty/lib3ds/lib3ds_impl.h
TEMPLATE = app

SOURCES += main.cpp\
    core/undohandler.cpp \
    core/undoaction.cpp \
    core/trackhandler.cpp \
    core/track.cpp \
    core/subfunction.cpp \
    core/smoothhandler.cpp \
    core/sectionhandler.cpp \
    core/section.cpp \
    core/secstraight.cpp \
    core/secgeometric.cpp \
    core/secforced.cpp \
    core/seccurved.cpp \
    core/secbezier.cpp \
    core/saver.cpp \
    core/nolimitsimporter.cpp \
    core/mnode.cpp \
    core/function.cpp \
    core/exportfuncs.cpp \
    core/trackstyle.cpp \
    osx/common.cpp \
    renderer/trackmesh.cpp \
    renderer/glviewwidget.cpp \
    ui/transitionwidget.cpp \
    ui/trackwidget.cpp \
    ui/trackproperties.cpp \
    ui/smoothui.cpp \
    ui/qcustomplot.cpp \
    ui/projectwidget.cpp \
    ui/optionsmenu.cpp \
    ui/theme.cpp \
    ui/cloudclient.cpp \
    ui/clouddialog.cpp \
    ui/modernstyle.cpp \
    ui/icons.cpp \
    ui/objectexporter.cpp \
    ui/mytreewidget.cpp \
    ui/myqdoublespinbox.cpp \
    ui/mainwindow.cpp \
    ui/importui.cpp \
    ui/graphwidget.cpp \
    ui/graphhandler.cpp \
    ui/exportui.cpp \
    ui/draglabel.cpp \
    ui/conversionpanel.cpp \
    core/secnlcsv.cpp

HEADERS  += core/undohandler.h \
    core/undoaction.h \
    core/trackhandler.h \
    core/track.h \
    core/subfunction.h \
    core/smoothhandler.h \
    core/sectionhandler.h \
    core/section.h \
    core/secstraight.h \
    core/secgeometric.h \
    core/secforced.h \
    core/seccurved.h \
    core/secbezier.h \
    core/saver.h \
    core/nolimitsimporter.h \
    core/mnode.h \
    core/function.h \
    core/exportfuncs.h \
    core/trackstyle.h \
    3rdparty/cgltf/cgltf.h \
    osx/common.h \
    renderer/trackmesh.h \
    renderer/glviewwidget.h \
    ui/transitionwidget.h \
    ui/trackwidget.h \
    ui/trackproperties.h \
    ui/smoothui.h \
    ui/qcustomplot.h \
    ui/projectwidget.h \
    ui/optionsmenu.h \
    ui/theme.h \
    ui/cloudclient.h \
    ui/clouddialog.h \
    ui/modernstyle.h \
    ui/icons.h \
    ui/objectexporter.h \
    ui/mytreewidget.h \
    ui/myqdoublespinbox.h \
    ui/mainwindow.h \
    ui/importui.h \
    ui/graphwidget.h \
    ui/graphhandler.h \
    ui/exportui.h \
    ui/draglabel.h \
    ui/conversionpanel.h \
    lenassert.h \
    core/secnlcsv.h

FORMS    += ui/transitionwidget.ui \
    ui/trackwidget.ui \
    ui/trackproperties.ui \
    ui/smoothui.ui \
    ui/projectwidget.ui \
    ui/optionsmenu.ui \
    ui/objectexporter.ui \
    ui/mainwindow.ui \
    ui/importui.ui \
    ui/graphwidget.ui \
    ui/exportui.ui \
    ui/conversionpanel.ui

win32 {
    RC_FILE = winicon.rc
}

unix:!macx {
    # make install (used by packaging/linux and packaging/freebsd)
    isEmpty(PREFIX): PREFIX = /usr/local
    target.path = $$PREFIX/lib/fvd
    INSTALLS += target
}

macx {
    ICON = fvd.icns
    QMAKE_INFO_PLIST = ./osx/resources/Info.plist

    LIBS += -framework Foundation -framework Cocoa

    QMAKE_CXXFLAGS_RELEASE += -O2

    OBJECTIVE_SOURCES += \
        osx/Document.mm \
        osx/MainDelagate.mm \
        osx/NSApplicationMain.mm

    HEADERS += \
        osx/Document.h \
        osx/MainDelagate.h \
        osx/NSApplicationMain.h

    SOURCES +=  \
        osx/Init.cpp
}

RESOURCES += \
    resources.qrc \
    track_styles.qrc

OTHER_FILES += \
    winicon.rc \
    background.png \
    metal.png \
    shaders/normals.vert \
    shaders/track.vert \
    shaders/track.frag \
    shaders/sky.vert \
    shaders/sky.frag \
    shaders/simpleSM.vert \
    shaders/simpleSM.frag \
    shaders/sunDepth.vert \
    shaders/sunDepth.frag \
    shaders/occlusion.vert \
    shaders/occlusion.frag \
    shaders/normals.frag \
    shaders/metal.dat \
    shaders/floor.vert \
    shaders/floor.frag \
    shaders/style.vert \
    metalnormals.png \
    readme.txt \
    sky/negx.jpg \
    sky/negy.jpg \
    sky/negz.jpg \
    sky/posx.jpg \
    sky/posy.jpg \
    sky/posz.jpg
