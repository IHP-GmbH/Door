#include "sessionlog.h"

#include "libman_test_mode.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>

SessionLog &SessionLog::instance()
{
    static SessionLog log;
    return log;
}

bool SessionLog::loggingEnabled() const
{
    if (!qgetenv("DOOR_SESSION_LOG_DIR").isEmpty()) {
        return true;
    }
    return !libmanAutomatedTestRun();
}

void SessionLog::reset()
{
    m_path.clear();
    m_sessionStarted = false;
}

void SessionLog::openForProjectFile(const QString &projectFile, const QString &fallbackDir)
{
    const QString forced = QString::fromLocal8Bit(qgetenv("DOOR_SESSION_LOG_DIR")).trimmed();
    if (!forced.isEmpty()) {
        openForDirectory(forced);
        return;
    }

    if (!projectFile.trimmed().isEmpty()) {
        const QString projectDir = QFileInfo(projectFile).absolutePath();
        if (QFileInfo(projectDir).isDir()) {
            openForDirectory(projectDir);
            return;
        }
    }

    openForDirectory(fallbackDir);
}

void SessionLog::openForDirectory(const QString &directory)
{
    if (!loggingEnabled()) {
        m_path.clear();
        return;
    }

    QString dir = directory.trimmed();
    const QString forced = QString::fromLocal8Bit(qgetenv("DOOR_SESSION_LOG_DIR")).trimmed();
    if (!forced.isEmpty()) {
        dir = forced;
    }
    if (dir.isEmpty()) {
        dir = QDir::currentPath();
    }

    QDir().mkpath(dir);
    const QString path = QDir(dir).absoluteFilePath(QStringLiteral("door.log"));
    if (path == m_path && m_sessionStarted) {
        return;
    }

    m_path = path;
    if (!m_sessionStarted) {
        writeRawLine(QStringLiteral("\\o DOOR session start %1")
                         .arg(QDateTime::currentDateTime().toString(Qt::ISODate)));
        m_sessionStarted = true;
    }
    writeRawLine(QStringLiteral("\\o Log file is \"%1\"")
                     .arg(QDir::fromNativeSeparators(m_path)));
}

void SessionLog::writeCommand(const QString &text)
{
    writePrefixed(QStringLiteral("\\i "), text);
}

void SessionLog::writeOutput(const QString &text)
{
    writePrefixed(QStringLiteral("\\o "), text);
}

void SessionLog::writeError(const QString &text)
{
    writePrefixed(QStringLiteral("\\e "), text);
}

QString SessionLog::pyQuote(const QString &value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    escaped.replace(QLatin1Char('\''), QStringLiteral("\\'"));
    escaped.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
    escaped.replace(QLatin1Char('\r'), QStringLiteral("\\r"));
    return QLatin1Char('\'') + escaped + QLatin1Char('\'');
}

void SessionLog::writePrefixed(const QString &prefix, const QString &text)
{
    if (text.isEmpty()) {
        return;
    }

    const QStringList lines = text.split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r'))) {
            line.chop(1);
        }
        writeRawLine(prefix + line);
    }
}

void SessionLog::writeRawLine(const QString &line)
{
    if (!loggingEnabled() || m_path.isEmpty()) {
        return;
    }

    QFile file(m_path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        return;
    }

    file.write(line.toUtf8());
    file.write("\n", 1);
    file.flush();
}
