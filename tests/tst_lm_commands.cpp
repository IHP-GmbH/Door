#include "tst_lm_commands.h"
#include "test_paths.h"

#include "mainwindow.h"
#include "mainwindow_test_hooks.h"
#include "sessionlog.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QListWidget>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QtTest/QtTest>

#include <memory>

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
    QFile layout(QDir(cellDir).filePath(QStringLiteral("inv.layout.room")));
    QVERIFY(layout.open(QIODevice::WriteOnly));
    layout.write("room");
    layout.close();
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
