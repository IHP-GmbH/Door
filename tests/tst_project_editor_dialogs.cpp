#include "tst_project_editor_dialogs.h"
#include "exportdialog.h"
#include "importdialog.h"
#include "mainwindow.h"
#include <QtTest/QtTest>

/*!*********************************************************************************************************************
 * \brief Import/Export dialog radio toggles only (no ProjectEditor; no QSettings write under LIBMAN_TESTING).
 **********************************************************************************************************************/
void ProjectEditorDialogsTest::projectEditorImportExport()
{
    MainWindow w(QString(), QString(), nullptr);
    w.setAttribute(Qt::WA_DontShowOnScreen, true);

    // ProjectEditor + QtPropertyBrowser crashes under QT_QPA_PLATFORM=offscreen on
    // MinGW ("pure virtual method called"). Cover Import/Export dialog slots only.
    ImportDialog idlg(&w);
    idlg.setAttribute(Qt::WA_DontShowOnScreen, true);
    QMetaObject::invokeMethod(&idlg, "on_radioFolder_toggled", Qt::DirectConnection, Q_ARG(bool, true));
    QMetaObject::invokeMethod(&idlg, "on_radioSingleFile_toggled", Qt::DirectConnection, Q_ARG(bool, true));

    ExportDialog edlg(&w);
    edlg.setAttribute(Qt::WA_DontShowOnScreen, true);
    QMetaObject::invokeMethod(&edlg, "on_radioFolder_toggled", Qt::DirectConnection, Q_ARG(bool, true));
    QMetaObject::invokeMethod(&edlg, "on_radioSingleFile_toggled", Qt::DirectConnection, Q_ARG(bool, true));
}
