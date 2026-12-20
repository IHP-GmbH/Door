#include "tst_door_pdk.h"

#include "door_pdk.h"
#include "door_pdk_lock.h"
#include "door_pdk_descriptor_dialog.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <QtTest/QtTest>

/*!*********************************************************************************************************************
 * \brief loadDoorPdk / writeDoorPdkDescriptor / openPdkTemplateJson on a temp PDK tree.
 **********************************************************************************************************************/
void DoorPdkTest::loadWriteAndTemplate()
{
    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString root = td.path() + QStringLiteral("/pdk");
    QVERIFY(QDir().mkpath(root + QStringLiteral("/libs.ref/demo_lib/gds")));
    QVERIFY(QDir().mkpath(root + QStringLiteral("/libs.tech/klayout")));
    {
        QFile f(root + QStringLiteral("/libs.ref/demo_lib/gds/a.gds"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("GDS");
    }

    DoorPdkInfo empty = loadDoorPdk(QString());
    QVERIFY(!empty.ok);

    DoorPdkInfo info = loadDoorPdk(root, QStringLiteral("demo-pdk"));
    QVERIFY2(info.ok, qPrintable(info.error));
    QVERIFY(!info.libraries.isEmpty());

    const QString tmpl = openPdkTemplateJson(QStringLiteral("demo-pdk"));
    QVERIFY(tmpl.contains(QStringLiteral("libs.ref")));

    QString err;
    QVERIFY(writeDoorPdkDescriptor(info, &err));
    QVERIFY(QFileInfo::exists(info.descriptorPath.isEmpty()
                                  ? root + QLatin1Char('/') + doorPdkDescriptorFileName()
                                  : info.descriptorPath));

    DoorPdkInfo again = loadDoorPdk(root);
    QVERIFY(again.ok);

    QVERIFY(QDir().mkpath(root + QStringLiteral("/libs.ref/stdcell_lib/lef")));
    QVERIFY(QDir().mkpath(root + QStringLiteral("/libs.ref/foo_pr/lib")));
    QVERIFY(QDir().mkpath(root + QStringLiteral("/libs.ref/.hidden")));
    DoorPdkInfo roles = loadDoorPdk(root);
    QVERIFY(roles.ok);
}

/*!*********************************************************************************************************************
 * \brief DoorPdkDescriptorDialog load/parse/template smoke (DontShowOnScreen).
 **********************************************************************************************************************/
void DoorPdkTest::descriptorDialogSmoke()
{
    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString root = td.path();
    QVERIFY(QDir().mkpath(root + QStringLiteral("/libs.ref/x")));
    const QString desc = root + QLatin1Char('/') + doorPdkDescriptorFileName();
    {
        QFile f(desc);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write(openPdkTemplateJson(QStringLiteral("t")).toUtf8());
    }

    DoorPdkDescriptorDialog dlg(root, desc);
    dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
    dlg.show();
    QTest::qWait(30);
    dlg.loadFile();
    dlg.onTextChanged();
    dlg.refreshPathTree();
    dlg.applyTemplate(0);
    QString err;
    QVERIFY(!dlg.parseAndFillTree(QStringLiteral("{"), &err));
    QVERIFY(dlg.parseAndFillTree(openPdkTemplateJson(QStringLiteral("t")), &err));
}

void DoorPdkTest::pdkLockMissingFileMeansLocked()
{
    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString proj = td.path() + QStringLiteral("/demo.projects");
    {
        QFile f(proj);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write("project();\n");
    }

    QVERIFY(doorPdkIsLocked(proj, QStringLiteral("ihp-sg13g2")));
    QVERIFY(doorPdkIsLocked(QString(), QStringLiteral("ihp-sg13g2")));
    QVERIFY(!QFileInfo::exists(doorPdkLockFilePath(proj, QStringLiteral("ihp-sg13g2"))));

    QString err;
    QVERIFY(doorPdkUnlock(proj, QStringLiteral("ihp-sg13g2"), &err));
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QVERIFY(QFileInfo::exists(doorPdkLockFilePath(proj, QStringLiteral("ihp-sg13g2"))));
    QVERIFY(!doorPdkIsLocked(proj, QStringLiteral("ihp-sg13g2")));

    QVERIFY(doorPdkLock(proj, QStringLiteral("ihp-sg13g2"), &err));
    QVERIFY(!QFileInfo::exists(doorPdkLockFilePath(proj, QStringLiteral("ihp-sg13g2"))));
    QVERIFY(doorPdkIsLocked(proj, QStringLiteral("ihp-sg13g2")));
}
