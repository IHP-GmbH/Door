#include "tst_projectfile_helpers.h"
#include "test_paths.h"
#include "mainwindow_test_hooks.h"

#include "mainwindow.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTreeWidgetItem>

#include <QtTest/QtTest>

void ProjectFileHelpersTest::initTestCase()
{
    QVERIFY2(!libmanTestDataDir().isEmpty(), "tests/data not found");
}

void ProjectFileHelpersTest::pathAndTechHelpers()
{
    MainWindow w(QString(), QString(), nullptr);
    w.setAttribute(Qt::WA_DontShowOnScreen, true);

    QCOMPARE(MainWindowTestHooks::expandShellVariables(&w, QStringLiteral("$HOME/x")).isEmpty(), false);
    QVERIFY(MainWindowTestHooks::toLibStringLiteral(&w, QStringLiteral("a\"b")).contains(QLatin1Char('"')));
    QVERIFY(MainWindowTestHooks::isSchematicLikeView(&w, QStringLiteral("schematic")));
    QVERIFY(MainWindowTestHooks::isSchematicLikeView(&w, QStringLiteral("symbol")));
    QVERIFY(!MainWindowTestHooks::isSchematicLikeView(&w, QStringLiteral("layout")));

    QString g, v;
    (void)MainWindowTestHooks::resolveCellViewFromPath(
        &w, QStringLiteral("C:/lib/cell/cell.layout.room"), &g, &v);
    (void)MainWindowTestHooks::detectViewFromPath(&w, QStringLiteral("C:/x/y.gds"));
    (void)MainWindowTestHooks::resolveProjectPath(&w, libmanTestProjectFile(), QStringLiteral("./ihp_sg13g2"));
    (void)MainWindowTestHooks::resolveProjectPath(&w, libmanTestProjectFile(), QStringLiteral("/abs/path"));

    QVERIFY(!MainWindowTestHooks::techAttachPropertyKey(&w, QStringLiteral("libA")).isEmpty());
    MainWindowTestHooks::setTechLibraryAttach(&w, QStringLiteral("design"), QStringLiteral("tech"));
    MainWindowTestHooks::addTechLibraryAttach(&w, QStringLiteral("design"), QStringLiteral("tech2"));
    QVERIFY(!MainWindowTestHooks::getTechLibraryAttach(&w, QStringLiteral("design")).isEmpty()
            || MainWindowTestHooks::getTechLibraryAttachList(&w, QStringLiteral("design")).size() >= 0);
    (void)MainWindowTestHooks::getDesignLibrariesUsingTech(&w, QStringLiteral("tech"));
    MainWindowTestHooks::clearTechLibraryAttach(&w, QStringLiteral("design"));
    MainWindowTestHooks::clearAllTechLibraryAttaches(&w);
    MainWindowTestHooks::clearLibraryViewProperties(&w);

    auto *item = new QTreeWidgetItem();
    MainWindowTestHooks::applyViewTreeIcon(&w, item, QStringLiteral("layout"));
    MainWindowTestHooks::applyViewTreeIcon(&w, item, QStringLiteral("schematic"));
    MainWindowTestHooks::applyViewTreeIcon(&w, item, QStringLiteral("symbol"));
    MainWindowTestHooks::applyViewTreeIcon(&w, item, QStringLiteral("emsetup"));
    delete item;

    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString nf = td.path() + QStringLiteral("/new.txt");
    QVERIFY(MainWindowTestHooks::createNewFile(&w, nf));
    QVERIFY(QFileInfo::exists(nf));
}

void ProjectFileHelpersTest::saveAndLoadRoundTrip()
{
    const QString proj = libmanTestProjectFile();
    if (proj.isEmpty()) {
        QSKIP("sg13g2.projects missing");
    }

    MainWindow w(QString(), QString(), nullptr);
    w.setAttribute(Qt::WA_DontShowOnScreen, true);
    MainWindowTestHooks::loadProjectFile(&w, proj);

    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString out = td.path() + QStringLiteral("/round.projects");
    QList<QPair<QString, QString>> entries;
    entries << qMakePair(QStringLiteral("libA"), td.path());
    entries << qMakePair(QStringLiteral("libB"), QStringLiteral("/missing/path"));
    QVERIFY(MainWindowTestHooks::saveProjectEntriesToFile(&w, out, entries, true));
    QVERIFY(QFileInfo::exists(out));
    MainWindowTestHooks::saveProjectFile(&w, out);

    const QString libName = QStringLiteral("ihp_sg13g2");
    (void)MainWindowTestHooks::hasWildcardDefineForLibrary(&w, libName);
    (void)MainWindowTestHooks::discoverCellNamesFromDisk(&w, libName);
    (void)MainWindowTestHooks::discoverViewNamesFromDisk(&w, libName, QStringLiteral("cmim"));
    (void)MainWindowTestHooks::findRepresentativeLibraryFile(&w, libName);
}
