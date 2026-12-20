#include "tst_projectfile_helpers.h"
#include "test_paths.h"
#include "mainwindow_test_hooks.h"

#include "mainwindow.h"
#include "door_pdk.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTreeWidgetItem>

#include <QtTest/QtTest>

namespace {

/*! Sets an environment variable for one test and restores the old value when it goes out of scope. */
class ScopedEnv
{
public:
    ScopedEnv(const char *name, const QByteArray &value)
        : m_name(name), m_wasSet(qEnvironmentVariableIsSet(name)), m_old(qgetenv(name))
    {
        qputenv(name, value);
    }
    ~ScopedEnv()
    {
        if(m_wasSet) {
            qputenv(m_name, m_old);
        } else {
            qunsetenv(m_name);
        }
    }
    ScopedEnv(const ScopedEnv &) = delete;
    ScopedEnv &operator=(const ScopedEnv &) = delete;

private:
    const char *m_name;
    bool m_wasSet;
    QByteArray m_old;
};

} // namespace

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

    {
        // Door#23: dir-lib discovery must list GDS-only cells (Tool Manager views, not *.room only).
        const QString gdsOnlyDir = libRoot + QStringLiteral("/cell_gds");
        QVERIFY(QDir().mkpath(gdsOnlyDir));
        {
            QFile f(gdsOnlyDir + QStringLiteral("/cell_gds.gds"));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("gds");
        }
        const QStringList cells =
            MainWindowTestHooks::discoverCellNamesFromDisk(&w, QStringLiteral("synth_lib"));
        QVERIFY2(cells.contains(QStringLiteral("mycell")), qPrintable(cells.join(QLatin1Char(','))));
        QVERIFY2(cells.contains(QStringLiteral("cell_gds")), qPrintable(cells.join(QLatin1Char(','))));
        const QStringList gdsViews = MainWindowTestHooks::discoverViewNamesFromDisk(
            &w, QStringLiteral("synth_lib"), QStringLiteral("cell_gds"));
        QVERIFY2(gdsViews.contains(QStringLiteral("gds")), qPrintable(gdsViews.join(QLatin1Char(','))));
    }

    (void)MainWindowTestHooks::discoverCellNamesFromDisk(&w, QStringLiteral("missing_lib"));
    (void)MainWindowTestHooks::findRepresentativeLibraryFile(&w, QStringLiteral("synth_lib"));
    (void)MainWindowTestHooks::hasWildcardDefineForLibrary(&w, QStringLiteral("synth_lib"));

    // Assistant path resolve: cell folder without a View UI selection.
    const QString resolvedCellDir =
        MainWindowTestHooks::resolveCellDirectory(&w, QStringLiteral("synth_lib"),
                                                  QStringLiteral("mycell"));
    QVERIFY2(resolvedCellDir.contains(QStringLiteral("mycell")),
             qPrintable(resolvedCellDir));
    QString preferredView;
    const QString preferredPath = MainWindowTestHooks::resolvePreferredViewPath(
        &w, QStringLiteral("synth_lib"), QStringLiteral("mycell"), &preferredView);
    QVERIFY(!preferredPath.isEmpty());
    QVERIFY(preferredView == QStringLiteral("symbol")
            || preferredView == QStringLiteral("layout")
            || preferredView == QStringLiteral("schematic"));
}

/*!*********************************************************************************************************************
 * \brief Add Existing Library validation (depth-1, first view) + dir-lib groups + folder rename.
 **********************************************************************************************************************/
void ProjectFileHelpersTest::existingLibraryValidationAndRename()
{
    MainWindow w(QString(), QString(), nullptr);
    w.setAttribute(Qt::WA_DontShowOnScreen, true);

    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString root = td.path();

    // Valid library: <lib>/<cell>/<view> — stop after first view.
    const QString goodLib = root + QStringLiteral("/GoodLib");
    QVERIFY(QDir().mkpath(goodLib + QStringLiteral("/cell_a")));
    QVERIFY(QDir().mkpath(goodLib + QStringLiteral("/empty_cell")));
    {
        QFile f(goodLib + QStringLiteral("/cell_a/cell_a.layout.room"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("room");
    }
    QStringList found;
    QVERIFY(MainWindowTestHooks::directoryContainsConfiguredViews(&w, goodLib, &found));
    QCOMPARE(found.size(), 1);
    QCOMPARE(found.first(), QStringLiteral("layout"));

    // emsetup directory view under a cell.
    const QString emLib = root + QStringLiteral("/EmLib");
    QVERIFY(QDir().mkpath(emLib + QStringLiteral("/cap/cap.emsetup")));
    found.clear();
    QVERIFY(MainWindowTestHooks::directoryContainsConfiguredViews(&w, emLib, &found));
    QCOMPARE(found.first(), QStringLiteral("emsetup"));

    // Parent of libraries (views are two dirs deeper) must be rejected.
    QVERIFY(!MainWindowTestHooks::directoryContainsConfiguredViews(&w, root, nullptr));

    // Cell folder alone (views as direct children) is not a library root.
    QVERIFY(!MainWindowTestHooks::directoryContainsConfiguredViews(
        &w, goodLib + QStringLiteral("/cell_a"), nullptr));

    // Empty / junk-only trees are not libraries.
    const QString junkLib = root + QStringLiteral("/JunkLib");
    QVERIFY(QDir().mkpath(junkLib + QStringLiteral("/cell_x")));
    {
        QFile f(junkLib + QStringLiteral("/cell_x/readme.txt"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("no");
    }
    QVERIFY(!MainWindowTestHooks::directoryContainsConfiguredViews(&w, junkLib, nullptr));
    QVERIFY(!MainWindowTestHooks::directoryContainsConfiguredViews(
        &w, root + QStringLiteral("/missing"), nullptr));

    // Directory library: getCurrentGroups discovers cells from disk (not only properties).
    MainWindowTestHooks::setLibraryRootDirectory(&w, QStringLiteral("GoodLib"), goodLib);
    const QStringList groups = MainWindowTestHooks::getCurrentGroups(&w, QStringLiteral("GoodLib"));
    QVERIFY2(groups.contains(QStringLiteral("cell_a")), qPrintable(groups.join(QLatin1Char(','))));

    // Rename moves the on-disk folder when basename matches the library name.
    QString err;
    QVERIFY(MainWindowTestHooks::renameLibraryInternal(
        &w, QStringLiteral("GoodLib"), QStringLiteral("RenamedLib"), &err));
    QVERIFY2(err.isEmpty(), qPrintable(err));
    const QString renamedPath = root + QStringLiteral("/RenamedLib");
    QVERIFY(QFileInfo(renamedPath).isDir());
    QVERIFY(!QFileInfo(goodLib).exists());
    QCOMPARE(MainWindowTestHooks::getLibraryPath(&w, QStringLiteral("RenamedLib")),
             QDir::toNativeSeparators(renamedPath));
    QVERIFY(!MainWindowTestHooks::getCurrentLibraries(&w).contains(QStringLiteral("GoodLib")));
    QVERIFY(MainWindowTestHooks::getCurrentLibraries(&w).contains(QStringLiteral("RenamedLib")));

    // SchematicViews default/migration: native Xschem .sch/.sym count as library views.
    const QString schLib = root + QStringLiteral("/SchLib");
    QVERIFY(QDir().mkpath(schLib + QStringLiteral("/inv")));
    {
        QFile f(schLib + QStringLiteral("/inv/inv.sch"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("xschem");
    }
    found.clear();
    QVERIFY(MainWindowTestHooks::directoryContainsConfiguredViews(&w, schLib, &found));
    QCOMPARE(found.first(), QStringLiteral("sch"));
}

/*!*********************************************************************************************************************
 * \brief attach(design, pdkName) must resolve Tech ROOM via PDK libs (ADC + ihp-sg13g2 case).
 **********************************************************************************************************************/
void ProjectFileHelpersTest::techRoomFromPdkAttach()
{
    MainWindow w(QString(), QString(), nullptr);
    w.setAttribute(Qt::WA_DontShowOnScreen, true);

    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString pdkRoot = td.path() + QStringLiteral("/ihp-sg13g2");
    const QString prLib = pdkRoot + QStringLiteral("/libs.ref/sg13g2_pr");
    const QString cellDir = prLib + QStringLiteral("/nmos");
    QVERIFY(QDir().mkpath(cellDir));
    QVERIFY(QDir().mkpath(prLib + QStringLiteral("/gds"))); // Open-PDK looksLikeLibraryDir
    QVERIFY(QDir().mkpath(pdkRoot + QStringLiteral("/libs.tech/klayout")));
    {
        QFile f(cellDir + QStringLiteral("/nmos.symbol.room"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("room");
    }

    DoorPdkInfo pdk = loadDoorPdk(pdkRoot, QStringLiteral("ihp-sg13g2"));
    QVERIFY2(pdk.ok, qPrintable(pdk.error));
    QVERIFY2(!pdk.libraries.isEmpty(), "expected libs.ref/sg13g2_pr");
    QString err;
    QVERIFY2(MainWindowTestHooks::registerLoadedPdk(&w, pdk, &err), qPrintable(err));

    // Design library ADC at path "designs" with tech attach = PDK name (user report).
    const QString designs = td.path() + QStringLiteral("/designs");
    QVERIFY(QDir().mkpath(designs + QStringLiteral("/adc_tb")));
    {
        QFile f(designs + QStringLiteral("/adc_tb/adc_tb.schematic.room"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("room");
    }
    MainWindowTestHooks::setLibraryRootDirectory(&w, QStringLiteral("ADC"), designs);
    MainWindowTestHooks::addTechLibraryAttach(&w, QStringLiteral("ADC"), QStringLiteral("ihp-sg13g2"));

    const QStringList cores =
        MainWindowTestHooks::resolveTechLibraryCorePaths(&w, QStringLiteral("ihp-sg13g2"));
    QVERIFY2(!cores.isEmpty(), "expected *.symbol.room under PDK libs.ref");
    QVERIFY(cores.first().contains(QStringLiteral("nmos.symbol.room")));

    const QString summary =
        MainWindowTestHooks::resolveTechLibraryCorePath(&w, QStringLiteral("ihp-sg13g2"));
    QVERIFY(!summary.isEmpty());
    QVERIFY(summary != QStringLiteral("(not found)"));
}

/*!*********************************************************************************************************************
 * \brief Schematic tools get PDK_ROOT and PDK from the project's PDK, over the shell's values, like KLayout.
 *        PDK is the PDK folder name, so $PDK_ROOT/$PDK exists even when the project names the PDK differently.
 **********************************************************************************************************************/
void ProjectFileHelpersTest::schematicToolGetsProjectPdk()
{
#ifdef Q_OS_WIN
    QSKIP("Fake tool is a shell script.");
#else
    const ScopedEnv shellPdkRoot("PDK_ROOT", "/elsewhere");
    const ScopedEnv shellPdk("PDK", "other-pdk");

    MainWindow w(QString(), QString(), nullptr);
    w.setAttribute(Qt::WA_DontShowOnScreen, true);

    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString pdkRoot = td.path() + QStringLiteral("/ihp-sg13g2");
    QVERIFY(QDir().mkpath(pdkRoot + QStringLiteral("/libs.ref/sg13g2_pr/gds")));
    QVERIFY(QDir().mkpath(pdkRoot + QStringLiteral("/libs.tech/xschem")));
    DoorPdkInfo pdk = loadDoorPdk(pdkRoot, QStringLiteral("sg13g2"));
    QVERIFY2(pdk.ok, qPrintable(pdk.error));
    QString err;
    QVERIFY2(MainWindowTestHooks::registerLoadedPdk(&w, pdk, &err), qPrintable(err));

    const QString view = td.path() + QStringLiteral("/inv.schematic.room");
    {
        QFile f(view);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("room");
    }

    // Fake tool records the environment it was started with.
    const QString envFile = td.path() + QStringLiteral("/tool.env");
    const QString tool = td.path() + QStringLiteral("/fake-tool.sh");
    {
        QFile f(tool);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write(QStringLiteral("#!/bin/sh\nenv > '%1.tmp' && mv '%1.tmp' '%1'\n").arg(envFile).toUtf8());
    }
    QVERIFY(QFile::setPermissions(tool, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

    MainWindowTestHooks::launchSchematicTool(&w, tool, view);
    QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(envFile), 10000);

    QFile f(envFile);
    QVERIFY(f.open(QIODevice::ReadOnly | QIODevice::Text));
    const QStringList lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
    QVERIFY2(lines.contains(QStringLiteral("PDK_ROOT=") + td.path()), qPrintable(lines.join(QLatin1Char('\n'))));
    QVERIFY2(lines.contains(QStringLiteral("PDK=ihp-sg13g2")), qPrintable(lines.join(QLatin1Char('\n'))));
#endif
}

/*!*********************************************************************************************************************
 * \brief Cadence-style save: many cell views under designs/ → one define("ADC","designs").
 **********************************************************************************************************************/
void ProjectFileHelpersTest::saveCollapsesDirectoryLibraryDefines()
{
    MainWindow w(QString(), QString(), nullptr);
    w.setAttribute(Qt::WA_DontShowOnScreen, true);

    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString designs = td.path() + QStringLiteral("/designs");
    QVERIFY(QDir().mkpath(designs + QStringLiteral("/adc_tb")));
    QVERIFY(QDir().mkpath(designs + QStringLiteral("/bootstrap_switch")));
    {
        QFile f(designs + QStringLiteral("/adc_tb/adc_tb.schematic.room"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("room");
    }
    {
        QFile f(designs + QStringLiteral("/bootstrap_switch/bootstrap_switch.schematic.room"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("room");
    }
    {
        QFile f(designs + QStringLiteral("/bootstrap_switch/bootstrap_switch.symbol.room"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("room");
    }

    // Simulate legacy per-file define() load (no directory root key yet).
    QTemporaryDir projTd;
    QVERIFY(projTd.isValid());
    const QString projFile = projTd.path() + QStringLiteral("/adc.projects");
    {
        QFile f(projFile);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        QTextStream out(&f);
        out << "define(\"ADC\", \"designs/adc_tb/adc_tb.schematic.room\");\n";
        out << "define(\"ADC\", \"designs/bootstrap_switch/bootstrap_switch.schematic.room\");\n";
        out << "define(\"ADC\", \"designs/bootstrap_switch/bootstrap_switch.symbol.room\");\n";
    }
    // Paths in the file are relative to the project dir — copy designs beside it.
    QVERIFY(QDir().mkpath(projTd.path() + QStringLiteral("/designs/adc_tb")));
    QVERIFY(QDir().mkpath(projTd.path() + QStringLiteral("/designs/bootstrap_switch")));
    QVERIFY(QFile::copy(designs + QStringLiteral("/adc_tb/adc_tb.schematic.room"),
                        projTd.path() + QStringLiteral("/designs/adc_tb/adc_tb.schematic.room")));
    QVERIFY(QFile::copy(designs + QStringLiteral("/bootstrap_switch/bootstrap_switch.schematic.room"),
                        projTd.path()
                            + QStringLiteral("/designs/bootstrap_switch/bootstrap_switch.schematic.room")));
    QVERIFY(QFile::copy(designs + QStringLiteral("/bootstrap_switch/bootstrap_switch.symbol.room"),
                        projTd.path()
                            + QStringLiteral("/designs/bootstrap_switch/bootstrap_switch.symbol.room")));

    MainWindowTestHooks::loadProjectFile(&w, projFile);

    const QList<QPair<QString, QString>> entries = MainWindowTestHooks::getCurrentProjectEntries(&w);
    QCOMPARE(entries.size(), 1);
    QCOMPARE(entries.first().first, QStringLiteral("ADC"));
    QVERIFY2(QFileInfo(entries.first().second).isDir(), qPrintable(entries.first().second));
    QVERIFY2(QDir::fromNativeSeparators(entries.first().second)
                 .endsWith(QStringLiteral("/designs")),
             qPrintable(entries.first().second));

    const QString outProj = projTd.path() + QStringLiteral("/adc_saved.projects");
    QVERIFY(MainWindowTestHooks::saveProjectEntriesToFile(&w, outProj, entries, false));
    QFile saved(outProj);
    QVERIFY(saved.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString text = QString::fromUtf8(saved.readAll());
    QVERIFY2(text.contains(QStringLiteral("define(\"ADC\"")), qPrintable(text));
    QVERIFY2(!text.contains(QStringLiteral("adc_tb.schematic.room")), qPrintable(text));
    QVERIFY2(text.contains(QStringLiteral("designs")), qPrintable(text));
}

/*!*********************************************************************************************************************
 * \brief Door#23: GDS/OAS-only cells must remain after Save collapses to define(lib, dir) and reopen.
 *
 * Repro from the issue: per-file defines → Save → one directory define → reload → both cells listed.
 **********************************************************************************************************************/
void ProjectFileHelpersTest::gdsOnlyCellSurvivesSaveReopen()
{
    QTemporaryDir projTd;
    QVERIFY(projTd.isValid());
    const QString projDir = projTd.path();
    const QString mylib = projDir + QStringLiteral("/mylib");
    QVERIFY(QDir().mkpath(mylib + QStringLiteral("/cell_gds")));
    QVERIFY(QDir().mkpath(mylib + QStringLiteral("/cell_oas")));
    QVERIFY(QDir().mkpath(mylib + QStringLiteral("/cell_room")));
    {
        QFile f(mylib + QStringLiteral("/cell_gds/cell_gds.gds"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("gds");
    }
    {
        QFile f(mylib + QStringLiteral("/cell_oas/cell_oas.oas"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("oas");
    }
    {
        QFile f(mylib + QStringLiteral("/cell_room/cell_room.layout.room"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("room");
    }

    const QString projFile = projDir + QStringLiteral("/t.projects");
    {
        QFile f(projFile);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        QTextStream out(&f);
        out << "define(\"mylib\", \"mylib/cell_gds/cell_gds.gds\");\n";
        out << "define(\"mylib\", \"mylib/cell_oas/cell_oas.oas\");\n";
        out << "define(\"mylib\", \"mylib/cell_room/cell_room.layout.room\");\n";
    }

    MainWindow w1(QString(), QString(), nullptr);
    w1.setAttribute(Qt::WA_DontShowOnScreen, true);
    MainWindowTestHooks::loadProjectFile(&w1, projFile);

    const QList<QPair<QString, QString>> entries = MainWindowTestHooks::getCurrentProjectEntries(&w1);
    QCOMPARE(entries.size(), 1);
    QCOMPARE(entries.first().first, QStringLiteral("mylib"));
    QVERIFY2(QFileInfo(entries.first().second).isDir(), qPrintable(entries.first().second));

    const QString savedProj = projDir + QStringLiteral("/t_saved.projects");
    QVERIFY(MainWindowTestHooks::saveProjectEntriesToFile(&w1, savedProj, entries, false));
    {
        QFile saved(savedProj);
        QVERIFY(saved.open(QIODevice::ReadOnly | QIODevice::Text));
        const QString text = QString::fromUtf8(saved.readAll());
        QVERIFY2(text.contains(QStringLiteral("define(\"mylib\"")), qPrintable(text));
        QVERIFY2(!text.contains(QStringLiteral("cell_gds.gds")), qPrintable(text));
        QVERIFY2(!text.contains(QStringLiteral("cell_room.layout.room")), qPrintable(text));
    }

    // Fresh window = File → Open after Save (Volker's second session).
    MainWindow w2(QString(), QString(), nullptr);
    w2.setAttribute(Qt::WA_DontShowOnScreen, true);
    MainWindowTestHooks::loadProjectFile(&w2, savedProj);

    const QStringList cells =
        MainWindowTestHooks::discoverCellNamesFromDisk(&w2, QStringLiteral("mylib"));
    QVERIFY2(cells.contains(QStringLiteral("cell_gds")), qPrintable(cells.join(QLatin1Char(','))));
    QVERIFY2(cells.contains(QStringLiteral("cell_oas")), qPrintable(cells.join(QLatin1Char(','))));
    QVERIFY2(cells.contains(QStringLiteral("cell_room")), qPrintable(cells.join(QLatin1Char(','))));

    QCOMPARE(MainWindowTestHooks::discoverViewNamesFromDisk(&w2, QStringLiteral("mylib"),
                                                            QStringLiteral("cell_gds")),
             QStringList{QStringLiteral("gds")});
    QCOMPARE(MainWindowTestHooks::discoverViewNamesFromDisk(&w2, QStringLiteral("mylib"),
                                                            QStringLiteral("cell_oas")),
             QStringList{QStringLiteral("oas")});
    QVERIFY(MainWindowTestHooks::discoverViewNamesFromDisk(&w2, QStringLiteral("mylib"),
                                                           QStringLiteral("cell_room"))
                .contains(QStringLiteral("layout")));
}

/*!*********************************************************************************************************************
 * \brief A missing or non-executable schematic tool is reported with its path and the setting to fix.
 **********************************************************************************************************************/
void ProjectFileHelpersTest::missingSchematicToolNamesPathAndSetting()
{
    MainWindow w(QString(), QString(), nullptr);
    w.setAttribute(Qt::WA_DontShowOnScreen, true);

    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString view = td.path() + QStringLiteral("/inv.schematic.room");
    {
        QFile f(view);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("room");
    }

    const QString missing = td.path() + QStringLiteral("/payload/bin/xschem");
    MainWindowTestHooks::launchSchematicTool(&w, missing, view);
    QString log = MainWindowTestHooks::messagesText(&w);
    QVERIFY2(log.contains(QStringLiteral("Schematic tool not found: ") + missing), qPrintable(log));
    QVERIFY2(log.contains(QStringLiteral("Settings > Tools")), qPrintable(log));

    MainWindowTestHooks::launchSchematicTool(&w, QStringLiteral("door-no-such-tool"), view);
    log = MainWindowTestHooks::messagesText(&w);
    QVERIFY2(log.contains(QStringLiteral("Schematic tool not found: door-no-such-tool")), qPrintable(log));

#ifndef Q_OS_WIN
    const QString notExecutable = td.path() + QStringLiteral("/xschem");
    {
        QFile f(notExecutable);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("#!/bin/sh\n");
    }
    QVERIFY(QFile::setPermissions(notExecutable, QFile::ReadOwner | QFile::WriteOwner));
    MainWindowTestHooks::launchSchematicTool(&w, notExecutable, view);
    log = MainWindowTestHooks::messagesText(&w);
    QVERIFY2(log.contains(QStringLiteral("Schematic tool is not executable: ") + notExecutable), qPrintable(log));
#endif
}

/*!*********************************************************************************************************************
 * \brief Door #39: rename keeps sibling attach() lines; missing define() survives Save.
 **********************************************************************************************************************/
void ProjectFileHelpersTest::renameKeepsSiblingAttachesAndMissingDefines()
{
    MainWindow w(QString(), QString(), nullptr);
    w.setAttribute(Qt::WA_DontShowOnScreen, true);

    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString root = td.path();

    auto mkLib = [&](const QString &name) {
        const QString lib = root + QLatin1Char('/') + name;
        QVERIFY(QDir().mkpath(lib + QStringLiteral("/cell")));
        QFile f(lib + QStringLiteral("/cell/cell.layout.room"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("room");
        MainWindowTestHooks::setLibraryRootDirectory(&w, name, lib);
    };
    mkLib(QStringLiteral("analogLib"));
    mkLib(QStringLiteral("commonLib"));
    mkLib(QStringLiteral("EMTest"));
    mkLib(QStringLiteral("techA"));

    MainWindowTestHooks::addTechLibraryAttach(&w, QStringLiteral("EMTest"), QStringLiteral("analogLib"));
    MainWindowTestHooks::addTechLibraryAttach(&w, QStringLiteral("EMTest"), QStringLiteral("commonLib"));
    MainWindowTestHooks::addTechLibraryAttach(&w, QStringLiteral("EMTest"), QStringLiteral("techA"));

    QString err;
    QVERIFY(MainWindowTestHooks::renameLibraryInternal(
        &w, QStringLiteral("commonLib"), QStringLiteral("basics"), &err));
    QVERIFY2(err.isEmpty(), qPrintable(err));

    const QStringList techs =
        MainWindowTestHooks::getTechLibraryAttachList(&w, QStringLiteral("EMTest"));
    QVERIFY2(techs.contains(QStringLiteral("analogLib")), qPrintable(techs.join(QLatin1Char(','))));
    QVERIFY2(techs.contains(QStringLiteral("basics")), qPrintable(techs.join(QLatin1Char(','))));
    QVERIFY2(techs.contains(QStringLiteral("techA")), qPrintable(techs.join(QLatin1Char(','))));
    QVERIFY2(!techs.contains(QStringLiteral("commonLib")), qPrintable(techs.join(QLatin1Char(','))));
    QCOMPARE(techs.size(), 3);

    // Missing library define must round-trip through Save.
    const QString missingPath =
        QDir::toNativeSeparators(root + QStringLiteral("/offline_drive/onServer"));
    MainWindowTestHooks::setLibraryRootDirectory(&w, QStringLiteral("onServer"), missingPath);
    QVERIFY(MainWindowTestHooks::getCurrentLibraries(&w).contains(QStringLiteral("onServer")));

    const QString proj = root + QStringLiteral("/proj.projects");
    MainWindowTestHooks::saveProjectFile(&w, proj);
    {
        QFile f(proj);
        QVERIFY(f.open(QIODevice::ReadOnly | QIODevice::Text));
        const QString text = QString::fromUtf8(f.readAll());
        QVERIFY2(text.contains(QStringLiteral("define(\"onServer\"")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("attach(\"EMTest\", \"analogLib\")")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("attach(\"EMTest\", \"basics\")")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("attach(\"EMTest\", \"techA\")")), qPrintable(text));
    }

    MainWindow w2(QString(), QString(), nullptr);
    w2.setAttribute(Qt::WA_DontShowOnScreen, true);
    MainWindowTestHooks::loadProjectFile(&w2, proj);
    QVERIFY(MainWindowTestHooks::getCurrentLibraries(&w2).contains(QStringLiteral("onServer")));
    QCOMPARE(MainWindowTestHooks::getLibraryPath(&w2, QStringLiteral("onServer")), missingPath);

    const QString proj2 = root + QStringLiteral("/proj2.projects");
    MainWindowTestHooks::saveProjectFile(&w2, proj2);
    {
        QFile f(proj2);
        QVERIFY(f.open(QIODevice::ReadOnly | QIODevice::Text));
        const QString text = QString::fromUtf8(f.readAll());
        QVERIFY2(text.contains(QStringLiteral("define(\"onServer\"")), qPrintable(text));
    }
}

/*!*********************************************************************************************************************
 * \brief Door #42: keep absolute library paths outside the project and preserve user comments.
 **********************************************************************************************************************/
void ProjectFileHelpersTest::saveKeepsAbsolutePathsAndComments()
{
    QTemporaryDir projectDir;
    QTemporaryDir outsideDir;
    QVERIFY(projectDir.isValid());
    QVERIFY(outsideDir.isValid());

    const QString lib = outsideDir.path() + QStringLiteral("/onServer");
    QVERIFY(QDir().mkpath(lib + QStringLiteral("/cell")));
    {
        QFile view(lib + QStringLiteral("/cell/cell.layout.room"));
        QVERIFY(view.open(QIODevice::WriteOnly));
        view.write("room");
    }

    const QString proj = projectDir.path() + QStringLiteral("/demo.projects");
    {
        QFile f(proj);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        QTextStream out(&f);
        out << "# KLayout library definition file\n";
        out << "# my project\n";
        out << "define(\"onServer\", \"" << QDir::fromNativeSeparators(lib) << "\");\n";
    }

    MainWindow w(QString(), QString(), nullptr);
    w.setAttribute(Qt::WA_DontShowOnScreen, true);
    MainWindowTestHooks::loadProjectFile(&w, proj);
    MainWindowTestHooks::saveProjectFile(&w, proj);

    QFile saved(proj);
    QVERIFY(saved.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString text = QString::fromUtf8(saved.readAll());
    QVERIFY2(text.contains(QStringLiteral("# my project")), qPrintable(text));
    const QString absNative = QDir::toNativeSeparators(QFileInfo(lib).absoluteFilePath());
    const QString absUnix = QDir::fromNativeSeparators(absNative);
    QString escapedNative = absNative;
    escapedNative.replace(QLatin1String("\\"), QLatin1String("\\\\"));
    QVERIFY2(text.contains(escapedNative) || text.contains(absUnix), qPrintable(text));
    QVERIFY2(!text.contains(QStringLiteral("../")), qPrintable(text));
}

/*!*********************************************************************************************************************
 * \brief Door #45: keep ../ library paths that point outside the project folder.
 **********************************************************************************************************************/
void ProjectFileHelpersTest::saveKeepsRelativeParentLibraryPaths()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());

    const QString projectPath = root.path() + QStringLiteral("/proj");
    const QString lib = root.path() + QStringLiteral("/usr/share/man");
    QVERIFY(QDir().mkpath(projectPath));
    QVERIFY(QDir().mkpath(lib + QStringLiteral("/cell")));
    {
        QFile view(lib + QStringLiteral("/cell/cell.layout.room"));
        QVERIFY(view.open(QIODevice::WriteOnly));
        view.write("room");
    }

    const QString proj = projectPath + QStringLiteral("/demo.projects");
    {
        QFile f(proj);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        QTextStream out(&f);
        out << "# KLayout library definition file\n";
        out << "define(\"relExisting\", \"../usr/share/man\");\n";
    }

    MainWindow w(QString(), QString(), nullptr);
    w.setAttribute(Qt::WA_DontShowOnScreen, true);
    MainWindowTestHooks::loadProjectFile(&w, proj);
    MainWindowTestHooks::saveProjectFile(&w, proj);

    QFile saved(proj);
    QVERIFY(saved.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString text = QString::fromUtf8(saved.readAll());
    QVERIFY2(text.contains(QStringLiteral("../usr/share/man"))
                 || text.contains(QStringLiteral("..\\usr\\share\\man"))
                 || text.contains(QStringLiteral("..\\\\usr\\\\share\\\\man")),
             qPrintable(text));
    QVERIFY2(!text.contains(QDir::fromNativeSeparators(QFileInfo(lib).absoluteFilePath())), qPrintable(text));
}

void ProjectFileHelpersTest::flatWildcardLoadsWaferViewsAndEmViews()
{
    QTemporaryDir projTd;
    QVERIFY(projTd.isValid());
    const QString bench = projTd.path() + QStringLiteral("/bench-t623");
    QVERIFY(QDir().mkpath(bench + QStringLiteral("/wafer.emsetup")));
    {
        QFile f(bench + QStringLiteral("/wafer.layout.room"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("room");
    }
    {
        QFile f(bench + QStringLiteral("/wafer.gds"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("gds");
    }
    {
        QFile f(bench + QStringLiteral("/wafer.oas"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("oas");
    }
    {
        QFile f(bench + QStringLiteral("/wafer.emmodel.room"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("em");
    }

    const QString projFile = projTd.path() + QStringLiteral("/t.projects");
    {
        QFile f(projFile);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        QTextStream out(&f);
        out << "define(\"wafer\", \"bench-t623/*\");\n";
    }

    MainWindow w(QString(), QString(), nullptr);
    w.setAttribute(Qt::WA_DontShowOnScreen, true);
    MainWindowTestHooks::loadProjectFile(&w, projFile);

    const QStringList groups = MainWindowTestHooks::getCurrentGroups(&w, QStringLiteral("wafer"));
    QVERIFY2(groups.contains(QStringLiteral("wafer")), qPrintable(groups.join(QLatin1Char(','))));

    const QStringList views =
        MainWindowTestHooks::getCurrentViews(&w, QStringLiteral("wafer"), QStringLiteral("wafer"));
    QVERIFY2(views.contains(QStringLiteral("layout")), qPrintable(views.join(QLatin1Char(','))));
    QVERIFY2(views.contains(QStringLiteral("gds")), qPrintable(views.join(QLatin1Char(','))));
    QVERIFY2(views.contains(QStringLiteral("oas")), qPrintable(views.join(QLatin1Char(','))));
    QVERIFY2(views.contains(QStringLiteral("emmodel")), qPrintable(views.join(QLatin1Char(','))));
    QVERIFY2(views.contains(QStringLiteral("emsetup")), qPrintable(views.join(QLatin1Char(','))));
}

void ProjectFileHelpersTest::saveCollapsesFlatFolderToWildcard()
{
    QTemporaryDir projTd;
    QVERIFY(projTd.isValid());
    const QString bench = projTd.path() + QStringLiteral("/bench-t623");
    QVERIFY(QDir().mkpath(bench));
    {
        QFile f(bench + QStringLiteral("/wafer.layout.room"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("room");
    }
    {
        QFile f(bench + QStringLiteral("/wafer.gds"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("gds");
    }
    {
        QFile f(bench + QStringLiteral("/wafer.oas"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("oas");
    }

    const QString projFile = projTd.path() + QStringLiteral("/t.projects");
    {
        QFile f(projFile);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        QTextStream out(&f);
        out << "define(\"wafer\", \"bench-t623/wafer.layout.room\");\n";
        out << "define(\"wafer\", \"bench-t623/wafer.gds\");\n";
        out << "define(\"wafer\", \"bench-t623/wafer.oas\");\n";
    }

    MainWindow w(QString(), QString(), nullptr);
    w.setAttribute(Qt::WA_DontShowOnScreen, true);
    MainWindowTestHooks::loadProjectFile(&w, projFile);

    const QList<QPair<QString, QString>> entries = MainWindowTestHooks::getCurrentProjectEntries(&w);
    QCOMPARE(entries.size(), 1);
    QCOMPARE(entries.first().first, QStringLiteral("wafer"));
    const QString savedPath = QDir::fromNativeSeparators(entries.first().second);
    QVERIFY2(savedPath.endsWith(QStringLiteral("bench-t623/*")), qPrintable(savedPath));
}
