#-------------------------------------------------
#
# Project created by QtCreator 2023-05-03T09:50:11
#
#-------------------------------------------------

QT += core gui concurrent network
greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

TARGET = door
TEMPLATE = app

CONFIG += c++17
DEFINES += QT_NO_DEPRECATED_WARNINGS
INCLUDEPATH += src src/assistant

LIBS += -lz
win32:LIBS += -lcrypt32 -lbcrypt -lole32 -luuid

win32 {
    QMAKE_CXXFLAGS += -Wa,-mbig-obj
    RC_ICONS = icons/door.ico
}
QMAKE_CXXFLAGS += -g1

SOURCES += \
    lstream/lstreamcellwriter.cpp \
    oas/oasCreate.cpp \
    src/main.cpp \
    gds/gdsReadAsync.cpp \
    src/libfileparser.cpp \
    src/libdefine_utils.cpp \
    src/door_pdk.cpp \
    src/door_pdk_lock.cpp \
    src/door_pdk_descriptor_dialog.cpp \
    oas/oasReadAsync.cpp \
    oas/oasReader.cpp \
    src/klayout_tools.cpp \
    src/klayoutCellResolver.cpp \
    src/layoutedit.cpp \
    src/lstreamcellreader.cpp \
    src/mainwindow.cpp \
    src/lmcommands.cpp \
    src/lmtools.cpp \
    src/assistant/assistantmcp.cpp \
    src/assistant/assistantagent.cpp \
    src/assistant/assistantchatpanel.cpp \
    src/assistant/securestore.cpp \
    src/assistant/skillcrypto.cpp \
    src/assistant/skillstore.cpp \
    src/assistant/agentskillsdialog.cpp \
    src/assistant/roommcpclient.cpp \
    src/python_console.cpp \
    src/sessionlog.cpp \
    src/roomapidocindex.cpp \
    src/roomapihelppanel.cpp \
    src/pythonsyntaxhighlighter.cpp \
    extension/variantmanager.cpp \
    extension/variantfactory.cpp \
    extension/qlineeditd2.cpp \
    extension/filepathmanager.cpp \
    extension/fileeditfactory.cpp \
    extension/fileedit.cpp \
    QtPropertyBrowser/qtvariantproperty.cpp \
    QtPropertyBrowser/qttreepropertybrowser.cpp \
    QtPropertyBrowser/qtpropertymanager.cpp \
    QtPropertyBrowser/qtpropertybrowserutils.cpp \
    QtPropertyBrowser/qtpropertybrowser.cpp \
    QtPropertyBrowser/qtgroupboxpropertybrowser.cpp \
    QtPropertyBrowser/qteditorfactory.cpp \
    QtPropertyBrowser/qtbuttonpropertybrowser.cpp \
    gds/gdsreader.cpp \
    src/projectmanager.cpp \
    src/projecteditor.cpp \
    src/importdialog.cpp \
    src/exportdialog.cpp \
    src/room_import_service.cpp \
    src/room_export_service.cpp \
    lstream/lstrReadAsync.cpp \
    src/property.cpp \
    src/toolcustomtool.cpp \
    src/toolmanager.cpp \
    src/view_tools.cpp \
    src/viewtoolstablewidget.cpp \
    src/toolpickerdialog.cpp \
    src/projectfile.cpp \
    src/categories.cpp \
    src/viewcontextmenu.cpp \
    src/groupcontextmenu.cpp \
    src/projectcontextmenu.cpp \
    src/categorycontextmenu.cpp \
    src/about.cpp \
    src/stackupdatesdialog.cpp \
    src/keybindings.cpp \
    src/keybindingsdialog.cpp \
    src/newview.cpp \
    src/snapshotscene.cpp \
    src/snapshotview.cpp \
    room/room_path_utils.cpp \
    room/room_file_lock.cpp \
    room/converter_paths.cpp

LIBMAN_ROOT = $$dirname(_PRO_FILE_)
include(core_build_config.pri)

contains(CONFIG, no_room) {
    DEFINES += LIBMAN_NO_ROOM
    SOURCES += room/libman_no_room_stubs.cpp
} else {
    SOURCES += \
        room/roomcellreader.cpp \
        room/roomReadAsync.cpp \
        room/roomKlayoutBridge.cpp
}

HEADERS += \
    lstream/lstreamcellwriter.h \
    src/mainwindow.h \
    src/assistant/assistantmcp.h \
    src/assistant/assistantagent.h \
    src/assistant/assistantchatpanel.h \
    src/assistant/securestore.h \
    src/assistant/skillcrypto.h \
    src/assistant/skillstore.h \
    src/assistant/agentskillsdialog.h \
    src/assistant/roommcpclient.h \
    src/room_python_path.h \
    src/python_console.h \
    src/sessionlog.h \
    src/roomapidocindex.h \
    src/roomapihelppanel.h \
    src/pythonsyntaxhighlighter.h \
    src/klayout_tools.h \
    extension/variantmanager.h \
    extension/variantfactory.h \
    extension/qlineeditd2.h \
    extension/filepathmanager.h \
    extension/fileeditfactory.h \
    extension/fileedit.h \
    QtPropertyBrowser/qtvariantproperty.h \
    QtPropertyBrowser/qttreepropertybrowser.h \
    QtPropertyBrowser/qtpropertymanager.h \
    QtPropertyBrowser/qtpropertybrowserutils_p.h \
    QtPropertyBrowser/qtpropertybrowser.h \
    QtPropertyBrowser/qtgroupboxpropertybrowser.h \
    QtPropertyBrowser/qteditorfactory.h \
    QtPropertyBrowser/qtbuttonpropertybrowser.h \
    gds/gdsreader.h \
    src/libfileparser.h \
    src/libdefine_utils.h \
    src/door_pdk.h \
    src/door_pdk_lock.h \
    src/door_pdk_descriptor_dialog.h \
    oas/oasReader.h \
    src/lstreamcellreader.h \
    src/projectmanager.h \
    src/projecteditor.h \
    src/importdialog.h \
    src/exportdialog.h \
    src/room_import_service.h \
    src/room_export_service.h \
    src/property.h \
    src/toolmanager.h \
    src/view_tools.h \
    src/viewtoolstablewidget.h \
    src/toolpickerdialog.h \
    src/about.h \
    src/stackupdatesdialog.h \
    src/keybindings.h \
    src/keybindingsdialog.h \
    src/newview.h \
    src/snapshotscene.h \
    src/snapshotview.h \
    room/roomcellreader.h \
    room/roomKlayoutBridge.h \
    room/room_path_utils.h \
    room/room_file_lock.h \
    room/converter_paths.h

FORMS += \
    src/mainwindow.ui \
    src/projectmanager.ui \
    src/projecteditor.ui \
    src/importdialog.ui \
    src/exportdialog.ui \
    src/toolmanager.ui \
    src/about.ui \
    src/stackupdatesdialog.ui \
    src/newview.ui

RESOURCES += icons.qrc

# -----------------------------
# Cap'n Proto (clone + build on first make via capnp_deps.pri)
# -----------------------------
# Repo root (directory of this .pro file), not the shadow-build cwd.
LIBMAN_ROOT = $$dirname(_PRO_FILE_)
include(capnp_deps.pri)
!contains(CONFIG, no_room) {
    include(room_deps.pri)
}

# Generated Cap'n Proto files
# Must be listed explicitly so qmake knows them.
# -----------------------------
SOURCES += \
    capnp/cell.capnp.cc \
    capnp/geometry.capnp.cc \
    capnp/header.capnp.cc \
    capnp/layoutView.capnp.cc \
    capnp/library.capnp.cc \
    capnp/metaData.capnp.cc \
    capnp/metaDataView.capnp.cc \
    capnp/propertySet.capnp.cc \
    capnp/repetition.capnp.cc \
    capnp/variant.capnp.cc

HEADERS += \
    capnp/cell.capnp.h \
    capnp/geometry.capnp.h \
    capnp/header.capnp.h \
    capnp/layoutView.capnp.h \
    capnp/library.capnp.h \
    capnp/metaData.capnp.h \
    capnp/metaDataView.capnp.h \
    capnp/propertySet.capnp.h \
    capnp/repetition.capnp.h \
    capnp/variant.capnp.h

include(capnp_deps_finalize.pri)
!contains(CONFIG, no_room) {
    include(room_deps_finalize.pri)
    include(core_converter_deploy.pri)
}

# CML driver next to the binary
CONSOLE_DST = $$OUT_PWD
!isEmpty(DESTDIR): CONSOLE_DST = $$OUT_PWD/$$DESTDIR
win32 {
    # GitHub bash qmake turns shell_path() into /D/a/... . cmd //c then treats
    # the /c in docs/cml as its /c switch and tries to run "ml".
    # Use native backslash paths, and do not end a recipe path with \.
    QMAKE_POST_LINK += $$quote(cmd //c if not exist $$system_path($$CONSOLE_DST/python) mkdir $$system_path($$CONSOLE_DST/python))$$escape_expand(\\n\\t)
    QMAKE_POST_LINK += $$quote(cmd //c copy /Y $$system_path($$LIBMAN_ROOT/python/door_console.py) $$system_path($$CONSOLE_DST/python/door_console.py))$$escape_expand(\\n\\t)
    QMAKE_POST_LINK += $$quote(cmd //c copy /Y $$system_path($$LIBMAN_ROOT/python/libman_console.py) $$system_path($$CONSOLE_DST/python/libman_console.py))$$escape_expand(\\n\\t)
    QMAKE_POST_LINK += $$quote(cmd //c if not exist $$system_path($$CONSOLE_DST/docs/cml) mkdir $$system_path($$CONSOLE_DST/docs/cml))$$escape_expand(\\n\\t)
    QMAKE_POST_LINK += $$quote(cmd //c copy /Y $$system_path($$LIBMAN_ROOT/docs/cml/command_line.html) $$system_path($$CONSOLE_DST/docs/cml/command_line.html))$$escape_expand(\\n\\t)
    QMAKE_POST_LINK += $$quote(cmd //c if not exist $$system_path($$CONSOLE_DST/agent-skills) mkdir $$system_path($$CONSOLE_DST/agent-skills))$$escape_expand(\\n\\t)
    QMAKE_POST_LINK += $$quote(cmd //c xcopy /E /I /Y $$system_path($$LIBMAN_ROOT/resources/agent-skills)\\* $$system_path($$CONSOLE_DST/agent-skills))$$escape_expand(\\n\\t)
} else {
    QMAKE_POST_LINK += $$quote(mkdir -p $$shell_path($$CONSOLE_DST/python) && cp -f $$shell_path($$LIBMAN_ROOT/python/door_console.py) $$shell_path($$CONSOLE_DST/python/door_console.py) && cp -f $$shell_path($$LIBMAN_ROOT/python/libman_console.py) $$shell_path($$CONSOLE_DST/python/libman_console.py))$$escape_expand(\\n\\t)
    QMAKE_POST_LINK += $$quote(mkdir -p $$shell_path($$CONSOLE_DST/docs/cml) && cp -f $$shell_path($$LIBMAN_ROOT/docs/cml/command_line.html) $$shell_path($$CONSOLE_DST/docs/cml/command_line.html))$$escape_expand(\\n\\t)
    QMAKE_POST_LINK += $$quote(mkdir -p $$shell_path($$CONSOLE_DST/agent-skills) && cp -a $$shell_path($$LIBMAN_ROOT/resources/agent-skills)/. $$shell_path($$CONSOLE_DST/agent-skills)/)$$escape_expand(\\n\\t)
}
