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
