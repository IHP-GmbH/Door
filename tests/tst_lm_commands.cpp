#include "tst_lm_commands.h"
#include "test_paths.h"

#include "mainwindow.h"
#include "mainwindow_test_hooks.h"
#include "sessionlog.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QListWidget>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QtTest/QtTest>

#include <exception>
#include <memory>

#ifndef LIBMAN_NO_ROOM
#include "database.h"
#include "instance.h"
#include "lib.h"
#include "room_json_io.h"
#include "transform.h"
#endif

namespace
{

static const char *kLibraryName = "ihp_sg13g2";
static const char *kGroupTest = "Test";

bool copyRecursively(const QString &srcPath, const QString &dstPath)
{
    QDir srcDir(srcPath);
    if (!srcDir.exists()) {
        return false;
    }
    if (!QDir().mkpath(dstPath)) {
        return false;
    }
    const QFileInfoList entries = srcDir.entryInfoList(QDir::NoDotAndDotDot | QDir::AllEntries);
    for (const QFileInfo &entry : entries) {
        const QString srcItem = entry.absoluteFilePath();
        const QString dstItem = dstPath + "/" + entry.fileName();
        if (entry.isDir()) {
            if (!copyRecursively(srcItem, dstItem)) {
                return false;
            }
        } else {
            QFile::remove(dstItem);
            if (!QFile::copy(srcItem, dstItem)) {
                return false;
            }
        }
    }
    return true;
}

struct TempProject
{
    std::unique_ptr<QTemporaryDir> dir;
    QString projectFile;
};

TempProject createTempProjectCopy()
{
    TempProject out;
    out.dir.reset(new QTemporaryDir);
    if (!out.dir->isValid()) {
        return out;
    }
    const QString srcProject = libmanTestProjectFile();
    if (srcProject.isEmpty()) {
        out.dir.reset();
        return out;
    }
    const QFileInfo srcProjInfo(srcProject);
    const QString dstRoot = out.dir->path() + "/fixture";
    if (!QDir().mkpath(dstRoot)
        || !QFile::copy(srcProject, dstRoot + "/" + srcProjInfo.fileName())
        || !copyRecursively(srcProjInfo.absolutePath() + "/sg13g2_stdcell/Test",
                            dstRoot + "/sg13g2_stdcell/Test")) {
        out.dir.reset();
        return out;
    }
    out.projectFile = dstRoot + "/" + srcProjInfo.fileName();
    return out;
}

QString readLog(const QString &dir)
{
    QFile file(QDir(dir).filePath(QStringLiteral("door.log")));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString();
    }
    return QString::fromUtf8(file.readAll());
}

bool writeRoomView(const QString &path,
                   const QString &cellName,
                   const QString &viewName,
                   const QString &instanceCell = QString())
{
#ifdef LIBMAN_NO_ROOM
    Q_UNUSED(cellName);
    Q_UNUSED(viewName);
    Q_UNUSED(instanceCell);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write("room");
    return true;
#else
    room::ViewType view = room::ViewType::Layout;
    if (viewName == QLatin1String("schematic")) {
        view = room::ViewType::Schematic;
    } else if (viewName == QLatin1String("symbol")) {
        view = room::ViewType::Symbol;
    }
    try {
        room::Database db;
        db.setFileView(view);
        room::Cell &cell = db.lib().getOrCreateCell(cellName.toStdString());
        room::CellContent &content = cell.getOrCreateContent(view, 1000.0);
        if (!instanceCell.isEmpty()) {
            content.block().instances().push_back(
                room::Instance(instanceCell.toStdString(), room::Transform()));
        }
        db.saveToFile(path.toStdString(), view);
        return QFileInfo::exists(path);
    } catch (const std::exception &) {
        return false;
    }
#endif
}

bool writeJsonRoomView(const QString &path,
                       const QString &cellName,
                       const QString &viewName,
                       const QString &instanceCell = QString())
{
#ifdef LIBMAN_NO_ROOM
    Q_UNUSED(path);
    Q_UNUSED(cellName);
    Q_UNUSED(viewName);
    Q_UNUSED(instanceCell);
    return false;
#else
    room::ViewType view = room::ViewType::Schematic;
    if (viewName == QLatin1String("symbol")) {
        view = room::ViewType::Symbol;
    }
    try {
        room::Database db;
        db.setFileView(view);
        room::Cell &cell = db.lib().getOrCreateCell(cellName.toStdString());
        room::CellContent &content = cell.getOrCreateContent(view, 1000.0);
        if (!instanceCell.isEmpty()) {
            content.block().instances().push_back(
                room::Instance(instanceCell.toStdString(), room::Transform()));
        }
        const room::RoomJsonIo::Result saved =
            room::RoomJsonIo::exportToFile(db, cellName.toStdString(), view, path.toStdString());
        return saved.ok && QFileInfo::exists(path) && room::RoomJsonIo::isJsonRoom(path.toStdString());
    } catch (const std::exception &) {
        return false;
    }
#endif
}

#ifndef LIBMAN_NO_ROOM
QString firstInstanceMaster(const QString &path)
{
    room::Database db = room::Database::loadFromFile(path.toStdString());
    for (const room::Cell &cell : db.lib().cells()) {
        for (const room::CellContent &content : cell.contents()) {
            if (!content.block().instances().empty()) {
                return QString::fromStdString(content.block().instances().front().cellName());
            }
        }
    }
    return QString();
}
#endif

int countCopyCellLines(const QString &logText)
{
    int count = 0;
    const QStringList lines = logText.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        if (line.contains(QStringLiteral("copy_cell("))) {
            ++count;
        }
    }
    return count;
}

} // namespace

void LmCommandsTest::initTestCase()
{
    QVERIFY2(!libmanTestProjectFile().isEmpty(), "sg13g2.projects not found");
}

void LmCommandsTest::menuCopyCellAndCommandShareOneLogLine()
{
    QTemporaryDir logDir;
    QVERIFY(logDir.isValid());
    const QByteArray previous = qgetenv("DOOR_SESSION_LOG_DIR");
    qputenv("DOOR_SESSION_LOG_DIR", logDir.path().toLocal8Bit());
    SessionLog::instance().reset();

    TempProject temp = createTempProjectCopy();
    QVERIFY(temp.dir && !temp.projectFile.isEmpty());

    std::unique_ptr<MainWindow> w(new MainWindow(temp.projectFile, QFileInfo(temp.projectFile).absolutePath()));
    w->show();
    QVERIFY(QTest::qWaitForWindowExposed(w.get()));
    QCoreApplication::processEvents();

    QTreeWidget *treeLibs = w->findChild<QTreeWidget *>("treeLibs");
    QListWidget *listGroups = w->findChild<QListWidget *>("listGroups");
    QVERIFY(treeLibs);
    QVERIFY(listGroups);

    QString selectError;
    QVERIFY2(MainWindowTestHooks::lmSelect(w.get(), QLatin1String(kLibraryName), QLatin1String(kGroupTest),
                                           QString(), &selectError),
             qPrintable(selectError));

    QMetaObject::invokeMethod(w.get(), "copySelectedGroup", Qt::DirectConnection);
    const QString logText = readLog(logDir.path());
    QCOMPARE(countCopyCellLines(logText), 1);
    QVERIFY(logText.contains(QStringLiteral("copy_cell('ihp_sg13g2', 'Test')")));

    SessionLog::instance().reset();
    if (previous.isEmpty()) {
        qunsetenv("DOOR_SESSION_LOG_DIR");
    } else {
        qputenv("DOOR_SESSION_LOG_DIR", previous);
    }
}

void LmCommandsTest::executeLmCommandCopiesCellWithoutSecondLog()
{
    QTemporaryDir logDir;
    QVERIFY(logDir.isValid());
    const QByteArray previous = qgetenv("DOOR_SESSION_LOG_DIR");
    qputenv("DOOR_SESSION_LOG_DIR", logDir.path().toLocal8Bit());
    SessionLog::instance().reset();

    TempProject temp = createTempProjectCopy();
    QVERIFY(temp.dir && !temp.projectFile.isEmpty());

    std::unique_ptr<MainWindow> w(new MainWindow(temp.projectFile, QFileInfo(temp.projectFile).absolutePath()));
    w->show();
    QVERIFY(QTest::qWaitForWindowExposed(w.get()));
    QCoreApplication::processEvents();

    QJsonObject cmd;
    cmd.insert(QStringLiteral("cmd"), QStringLiteral("copy_cell"));
    cmd.insert(QStringLiteral("library"), QLatin1String(kLibraryName));
    cmd.insert(QStringLiteral("cell"), QLatin1String(kGroupTest));
    QString error;
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), cmd, &error), qPrintable(error));

    const QString logText = readLog(logDir.path());
    QCOMPARE(countCopyCellLines(logText), 0);

    SessionLog::instance().reset();
    if (previous.isEmpty()) {
        qunsetenv("DOOR_SESSION_LOG_DIR");
    } else {
        qputenv("DOOR_SESSION_LOG_DIR", previous);
    }
}

void LmCommandsTest::lockedLibraryRejectsPaste()
{
    TempProject temp = createTempProjectCopy();
    QVERIFY(temp.dir && !temp.projectFile.isEmpty());

    std::unique_ptr<MainWindow> w(new MainWindow(temp.projectFile, QFileInfo(temp.projectFile).absolutePath()));
    w->show();
    QVERIFY(QTest::qWaitForWindowExposed(w.get()));
    QCoreApplication::processEvents();

    QString copyError;
    QVERIFY2(MainWindowTestHooks::lmCopyCell(w.get(), QLatin1String(kLibraryName), QLatin1String(kGroupTest),
                                            &copyError),
             qPrintable(copyError));

    QJsonObject cmd;
    cmd.insert(QStringLiteral("cmd"), QStringLiteral("paste_cell"));
    cmd.insert(QStringLiteral("cell"), QLatin1String(kGroupTest));
    cmd.insert(QStringLiteral("dest_library"), QLatin1String(kLibraryName));
    cmd.insert(QStringLiteral("replace"), false);
    QString error;
    QVERIFY(!MainWindowTestHooks::executeLmCommand(w.get(), cmd, &error));
    QVERIFY(!error.isEmpty());
}

void LmCommandsTest::replayRunsSelectCopyAndRename()
{
    TempProject temp = createTempProjectCopy();
    QVERIFY(temp.dir && !temp.projectFile.isEmpty());

    std::unique_ptr<MainWindow> w(new MainWindow(temp.projectFile, QFileInfo(temp.projectFile).absolutePath()));
    w->show();
    QVERIFY(QTest::qWaitForWindowExposed(w.get()));
    QCoreApplication::processEvents();

    const QString libDir = QDir(temp.dir->path()).filePath(QStringLiteral("replaylib"));
    const QString logPath = QDir(temp.dir->path()).filePath(QStringLiteral("scenario.log"));
    QFile log(logPath);
    QVERIFY(log.open(QIODevice::WriteOnly | QIODevice::Text));
    QTextStream out(&log);
    out << "\\o [INFO] ignored\n";
    out << "\\i create_library('replaylib', " << SessionLog::pyQuote(libDir) << ")\n";
    out << "\\i create_cell('replaylib', 'inv')\n";
    out << "\\e [ERROR] ignored\n";
    out << "\\i select('replaylib', 'inv')\n";
    out << "\\i copy_cell('replaylib', 'inv')\n";
    out << "\\i rename_library('replaylib', 'replaylib2')\n";
    out << "\\i replay(" << SessionLog::pyQuote(logPath) << ")\n";
    log.close();

    QString replayError;
    QVERIFY2(MainWindowTestHooks::replaySessionLog(w.get(), logPath, &replayError), qPrintable(replayError));

    QTreeWidget *treeLibs = w->findChild<QTreeWidget *>("treeLibs");
    QVERIFY(treeLibs);
    bool found = false;
    for (int i = 0; i < treeLibs->topLevelItemCount(); ++i) {
        if (treeLibs->topLevelItem(i) && treeLibs->topLevelItem(i)->text(0) == QLatin1String("replaylib2")) {
            found = true;
            break;
        }
    }
    QVERIFY(found);
    QVERIFY(QFileInfo(QDir(libDir).filePath(QStringLiteral("inv"))).isDir()
            || QFileInfo(QDir(temp.dir->path()).filePath(QStringLiteral("replaylib2/inv"))).isDir());
}

void LmCommandsTest::replayStopsOnFirstError()
{
    TempProject temp = createTempProjectCopy();
    QVERIFY(temp.dir && !temp.projectFile.isEmpty());

    std::unique_ptr<MainWindow> w(new MainWindow(temp.projectFile, QFileInfo(temp.projectFile).absolutePath()));
    w->show();
    QVERIFY(QTest::qWaitForWindowExposed(w.get()));
    QCoreApplication::processEvents();

    const QString logPath = QDir(temp.dir->path()).filePath(QStringLiteral("fail.log"));
    QFile log(logPath);
    QVERIFY(log.open(QIODevice::WriteOnly | QIODevice::Text));
    QTextStream out(&log);
    out << "\\i select('ihp_sg13g2', 'Test')\n";
    out << "\\i rename_library('missing_lib', 'other')\n";
    out << "\\i create_library('should_not_exist', "
        << SessionLog::pyQuote(QDir(temp.dir->path()).filePath(QStringLiteral("should_not_exist"))) << ")\n";
    log.close();

    QString replayError;
    QVERIFY(!MainWindowTestHooks::replaySessionLog(w.get(), logPath, &replayError));
    QVERIFY(!replayError.isEmpty());
    QVERIFY(!QFileInfo(QDir(temp.dir->path()).filePath(QStringLiteral("should_not_exist"))).exists());
}

void LmCommandsTest::renameCellAndViewUpdatesDiskAndProject()
{
    TempProject temp = createTempProjectCopy();
    QVERIFY(temp.dir && !temp.projectFile.isEmpty());

    std::unique_ptr<MainWindow> w(new MainWindow(temp.projectFile, QFileInfo(temp.projectFile).absolutePath()));
    w->show();
    QVERIFY(QTest::qWaitForWindowExposed(w.get()));
    QCoreApplication::processEvents();

    const QString libDir = QDir(temp.dir->path()).filePath(QStringLiteral("renamelib"));
    QJsonObject createLib;
    createLib.insert(QStringLiteral("cmd"), QStringLiteral("create_library"));
    createLib.insert(QStringLiteral("library"), QStringLiteral("renamelib"));
    createLib.insert(QStringLiteral("path"), libDir);
    QString error;
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), createLib, &error), qPrintable(error));

    QJsonObject createCell;
    createCell.insert(QStringLiteral("cmd"), QStringLiteral("create_cell"));
    createCell.insert(QStringLiteral("library"), QStringLiteral("renamelib"));
    createCell.insert(QStringLiteral("cell"), QStringLiteral("inv"));
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), createCell, &error), qPrintable(error));

    const QString cellDir = QDir(libDir).filePath(QStringLiteral("inv"));
    QVERIFY(QDir().mkpath(cellDir));
    QVERIFY(writeRoomView(QDir(cellDir).filePath(QStringLiteral("inv.layout.room")),
                          QStringLiteral("inv"),
                          QStringLiteral("layout")));
    QFile gds(QDir(cellDir).filePath(QStringLiteral("inv.gds")));
    QVERIFY(gds.open(QIODevice::WriteOnly));
    gds.write("gds");
    gds.close();

    const QString groupPath = QDir(libDir).filePath(QStringLiteral("gates.group"));
    QFile group(groupPath);
    QVERIFY(group.open(QIODevice::WriteOnly | QIODevice::Text));
    group.write("inv\n");
    group.close();

    QJsonObject renameCell;
    renameCell.insert(QStringLiteral("cmd"), QStringLiteral("rename_cell"));
    renameCell.insert(QStringLiteral("library"), QStringLiteral("renamelib"));
    renameCell.insert(QStringLiteral("cell"), QStringLiteral("inv"));
    renameCell.insert(QStringLiteral("new_name"), QStringLiteral("inv2"));
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), renameCell, &error), qPrintable(error));

    QVERIFY(!QFileInfo(QDir(libDir).filePath(QStringLiteral("inv"))).exists());
    QVERIFY(QFileInfo(QDir(libDir).filePath(QStringLiteral("inv2"))).isDir());
    QVERIFY(QFileInfo(QDir(libDir).filePath(QStringLiteral("inv2/inv2.layout.room"))).isFile());
    QVERIFY(QFileInfo(QDir(libDir).filePath(QStringLiteral("inv2/inv2.gds"))).isFile());
    QVERIFY(!QFileInfo(QDir(libDir).filePath(QStringLiteral("inv2/inv.layout.room"))).exists());
    QVERIFY(!QFileInfo(QDir(libDir).filePath(QStringLiteral("inv2/inv.gds"))).exists());

    QFile groupRead(groupPath);
    QVERIFY(groupRead.open(QIODevice::ReadOnly | QIODevice::Text));
    QCOMPARE(QString::fromUtf8(groupRead.readAll()).trimmed(), QStringLiteral("inv2"));
    groupRead.close();

    QJsonObject selectRenamed;
    selectRenamed.insert(QStringLiteral("cmd"), QStringLiteral("select"));
    selectRenamed.insert(QStringLiteral("library"), QStringLiteral("renamelib"));
    selectRenamed.insert(QStringLiteral("cell"), QStringLiteral("inv2"));
    selectRenamed.insert(QStringLiteral("view"), QStringLiteral("layout"));
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), selectRenamed, &error), qPrintable(error));
    const QString renamedView = MainWindowTestHooks::getViewPath(
        w.get(), QStringLiteral("renamelib"), QStringLiteral("inv2"), QStringLiteral("layout"));
    QVERIFY(renamedView.contains(QStringLiteral("inv2")));
    QVERIFY(QFileInfo(renamedView).isFile());

    QJsonObject renameView;
    renameView.insert(QStringLiteral("cmd"), QStringLiteral("rename_view"));
    renameView.insert(QStringLiteral("library"), QStringLiteral("renamelib"));
    renameView.insert(QStringLiteral("cell"), QStringLiteral("inv2"));
    renameView.insert(QStringLiteral("view"), QStringLiteral("layout"));
    renameView.insert(QStringLiteral("new_name"), QStringLiteral("abstract"));
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), renameView, &error), qPrintable(error));
    QVERIFY(QFileInfo(QDir(libDir).filePath(QStringLiteral("inv2/inv2.abstract.room"))).isFile());
    QVERIFY(!QFileInfo(QDir(libDir).filePath(QStringLiteral("inv2/inv2.layout.room"))).exists());

    QJsonObject select;
    select.insert(QStringLiteral("cmd"), QStringLiteral("select"));
    select.insert(QStringLiteral("library"), QStringLiteral("renamelib"));
    select.insert(QStringLiteral("cell"), QStringLiteral("inv2"));
    select.insert(QStringLiteral("view"), QStringLiteral("abstract"));
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), select, &error), qPrintable(error));
}

void LmCommandsTest::lockedLibraryRejectsRename()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString pdkRoot = temp.path() + QStringLiteral("/pdk");
    const QString cellDir = pdkRoot + QStringLiteral("/libs.ref/demo_lib/inv");
    QVERIFY(QDir().mkpath(cellDir));
    QVERIFY(QDir().mkpath(pdkRoot + QStringLiteral("/libs.tech")));
    QFile gds(cellDir + QStringLiteral("/inv.gds"));
    QVERIFY(gds.open(QIODevice::WriteOnly));
    gds.write("gds");
    gds.close();

    const QString projectFile = temp.path() + QStringLiteral("/demo.projects");
    QFile project(projectFile);
    QVERIFY(project.open(QIODevice::WriteOnly | QIODevice::Text));
    QTextStream out(&project);
    out << "pdk(\"demo-pdk\", " << SessionLog::pyQuote(pdkRoot) << ");\n";
    project.close();

    std::unique_ptr<MainWindow> w(new MainWindow(projectFile, temp.path()));
    w->show();
    QVERIFY(QTest::qWaitForWindowExposed(w.get()));
    QCoreApplication::processEvents();

    QJsonObject renameCell;
    renameCell.insert(QStringLiteral("cmd"), QStringLiteral("rename_cell"));
    renameCell.insert(QStringLiteral("library"), QStringLiteral("demo_lib"));
    renameCell.insert(QStringLiteral("cell"), QStringLiteral("inv"));
    renameCell.insert(QStringLiteral("new_name"), QStringLiteral("inv2"));
    QString error;
    QVERIFY(!MainWindowTestHooks::executeLmCommand(w.get(), renameCell, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(QFileInfo(cellDir).isDir());
    QVERIFY(!QFileInfo(pdkRoot + QStringLiteral("/libs.ref/demo_lib/inv2")).exists());
}

void LmCommandsTest::renameCellUpdatesRoomInstances()
{
    TempProject temp = createTempProjectCopy();
    QVERIFY(temp.dir && !temp.projectFile.isEmpty());

    std::unique_ptr<MainWindow> w(new MainWindow(temp.projectFile, QFileInfo(temp.projectFile).absolutePath()));
    w->show();
    QVERIFY(QTest::qWaitForWindowExposed(w.get()));
    QCoreApplication::processEvents();

    const QString libDir = QDir(temp.dir->path()).filePath(QStringLiteral("instlib"));
    QJsonObject createLib;
    createLib.insert(QStringLiteral("cmd"), QStringLiteral("create_library"));
    createLib.insert(QStringLiteral("library"), QStringLiteral("instlib"));
    createLib.insert(QStringLiteral("path"), libDir);
    QString error;
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), createLib, &error), qPrintable(error));

    const QString leafDir = QDir(libDir).filePath(QStringLiteral("inv"));
    const QString topDir = QDir(libDir).filePath(QStringLiteral("top"));
    QVERIFY(QDir().mkpath(leafDir));
    QVERIFY(QDir().mkpath(topDir));
    QVERIFY(writeRoomView(QDir(leafDir).filePath(QStringLiteral("inv.schematic.room")),
                          QStringLiteral("inv"),
                          QStringLiteral("schematic")));
    QVERIFY(writeRoomView(QDir(topDir).filePath(QStringLiteral("top.schematic.room")),
                          QStringLiteral("top"),
                          QStringLiteral("schematic"),
                          QStringLiteral("inv")));
    QFile native(QDir(topDir).filePath(QStringLiteral("top.sch")));
    QVERIFY(native.open(QIODevice::WriteOnly | QIODevice::Text));
    native.write("X1 inv\n");
    native.close();

    QJsonObject renameCell;
    renameCell.insert(QStringLiteral("cmd"), QStringLiteral("rename_cell"));
    renameCell.insert(QStringLiteral("library"), QStringLiteral("instlib"));
    renameCell.insert(QStringLiteral("cell"), QStringLiteral("inv"));
    renameCell.insert(QStringLiteral("new_name"), QStringLiteral("inv2"));
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), renameCell, &error), qPrintable(error));

#ifndef LIBMAN_NO_ROOM
    QCOMPARE(firstInstanceMaster(QDir(topDir).filePath(QStringLiteral("top.schematic.room"))),
             QStringLiteral("inv2"));
#endif
    QFile nativeRead(QDir(topDir).filePath(QStringLiteral("top.sch")));
    QVERIFY(nativeRead.open(QIODevice::ReadOnly | QIODevice::Text));
    QVERIFY(QString::fromUtf8(nativeRead.readAll()).contains(QStringLiteral("inv")));
}

void LmCommandsTest::renameCellCanKeepOldInstances()
{
    TempProject temp = createTempProjectCopy();
    QVERIFY(temp.dir && !temp.projectFile.isEmpty());

    std::unique_ptr<MainWindow> w(new MainWindow(temp.projectFile, QFileInfo(temp.projectFile).absolutePath()));
    w->show();
    QVERIFY(QTest::qWaitForWindowExposed(w.get()));
    QCoreApplication::processEvents();

    const QString libDir = QDir(temp.dir->path()).filePath(QStringLiteral("keeplib"));
    QJsonObject createLib;
    createLib.insert(QStringLiteral("cmd"), QStringLiteral("create_library"));
    createLib.insert(QStringLiteral("library"), QStringLiteral("keeplib"));
    createLib.insert(QStringLiteral("path"), libDir);
    QString error;
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), createLib, &error), qPrintable(error));

    const QString leafDir = QDir(libDir).filePath(QStringLiteral("inv"));
    const QString topDir = QDir(libDir).filePath(QStringLiteral("top"));
    QVERIFY(QDir().mkpath(leafDir));
    QVERIFY(QDir().mkpath(topDir));
    QVERIFY(writeRoomView(QDir(leafDir).filePath(QStringLiteral("inv.schematic.room")),
                          QStringLiteral("inv"),
                          QStringLiteral("schematic")));
    QVERIFY(writeRoomView(QDir(topDir).filePath(QStringLiteral("top.schematic.room")),
                          QStringLiteral("top"),
                          QStringLiteral("schematic"),
                          QStringLiteral("inv")));

    QJsonObject renameCell;
    renameCell.insert(QStringLiteral("cmd"), QStringLiteral("rename_cell"));
    renameCell.insert(QStringLiteral("library"), QStringLiteral("keeplib"));
    renameCell.insert(QStringLiteral("cell"), QStringLiteral("inv"));
    renameCell.insert(QStringLiteral("new_name"), QStringLiteral("inv2"));
    renameCell.insert(QStringLiteral("update_instances"), false);
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), renameCell, &error), qPrintable(error));
    QVERIFY(QFileInfo(QDir(libDir).filePath(QStringLiteral("inv2"))).isDir());

#ifndef LIBMAN_NO_ROOM
    QCOMPARE(firstInstanceMaster(QDir(topDir).filePath(QStringLiteral("top.schematic.room"))),
             QStringLiteral("inv"));
#endif
}

void LmCommandsTest::categoryMembershipPersistsAcrossReload()
{
    TempProject temp = createTempProjectCopy();
    QVERIFY(temp.dir && !temp.projectFile.isEmpty());

    const QString libDir = QDir(temp.dir->path()).filePath(QStringLiteral("catlib"));
    {
        std::unique_ptr<MainWindow> w(new MainWindow(temp.projectFile, QFileInfo(temp.projectFile).absolutePath()));
        w->show();
        QVERIFY(QTest::qWaitForWindowExposed(w.get()));
        QCoreApplication::processEvents();

        QJsonObject createLib;
        createLib.insert(QStringLiteral("cmd"), QStringLiteral("create_library"));
        createLib.insert(QStringLiteral("library"), QStringLiteral("catlib"));
        createLib.insert(QStringLiteral("path"), libDir);
        QString error;
        QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), createLib, &error), qPrintable(error));

        QJsonObject createCat;
        createCat.insert(QStringLiteral("cmd"), QStringLiteral("category_create"));
        createCat.insert(QStringLiteral("library"), QStringLiteral("catlib"));
        createCat.insert(QStringLiteral("name"), QStringLiteral("gates"));
        QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), createCat, &error), qPrintable(error));

        QJsonObject setCells;
        setCells.insert(QStringLiteral("cmd"), QStringLiteral("category_set_cells"));
        setCells.insert(QStringLiteral("library"), QStringLiteral("catlib"));
        setCells.insert(QStringLiteral("category"), QStringLiteral("gates"));
        setCells.insert(QStringLiteral("cells"), QJsonArray{QStringLiteral("inv"), QStringLiteral("nand")});
        QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), setCells, &error), qPrintable(error));

        QJsonObject renameCat;
        renameCat.insert(QStringLiteral("cmd"), QStringLiteral("category_rename"));
        renameCat.insert(QStringLiteral("library"), QStringLiteral("catlib"));
        renameCat.insert(QStringLiteral("category"), QStringLiteral("gates"));
        renameCat.insert(QStringLiteral("new_name"), QStringLiteral("logic"));
        QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), renameCat, &error), qPrintable(error));
    }

    QFile group(QDir(libDir).filePath(QStringLiteral("logic.group")));
    QVERIFY(group.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString text = QString::fromUtf8(group.readAll());
    QVERIFY(text.contains(QStringLiteral("inv")));
    QVERIFY(text.contains(QStringLiteral("nand")));
    QVERIFY(!QFileInfo(QDir(libDir).filePath(QStringLiteral("gates.group"))).exists());

    std::unique_ptr<MainWindow> reloaded(new MainWindow(temp.projectFile, QFileInfo(temp.projectFile).absolutePath()));
    reloaded->show();
    QVERIFY(QTest::qWaitForWindowExposed(reloaded.get()));
    QCoreApplication::processEvents();
    QJsonObject selectLib;
    selectLib.insert(QStringLiteral("cmd"), QStringLiteral("select"));
    selectLib.insert(QStringLiteral("library"), QStringLiteral("catlib"));
    QString error;
    QVERIFY2(MainWindowTestHooks::executeLmCommand(reloaded.get(), selectLib, &error), qPrintable(error));
    QCOMPARE(MainWindowTestHooks::messagesText(reloaded.get()).contains(QStringLiteral("logic"))
                 || QFileInfo(QDir(libDir).filePath(QStringLiteral("logic.group"))).isFile(),
             true);
}

void LmCommandsTest::hierarchyWalkListsMastersAndSkipped()
{
    TempProject temp = createTempProjectCopy();
    QVERIFY(temp.dir && !temp.projectFile.isEmpty());

    std::unique_ptr<MainWindow> w(new MainWindow(temp.projectFile, QFileInfo(temp.projectFile).absolutePath()));
    w->show();
    QVERIFY(QTest::qWaitForWindowExposed(w.get()));
    QCoreApplication::processEvents();

    const QString hierDir = QDir(temp.dir->path()).filePath(QStringLiteral("hierlib"));
    const QString skipDir = QDir(temp.dir->path()).filePath(QStringLiteral("skiplib"));
    QJsonObject createHier;
    createHier.insert(QStringLiteral("cmd"), QStringLiteral("create_library"));
    createHier.insert(QStringLiteral("library"), QStringLiteral("hierlib"));
    createHier.insert(QStringLiteral("path"), hierDir);
    QString error;
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), createHier, &error), qPrintable(error));
    QJsonObject createSkip;
    createSkip.insert(QStringLiteral("cmd"), QStringLiteral("create_library"));
    createSkip.insert(QStringLiteral("library"), QStringLiteral("skiplib"));
    createSkip.insert(QStringLiteral("path"), skipDir);
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), createSkip, &error), qPrintable(error));

    QVERIFY(QDir().mkpath(QDir(hierDir).filePath(QStringLiteral("top"))));
    QVERIFY(QDir().mkpath(QDir(hierDir).filePath(QStringLiteral("inv"))));
    QVERIFY(QDir().mkpath(QDir(skipDir).filePath(QStringLiteral("nmos"))));
    QVERIFY(writeRoomView(QDir(hierDir).filePath(QStringLiteral("inv/inv.schematic.room")),
                          QStringLiteral("inv"), QStringLiteral("schematic")));
    QVERIFY(writeRoomView(QDir(skipDir).filePath(QStringLiteral("nmos/nmos.schematic.room")),
                          QStringLiteral("nmos"), QStringLiteral("schematic")));
#ifdef LIBMAN_NO_ROOM
    QVERIFY(writeRoomView(QDir(hierDir).filePath(QStringLiteral("top/top.schematic.room")),
                          QStringLiteral("top"), QStringLiteral("schematic")));
#else
    {
        room::Database db;
        db.setFileView(room::ViewType::Schematic);
        room::Cell &top = db.lib().getOrCreateCell("top");
        room::CellContent &content = top.getOrCreateContent(room::ViewType::Schematic, 1000.0);
        content.block().instances().push_back(room::Instance("inv", room::Transform()));
        content.block().instances().push_back(room::Instance("nmos", room::Transform()));
        db.saveToFile(QDir(hierDir).filePath(QStringLiteral("top/top.schematic.room")).toStdString(),
                      room::ViewType::Schematic);
    }
#endif
    MainWindowTestHooks::addTechLibraryAttach(w.get(), QStringLiteral("hierlib"), QStringLiteral("skiplib"));

    QJsonObject walk;
    walk.insert(QStringLiteral("cmd"), QStringLiteral("hierarchy_walk"));
    walk.insert(QStringLiteral("library"), QStringLiteral("hierlib"));
    walk.insert(QStringLiteral("cell"), QStringLiteral("top"));
    walk.insert(QStringLiteral("view"), QStringLiteral("schematic"));
    walk.insert(QStringLiteral("skip_libraries"), QJsonArray{QStringLiteral("skiplib")});
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), walk, &error), qPrintable(error));

    const QString messages = MainWindowTestHooks::messagesText(w.get());
    QVERIFY(messages.contains(QStringLiteral("Hierarchy hierlib/top/schematic")));
#ifndef LIBMAN_NO_ROOM
    QVERIFY(messages.contains(QStringLiteral("inv")));
    QVERIFY(messages.contains(QStringLiteral("skiplib/nmos")));
    QVERIFY(messages.contains(QStringLiteral("\u2514\u2500\u2500"))
            || messages.contains(QStringLiteral("\u251C\u2500\u2500")));
#endif
}

void LmCommandsTest::hierarchyWalkWaferDoesNotHang()
{
#ifdef LIBMAN_NO_ROOM
    QSKIP("ROOM hierarchy sniff is required");
#else
    const QString waferFile = QFileInfo(QDir(libmanTestDataDir()).filePath(
                                            QStringLiteral("../../data/bench-t623/wafer.layout.room")))
                                  .absoluteFilePath();
    if (!QFileInfo::exists(waferFile)) {
        QSKIP("wafer.layout.room is not available");
    }

    TempProject temp = createTempProjectCopy();
    QVERIFY(temp.dir && !temp.projectFile.isEmpty());

    std::unique_ptr<MainWindow> w(new MainWindow(temp.projectFile, QFileInfo(temp.projectFile).absolutePath()));
    w->show();
    QVERIFY(QTest::qWaitForWindowExposed(w.get()));
    QCoreApplication::processEvents();

    QJsonObject createLib;
    createLib.insert(QStringLiteral("cmd"), QStringLiteral("create_library"));
    createLib.insert(QStringLiteral("library"), QStringLiteral("waferlib"));
    createLib.insert(QStringLiteral("path"), QFileInfo(waferFile).absolutePath());
    QString error;
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), createLib, &error), qPrintable(error));

    QJsonObject walk;
    walk.insert(QStringLiteral("cmd"), QStringLiteral("hierarchy_walk"));
    walk.insert(QStringLiteral("library"), QStringLiteral("waferlib"));
    walk.insert(QStringLiteral("cell"), QStringLiteral("wafer"));
    walk.insert(QStringLiteral("view"), QStringLiteral("layout"));
    QElapsedTimer timer;
    timer.start();
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), walk, &error), qPrintable(error));
    QVERIFY2(timer.elapsed() < 30000, qPrintable(QStringLiteral("wafer hierarchy walk took %1 ms").arg(timer.elapsed())));

    const QString messages = MainWindowTestHooks::messagesText(w.get());
    QVERIFY(messages.contains(QStringLiteral("Cells:")));
    const QRegularExpression cellsRe(QStringLiteral("Cells: (\\d+)"));
    const QRegularExpressionMatch match = cellsRe.match(messages);
    QVERIFY(match.hasMatch());
    QVERIFY(match.captured(1).toInt() > 1000);
    QVERIFY(messages.contains(QStringLiteral("T623_all")));
    QVERIFY(messages.contains(QStringLiteral("\u251C\u2500\u2500"))
            || messages.contains(QStringLiteral("\u2514\u2500\u2500")));
    QVERIFY(messages.contains(QStringLiteral("more cell(s)")));
    const QString moreAnchor = MainWindowTestHooks::firstHierarchyMoreAnchor(w.get());
    QVERIFY2(moreAnchor.contains(QStringLiteral("more cell(s)")), qPrintable(moreAnchor));
    const int linesBefore = messages.count(QLatin1Char('\n'));
    MainWindowTestHooks::clickLogAnchor(w.get(), QStringLiteral("door-hierarchy:more"));
    const QString continued = MainWindowTestHooks::messagesText(w.get());
    QVERIFY(continued.count(QLatin1Char('\n')) > linesBefore);
    QVERIFY(continued.contains(QStringLiteral("T623_just"))
            || continued.contains(QStringLiteral("T623_pdl"))
            || continued.count(QStringLiteral("more cell(s)")) >= 1);
#endif
}

void LmCommandsTest::hierarchyWalkReadsJsonRoomSchematic()
{
#ifdef LIBMAN_NO_ROOM
    QSKIP("ROOM hierarchy sniff is required");
#else
    TempProject temp = createTempProjectCopy();
    QVERIFY(temp.dir && !temp.projectFile.isEmpty());

    std::unique_ptr<MainWindow> w(new MainWindow(temp.projectFile, QFileInfo(temp.projectFile).absolutePath()));
    w->show();
    QVERIFY(QTest::qWaitForWindowExposed(w.get()));
    QCoreApplication::processEvents();

    const QString libDir = QDir(temp.dir->path()).filePath(QStringLiteral("jsonhier"));
    QJsonObject createLib;
    createLib.insert(QStringLiteral("cmd"), QStringLiteral("create_library"));
    createLib.insert(QStringLiteral("library"), QStringLiteral("jsonhier"));
    createLib.insert(QStringLiteral("path"), libDir);
    QString error;
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), createLib, &error), qPrintable(error));

    QVERIFY(QDir().mkpath(QDir(libDir).filePath(QStringLiteral("top"))));
    QVERIFY(QDir().mkpath(QDir(libDir).filePath(QStringLiteral("inv"))));
    QVERIFY(writeJsonRoomView(QDir(libDir).filePath(QStringLiteral("inv/inv.schematic.room")),
                              QStringLiteral("inv"), QStringLiteral("schematic")));
    QVERIFY(writeJsonRoomView(QDir(libDir).filePath(QStringLiteral("top/top.schematic.room")),
                              QStringLiteral("top"), QStringLiteral("schematic"), QStringLiteral("inv")));

    QJsonObject walk;
    walk.insert(QStringLiteral("cmd"), QStringLiteral("hierarchy_walk"));
    walk.insert(QStringLiteral("library"), QStringLiteral("jsonhier"));
    walk.insert(QStringLiteral("cell"), QStringLiteral("top"));
    walk.insert(QStringLiteral("view"), QStringLiteral("schematic"));
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), walk, &error), qPrintable(error));

    const QString messages = MainWindowTestHooks::messagesText(w.get());
    QVERIFY(messages.contains(QStringLiteral("Hierarchy jsonhier/top/schematic")));
    QVERIFY(messages.contains(QStringLiteral("inv")));
    QVERIFY(messages.contains(QStringLiteral("\u2514\u2500\u2500"))
            || messages.contains(QStringLiteral("\u251C\u2500\u2500")));
#endif
}

void LmCommandsTest::copyWizardHierarchicalCopiesChildren()
{
    TempProject temp = createTempProjectCopy();
    QVERIFY(temp.dir && !temp.projectFile.isEmpty());

    std::unique_ptr<MainWindow> w(new MainWindow(temp.projectFile, QFileInfo(temp.projectFile).absolutePath()));
    w->show();
    QVERIFY(QTest::qWaitForWindowExposed(w.get()));
    QCoreApplication::processEvents();

    const QString hierDir = QDir(temp.dir->path()).filePath(QStringLiteral("copylib"));
    const QString skipDir = QDir(temp.dir->path()).filePath(QStringLiteral("copyskip"));
    QJsonObject createHier;
    createHier.insert(QStringLiteral("cmd"), QStringLiteral("create_library"));
    createHier.insert(QStringLiteral("library"), QStringLiteral("copylib"));
    createHier.insert(QStringLiteral("path"), hierDir);
    QString error;
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), createHier, &error), qPrintable(error));
    QJsonObject createSkip;
    createSkip.insert(QStringLiteral("cmd"), QStringLiteral("create_library"));
    createSkip.insert(QStringLiteral("library"), QStringLiteral("copyskip"));
    createSkip.insert(QStringLiteral("path"), skipDir);
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), createSkip, &error), qPrintable(error));

    QVERIFY(QDir().mkpath(QDir(hierDir).filePath(QStringLiteral("top"))));
    QVERIFY(QDir().mkpath(QDir(hierDir).filePath(QStringLiteral("inv"))));
    QVERIFY(QDir().mkpath(QDir(skipDir).filePath(QStringLiteral("nmos"))));
    QVERIFY(writeRoomView(QDir(hierDir).filePath(QStringLiteral("inv/inv.schematic.room")),
                          QStringLiteral("inv"), QStringLiteral("schematic")));
    QVERIFY(writeRoomView(QDir(skipDir).filePath(QStringLiteral("nmos/nmos.schematic.room")),
                          QStringLiteral("nmos"), QStringLiteral("schematic")));
#ifdef LIBMAN_NO_ROOM
    QVERIFY(writeRoomView(QDir(hierDir).filePath(QStringLiteral("top/top.schematic.room")),
                          QStringLiteral("top"), QStringLiteral("schematic")));
#else
    {
        room::Database db;
        db.setFileView(room::ViewType::Schematic);
        room::Cell &top = db.lib().getOrCreateCell("top");
        room::CellContent &content = top.getOrCreateContent(room::ViewType::Schematic, 1000.0);
        content.block().instances().push_back(room::Instance("inv", room::Transform()));
        content.block().instances().push_back(room::Instance("nmos", room::Transform()));
        db.saveToFile(QDir(hierDir).filePath(QStringLiteral("top/top.schematic.room")).toStdString(),
                      room::ViewType::Schematic);
    }
#endif
    MainWindowTestHooks::addTechLibraryAttach(w.get(), QStringLiteral("copylib"), QStringLiteral("copyskip"));

    QJsonObject wizard;
    wizard.insert(QStringLiteral("cmd"), QStringLiteral("copy_wizard"));
    wizard.insert(QStringLiteral("mode"), QStringLiteral("hierarchical"));
    wizard.insert(QStringLiteral("library"), QStringLiteral("copylib"));
    wizard.insert(QStringLiteral("dest_library"), QStringLiteral("copydest"));
    wizard.insert(QStringLiteral("cell"), QStringLiteral("top"));
    wizard.insert(QStringLiteral("view"), QStringLiteral("schematic"));
    wizard.insert(QStringLiteral("skip_libraries"), QJsonArray{QStringLiteral("copyskip")});
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), wizard, &error), qPrintable(error));

    const QString destDir = QDir(temp.dir->path()).filePath(QStringLiteral("copydest"));
    QVERIFY(QFileInfo(QDir(destDir).filePath(QStringLiteral("top/top.schematic.room"))).isFile());
#ifndef LIBMAN_NO_ROOM
    QVERIFY(QFileInfo(QDir(destDir).filePath(QStringLiteral("inv/inv.schematic.room"))).isFile());
    QVERIFY(!QFileInfo(QDir(destDir).filePath(QStringLiteral("nmos"))).exists());
    QCOMPARE(firstInstanceMaster(QDir(destDir).filePath(QStringLiteral("top/top.schematic.room"))),
             QStringLiteral("inv"));
#endif
}

void LmCommandsTest::changeReferencesRetargetsRoomInstances()
{
    TempProject temp = createTempProjectCopy();
    QVERIFY(temp.dir && !temp.projectFile.isEmpty());

    std::unique_ptr<MainWindow> w(new MainWindow(temp.projectFile, QFileInfo(temp.projectFile).absolutePath()));
    w->show();
    QVERIFY(QTest::qWaitForWindowExposed(w.get()));
    QCoreApplication::processEvents();

    const QString libDir = QDir(temp.dir->path()).filePath(QStringLiteral("reflib"));
    QJsonObject createLib;
    createLib.insert(QStringLiteral("cmd"), QStringLiteral("create_library"));
    createLib.insert(QStringLiteral("library"), QStringLiteral("reflib"));
    createLib.insert(QStringLiteral("path"), libDir);
    QString error;
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), createLib, &error), qPrintable(error));

    QVERIFY(QDir().mkpath(QDir(libDir).filePath(QStringLiteral("top"))));
    QVERIFY(writeRoomView(QDir(libDir).filePath(QStringLiteral("top/top.schematic.room")),
                          QStringLiteral("top"),
                          QStringLiteral("schematic"),
                          QStringLiteral("inv")));
    QFile native(QDir(libDir).filePath(QStringLiteral("top/top.sch")));
    QVERIFY(native.open(QIODevice::WriteOnly | QIODevice::Text));
    native.write("X1 inv\n");
    native.close();

    QJsonObject change;
    change.insert(QStringLiteral("cmd"), QStringLiteral("change_references"));
    change.insert(QStringLiteral("library"), QStringLiteral("reflib"));
    change.insert(QStringLiteral("from_cell"), QStringLiteral("inv"));
    change.insert(QStringLiteral("to_cell"), QStringLiteral("inv2"));
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), change, &error), qPrintable(error));

#ifndef LIBMAN_NO_ROOM
    QCOMPARE(firstInstanceMaster(QDir(libDir).filePath(QStringLiteral("top/top.schematic.room"))),
             QStringLiteral("inv2"));
#endif
    QFile nativeRead(QDir(libDir).filePath(QStringLiteral("top/top.sch")));
    QVERIFY(nativeRead.open(QIODevice::ReadOnly | QIODevice::Text));
    QVERIFY(QString::fromUtf8(nativeRead.readAll()).contains(QStringLiteral("inv")));
}

void LmCommandsTest::combinedLibraryGroupPersistsAndShowsCells()
{
    TempProject temp = createTempProjectCopy();
    QVERIFY(temp.dir && !temp.projectFile.isEmpty());

    const QString libA = QDir(temp.dir->path()).filePath(QStringLiteral("liba"));
    const QString libB = QDir(temp.dir->path()).filePath(QStringLiteral("libb"));
    {
        std::unique_ptr<MainWindow> w(new MainWindow(temp.projectFile, QFileInfo(temp.projectFile).absolutePath()));
        w->show();
        QVERIFY(QTest::qWaitForWindowExposed(w.get()));
        QCoreApplication::processEvents();

        QString error;
        QJsonObject createA;
        createA.insert(QStringLiteral("cmd"), QStringLiteral("create_library"));
        createA.insert(QStringLiteral("library"), QStringLiteral("liba"));
        createA.insert(QStringLiteral("path"), libA);
        QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), createA, &error), qPrintable(error));
        QJsonObject createB;
        createB.insert(QStringLiteral("cmd"), QStringLiteral("create_library"));
        createB.insert(QStringLiteral("library"), QStringLiteral("libb"));
        createB.insert(QStringLiteral("path"), libB);
        QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), createB, &error), qPrintable(error));

        QVERIFY(QDir().mkpath(QDir(libA).filePath(QStringLiteral("inv"))));
        QVERIFY(QDir().mkpath(QDir(libB).filePath(QStringLiteral("nand"))));
        QFile viewA(QDir(libA).filePath(QStringLiteral("inv/inv.layout")));
        QVERIFY(viewA.open(QIODevice::WriteOnly));
        viewA.write("layout");
        viewA.close();
        QFile viewB(QDir(libB).filePath(QStringLiteral("nand/nand.layout")));
        QVERIFY(viewB.open(QIODevice::WriteOnly));
        viewB.write("layout");
        viewB.close();

        MainWindowTestHooks::saveProjectFile(w.get(), temp.projectFile);
    }

    QFile project(temp.projectFile);
    QVERIFY(project.open(QIODevice::Append | QIODevice::Text));
    project.write("\ngroup(\"pair\", \"liba\", \"libb\");\n");
    project.close();

    std::unique_ptr<MainWindow> reloaded(new MainWindow(temp.projectFile, QFileInfo(temp.projectFile).absolutePath()));
    reloaded->show();
    QVERIFY(QTest::qWaitForWindowExposed(reloaded.get()));
    QCoreApplication::processEvents();

    QTreeWidgetItem *groupItem = nullptr;
    QTreeWidget *tree = MainWindowTestHooks::libraryTree(reloaded.get());
    for (int i = 0; i < tree->topLevelItemCount(); ++i) {
        if (tree->topLevelItem(i) && tree->topLevelItem(i)->text(0) == QLatin1String("pair")) {
            groupItem = tree->topLevelItem(i);
            break;
        }
    }
    QVERIFY(groupItem);
    QCOMPARE(groupItem->childCount(), 2);

    tree->setCurrentItem(groupItem);
    MainWindowTestHooks::populateCombinedLibraryGroup(reloaded.get(), QStringLiteral("pair"));
    QStringList cells;
    QListWidget *list = MainWindowTestHooks::cellList(reloaded.get());
    for (int i = 0; i < list->count(); ++i) {
        cells << list->item(i)->text();
    }
    QVERIFY(cells.contains(QStringLiteral("inv")));
    QVERIFY(cells.contains(QStringLiteral("nand")));

    MainWindowTestHooks::saveProjectFile(reloaded.get(), temp.projectFile);
    QFile saved(temp.projectFile);
    QVERIFY(saved.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString savedText = QString::fromUtf8(saved.readAll());
    QVERIFY(savedText.contains(QStringLiteral("group(\"pair\"")));
}

void LmCommandsTest::showFilesListsCopiesAndDeletesExtraFile()
{
    TempProject temp = createTempProjectCopy();
    QVERIFY(temp.dir && !temp.projectFile.isEmpty());

    std::unique_ptr<MainWindow> w(new MainWindow(temp.projectFile, QFileInfo(temp.projectFile).absolutePath()));
    w->show();
    QVERIFY(QTest::qWaitForWindowExposed(w.get()));
    QCoreApplication::processEvents();

    const QString libDir = QDir(temp.dir->path()).filePath(QStringLiteral("filelib"));
    QJsonObject createLib;
    createLib.insert(QStringLiteral("cmd"), QStringLiteral("create_library"));
    createLib.insert(QStringLiteral("library"), QStringLiteral("filelib"));
    createLib.insert(QStringLiteral("path"), libDir);
    QString error;
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), createLib, &error), qPrintable(error));

    const QString cellDir = QDir(libDir).filePath(QStringLiteral("inv"));
    QVERIFY(QDir().mkpath(cellDir));
    QFile view(QDir(cellDir).filePath(QStringLiteral("inv.layout")));
    QVERIFY(view.open(QIODevice::WriteOnly));
    view.write("layout");
    view.close();
    QFile extra(QDir(cellDir).filePath(QStringLiteral("notes.txt")));
    QVERIFY(extra.open(QIODevice::WriteOnly | QIODevice::Text));
    extra.write("keep me");
    extra.close();

    MainWindowTestHooks::selectLibrary(w.get(), QStringLiteral("filelib"));
    MainWindowTestHooks::selectCell(w.get(), QStringLiteral("inv"));
    const QStringList files = MainWindowTestHooks::listNonViewFiles(w.get(),
                                                                   QStringLiteral("filelib"),
                                                                   QStringLiteral("inv"));
    QVERIFY(files.contains(QDir::toNativeSeparators(QDir(cellDir).filePath(QStringLiteral("notes.txt"))))
            || files.contains(QDir(cellDir).filePath(QStringLiteral("notes.txt"))));
    QVERIFY(!files.join(QLatin1Char('\n')).contains(QStringLiteral("inv.layout")));

    MainWindowTestHooks::refreshShowFiles(w.get());
    QListWidget *fileList = MainWindowTestHooks::fileList(w.get());
    bool sawNotes = false;
    for (int i = 0; i < fileList->count(); ++i) {
        if (fileList->item(i)->text() == QLatin1String("notes.txt")) {
            sawNotes = true;
        }
        QVERIFY(fileList->item(i)->text() != QLatin1String("inv.layout"));
    }
    QVERIFY(sawNotes);

    const QString copyPath = QDir(cellDir).filePath(QStringLiteral("notes_copy.txt"));
    QVERIFY(QFile::copy(QDir(cellDir).filePath(QStringLiteral("notes.txt")), copyPath));
    QVERIFY(QFile::remove(QDir(cellDir).filePath(QStringLiteral("notes.txt"))));
    MainWindowTestHooks::refreshShowFiles(w.get());
    bool sawCopy = false;
    bool sawOriginal = false;
    for (int i = 0; i < fileList->count(); ++i) {
        if (fileList->item(i)->text() == QLatin1String("notes_copy.txt")) {
            sawCopy = true;
        }
        if (fileList->item(i)->text() == QLatin1String("notes.txt")) {
            sawOriginal = true;
        }
    }
    QVERIFY(sawCopy);
    QVERIFY(!sawOriginal);
}

void LmCommandsTest::deleteByViewRemovesMatchingLayouts()
{
    TempProject temp = createTempProjectCopy();
    QVERIFY(temp.dir && !temp.projectFile.isEmpty());

    std::unique_ptr<MainWindow> w(new MainWindow(temp.projectFile, QFileInfo(temp.projectFile).absolutePath()));
    w->show();
    QVERIFY(QTest::qWaitForWindowExposed(w.get()));
    QCoreApplication::processEvents();

    const QString libDir = QDir(temp.dir->path()).filePath(QStringLiteral("dellib"));
    QJsonObject createLib;
    createLib.insert(QStringLiteral("cmd"), QStringLiteral("create_library"));
    createLib.insert(QStringLiteral("library"), QStringLiteral("dellib"));
    createLib.insert(QStringLiteral("path"), libDir);
    QString error;
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), createLib, &error), qPrintable(error));

    auto writeView = [](const QString &path) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly) && file.write("x") > 0;
    };
    QVERIFY(QDir().mkpath(QDir(libDir).filePath(QStringLiteral("inv"))));
    QVERIFY(QDir().mkpath(QDir(libDir).filePath(QStringLiteral("inv2"))));
    QVERIFY(QDir().mkpath(QDir(libDir).filePath(QStringLiteral("nand"))));
    QVERIFY(writeView(QDir(libDir).filePath(QStringLiteral("inv/inv.layout"))));
    QVERIFY(writeView(QDir(libDir).filePath(QStringLiteral("inv/inv.schematic"))));
    QVERIFY(writeView(QDir(libDir).filePath(QStringLiteral("inv2/inv2.layout"))));
    QVERIFY(writeView(QDir(libDir).filePath(QStringLiteral("inv2/inv2.schematic"))));
    QVERIFY(writeView(QDir(libDir).filePath(QStringLiteral("nand/nand.layout"))));

    QJsonObject del;
    del.insert(QStringLiteral("cmd"), QStringLiteral("delete_by_view"));
    del.insert(QStringLiteral("library"), QStringLiteral("dellib"));
    del.insert(QStringLiteral("cell_filter"), QStringLiteral("inv*"));
    del.insert(QStringLiteral("view_filter"), QStringLiteral("layout"));
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), del, &error), qPrintable(error));

    QVERIFY(!QFileInfo(QDir(libDir).filePath(QStringLiteral("inv/inv.layout"))).exists());
    QVERIFY(!QFileInfo(QDir(libDir).filePath(QStringLiteral("inv2/inv2.layout"))).exists());
    QVERIFY(QFileInfo(QDir(libDir).filePath(QStringLiteral("inv/inv.schematic"))).exists());
    QVERIFY(QFileInfo(QDir(libDir).filePath(QStringLiteral("inv2/inv2.schematic"))).exists());
    QVERIFY(QFileInfo(QDir(libDir).filePath(QStringLiteral("nand/nand.layout"))).exists());
}

void LmCommandsTest::cellFilterWildcardsMatchMosNames()
{
    TempProject temp = createTempProjectCopy();
    QVERIFY(temp.dir && !temp.projectFile.isEmpty());

    std::unique_ptr<MainWindow> w(new MainWindow(temp.projectFile, QFileInfo(temp.projectFile).absolutePath()));
    w->show();
    QVERIFY(QTest::qWaitForWindowExposed(w.get()));
    QCoreApplication::processEvents();

    const QString libDir = QDir(temp.dir->path()).filePath(QStringLiteral("moslib"));
    QJsonObject createLib;
    createLib.insert(QStringLiteral("cmd"), QStringLiteral("create_library"));
    createLib.insert(QStringLiteral("library"), QStringLiteral("moslib"));
    createLib.insert(QStringLiteral("path"), libDir);
    QString error;
    QVERIFY2(MainWindowTestHooks::executeLmCommand(w.get(), createLib, &error), qPrintable(error));

    auto addCell = [&](const QString &cell) {
        QVERIFY(QDir().mkpath(QDir(libDir).filePath(cell)));
        QFile view(QDir(libDir).filePath(cell + QLatin1Char('/') + cell + QStringLiteral(".layout")));
        QVERIFY(view.open(QIODevice::WriteOnly));
        view.write("x");
        view.close();
    };
    addCell(QStringLiteral("nmos"));
    addCell(QStringLiteral("pmos_hv"));
    addCell(QStringLiteral("inv"));

    MainWindowTestHooks::selectLibrary(w.get(), QStringLiteral("moslib"));
    MainWindowTestHooks::filterCells(w.get(), QStringLiteral("*mos*"));

    QListWidget *list = MainWindowTestHooks::cellList(w.get());
    bool nmosVisible = false;
    bool pmosVisible = false;
    bool invVisible = false;
    for (int i = 0; i < list->count(); ++i) {
        QListWidgetItem *item = list->item(i);
        if (!item || item->isHidden()) {
            continue;
        }
        if (item->text() == QLatin1String("nmos")) {
            nmosVisible = true;
        } else if (item->text() == QLatin1String("pmos_hv")) {
            pmosVisible = true;
        } else if (item->text() == QLatin1String("inv")) {
            invVisible = true;
        }
    }
    QVERIFY(nmosVisible);
    QVERIFY(pmosVisible);
    QVERIFY(!invVisible);
}
