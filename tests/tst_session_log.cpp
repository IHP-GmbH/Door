#include "tst_session_log.h"

#include "sessionlog.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest/QtTest>

void SessionLogTest::cleanup()
{
    SessionLog::instance().reset();
}

void SessionLogTest::appendsCommandsAndKeepsPreviousSession()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QByteArray previous = qgetenv("DOOR_SESSION_LOG_DIR");
    qputenv("DOOR_SESSION_LOG_DIR", dir.path().toLocal8Bit());

    SessionLog &log = SessionLog::instance();
    log.reset();
    log.openForDirectory(dir.path());
    log.writeCommand(QStringLiteral("copy_cell('lib', 'inv')"));
    log.writeOutput(QStringLiteral("[INFO] copied"));
    log.writeError(QStringLiteral("[ERROR] failed"));

    const QString path = QDir(dir.path()).filePath(QStringLiteral("door.log"));
    QCOMPARE(QDir::fromNativeSeparators(log.filePath()), QDir::fromNativeSeparators(path));

    QFile first(path);
    QVERIFY(first.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString firstText = QString::fromUtf8(first.readAll());
    first.close();

    QVERIFY(firstText.contains(QStringLiteral("\\i copy_cell('lib', 'inv')")));
    QVERIFY(firstText.contains(QStringLiteral("\\o [INFO] copied")));
    QVERIFY(firstText.contains(QStringLiteral("\\e [ERROR] failed")));
    QVERIFY(firstText.contains(QStringLiteral("\\o Log file is")));

    log.reset();
    log.openForDirectory(dir.path());
    log.writeCommand(QStringLiteral("rename_library('a', 'b')"));

    QFile second(path);
    QVERIFY(second.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString secondText = QString::fromUtf8(second.readAll());
    second.close();

    QVERIFY(secondText.startsWith(firstText));
    QVERIFY(secondText.contains(QStringLiteral("\\i rename_library('a', 'b')")));

    log.reset();
    if (previous.isEmpty()) {
        qunsetenv("DOOR_SESSION_LOG_DIR");
    } else {
        qputenv("DOOR_SESSION_LOG_DIR", previous);
    }
}

void SessionLogTest::quotesPythonLiterals()
{
    QCOMPARE(SessionLog::pyQuote(QStringLiteral("a'b")), QStringLiteral("'a\\'b'"));
    QCOMPARE(SessionLog::pyQuote(QStringLiteral("c:\\lib")), QStringLiteral("'c:\\\\lib'"));
}

void SessionLogTest::skipsFileWhenAutomatedAndNoOverride()
{
    const QByteArray previousLog = qgetenv("DOOR_SESSION_LOG_DIR");
    const QByteArray previousTest = qgetenv("LIBMAN_TEST_DATA_DIR");
    qunsetenv("DOOR_SESSION_LOG_DIR");
    qputenv("LIBMAN_TEST_DATA_DIR", "C:/door-session-log-test");

    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    SessionLog &log = SessionLog::instance();
    log.reset();
    log.openForDirectory(dir.path());
    log.writeCommand(QStringLiteral("copy_library('x')"));

    QVERIFY(log.filePath().isEmpty());
    QVERIFY(!QFileInfo::exists(QDir(dir.path()).filePath(QStringLiteral("door.log"))));

    log.reset();
    if (previousLog.isEmpty()) {
        qunsetenv("DOOR_SESSION_LOG_DIR");
    } else {
        qputenv("DOOR_SESSION_LOG_DIR", previousLog);
    }
    if (previousTest.isEmpty()) {
        qunsetenv("LIBMAN_TEST_DATA_DIR");
    } else {
        qputenv("LIBMAN_TEST_DATA_DIR", previousTest);
    }
}
