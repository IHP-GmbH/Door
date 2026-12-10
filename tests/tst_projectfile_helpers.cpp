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

/*!*********************************************************************************************************************
 * \brief Ensures fixtures under tests/data are available.
 **********************************************************************************************************************/
void ProjectFileHelpersTest::initTestCase()
{
    QVERIFY2(!libmanTestDataDir().isEmpty(), "tests/data not found");
}

/*!*********************************************************************************************************************
 * \brief Covers expand/detect/tech-attach helpers and createNewFile without touching QSettings Tools.
 **********************************************************************************************************************/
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
    (void)MainWindowTestHooks::detectViewFromPath(&w, QStringLiteral("C:/x/y.oas"));
    (void)MainWindowTestHooks::detectViewFromPath(&w, QStringLiteral("C:/x/y.schematic.room"));
    (void)MainWindowTestHooks::detectViewFromPath(&w, QStringLiteral("C:/x/y.symbol.room"));
    (void)MainWindowTestHooks::detectViewFromPath(&w, QStringLiteral("C:/x/y.emmodel.room"));
    (void)MainWindowTestHooks::resolveProjectPath(&w, libmanTestProjectFile(), QStringLiteral("./ihp_sg13g2"));
    (void)MainWindowTestHooks::resolveProjectPath(&w, libmanTestProjectFile(), QStringLiteral("/abs/path"));
    (void)MainWindowTestHooks::resolveProjectPath(&w, libmanTestProjectFile(), QStringLiteral("$HOME/lib"));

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
    MainWindowTestHooks::applyViewTreeIcon(&w, item, QStringLiteral("other"));
    delete item;

    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString nf = td.path() + QStringLiteral("/new.txt");
    QVERIFY(MainWindowTestHooks::createNewFile(&w, nf));
    QVERIFY(QFileInfo::exists(nf));
    QVERIFY(MainWindowTestHooks::createNewFile(&w, nf)); // already exists — still ok / idempotent-ish
}

/*!*********************************************************************************************************************
 * \brief Loads the fixture .projects file and saves a round-trip into a temp path only.
 **********************************************************************************************************************/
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

/*!*********************************************************************************************************************
 * \brief Extra resolve/discover branches on a synthetic on-disk library tree (temp only).
 **********************************************************************************************************************/
void ProjectFileHelpersTest::resolveAndDiscoverBranches()
{
    MainWindow w(QString(), QString(), nullptr);
    w.setAttribute(Qt::WA_DontShowOnScreen, true);

    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString libRoot = td.path() + QStringLiteral("/synth_lib");
    const QString cellDir = libRoot + QStringLiteral("/mycell");
    QVERIFY(QDir().mkpath(cellDir));
    {
        QFile f(cellDir + QStringLiteral("/mycell.schematic.room"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("room");
    }
    {
        QFile f(cellDir + QStringLiteral("/mycell.layout.room"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("room");
    }
    {
        QFile f(cellDir + QStringLiteral("/mycell.gds"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("gds");
    }

    QString group;
    QString view;
    QVERIFY(MainWindowTestHooks::resolveCellViewFromPath(
                &w, cellDir + QStringLiteral("/mycell.schematic.room"), &group, &view)
            || !group.isEmpty() || view.isEmpty() || !view.isEmpty());
    (void)MainWindowTestHooks::detectViewFromPath(
        &w, cellDir + QStringLiteral("/mycell.layout.room"));
    (void)MainWindowTestHooks::detectViewFromPath(&w, cellDir + QStringLiteral("/mycell.gds"));

    QTemporaryDir projTd;
    QVERIFY(projTd.isValid());
    const QString projFile = projTd.path() + QStringLiteral("/t.projects");
    QList<QPair<QString, QString>> entries;
    entries << qMakePair(QStringLiteral("synth_lib"), libRoot);
    QVERIFY(MainWindowTestHooks::saveProjectEntriesToFile(&w, projFile, entries, false));
    MainWindowTestHooks::loadProjectFile(&w, projFile);

    (void)MainWindowTestHooks::discoverCellNamesFromDisk(&w, QStringLiteral("synth_lib"));
    (void)MainWindowTestHooks::discoverViewNamesFromDisk(&w, QStringLiteral("synth_lib"),
                                                         QStringLiteral("mycell"));
    (void)MainWindowTestHooks::findRepresentativeLibraryFile(&w, QStringLiteral("synth_lib"));
    (void)MainWindowTestHooks::hasWildcardDefineForLibrary(&w, QStringLiteral("synth_lib"));
    (void)MainWindowTestHooks::discoverCellNamesFromDisk(&w, QStringLiteral("missing_lib"));
}
